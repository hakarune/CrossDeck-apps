// Jigsaw for CrossDeck: pick a picture, then put the pieces back in place.
// Ported from CrossRetro's kids Jigsaw. GPL-3.0-or-later.
#include "deckpp.h"
#include "kids/KidsArt.h"
#include "kids/kidsdeck.h"
#include "logic.h"

namespace {

const char* const kHowTo[] = {
    "FIRST PICK A PICTURE. WITH THE BUTTONS: PREV AND NEXT CHANGE IT, SELECT PLAYS WITH IT.",
    "THE PICTURE IS CUT INTO JIGSAW PIECES. TAP A PIECE IN THE TRAY, THEN TAP WHERE IT GOES IN THE PICTURE.",
    "WITH THE BUTTONS: PREV AND NEXT PICK A TRAY PIECE OR A SPOT ON THE PICTURE, AND SELECT PICKS IT UP OR PUTS IT DOWN.",
    "A PIECE ONLY FITS IN ITS OWN PLACE. MORE PIECES SHOWS THE REST WHEN THEY DO NOT ALL FIT BELOW.",
};

constexpr int kMargin = 24;
constexpr int kGap = 8;
constexpr int kMoreH = 36;
constexpr int kTrayH = 184;
constexpr int kSlotGap = 6;
constexpr int kMaxBoxW = 432;
constexpr int kMaxBoxH = 380;
constexpr int kMaxBoardBytes = jigsaw::strideFor(kMaxBoxH) * kMaxBoxH;

jigsaw::Game game;
uint8_t bits[kMaxBoardBytes];
uint8_t gray[kidsart::kBigSide];
jigsaw::Cuts cuts;
int16_t trayColumn[jigsaw::kMaxWidth];

// Working out which piece owns a pixel is slow on the reader, so the board and
// the tray pieces are kept as drawn. A placed piece redraws only its own part
// of the board.
alignas(8) uint8_t composed[kMaxBoardBytes];
// While a picture is shrunk into bits nothing is drawn yet: the same room then
// holds the decoded picture and what the shrinker needs.
struct Shrinking {
  uint8_t art[kidsart::kBigBytes];
  jigsaw::Shrinker shrinker;
};
static_assert(sizeof(Shrinking) <= sizeof composed, "room for shrinking");
bool composedPlaced[jigsaw::kMaxPieces];
bool composedValid = false;
constexpr int kMaxSlots = 10;
constexpr int kPieceBytes = 2400;
struct PieceImage {
  int8_t piece;  // -1: empty
  int16_t w;
  int16_t h;
  uint8_t bits[kPieceBytes];
};
PieceImage pieceImages[kMaxSlots];
// The owners of the last few rows asked for.
struct OwnerRows {
  int8_t rows[4][kMaxBoxW + 16];
  int kinds[4];
  int from;
  int to;
  int given[2];  // the rows given last
};
OwnerRows owners;

void forgetDrawn() {
  composedValid = false;
  for (PieceImage& image : pieceImages) image.piece = -1;
}

int picture = 0;
int pictureW = 0;
int pictureH = 0;
bool choosing = true;
bool loaded = false;

// Button cursor: a tray slot, MORE PIECES (slot == slots()), or a board cell.
int trayCursor = 0;
int cellCursor = 0;

// A line after a tap or wrong try, cleared on the next move.
const char* note = nullptr;

ui::Rect area;
ui::Rect board;
ui::Rect tray;
ui::Rect moreButton;
ui::Rect chooserPrev;
ui::Rect chooserNext;
ui::Rect chooserPlay;

kidsdeck::State& st() { return kidsdeck::state(); }

int slots() { return jigsaw::traySlots(st().level); }

// The play area kidsdeck::drawPlay will hand us, for fitting before the first draw.
ui::Rect computedArea() {
  const int bodyH = ui::lineHeight(DSN_FONT_BODY);
  const int top = 12 + ui::lineHeight(DSN_FONT_TITLE) + 12;
  const int bottom = ui::height() - ui::hintBand() - 8;
  const int pillH = bodyH + 16;
  const int pillY = bottom - pillH;
  return ui::Rect{kMargin, top + bodyH * 3 + 16, ui::width() - 2 * kMargin, pillY - 12 - (top + bodyH * 3 + 16)};
}

void layoutFor(const ui::Rect& a, int& boxW, int& boxH) {
  boxW = a.w;
  if (boxW > kMaxBoxW) boxW = kMaxBoxW;
  boxH = a.h - kTrayH - kMoreH - 2 * kGap;
  if (boxH < 80) boxH = 80;
  if (boxH > kMaxBoxH) boxH = kMaxBoxH;
}

void layout() {
  int boxW = 0;
  int boxH = 0;
  layoutFor(area, boxW, boxH);
  const int moreY = area.y + area.h - kTrayH - kGap - kMoreH;
  moreButton = ui::Rect{area.x + (area.w - 200) / 2, moreY, 200, kMoreH};
  tray = ui::Rect{area.x, area.y + area.h - kTrayH, area.w, kTrayH};
  const int freeTop = area.y;
  const int freeBottom = moreY - kGap;
  const int bx = area.x + (area.w - boxW) / 2;
  const int by = freeTop + (freeBottom - freeTop - boxH) / 2;
  board = ui::Rect{bx + (boxW - pictureW) / 2, by + (boxH - pictureH) / 2, pictureW, pictureH};
}

ui::Rect slotRect(const int slot) {
  const int cols = jigsaw::trayColumns(st().level);
  const int w = (tray.w - kSlotGap * (cols - 1)) / cols;
  const int h = (tray.h - kSlotGap) / 2;
  return ui::Rect{tray.x + (slot % cols) * (w + kSlotGap), tray.y + (slot / cols) * (h + kSlotGap), w, h};
}

bool hasMore() { return jigsaw::morePieces(game, slots()); }

void fixTrayCursor() {
  const int entries = slots() + (hasMore() ? 1 : 0);
  if (entries <= 0) {
    trayCursor = 0;
    return;
  }
  if (trayCursor < 0) trayCursor = 0;
  if (trayCursor >= entries) trayCursor = entries - 1;
  for (int i = 0; i < entries; ++i) {
    const int at = (trayCursor + i) % entries;
    if (at == slots()) {
      if (hasMore()) {
        trayCursor = at;
        return;
      }
    } else if (jigsaw::trayPiece(game, slots(), at) >= 0) {
      trayCursor = at;
      return;
    }
  }
}

void fixCellCursor() {
  const int n = jigsaw::pieceCount(game);
  if (n <= 0) {
    cellCursor = 0;
    return;
  }
  cellCursor %= n;
  if (cellCursor < 0) cellCursor += n;
  for (int i = 0; i < n && game.placed[cellCursor]; ++i) cellCursor = (cellCursor + 1) % n;
}

// What the shrinker gives for a black and white picture that grows: each pixel
// again and again. It asks less of the reader.
bool enlarge(const jigsaw::Fit& f, const uint8_t* art) {
  if (f.w < 1 || f.h < 1 || f.w > kMaxBoxW || f.h > kMaxBoxH) return false;
  const int stride = jigsaw::strideFor(f.w);
  std::memset(bits, 0, static_cast<size_t>(stride * f.h));
  int drawn = -1;
  for (int y = 0; y < f.h; ++y) {
    const int sy = f.cropY + y * f.cropH / f.h;
    uint8_t* row = bits + y * stride;
    if (sy == drawn) {
      std::memcpy(row, row - stride, static_cast<size_t>(stride));
      continue;
    }
    drawn = sy;
    const uint8_t* from = art + sy * (kidsart::kBigSide / 8);
    int part = 0;
    int sx = f.cropX;
    for (int x = 0; x < f.w; ++x) {
      if ((from[sx >> 3] >> (7 - (sx & 7))) & 1) row[x >> 3] |= static_cast<uint8_t>(0x80 >> (x & 7));
      for (part += f.cropW; part >= f.w; part -= f.w) ++sx;
    }
  }
  return true;
}

void choose(const int index) {
  const int count = kidsart::bigCount();
  if (count < 1) {
    loaded = false;
    return;
  }
  picture = ((index % count) + count) % count;
  loaded = false;
  forgetDrawn();
  auto& work = *reinterpret_cast<Shrinking*>(composed);
  if (!kidsart::decodeBig(picture, work.art)) return;
  int boxW = 0;
  int boxH = 0;
  layoutFor(computedArea(), boxW, boxH);
  const jigsaw::Fit f = jigsaw::fit(kidsart::kBigSide, kidsart::kBigSide, boxW, boxH);
  const bool grows = f.w >= f.cropW && f.h >= f.cropH;
  const bool ok = grows ? enlarge(f, work.art) : work.shrinker.run(
      f,
      [&work](const int sy, uint8_t* out) {
        for (int x = 0; x < kidsart::kBigSide; ++x) out[x] = kidsart::inkAt(work.art, x, sy) ? 0 : 255;
        return true;
      },
      gray, bits);
  if (!ok) return;
  pictureW = f.w;
  pictureH = f.h;
  loaded = true;
}

bool startPuzzle() {
  if (!loaded) return false;
  jigsaw::start(game, st().level, st().rng, pictureW, pictureH);
  jigsaw::makeCuts(cuts, game);
  forgetDrawn();
  choosing = false;
  note = nullptr;
  trayCursor = 0;
  cellCursor = 0;
  return true;
}

void newGame() {
  const int start = game.cols > 0 && jigsaw::solved(game) ? picture + 1 : picture;
  choosing = true;
  loaded = false;
  note = nullptr;
  trayCursor = 0;
  cellCursor = 0;
  game = jigsaw::Game{};
  choose(start);
}

bool over() { return !choosing && jigsaw::solved(game); }
int winner() { return 0; }
int toAct() { return 0; }
void deviceStep() {}

void drawButton(const ui::Rect& r, const char* label, const uint8_t font, const bool focused) {
  ui::fill(r, DSN_COLOR_LIGHT_GRAY);
  ui::frame(r, DSN_COLOR_BLACK, 2, 10);
  ui::text(r, label, font, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
  if (focused) ui::frame(ui::Rect{r.x - 4, r.y - 4, r.w + 8, r.h + 8}, DSN_COLOR_DARK_GRAY, 2, 12);
}

void drawChooser() {
  const int btnH = 44;
  const int rowH = 44;
  chooserPlay = ui::Rect{area.x + (area.w - 260) / 2, area.y + area.h - btnH, 260, btnH};
  const int rowY = chooserPlay.y - kGap - rowH;
  chooserPrev = ui::Rect{area.x, rowY, rowH, rowH};
  chooserNext = ui::Rect{area.x + area.w - rowH, rowY, rowH, rowH};
  const ui::Rect nameRect{chooserPrev.x + rowH + kGap, rowY, area.w - 2 * (rowH + kGap), rowH};

  const int roomTop = area.y;
  const int roomBottom = rowY - kGap;
  const int roomH = roomBottom - roomTop;
  if (loaded && pictureW > 0 && pictureH > 0 && roomH > 0) {
    int dw = pictureW;
    int dh = pictureH;
    if (dw > area.w || dh > roomH) {
      if (static_cast<int32_t>(pictureW) * roomH > static_cast<int32_t>(pictureH) * area.w) {
        dw = area.w;
        dh = pictureH * area.w / pictureW;
      } else {
        dh = roomH;
        dw = pictureW * roomH / pictureH;
      }
    }
    if (dw < 1) dw = 1;
    if (dh < 1) dh = 1;
    const ui::Rect preview{area.x + (area.w - dw) / 2, roomTop + (roomH - dh) / 2, dw, dh};
    ui::picture(preview, bits, pictureW, pictureH, dw != pictureW || dh != pictureH);
    ui::frame(ui::Rect{preview.x - 3, preview.y - 3, preview.w + 6, preview.h + 6}, DSN_COLOR_BLACK, 2, 0);
  }

  drawButton(chooserPrev, "<", DSN_FONT_TITLE, false);
  drawButton(chooserNext, ">", DSN_FONT_TITLE, false);
  ui::Str<48> name;
  name.add("THE ").add(kidsart::bigLabel(picture));
  ui::text(nameRect, name.c_str(), DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
  drawButton(chooserPlay, loaded ? "PLAY WITH THIS ONE" : "CANNOT READ THIS ONE", DSN_FONT_BODY, false);
}

bool same(const int8_t* row, const int piece, const int count) {
  for (int i = 0; i < count; ++i) {
    if (row[i] != piece) return false;
  }
  return true;
}

void startOwners(const int from, const int to) {
  owners.from = from;
  owners.to = to;
  owners.given[0] = owners.given[1] = -1;
  for (int& kind : owners.kinds) kind = -2;
}

// The last three rows given stay as they are.
const int8_t* ownersOf(const int y) {
  const int kind = jigsaw::rowKind(cuts, y);
  int at = 0;
  while (at < 4 && owners.kinds[at] != kind) ++at;
  if (at == 4) {
    at = 0;
    while (at == owners.given[0] || at == owners.given[1]) ++at;
    owners.kinds[at] = kind;
    jigsaw::ownerRow(game, cuts, y, owners.from, owners.to, owners.rows[at]);
  }
  owners.given[0] = owners.given[1];
  owners.given[1] = at;
  return owners.rows[at];
}

// Draws part of the board into `composed`: ink where a piece is placed, and
// the outline of its place, with a faint picture below Hard, where it is not.
// It starts and ends on whole bytes.
void composeBoard(int x0, const int y0, int x1, const int y1) {
  const int stride = jigsaw::strideFor(pictureW);
  const uint8_t faint = st().level != kids::Level::Hard ? 0xAA : 0;
  x0 &= ~7;
  x1 = (x1 + 7) & ~7;
  if (x1 > pictureW) x1 = pictureW;
  startOwners(x0 - 1, x1 + 1);  // one column more on either side
  const int n = x1 - x0;
  const int8_t* above = ownersOf(y0 - 1);
  const int8_t* here = ownersOf(y0);
  for (int y = y0; y < y1; ++y) {
    const int8_t* const below = ownersOf(y + 1);
    const bool alike = above == here && below == here;
    uint8_t* row = composed + y * stride + (x0 >> 3);
    const uint8_t* ink = bits + y * stride + (x0 >> 3);
    const uint8_t keep = (y & 1) == 0 ? faint : 0;
    for (int x = 0; x < n; x += 8, ++row, ++ink) {
      const int8_t* at = here + 1 + x;
      const int count = n - x < 8 ? n - x : 8;
      // Most bytes lie inside one piece, rows above and below included.
      const int piece = at[0];
      const bool inside = at[-1] == piece && same(at + 1, piece, count) &&
                          (alike || (same(above + 1 + x, piece, count) && same(below + 1 + x, piece, count)));
      if (inside) {
        *row = piece < 0 || game.placed[piece] ? *ink : static_cast<uint8_t>(*ink & keep);
        continue;
      }
      uint8_t out = 0;
      for (int i = 0; i < count; ++i) {
        const int p = at[i];
        const uint8_t bit = static_cast<uint8_t>(0x80 >> i);
        if (p < 0 || game.placed[p]) {
          out |= static_cast<uint8_t>(*ink & bit);
        } else if (at[i - 1] != p || at[i + 1] != p || above[1 + x + i] != p || below[1 + x + i] != p) {
          out |= bit;
        } else {
          out |= static_cast<uint8_t>(*ink & keep & bit);
        }
      }
      *row = out;
    }
    above = here;
    here = below;
  }
}

void drawBoard() {
  if (!jigsaw::cutsMatch(cuts, game)) {
    jigsaw::makeCuts(cuts, game);
    forgetDrawn();
  }
  if (pictureW < 1 || pictureH < 1 || pictureW > kMaxBoxW) return;
  if (!composedValid) composeBoard(0, 0, pictureW, pictureH);
  for (int piece = 0; piece < jigsaw::pieceCount(game); ++piece) {
    if (composedValid && composedPlaced[piece] != game.placed[piece]) {
      const jigsaw::Box box = jigsaw::pieceBox(game, piece);
      composeBoard(box.x0, box.y0, box.x1, box.y1);
    }
    composedPlaced[piece] = game.placed[piece];
  }
  composedValid = true;
  ui::picture(ui::Rect{board.x, board.y, pictureW, pictureH}, composed, pictureW, pictureH, false);
  ui::frame(ui::Rect{board.x - 3, board.y - 3, board.w + 6, board.h + 6}, DSN_COLOR_BLACK, 2, 0);
  if (!ui::hasTouch() && game.selected >= 0 && game.cols > 0) {
    const int c = cellCursor % game.cols;
    const int r = cellCursor / game.cols;
    const int x0 = board.x + jigsaw::edgeX(game, c);
    const int x1 = board.x + jigsaw::edgeX(game, c + 1);
    const int y0 = board.y + jigsaw::edgeY(game, r);
    const int y1 = board.y + jigsaw::edgeY(game, r + 1);
    ui::frame(ui::Rect{x0 + 1, y0 + 1, x1 - x0 - 2, y1 - y0 - 2}, DSN_COLOR_DARK_GRAY, 3, 6);
  }
}

void drawPiece(const int piece, const ui::Rect& r) {
  const jigsaw::Box box = jigsaw::pieceBox(game, piece);
  const int bw = box.width();
  const int bh = box.height();
  if (bw < 1 || bh < 1) return;
  const int roomW = r.w - 8;
  const int roomH = r.h - 8;
  if (roomW < 1 || roomH < 1) return;
  int dw = bw;
  int dh = bh;
  if (dw > roomW || dh > roomH) {
    if (static_cast<int32_t>(bw) * roomH > static_cast<int32_t>(bh) * roomW) {
      dw = roomW;
      dh = bh * roomW / bw;
    } else {
      dh = roomH;
      dw = bw * roomH / bh;
    }
  }
  if (dw < 1 || dh < 1 || dw > jigsaw::kMaxWidth) return;
  const int stride = jigsaw::strideFor(dw);
  const int x0 = r.x + (r.w - dw) / 2;
  const int y0 = r.y + (r.h - dh) / 2;
  if (stride * dh > kPieceBytes) return;

  PieceImage* image = nullptr;
  for (PieceImage& kept : pieceImages) {
    if (kept.piece == piece && kept.w == dw && kept.h == dh) image = &kept;
  }
  if (image == nullptr) {
    // Take the place of a piece that is not in the tray now.
    for (PieceImage& kept : pieceImages) {
      bool shown = false;
      for (int slot = 0; slot < slots(); ++slot) {
        shown = shown || (kept.piece >= 0 && jigsaw::trayPiece(game, slots(), slot) == kept.piece);
      }
      if (!shown) image = &kept;
    }
    if (image == nullptr) return;
    image->piece = static_cast<int8_t>(piece);
    image->w = static_cast<int16_t>(dw);
    image->h = static_cast<int16_t>(dh);
    std::memset(image->bits, 0, sizeof image->bits);
    const int cut = (bw + dw - 1) / dw;
    if (bw + 2 * cut > static_cast<int>(sizeof owners.rows[0])) return;
    const int picStride = jigsaw::strideFor(pictureW);
    // Column 0 of the owners is `cut` to the left of the piece's box.
    for (int dx = 0; dx < dw; ++dx) trayColumn[dx] = static_cast<int16_t>(cut + dx * bw / dw);
    const int from = box.x0 - cut;
    startOwners(from, box.x1 + cut);
    for (int dy = 0; dy < dh; ++dy) {
      const int py = box.y0 + dy * bh / dh;
      uint8_t* out = image->bits + dy * stride;
      const int8_t* const above = ownersOf(py - cut);
      const int8_t* const here = ownersOf(py);
      const int8_t* const below = ownersOf(py + cut);
      const uint8_t* const ink = bits + py * picStride;
      for (int dx = 0; dx < dw; ++dx) {
        const int at = trayColumn[dx];
        if (here[at] != piece) continue;
        if (here[at - cut] != piece || here[at + cut] != piece || above[at] != piece || below[at] != piece ||
            jigsaw::inkAt(ink, picStride, from + at, 0)) {
          out[dx >> 3] |= static_cast<uint8_t>(0x80 >> (dx & 7));
        }
      }
    }
  }
  ui::picture(ui::Rect{x0, y0, dw, dh}, image->bits, dw, dh, false);
}

bool slotHasCursor() {
  return trayCursor >= 0 && trayCursor < slots() && jigsaw::trayPiece(game, slots(), trayCursor) >= 0;
}

void drawTray() {
  if (!jigsaw::cutsMatch(cuts, game)) jigsaw::makeCuts(cuts, game);
  const int n = slots();
  const bool buttons = !ui::hasTouch();
  for (int slot = 0; slot < n; ++slot) {
    const int piece = jigsaw::trayPiece(game, n, slot);
    if (piece < 0) continue;
    const ui::Rect r = slotRect(slot);
    drawPiece(piece, r);
    if (piece == game.selected) ui::frame(r, DSN_COLOR_BLACK, 4, 10);
  }
  if (buttons && game.selected < 0 && slotHasCursor()) {
    const ui::Rect r = slotRect(trayCursor);
    ui::frame(ui::Rect{r.x - 3, r.y - 3, r.w + 6, r.h + 6}, DSN_COLOR_DARK_GRAY, 2, 10);
  }
  if (hasMore()) {
    const bool focused = buttons && game.selected < 0 && trayCursor == n;
    drawButton(moreButton, "MORE PIECES", DSN_FONT_BODY, focused);
  }
}

void drawPlay(const ui::Rect& r) {
  area = r;
  if (choosing) {
    drawChooser();
    return;
  }
  layout();
  drawBoard();
  drawTray();
}

bool startFromChooser() { return startPuzzle(); }

bool onTap(const int x, const int y) {
  if (choosing) {
    if (chooserPrev.contains(x, y)) {
      choose(picture - 1);
      return true;
    }
    if (chooserNext.contains(x, y)) {
      choose(picture + 1);
      return true;
    }
    if (chooserPlay.contains(x, y) && loaded) return startFromChooser();
    return false;
  }
  note = nullptr;
  const int n = slots();
  if (hasMore() && moreButton.contains(x, y)) {
    jigsaw::nextPieces(game, n);
    if (trayCursor == n) trayCursor = 0;
    fixTrayCursor();
    return true;
  }
  if (tray.contains(x, y)) {
    for (int slot = 0; slot < n; ++slot) {
      if (slotRect(slot).contains(x, y)) {
        if (!jigsaw::select(game, n, slot)) return false;
        if (game.selected >= 0) {
          cellCursor = 0;
          fixCellCursor();
        }
        return true;
      }
    }
    return false;
  }
  if (board.contains(x, y)) {
    if (game.selected < 0) {
      note = ui::say("TAP A PIECE FIRST", "PICK A PIECE FIRST");
      return true;
    }
    const jigsaw::Drop drop = jigsaw::drop(game, x - board.x, y - board.y);
    if (drop == jigsaw::Drop::Wrong) note = "NOT THERE, TRY AGAIN";
    if (drop == jigsaw::Drop::Placed) fixTrayCursor();
    return drop != jigsaw::Drop::Nothing;
  }
  return false;
}

void moveTrayCursor(const int dir) {
  const int n = slots();
  const int entries = n + (hasMore() ? 1 : 0);
  if (entries <= 0) return;
  for (int step = 0; step < entries; ++step) {
    trayCursor = (trayCursor + (dir > 0 ? 1 : entries - 1)) % entries;
    if (trayCursor == n) {
      if (hasMore()) return;
    } else if (jigsaw::trayPiece(game, n, trayCursor) >= 0) {
      return;
    }
  }
}

void moveCellCursor(const int dir) {
  const int n = jigsaw::pieceCount(game);
  if (n <= 0) return;
  for (int step = 0; step < n; ++step) {
    cellCursor = (cellCursor + (dir > 0 ? 1 : n - 1)) % n;
    if (!game.placed[cellCursor]) return;
  }
}

bool onKey(const uint32_t type) {
  if (choosing) {
    if (type == DSN_EV_PREV) {
      choose(picture - 1);
      return true;
    }
    if (type == DSN_EV_NEXT) {
      choose(picture + 1);
      return true;
    }
    if (type == DSN_EV_CONFIRM) return startFromChooser();
    return false;
  }
  const int n = slots();
  if (game.selected >= 0) {
    if (type == DSN_EV_CONFIRM) {
      note = nullptr;
      if (game.cols == 0 || game.rows == 0) return false;
      fixCellCursor();
      const int c = cellCursor % game.cols;
      const int r = cellCursor / game.cols;
      const int x = (jigsaw::edgeX(game, c) + jigsaw::edgeX(game, c + 1)) / 2;
      const int y = (jigsaw::edgeY(game, r) + jigsaw::edgeY(game, r + 1)) / 2;
      const jigsaw::Drop drop = jigsaw::drop(game, x, y);
      if (drop == jigsaw::Drop::Wrong) {
        note = "NOT THERE, TRY AGAIN";
        return true;
      }
      if (drop == jigsaw::Drop::Placed) {
        fixTrayCursor();
        return true;
      }
      return false;
    }
    if (type == DSN_EV_PREV || type == DSN_EV_NEXT) {
      moveCellCursor(type == DSN_EV_NEXT ? 1 : -1);
      return true;
    }
    return false;
  }
  if (type == DSN_EV_CONFIRM) {
    if (hasMore() && trayCursor == n) {
      jigsaw::nextPieces(game, n);
      trayCursor = 0;
      fixTrayCursor();
      return true;
    }
    if (trayCursor >= 0 && trayCursor < n && jigsaw::select(game, n, trayCursor)) {
      if (game.selected >= 0) {
        cellCursor = 0;
        fixCellCursor();
        note = nullptr;
        return true;
      }
    }
    return false;
  }
  if (type == DSN_EV_PREV || type == DSN_EV_NEXT) {
    moveTrayCursor(type == DSN_EV_NEXT ? 1 : -1);
    return true;
  }
  return false;
}

void statusLine(ui::Str<96>& out) {
  if (choosing) {
    out.add("PICTURE ").add(picture + 1).add(" OF ").add(kidsart::bigCount());
    return;
  }
  const int total = jigsaw::pieceCount(game);
  const int placed = total - game.trayCount;
  if (note != nullptr) {
    out.add(note).add(" - ");
  } else if (game.selected >= 0) {
    out.add(ui::hasTouch() ? "TAP WHERE IT GOES" : "MOVE IT INTO PLACE").add(" - ");
  } else {
    out.add(ui::hasTouch() ? "TAP A PIECE" : "PICK A PIECE").add(" - ");
  }
  out.add(placed).add(" OF ").add(total).add(" PLACED");
}

void resultLine(ui::Str<96>& out) {
  const int pieces = jigsaw::pieceCount(game);
  out.add(pieces).add(" PIECES, ");
  if (game.wrong == 0) {
    out.add("NOT ONE WRONG");
  } else {
    out.add(game.wrong).add(" WRONG TRIES");
  }
}

}  // namespace

int main() {
  static const kidsdeck::Game g = {
      "JIGSAW", kHowTo, 4, false, false, {"6 PIECES", "12 PIECES", "24 PIECES"},
      "Menu\nSelect\nPrev\nNext",
      newGame, over, winner, toAct, deviceStep, drawPlay, onTap, onKey, statusLine, resultLine,
  };
  return kidsdeck::run(g);
}
