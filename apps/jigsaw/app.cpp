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
constexpr int kBandRows = 16;
constexpr int kMaxBoxW = 432;
constexpr int kMaxBoxH = 380;
constexpr int kMaxBoardBytes = jigsaw::strideFor(kMaxBoxH) * kMaxBoxH;
constexpr int kBandBytes = jigsaw::strideFor(jigsaw::kMaxWidth) * kBandRows;
static_assert(kBandBytes <= kidsart::kBigBytes, "band scratch does not fit in the art buffer");

jigsaw::Game game;
// The decoded picture is only needed while shrinking it into bits; drawBoard
// and drawPiece then reuse the same buffer as their band scratch.
uint8_t art[kidsart::kBigBytes];
uint8_t bits[kMaxBoardBytes];
uint8_t gray[kidsart::kBigSide];
jigsaw::Shrinker shrinker;
jigsaw::Cuts cuts;
int16_t trayColumn[jigsaw::kMaxWidth];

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

void choose(const int index) {
  const int count = kidsart::bigCount();
  if (count < 1) {
    loaded = false;
    return;
  }
  picture = ((index % count) + count) % count;
  loaded = false;
  if (!kidsart::decodeBig(picture, art)) return;
  int boxW = 0;
  int boxH = 0;
  layoutFor(computedArea(), boxW, boxH);
  const jigsaw::Fit f = jigsaw::fit(kidsart::kBigSide, kidsart::kBigSide, boxW, boxH);
  const bool ok = shrinker.run(
      f,
      [](const int sy, uint8_t* out) {
        for (int x = 0; x < kidsart::kBigSide; ++x) out[x] = kidsart::inkAt(art, x, sy) ? 0 : 255;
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

void drawBoard() {
  if (!jigsaw::cutsMatch(cuts, game)) jigsaw::makeCuts(cuts, game);
  if (pictureW < 1 || pictureH < 1) return;
  const int picStride = jigsaw::strideFor(pictureW);
  const bool ghost = st().level != kids::Level::Hard;
  for (int y0 = 0; y0 < pictureH; y0 += kBandRows) {
    int rows = pictureH - y0;
    if (rows > kBandRows) rows = kBandRows;
    std::memset(art, 0, static_cast<size_t>(picStride) * static_cast<size_t>(rows));
    for (int dy = 0; dy < rows; ++dy) {
      const int py = y0 + dy;
      uint8_t* row = art + dy * picStride;
      for (int px = 0; px < pictureW; ++px) {
        const bool ink = jigsaw::inkAt(bits, picStride, px, py);
        const int piece = jigsaw::ownerAt(game, cuts, px, py);
        bool black = false;
        if (piece < 0 || game.placed[piece]) {
          black = ink;
        } else {
          black = jigsaw::onCutAt(game, cuts, piece, px, py) ||
                  (ghost && ink && ((px ^ py) & 1) == 0 && (py & 1) == 0);
        }
        if (black) row[px >> 3] |= static_cast<uint8_t>(0x80 >> (px & 7));
      }
    }
    ui::picture(ui::Rect{board.x, board.y + y0, pictureW, rows}, art, pictureW, rows, false);
  }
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
  const int cut = (bw + dw - 1) / dw;
  for (int dx = 0; dx < dw; ++dx) trayColumn[dx] = static_cast<int16_t>(box.x0 + dx * bw / dw);
  const int picStride = jigsaw::strideFor(pictureW);
  const int stride = jigsaw::strideFor(dw);
  const int x0 = r.x + (r.w - dw) / 2;
  const int y0 = r.y + (r.h - dh) / 2;
  for (int dy0 = 0; dy0 < dh; dy0 += kBandRows) {
    int rows = dh - dy0;
    if (rows > kBandRows) rows = kBandRows;
    std::memset(art, 0, static_cast<size_t>(stride) * static_cast<size_t>(rows));
    for (int dy = 0; dy < rows; ++dy) {
      const int py = box.y0 + (dy0 + dy) * bh / dh;
      uint8_t* out = art + dy * stride;
      for (int dx = 0; dx < dw; ++dx) {
        const int px = trayColumn[dx];
        if (jigsaw::ownerAt(game, cuts, px, py) != piece) continue;
        const bool black =
            jigsaw::onCutAt(game, cuts, piece, px, py, cut) || jigsaw::inkAt(bits, picStride, px, py);
        if (black) out[dx >> 3] |= static_cast<uint8_t>(0x80 >> (dx & 7));
      }
    }
    ui::picture(ui::Rect{x0, y0 + dy0, dw, rows}, art, dw, rows, false);
  }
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
      note = "TAP A PIECE FIRST";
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
