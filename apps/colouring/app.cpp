// Colouring for CrossDeck: choose a shade and tap a space in an outline picture.
// After CrossRetro's kids Colouring. GPL-3.0-or-later.
#include "deckpp.h"
#include "kids/kidsdeck.h"
#include "logic.h"

namespace {

const char* const kHowTo[] = {
    "TAP A SHADE AT THE BOTTOM, THEN TAP A SPACE IN THE PICTURE TO FILL IT. WHITE RUBS IT OUT AGAIN.",
    "WITH THE BUTTONS: LEFT AND RIGHT CHANGE THE SHADE, UP AND DOWN GO FROM SPACE TO SPACE, AND SELECT FILLS IT.",
    "UNDO TAKES BACK WHAT YOU DID LAST. NEXT BRINGS ANOTHER PICTURE. TAP DONE WHEN YOURS IS FINISHED.",
    "THE LEVEL CHOOSES PICTURES WITH BIGGER OR SMALLER SPACES.",
};

enum Button : int { Next, Undo, Done, kButtons };
const char* const kButtonNames[kButtons] = {"NEXT", "UNDO", "DONE"};

constexpr int kAcross = 8;  // shades in a row
constexpr int kDown = colouring::kShades / kAcross;
constexpr int kGap = 6;
constexpr int kMaxSwatch = 48;

colouring::Game game;
alignas(4) uint8_t page[colouring::kPageBytes];
alignas(4) uint8_t swatch[(kMaxSwatch + 7) / 8 * kMaxSwatch];
int turns[3];     // pictures seen, by level
int startedLevel = -1;
int cursor = 0;   // button readers: a button, then kButtons + the space less one
ui::Rect board;
ui::Rect swatches[colouring::kShades];
ui::Rect buttons[kButtons];

kidsdeck::State& st() { return kidsdeck::state(); }

void layout(const ui::Rect& area) {
  const int buttonH = 42;
  int size = (area.w - (kAcross - 1) * kGap) / kAcross;
  if (size > kMaxSwatch) size = kMaxSwatch;
  const int paletteH = kDown * size + (kDown - 1) * kGap;
  int side = area.w;
  const int room = area.h - paletteH - buttonH - 2 * 6;
  if (side > room) side = room;
  if (side > colouring::kSide) side = colouring::kSide;
  const int spare = area.h - side - paletteH - buttonH;
  board = ui::Rect{area.x + (area.w - side) / 2, area.y, side, side};
  const int paletteY = board.y + side + spare / 2;
  const int left = area.x + (area.w - kAcross * size - (kAcross - 1) * kGap) / 2;
  for (int i = 0; i < colouring::kShades; ++i) {
    swatches[i] = ui::Rect{left + i % kAcross * (size + kGap), paletteY + i / kAcross * (size + kGap), size, size};
  }
  const int w = (area.w - (kButtons - 1) * 12) / kButtons;
  for (int i = 0; i < kButtons; ++i) {
    buttons[i] = ui::Rect{area.x + i * (w + 12), area.y + area.h - buttonH, w, buttonH};
  }
}

void open(const int picture) {
  colouring::start(game, picture);
  colouring::drawPage(game, page);
  cursor = kButtons;
}

void nextPicture() {
  const int level = kids::levelIndex(st().level);
  startedLevel = level;
  open(colouring::pictureFor(st().level, turns[level]++));
}

void newGame() {
  // A picture that was left for the menu is still there.
  if (startedLevel == kids::levelIndex(st().level) && !game.done && game.filled > 0) return;
  nextPicture();
}

bool over() { return game.done != 0; }
int winner() { return 0; }
int toAct() { return 0; }
void deviceStep() {}

void drawShade(const int shade) {
  const ui::Rect& r = swatches[shade];
  const int stride = (r.w + 7) / 8;
  for (int y = 0; y < r.h; ++y) {
    for (int x = 0; x < stride; ++x) swatch[y * stride + x] = colouring::kTiles[shade][y & 7];
  }
  ui::picture(r, swatch, r.w, r.h);
  ui::frame(r, DSN_COLOR_BLACK, 2);
  if (game.brush == shade) {
    // White between the frames, so that it shows round a black shade too.
    ui::frame(ui::Rect{r.x + 2, r.y + 2, r.w - 4, r.h - 4}, DSN_COLOR_WHITE, 3);
    ui::frame(ui::Rect{r.x - 3, r.y - 3, r.w + 6, r.h + 6}, DSN_COLOR_BLACK, 5);
  }
}

void drawBoard(const ui::Rect& r) {
  ui::picture(r, page, colouring::kSide, colouring::kSide, r.w != colouring::kSide);
}

void drawPlay(const ui::Rect& area) {
  layout(area);
  drawBoard(board);
  for (int i = 0; i < colouring::kShades; ++i) drawShade(i);
  const bool keys = !ui::hasTouch();
  for (int i = 0; i < kButtons; ++i) {
    ui::frame(buttons[i], DSN_COLOR_BLACK, keys && cursor == i ? 5 : 2, 12);
    ui::text(buttons[i], kButtonNames[i], DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
  }
  if (keys && cursor >= kButtons) {
    const colouring::Mark mark = colouring::pictureOf(game).marks[cursor - kButtons];
    const int x = board.x + mark.x * board.w / colouring::kSide;
    const int y = board.y + mark.y * board.h / colouring::kSide;
    const ui::Rect at{x - 9, y - 9, 18, 18};
    ui::fill(at, DSN_COLOR_WHITE);
    ui::frame(at, DSN_COLOR_BLACK, 4, 4);
  }
}

bool fillSpace(const int space) {
  if (!colouring::fill(game, space)) return false;
  colouring::drawSpace(game, page, space);
  return true;
}

bool press(const int button) {
  if (button == Next) {
    nextPicture();
    return true;
  }
  if (button == Undo) {
    const int space = colouring::undo(game);
    if (space > 0) colouring::drawSpace(game, page, space);
    return space > 0;
  }
  game.done = 1;
  return true;
}

bool onTap(const int x, const int y) {
  for (int i = 0; i < colouring::kShades; ++i) {
    const ui::Rect& r = swatches[i];
    if (!ui::Rect{r.x - kGap / 2, r.y - kGap / 2, r.w + kGap, r.h + kGap}.contains(x, y)) continue;
    if (game.brush == i) return false;
    game.brush = static_cast<uint8_t>(i);
    return true;
  }
  for (int i = 0; i < kButtons; ++i) {
    if (buttons[i].contains(x, y)) return press(i);
  }
  if (!board.contains(x, y)) return false;
  const int px = (x - board.x) * colouring::kSide / board.w;
  const int py = (y - board.y) * colouring::kSide / board.h;
  return fillSpace(colouring::spaceNear(colouring::pictureOf(game), px, py));
}

bool onKey(const uint32_t type) {
  if (type == DSN_EV_CONFIRM) return cursor < kButtons ? press(cursor) : fillSpace(cursor - kButtons + 1);
  const bool on = type == DSN_EV_NEXT;
  if (st().event & DSN_EV_HORIZONTAL) {
    game.brush = static_cast<uint8_t>((game.brush + (on ? 1 : colouring::kShades - 1)) % colouring::kShades);
    return true;
  }
  const int all = kButtons + colouring::pictureOf(game).spaces;
  cursor = (cursor + (on ? 1 : all - 1)) % all;
  return true;
}

void statusLine(ui::Str<96>& out) {
  out.add(colouring::pictureOf(game).name).add(" - ").add(colouring::kShadeNames[game.brush]);
}

void resultLine(ui::Str<96>& out) { out.add("WHAT A LOVELY ").add(colouring::pictureOf(game).name).add("!"); }

void drawResult(const ui::Rect& area) {
  int side = area.w < area.h ? area.w : area.h;
  if (side > colouring::kSide) side = colouring::kSide;
  const ui::Rect r{area.x + (area.w - side) / 2, area.y + (area.h - side) / 2, side, side};
  drawBoard(r);
}

}  // namespace

int main() {
  static const kidsdeck::Game g = {
      "COLOURING", kHowTo, 4, false, false, {"BIG SPACES", "MEDIUM", "SMALL SPACES"},
      "Menu\nFill\nShade -\nShade +",
      newGame, over, winner, toAct, deviceStep, drawPlay, onTap, onKey, statusLine, resultLine, true, drawResult,
  };
  return kidsdeck::run(g);
}
