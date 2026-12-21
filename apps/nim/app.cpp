// Nim for CrossDeck: who takes the last apple. Ported from CrossRetro's kids
// Nim. GPL-3.0-or-later.
#include "deckpp.h"
#include "kids/KidsArtData.h"
#include "kids/kidsdeck.h"
#include "logic.h"

namespace {

const char* const kHowTo[] = {
    "ON YOUR TURN, TAKE AS MANY APPLES AS YOU LIKE, BUT ONLY FROM ONE ROW.",
    "TAP AN APPLE TO TAKE IT AND EVERY APPLE TO ITS RIGHT IN THAT ROW. "
    "WITH THE BUTTONS: PREV AND NEXT PICK, SELECT TAKES.",
    "WHOEVER TAKES THE VERY LAST APPLE WINS!",
    "THERE IS A SECRET WAY TO ALWAYS WIN. ON HARD THE DEVICE KNOWS IT. CAN YOU FIND IT TOO?",
};

nim::Game game;
ui::Rect area;
// Button cursor: the apple that would be taken first, counted from the left.
int cursorRow = 0;
int cursorApple = 0;
// The player's own last move in a device game, said beside the device's answer.
int mineRow = -1;
int mineTaken = 0;

kidsdeck::State& st() { return kidsdeck::state(); }

ui::Rect appleRect(const int row, const int i) {
  const int rows = game.rows < 1 ? 1 : game.rows;
  const int rowH = area.h / rows;
  int side = area.w / nim::kMaxPerRow - 6;
  if (side > rowH - 12) side = rowH - 12;
  if (side > kidsart::data::kCardSide) side = kidsart::data::kCardSide;
  const int left = area.x + (area.w - nim::kMaxPerRow * (side + 6)) / 2;
  return ui::Rect{left + i * (side + 6), area.y + row * rowH + (rowH - side) / 2, side, side};
}

void fixCursor() {
  for (int tries = 0; tries < nim::kMaxRows && game.count[cursorRow] == 0; ++tries) {
    cursorRow = (cursorRow + 1) % game.rows;
  }
  if (cursorApple >= game.count[cursorRow]) cursorApple = game.count[cursorRow] - 1;
  if (cursorApple < 0) cursorApple = 0;
}

void newGame() {
  nim::deal(game, st().level, st().rng);
  cursorRow = 0;
  cursorApple = 0;
  mineRow = -1;
  fixCursor();
}

bool over() { return nim::over(game); }
int winner() { return nim::winner(game); }
int toAct() { return game.turn; }

void deviceStep() {
  const nim::Move move = nim::choose(game, st().level, st().rng);
  nim::take(game, move.row, move.n);
  fixCursor();
}

void drawPlay(const ui::Rect& r) {
  area = r;
  const bool buttons = !ui::hasTouch();
  for (int row = 0; row < game.rows; ++row) {
    for (int i = 0; i < nim::kMaxPerRow; ++i) {
      const ui::Rect a = appleRect(row, i);
      if (i < game.count[row]) {
        ui::picture(a, kidsart::data::kCard_apple, kidsart::data::kCardSide, kidsart::data::kCardSide,
                    a.w < kidsart::data::kCardSide);
        if (buttons && row == cursorRow && i >= cursorApple) {
          ui::frame(ui::Rect{a.x - 3, a.y - 3, a.w + 6, a.h + 6}, DSN_COLOR_BLACK, 2, 6);
        }
      } else if (i == game.count[row]) {
        // Where the row ends: a short rule, so an empty row is still a row.
        ui::fill(ui::Rect{a.x, a.y + a.h / 2, 12, 3}, DSN_COLOR_BLACK);
      }
    }
  }
}

bool take(const int row, const int i) {
  const int n = game.count[row] - i;
  if (!nim::take(game, row, n)) return false;
  mineRow = row;
  mineTaken = n;
  fixCursor();
  return true;
}

bool onTap(const int x, const int y) {
  for (int row = 0; row < game.rows; ++row) {
    for (int i = 0; i < game.count[row]; ++i) {
      const ui::Rect a = appleRect(row, i);
      if (ui::Rect{a.x - 3, a.y - 6, a.w + 6, a.h + 12}.contains(x, y)) return take(row, i);
    }
  }
  return false;
}

// NEXT moves the cursor to take one apple fewer, then on to the next row.
bool onKey(const uint32_t type) {
  if (type == DSN_EV_CONFIRM) return take(cursorRow, cursorApple);
  const int dir = type == DSN_EV_NEXT ? 1 : -1;
  for (int step = 0; step < nim::kMaxRows * nim::kMaxPerRow; ++step) {
    cursorApple += dir;
    if (cursorApple >= game.count[cursorRow]) {
      cursorRow = (cursorRow + 1) % game.rows;
      cursorApple = 0;
    } else if (cursorApple < 0) {
      cursorRow = (cursorRow + game.rows - 1) % game.rows;
      cursorApple = game.count[cursorRow] - 1;
    }
    if (cursorApple >= 0 && cursorApple < game.count[cursorRow]) break;
  }
  return true;
}

void statusLine(ui::Str<96>& out) {
  if (st().mode == kids::Mode::Device && mineRow >= 0 && game.lastSeat == 1) {
    out.add("YOU TOOK ").add(mineTaken).add(" FROM ROW ").add(mineRow + 1);
    out.add(". THE DEVICE TOOK ").add(game.lastTaken).add(" FROM ROW ").add(game.lastRow + 1);
    out.add(". ").add(nim::left(game)).add(" LEFT.");
  } else if (game.lastSeat > 1) {
    out.add(nim::left(game)).add(" APPLES LEFT");
  } else {
    out.add(kidsdeck::seatName(game.lastSeat))
        .add(" TOOK ")
        .add(game.lastTaken)
        .add(" FROM ROW ")
        .add(game.lastRow + 1)
        .add(". ")
        .add(nim::left(game))
        .add(" LEFT.");
  }
}

void resultLine(ui::Str<96>& out) {
  const int w = nim::winner(game);
  out.add(kidsdeck::seatName(w < 0 ? 0 : w)).add(" TOOK THE LAST APPLE");
}

}  // namespace

int main() {
  static const kidsdeck::Game g = {
      "NIM", kHowTo, 4, true, true, {"EASY", "NORMAL", "HARD"},
      "Menu\nTake\nPrev\nNext",
      newGame, over, winner, toAct, deviceStep, drawPlay, onTap, onKey, statusLine, resultLine,
  };
  return kidsdeck::run(g);
}
