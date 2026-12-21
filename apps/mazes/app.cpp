// Mazes for CrossDeck: help a friend find the star. Ported from CrossRetro's
// kids Mazes. GPL-3.0-or-later.
#include "deckpp.h"
#include "kids/KidsArt.h"
#include "kids/kidsdeck.h"
#include "logic.h"

namespace {

const char* const kHowTo[] = {
    "HELP YOUR FRIEND FIND THE WAY FROM THE TOP CORNER TO THE STAR AT THE BOTTOM.",
    "TAP A SQUARE IN A STRAIGHT LINE FROM YOUR FRIEND, WITH NO WALL IN THE WAY, AND THEY WALK THERE. "
    "WITH THE BUTTONS: PREV AND NEXT PICK A SQUARE, SELECT WALKS THERE.",
    "THE DOTS SHOW WHERE YOU HAVE BEEN. EVERY MAZE IS NEW, AND THE LEVEL SETS HOW BIG IT IS.",
};

// Friends who walk the maze: animals with a clear shape at small sizes.
constexpr uint8_t kHeroes[] = {0, 1, 3, 7, 8, 11, 13, 14};
constexpr int kStar = 29;
constexpr int kMaxTargets = 32;

maze::Game game;
ui::Rect area;
// Button cursor: a square the friend can walk to in a straight line.
int cursor = 0;

kidsdeck::State& st() { return kidsdeck::state(); }

void layout(int& left, int& top, int& cell) {
  const int cols = game.cols < 1 ? 1 : game.cols;
  const int rows = game.rows < 1 ? 1 : game.rows;
  cell = area.w / cols;
  if (area.h / rows < cell) cell = area.h / rows;
  if (cell < 1) cell = 1;
  left = area.x + (area.w - cell * cols) / 2;
  top = area.y + (area.h - cell * rows) / 2;
}

// Every square in a straight, open line from the friend, nearest first.
int buildTargets(uint8_t* tx, uint8_t* ty) {
  if (maze::solved(game)) return 0;
  const int dxs[4] = {1, 0, -1, 0};
  const int dys[4] = {0, 1, 0, -1};
  int n = 0;
  for (int d = 0; d < 4; ++d) {
    int x = game.x;
    int y = game.y;
    while (n < kMaxTargets && !maze::wall(game, x, y, dxs[d], dys[d])) {
      x += dxs[d];
      y += dys[d];
      tx[n] = static_cast<uint8_t>(x);
      ty[n] = static_cast<uint8_t>(y);
      ++n;
    }
  }
  return n;
}

void newGame() {
  const uint8_t hero = kHeroes[st().rng.below(static_cast<int>(sizeof(kHeroes)))];
  maze::generate(game, st().level, st().rng, hero);
  cursor = 0;
}

bool over() { return maze::solved(game); }
int winner() { return 0; }
int toAct() { return 0; }

void drawPlay(const ui::Rect& r) {
  area = r;
  int left = 0;
  int top = 0;
  int cell = 1;
  layout(left, top, cell);
  const int weight = cell >= 50 ? 5 : 4;
  for (int y = 0; y < game.rows; ++y) {
    for (int x = 0; x < game.cols; ++x) {
      const uint8_t here = game.cell[y * game.cols + x];
      const int px = left + x * cell;
      const int py = top + y * cell;
      if (here & maze::kVisited) {
        const int radius = cell / 9 < 3 ? 3 : cell / 9;
        const int side = radius * 2;
        dsn_fill_round(static_cast<int16_t>(px + cell / 2 - radius),
                       static_cast<int16_t>(py + cell / 2 - radius), static_cast<int16_t>(side),
                       static_cast<int16_t>(side), DSN_COLOR_BLACK, static_cast<uint8_t>(radius), 15);
      }
      if (here & maze::kRight) {
        ui::fill(ui::Rect{px + cell - weight / 2, py - weight / 2, weight, cell + weight}, DSN_COLOR_BLACK);
      }
      if (here & maze::kBottom) {
        ui::fill(ui::Rect{px - weight / 2, py + cell - weight / 2, cell + weight, weight}, DSN_COLOR_BLACK);
      }
    }
  }
  // The outer wall's top and left edges, which no square owns.
  ui::fill(ui::Rect{left - weight / 2, top - weight / 2, cell * game.cols + weight, weight}, DSN_COLOR_BLACK);
  ui::fill(ui::Rect{left - weight / 2, top - weight / 2, weight, cell * game.rows + weight}, DSN_COLOR_BLACK);

  const int pad = weight + 1;
  const int gx = left + (game.cols - 1) * cell;
  const int gy = top + (game.rows - 1) * cell;
  const int inner = cell - pad * 2;
  if (!maze::solved(game)) {
    ui::picture(ui::Rect{gx + pad, gy + pad, inner, inner}, kidsart::cardBits(kStar), kidsart::kCardSide,
                kidsart::kCardSide, true);
  }
  if (!ui::hasTouch()) {
    uint8_t tx[kMaxTargets];
    uint8_t ty[kMaxTargets];
    const int n = buildTargets(tx, ty);
    if (n > 0) {
      if (cursor >= n) cursor = n - 1;
      if (cursor < 0) cursor = 0;
      ui::frame(ui::Rect{left + tx[cursor] * cell + 2, top + ty[cursor] * cell + 2, cell - 4, cell - 4},
                DSN_COLOR_BLACK, 2, 6);
    }
  }
  const int hx = left + game.x * cell;
  const int hy = top + game.y * cell;
  ui::fill(ui::Rect{hx + pad, hy + pad, inner, inner}, DSN_COLOR_WHITE);
  ui::picture(ui::Rect{hx + pad, hy + pad, inner, inner}, kidsart::cardBits(game.hero), kidsart::kCardSide,
              kidsart::kCardSide, true);
}

bool onTap(const int x, const int y) {
  int left = 0;
  int top = 0;
  int cell = 1;
  layout(left, top, cell);
  if (x < left || y < top) return false;
  const int cx = (x - left) / cell;
  const int cy = (y - top) / cell;
  if (!maze::walk(game, cx, cy)) return false;
  cursor = 0;
  return true;
}

bool onKey(const uint32_t type) {
  uint8_t tx[kMaxTargets];
  uint8_t ty[kMaxTargets];
  const int n = buildTargets(tx, ty);
  if (n == 0) return false;
  if (cursor >= n) cursor = n - 1;
  if (cursor < 0) cursor = 0;
  if (type == DSN_EV_CONFIRM) {
    if (!maze::walk(game, tx[cursor], ty[cursor])) return false;
    cursor = 0;
    return true;
  }
  cursor = (cursor + (type == DSN_EV_NEXT ? 1 : n - 1)) % n;
  return true;
}

void statusLine(ui::Str<96>& out) {
  out.add("STEPS: ").add(game.steps).add(". TAKE THE ").add(kidsart::cardLabel(game.hero)).add(" TO THE STAR");
}

void resultLine(ui::Str<96>& out) {
  out.add("THE ").add(kidsart::cardLabel(game.hero)).add(" FOUND THE STAR IN ").add(game.steps).add(" STEPS");
}

}  // namespace

int main() {
  static const kidsdeck::Game g = {
      "MAZES", kHowTo, 3, false, false, {"SMALL", "MEDIUM", "BIG"},
      "Menu\nWalk\nPrev\nNext",
      newGame, over, winner, toAct, nullptr, drawPlay, onTap, onKey, statusLine, resultLine,
  };
  return kidsdeck::run(g);
}
