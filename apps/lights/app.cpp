// Night Lights for CrossDeck. Ported from CrossRetro's kids Night Lights.
// GPL-3.0-or-later.
#include "deckpp.h"
#include "kids/KidsArt.h"
#include "kids/kidsdeck.h"
#include "logic.h"

namespace {

constexpr int kSun = 30;
constexpr int kMoon = 31;

const char* const kHowTo[] = {
    "IT IS BEDTIME IN TOWN, BUT SOME WINDOWS STILL HAVE THEIR LIGHTS ON. A SUN MEANS ON, A MOON MEANS OFF.",
    "TAP A WINDOW TO SWITCH IT, AND THE WINDOWS ABOVE, BELOW AND BESIDE IT SWITCH TOO.",
    "TURN EVERY LIGHT OFF SO THE TOWN CAN SLEEP. THE LEVEL SETS HOW MANY WINDOWS THERE ARE.",
};

lights::Game game;
ui::Rect area;
// Button cursor: the window Select would switch.
int cursorX = 0;
int cursorY = 0;

kidsdeck::State& st() { return kidsdeck::state(); }

// The square grid, centred in the area, an exact number of cells wide.
ui::Rect gridRect(const ui::Rect& a) {
  const int side = game.side < 1 ? 1 : game.side;
  int span = a.w < a.h ? a.w : a.h;
  span -= span % side;
  return ui::Rect{a.x + (a.w - span) / 2, a.y + (a.h - span) / 2, span, span};
}

void newGame() {
  lights::start(game, st().level, st().rng);
  cursorX = 0;
  cursorY = 0;
}

bool over() { return lights::solved(game); }
int winner() { return 0; }
int toAct() { return 0; }
void deviceStep() {}

void drawPlay(const ui::Rect& r) {
  area = r;
  const int side = game.side < 1 ? 1 : game.side;
  const ui::Rect square = gridRect(r);
  const int cell = square.w / side;
  for (int i = 0; i < side * side; ++i) {
    const ui::Rect window{square.x + (i % side) * cell + 5, square.y + (i / side) * cell + 5, cell - 10,
                          cell - 10};
    // A lit window is white with a sun; a dark one is grey with a moon on a
    // white disc, so the two differ in tone as well as in picture.
    if (game.on[i]) {
      ui::fill(window, DSN_COLOR_WHITE);
      ui::frame(window, DSN_COLOR_BLACK, 4);
      const ui::Rect pic{window.x + 8, window.y + 8, window.w - 16, window.h - 16};
      ui::picture(pic, kidsart::cardBits(kSun), kidsart::kCardSide, kidsart::kCardSide,
                  pic.w < kidsart::kCardSide || pic.h < kidsart::kCardSide);
    } else {
      ui::fill(window, DSN_COLOR_DARK_GRAY);
      const int radius = window.w / 3;
      const int cx = window.x + window.w / 2;
      const int cy = window.y + window.h / 2;
      dsn_fill_round(static_cast<int16_t>(cx - radius), static_cast<int16_t>(cy - radius),
                     static_cast<int16_t>(radius * 2), static_cast<int16_t>(radius * 2), DSN_COLOR_WHITE,
                     static_cast<uint8_t>(radius), 15);
      const int half = radius * 3 / 4;
      const int moon = radius * 3 / 2;
      const ui::Rect moonRect{cx - half, cy - half, moon, moon};
      ui::picture(moonRect, kidsart::cardBits(kMoon), kidsart::kCardSide, kidsart::kCardSide,
                  moonRect.w < kidsart::kCardSide || moonRect.h < kidsart::kCardSide);
    }
  }
  if (!ui::hasTouch() && !lights::solved(game)) {
    const ui::Rect cur{square.x + cursorX * cell + 2, square.y + cursorY * cell + 2, cell - 4, cell - 4};
    ui::frame(cur, DSN_COLOR_BLACK, 3, 6);
  }
}

bool onTap(const int x, const int y) {
  if (game.side < 1 || lights::solved(game)) return false;
  const ui::Rect square = gridRect(area);
  if (!square.contains(x, y)) return false;
  const int cell = square.w / game.side;
  if (cell <= 0) return false;
  const int col = (x - square.x) / cell;
  const int row = (y - square.y) / cell;
  if (!lights::tap(game, col, row)) return false;
  cursorX = col;
  cursorY = row;
  return true;
}

bool onKey(const uint32_t type) {
  const uint32_t key = DSN_EV_TYPE(type);
  if (key == DSN_EV_CONFIRM) return lights::tap(game, cursorX, cursorY);
  // kidsdeck passes PREV/NEXT without the horizontal flag, so walk the windows
  // in reading order; every window stays reachable with the side keys alone.
  const int dir = key == DSN_EV_NEXT ? 1 : -1;
  const int side = game.side < 1 ? 1 : game.side;
  const int count = side * side;
  const int at = (cursorY * side + cursorX + dir + count) % count;
  cursorX = at % side;
  cursorY = at / side;
  return true;
}

void statusLine(ui::Str<96>& out) {
  const int n = lights::lit(game);
  out.add(n).add(n == 1 ? " LIGHT STILL ON" : " LIGHTS STILL ON");
}

void resultLine(ui::Str<96>& out) {
  out.add("ALL LIGHTS OFF IN ").add(game.moves).add(" MOVES");
}

}  // namespace

int main() {
  static const kidsdeck::Game g = {
      "NIGHT LIGHTS", kHowTo, 3, false, false, {"3 BY 3", "4 BY 4", "5 BY 5"},
      "Menu\nToggle\nPrev\nNext",
      newGame, over, winner, toAct, deviceStep, drawPlay, onTap, onKey, statusLine, resultLine,
  };
  return kidsdeck::run(g);
}
