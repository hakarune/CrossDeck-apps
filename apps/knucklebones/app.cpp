// Knucklebones for CrossDeck. The rules and the one-ply opponent are
// CrossRetro's KnucklebonesCore, KnucklebonesBrain and KnucklebonesFlow,
// unchanged; this file draws the board and reads taps and buttons.
// GPL-3.0-or-later.
#include "deckpp.h"
#include "kids/kidsdeck.h"
#include "logic.h"

namespace kb = knucklebones;

namespace {

const char* const kHowTo[] = {
    "TWO BOARDS FACING. ROLL A DIE, THEN DROP IT IN ONE OF YOUR THREE COLUMNS.",
    "MATCHING DICE MULTIPLY. THREE 4s SCORE 36, NOT 12.",
    "YOUR 5 DESTROYS EVERY 5 IN THEIR FACING COLUMN.",
    "TAP A COLUMN OF YOUR GRID TO PLACE THE DIE. WITH THE BUTTONS: PREV AND NEXT PICK A COLUMN, SELECT PLACES IT.",
    "THE GAME ENDS THE MOMENT EITHER GRID FILLS. THE HIGHER TOTAL WINS. THE LEVEL SETS HOW OFTEN THE DEVICE PLAYS ITS "
    "BEST MOVE.",
};

// The pip layout of a die face, as a 3x3 lattice. Value 0 is an empty cell.
constexpr int8_t kPips[7][9] = {
    {0, 0, 0, 0, 0, 0, 0, 0, 0}, {0, 0, 0, 0, 1, 0, 0, 0, 0}, {1, 0, 0, 0, 0, 0, 0, 0, 1},
    {1, 0, 0, 0, 1, 0, 0, 0, 1}, {1, 0, 1, 0, 0, 0, 1, 0, 1}, {1, 0, 1, 0, 1, 0, 1, 0, 1},
    {1, 0, 1, 1, 0, 1, 1, 0, 1},
};

kb::Game game;
// Button cursor: one of your three columns, moved linearly by Prev and Next.
int cursorColumn = 0;
// What the last placement did, so the status line can say it.
int lastSeat = -1;
int lastColumn = -1;
uint8_t lastValue = 0;

// Board layout, worked out on each draw and kept for taps.
int cell = 68;
int gap = 6;
int gridSide = 216;
int gridLeft = 0;
int theirsLabelTop = 0;
int theirsTop = 0;
int theirsScoreTop = 0;
int dieTop = 0;
int yoursLabelTop = 0;
int yoursTop = 0;
int yoursScoreTop = 0;

kidsdeck::State& st() { return kidsdeck::state(); }

void fixCursor() {
  if (kb::canPlace(game, cursorColumn)) return;
  for (int step = 0; step < kb::kColumns; ++step) {
    const int column = (cursorColumn + step) % kb::kColumns;
    if (kb::canPlace(game, column)) {
      cursorColumn = column;
      return;
    }
  }
  if (cursorColumn < 0) cursorColumn = 0;
  if (cursorColumn >= kb::kColumns) cursorColumn = kb::kColumns - 1;
}

void newGame() {
  kb::start(game, st().rng.next());
  cursorColumn = 0;
  lastSeat = -1;
  lastColumn = -1;
  lastValue = 0;
  fixCursor();
}

bool over() { return kb::over(game); }
int winner() { return kb::winner(game); }
int toAct() { return game.turn; }

bool placeMove(const int column) {
  if (!kb::canPlace(game, column)) return false;
  const int seat = game.turn;
  const uint8_t value = game.die;
  if (!kb::place(game, column)) return false;
  lastSeat = seat;
  lastColumn = column;
  lastValue = value;
  cursorColumn = column;
  fixCursor();
  return true;
}

// The device places one die. All three levels use the rules; Normal and Hard
// use the Brain's one-ply choice, while Easy and the occasional Normal slip
// pick any legal column.
void deviceStep() {
  int legal[kb::kColumns];
  int count = 0;
  for (int column = 0; column < kb::kColumns; ++column) {
    if (kb::canPlace(game, column)) legal[count++] = column;
  }
  if (count == 0) return;
  int column = -1;
  if (st().level == kids::Level::Easy) {
    column = legal[st().rng.below(count)];
  } else if (st().level == kids::Level::Normal) {
    column = st().rng.oneIn(3) ? legal[st().rng.below(count)] : kb::chooseColumn(game);
  } else {
    column = kb::chooseColumn(game);
  }
  if (column < 0 || !kb::canPlace(game, column)) column = legal[0];
  placeMove(column);
}

void drawFace(const ui::Rect& r, const int value, const uint8_t color) {
  if (value < 1 || value > kb::kFaces) return;
  const int side = r.w < r.h ? r.w : r.h;
  const int originX = r.x + (r.w - side) / 2;
  const int originY = r.y + (r.h - side) / 2;
  const int step = side / 4;
  int pip = side / 8;
  if (pip < 2) pip = 2;
  for (int index = 0; index < 9; ++index) {
    if (kPips[value][index] == 0) continue;
    const int cx = originX + step * (index % 3 + 1);
    const int cy = originY + step * (index / 3 + 1);
    dsn_fill_round(static_cast<int16_t>(cx - pip / 2), static_cast<int16_t>(cy - pip / 2), static_cast<int16_t>(pip),
                   static_cast<int16_t>(pip), color, static_cast<uint8_t>(pip / 2), 15);
  }
}

void drawGrid(const kb::Grid& grid, const int top, const int scoreTop, const bool yours) {
  for (int column = 0; column < kb::kColumns; ++column) {
    for (int row = 0; row < kb::kRows; ++row) {
      const int x = gridLeft + column * (cell + gap);
      const int y = yours ? top + gridSide - cell - row * (cell + gap) : top + row * (cell + gap);
      const ui::Rect box{x, y, cell, cell};
      const uint8_t value = grid.cell[column][row];
      bool matched = false;
      if (value != kb::kEmpty) {
        int same = 0;
        for (int other = 0; other < kb::kRows; ++other) {
          if (grid.cell[column][other] == value) ++same;
        }
        matched = same >= 2;
      }
      if (matched) {
        ui::fill(box, DSN_COLOR_BLACK);
        drawFace(box, value, DSN_COLOR_WHITE);
      } else {
        ui::fill(box, DSN_COLOR_WHITE);
        ui::frame(box, DSN_COLOR_BLACK, 2, 0);
        drawFace(box, value, DSN_COLOR_BLACK);
      }
    }
    const int total = kb::columnScore(grid, column);
    if (total > 0) {
      ui::Str<12> label;
      label.add(total);
      ui::text(ui::Rect{gridLeft + column * (cell + gap), scoreTop, cell, ui::lineHeight(DSN_FONT_BODY) + 2},
               label.c_str(), DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, 0);
    }
  }
}

void layout(const ui::Rect& area) {
  const int labelH = ui::lineHeight(DSN_FONT_BODY);
  const int scoreH = ui::lineHeight(DSN_FONT_BODY) + 2;
  gap = 6;
  const int smallGap = 4;
  const int fixed = 2 * labelH + 2 * scoreH + 4 * gap + 6 * smallGap;
  const int byHeight = (area.h - fixed) / 7;
  const int byWidth = (area.w - 16 - 2 * gap) / 3;
  cell = byHeight < byWidth ? byHeight : byWidth;
  if (cell > 72) cell = 72;
  if (cell < 24) cell = 24;
  gridSide = 3 * cell + 2 * gap;
  gridLeft = area.x + (area.w - gridSide) / 2;
  const int totalH = 2 * labelH + 2 * scoreH + 7 * cell + 4 * gap + 6 * smallGap;
  int y = area.y + (area.h - totalH) / 2;
  theirsLabelTop = y;
  y += labelH + smallGap;
  theirsTop = y;
  y += gridSide + smallGap;
  theirsScoreTop = y;
  y += scoreH + smallGap;
  dieTop = y;
  y += cell + smallGap;
  yoursLabelTop = y;
  y += labelH + smallGap;
  yoursTop = y;
  y += gridSide + smallGap;
  yoursScoreTop = y;
}

const char* gridLabel(const int seat) {
  if (st().mode == kids::Mode::Pass) return seat == 0 ? "PLAYER 1 GRID" : "PLAYER 2 GRID";
  if (st().mode == kids::Mode::Device) return seat == 0 ? "YOUR GRID" : "THEIR GRID";
  return "GRID";
}

void drawPlay(const ui::Rect& area) {
  layout(area);
  fixCursor();

  ui::text(ui::Rect{area.x, theirsLabelTop, area.w, ui::lineHeight(DSN_FONT_BODY)}, gridLabel(1), DSN_FONT_BODY,
           DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
  ui::text(ui::Rect{area.x, yoursLabelTop, area.w, ui::lineHeight(DSN_FONT_BODY)}, gridLabel(0), DSN_FONT_BODY,
           DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
  drawGrid(game.grid[1], theirsTop, theirsScoreTop, false);
  drawGrid(game.grid[0], yoursTop, yoursScoreTop, true);

  const int dieX = area.x + (area.w - cell) / 2;
  if (game.die != kb::kEmpty) {
    const ui::Rect die{dieX, dieTop, cell, cell};
    ui::fill(die, DSN_COLOR_WHITE);
    ui::frame(die, DSN_COLOR_BLACK, 4, 0);
    drawFace(die, game.die, DSN_COLOR_BLACK);
  }

  // The two totals flank the die: the top grid's side on the left, the bottom
  // grid's side on the right.
  const int stripH = ui::lineHeight(DSN_FONT_SMALL) + 4 + ui::lineHeight(DSN_FONT_TITLE);
  const int stripY = dieTop + (cell - stripH) / 2;
  const int leftX = area.x;
  const int leftW = dieX - 8 - leftX;
  const int rightX = dieX + cell + 8;
  const int rightW = area.x + area.w - rightX;
  if (leftW > 0 && rightW > 0) {
    ui::Str<24> leftLabel;
    leftLabel.add(kidsdeck::seatName(1));
    ui::Str<24> rightLabel;
    rightLabel.add(kidsdeck::seatName(0));
    ui::Str<12> leftScore;
    leftScore.add(kb::score(game.grid[1]));
    ui::Str<12> rightScore;
    rightScore.add(kb::score(game.grid[0]));
    const int labelH = ui::lineHeight(DSN_FONT_SMALL);
    const int numberH = ui::lineHeight(DSN_FONT_TITLE);
    ui::text(ui::Rect{leftX, stripY, leftW, labelH}, leftLabel.c_str(), DSN_FONT_SMALL, DSN_ALIGN_LEFT, 1, 0);
    ui::text(ui::Rect{rightX, stripY, rightW, labelH}, rightLabel.c_str(), DSN_FONT_SMALL, DSN_ALIGN_RIGHT, 1, 0);
    ui::text(ui::Rect{leftX, stripY + labelH + 4, leftW, numberH}, leftScore.c_str(), DSN_FONT_TITLE, DSN_ALIGN_LEFT,
             1, 0);
    ui::text(ui::Rect{rightX, stripY + labelH + 4, rightW, numberH}, rightScore.c_str(), DSN_FONT_TITLE,
             DSN_ALIGN_RIGHT, 1, 0);
  }

  // The column Confirm would place into, on whichever grid is playing now.
  if (!kb::over(game) && game.die != kb::kEmpty) {
    const int activeTop = game.turn == 0 ? yoursTop : theirsTop;
    const int columnX = gridLeft + cursorColumn * (cell + gap);
    ui::frame(ui::Rect{columnX - 3, activeTop - 3, cell + 6, gridSide + 6}, DSN_COLOR_BLACK, 3, 0);
  }
}

bool onTap(const int x, const int y) {
  if (kb::over(game) || game.die == kb::kEmpty) return false;
  const int top = game.turn == 0 ? yoursTop : theirsTop;
  for (int column = 0; column < kb::kColumns; ++column) {
    const ui::Rect where{gridLeft + column * (cell + gap), top, cell, gridSide};
    if (!where.contains(x, y)) continue;
    if (!kb::canPlace(game, column)) return false;
    cursorColumn = column;
    return placeMove(column);
  }
  return false;
}

bool onKey(const uint32_t type) {
  if (type != DSN_EV_CONFIRM && type != DSN_EV_PREV && type != DSN_EV_NEXT) return false;
  if (kb::over(game) || game.die == kb::kEmpty) return false;
  fixCursor();
  if (type == DSN_EV_CONFIRM) return placeMove(cursorColumn);
  const int dir = type == DSN_EV_NEXT ? 1 : -1;
  for (int step = 0; step < kb::kColumns; ++step) {
    cursorColumn = (cursorColumn + dir + kb::kColumns) % kb::kColumns;
    if (kb::canPlace(game, cursorColumn)) return true;
  }
  return false;
}

void statusLine(ui::Str<96>& out) {
  if (kb::over(game)) {
    out.add("THE GRID IS FULL.");
    return;
  }
  if (lastSeat >= 0 && lastColumn >= 0) {
    out.add(kidsdeck::seatName(lastSeat)).add(" PLACED ").add(static_cast<int>(lastValue));
    out.add(" IN COLUMN ").add(lastColumn + 1).add(". ");
  }
  if (game.die != kb::kEmpty) {
    out.add(kidsdeck::seatName(game.turn)).add(" ROLLED ").add(static_cast<int>(game.die)).add(".");
  }
}

void resultLine(ui::Str<96>& out) {
  out.add(kidsdeck::seatName(0)).add(" ").add(kb::score(game.grid[0]));
  out.add("   ").add(kidsdeck::seatName(1)).add(" ").add(kb::score(game.grid[1]));
}

}  // namespace

int main() {
  static const kidsdeck::Game g = {
      "KNUCKLEBONES", kHowTo, 5, true, true, {"EASY", "NORMAL", "HARD"},
      "Menu\nPlace\nPrev\nNext",
      newGame, over, winner, toAct, deviceStep, drawPlay, onTap, onKey, statusLine, resultLine,
  };
  return kidsdeck::run(g);
}
