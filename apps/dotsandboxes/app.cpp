// Dots and Boxes for CrossDeck. Ported from CrossRetro's kids Dots & Boxes.
// GPL-3.0-or-later.
#include "deckpp.h"
#include "kids/kidsdeck.h"
#include "logic.h"

namespace {

const char* const kHowTo[] = {
    "TAP BETWEEN TWO DOTS THAT ARE NEXT TO EACH OTHER TO DRAW A LINE. "
    "WITH THE BUTTONS: PREV AND NEXT PICK A LINE, SELECT DRAWS IT.",
    "DRAW THE FOURTH SIDE OF A BOX AND THE BOX IS YOURS. THEN YOU DRAW AGAIN!",
    "TRY NOT TO DRAW THE THIRD SIDE OF A BOX: THE OTHER PLAYER CAN FINISH IT.",
    "WHOEVER HAS THE MOST BOXES AT THE END WINS. THE LEVEL SETS THE SIZE, AND HOW CAREFUL THE DEVICE IS.",
};

dots::Game game;
ui::Rect area;
// Button cursor: an open line, by its place in openLines() order.
int cursor = 0;
// Boxes the device took on its last turn, said in the status line.
int deviceTook = -1;

kidsdeck::State& st() { return kidsdeck::state(); }

void layout(int& left, int& top, int& step) {
  const int n = game.cols < 1 ? 3 : game.cols;
  const int span = (area.w < area.h ? area.w : area.h) - 40;
  step = span / n;
  left = area.x + (area.w - step * n) / 2;
  top = area.y + (area.h - step * n) / 2;
}

void newGame() {
  dots::deal(game, st().level);
  cursor = 0;
  deviceTook = -1;
}

bool over() { return dots::over(game); }
int winner() { return dots::winner(game); }
int toAct() { return game.turn; }

void deviceStep() {
  if (deviceTook < 0) deviceTook = 0;
  const int closed = dots::play(game, dots::choose(game, st().level, st().rng));
  if (closed > 0) deviceTook += closed;
}

dots::Line cursorLine() {
  dots::Line lines[dots::kMaxH + dots::kMaxV];
  const int n = dots::openLines(game, lines);
  if (n == 0) return dots::Line{0, 0};
  if (cursor >= n) cursor = n - 1;
  if (cursor < 0) cursor = 0;
  return lines[cursor];
}

void bar(const int x, const int y, const int w, const int h, const uint8_t color) {
  dsn_fill(static_cast<int16_t>(x), static_cast<int16_t>(y), static_cast<int16_t>(w), static_cast<int16_t>(h), color);
}

void drawPlay(const ui::Rect& r) {
  area = r;
  int left = 0;
  int top = 0;
  int step = 1;
  layout(left, top, step);
  // Boxes: seat 0's dark, seat 1's light, so the board says who is winning.
  for (int row = 0; row < game.rows; ++row) {
    for (int c = 0; c < game.cols; ++c) {
      const uint8_t owner = game.box[row * game.cols + c];
      if (owner == 0) continue;
      bar(left + c * step + 6, top + row * step + 6, step - 12, step - 12,
          owner == 1 ? DSN_COLOR_DARK_GRAY : DSN_COLOR_LIGHT_GRAY);
    }
  }
  for (int row = 0; row <= game.rows; ++row) {
    for (int c = 0; c < game.cols; ++c) {
      const int i = row * game.cols + c;
      if (game.h[i] == 0) continue;
      const bool last = game.lastKind == 1 && game.lastIndex == i;
      bar(left + c * step, top + row * step - (last ? 4 : 2), step, last ? 8 : 5, DSN_COLOR_BLACK);
    }
  }
  for (int row = 0; row < game.rows; ++row) {
    for (int c = 0; c <= game.cols; ++c) {
      const int i = row * (game.cols + 1) + c;
      if (game.v[i] == 0) continue;
      const bool last = game.lastKind == 2 && game.lastIndex == i;
      bar(left + c * step - (last ? 4 : 2), top + row * step, last ? 8 : 5, step, DSN_COLOR_BLACK);
    }
  }
  if (!ui::hasTouch() && !dots::over(game)) {
    // The line the buttons would draw, in grey.
    const dots::Line line = cursorLine();
    if (line.kind == 1) {
      const int row = line.index / game.cols;
      const int c = line.index % game.cols;
      bar(left + c * step + 10, top + row * step - 3, step - 20, 6, DSN_COLOR_DARK_GRAY);
    } else if (line.kind == 2) {
      const int row = line.index / (game.cols + 1);
      const int c = line.index % (game.cols + 1);
      bar(left + c * step - 3, top + row * step + 10, 6, step - 20, DSN_COLOR_DARK_GRAY);
    }
  }
  for (int row = 0; row <= game.rows; ++row) {
    for (int c = 0; c <= game.cols; ++c) {
      dsn_fill_round(static_cast<int16_t>(left + c * step - 8), static_cast<int16_t>(top + row * step - 8), 16, 16,
                     DSN_COLOR_BLACK, 8, 15);
    }
  }
}

bool drawLine(const dots::Line line) {
  deviceTook = -1;
  return dots::play(game, line) >= 0;
}

bool onTap(const int x, const int y) {
  int left = 0;
  int top = 0;
  int step = 1;
  layout(left, top, step);
  // The nearest open line's midpoint, if it is close enough to mean that line.
  int best = -1;
  int bestKind = 0;
  int bestDistance = step * step / 4;
  for (int row = 0; row <= game.rows; ++row) {
    for (int c = 0; c < game.cols; ++c) {
      const int mx = left + c * step + step / 2;
      const int my = top + row * step;
      const int d = (x - mx) * (x - mx) + (y - my) * (y - my);
      if (d < bestDistance && game.h[row * game.cols + c] == 0) {
        bestDistance = d;
        best = row * game.cols + c;
        bestKind = 1;
      }
    }
  }
  for (int row = 0; row < game.rows; ++row) {
    for (int c = 0; c <= game.cols; ++c) {
      const int mx = left + c * step;
      const int my = top + row * step + step / 2;
      const int d = (x - mx) * (x - mx) + (y - my) * (y - my);
      if (d < bestDistance && game.v[row * (game.cols + 1) + c] == 0) {
        bestDistance = d;
        best = row * (game.cols + 1) + c;
        bestKind = 2;
      }
    }
  }
  if (best < 0) return false;
  return drawLine(dots::Line{static_cast<uint8_t>(bestKind), static_cast<uint8_t>(best)});
}

bool onKey(const uint32_t type) {
  if (type == DSN_EV_CONFIRM) return drawLine(cursorLine());
  dots::Line lines[dots::kMaxH + dots::kMaxV];
  const int n = dots::openLines(game, lines);
  if (n == 0) return false;
  cursor = (cursor + (type == DSN_EV_NEXT ? 1 : n - 1)) % n;
  return true;
}

void statusLine(ui::Str<96>& out) {
  if (deviceTook > 0) {
    out.add("THE DEVICE TOOK ").add(deviceTook).add(deviceTook == 1 ? " BOX. " : " BOXES. ");
  }
  out.add(kidsdeck::seatName(0)).add(" (DARK): ").add(game.score[0]);
  out.add("   ").add(kidsdeck::seatName(1)).add(" (LIGHT): ").add(game.score[1]);
}

void resultLine(ui::Str<96>& out) {
  const int hi = game.score[0] > game.score[1] ? game.score[0] : game.score[1];
  const int lo = game.score[0] > game.score[1] ? game.score[1] : game.score[0];
  out.add(hi).add(" BOXES TO ").add(lo);
}

}  // namespace

int main() {
  static const kidsdeck::Game g = {
      "DOTS & BOXES", kHowTo, 4, true, true, {"EASY", "NORMAL", "HARD"},
      "Menu\nDraw\nPrev\nNext",
      newGame, over, winner, toAct, deviceStep, drawPlay, onTap, onKey, statusLine, resultLine,
  };
  return kidsdeck::run(g);
}
