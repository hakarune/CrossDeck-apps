// Connect Four for CrossDeck. The rules and the three-strength opponent are
// CrossRetro's ConnectFourCore, ConnectFourBrain and ConnectFourFlow,
// unchanged; this file draws the board and reads taps and buttons.
// GPL-3.0-or-later.
#include "deckpp.h"
#include "logic.h"

namespace c4 = connectfour;

namespace {

enum class Screen : uint8_t { Menu, Play, Result, HowTo };
enum class Mode : uint8_t { Device = 0, Pass = 1 };

const char* const kHowTo[] = {
    "DROP A DISC INTO A COLUMN: TAP THE COLUMN, OR MOVE THE FRAME WITH PREV AND NEXT AND PRESS SELECT.",
    "FOUR OF YOUR DISCS IN A LINE WINS: ACROSS, UP, OR ON EITHER DIAGONAL.",
    "A FULL COLUMN SHOWS A DIMMED SLOT AND TAKES NO MORE DISCS. A FULL BOARD WITH NO LINE IS A DRAW.",
    "DARK DISCS ARE SOLID, LIGHT DISCS ARE OUTLINED. A DOT MARKS THE LAST DISC AND A LINE MARKS THE WINNING FOUR.",
};
constexpr int kHowToCount = 4;
constexpr int kMenuRows = 4;

c4::Game game{};
uint8_t modeByte = static_cast<uint8_t>(Mode::Device);
uint8_t levelByte = static_cast<uint8_t>(c4::Level::Normal);
uint32_t dice = 0;
Screen screen = Screen::Menu;
int menuSelected = 0;
int howToPage = 0;
int curCol = 3;
int lastDeviceCol = -1;
ui::Rect menuRows[kMenuRows];

int boardLeft = 0;
int boardLipTop = 0;
int boardGridTop = 0;
int boardCell = 64;
int boardLip = 42;

int top() { return 12 + ui::lineHeight(DSN_FONT_TITLE) + 8; }
int bottom() { return ui::height() - ui::hintBand() - 8; }

void title(const char* text) {
  ui::text(ui::Rect{0, 12, ui::width(), ui::lineHeight(DSN_FONT_TITLE)}, text, DSN_FONT_TITLE);
}

void circleFill(const int cx, const int cy, const int r, const uint8_t color) {
  const ui::Rect box{cx - r, cy - r, 2 * r, 2 * r};
  dsn_fill_round(static_cast<int16_t>(box.x), static_cast<int16_t>(box.y), static_cast<int16_t>(box.w),
                 static_cast<int16_t>(box.h), color, static_cast<uint8_t>(r), 15);
}

void circleFrame(const int cx, const int cy, const int r, const uint8_t color, const uint8_t width) {
  const ui::Rect box{cx - r, cy - r, 2 * r, 2 * r};
  dsn_stroke(static_cast<int16_t>(box.x), static_cast<int16_t>(box.y), static_cast<int16_t>(box.w),
             static_cast<int16_t>(box.h), color, width, static_cast<uint8_t>(r), 15);
}

Mode mode() { return static_cast<Mode>(modeByte); }
c4::Level level() { return static_cast<c4::Level>(levelByte); }

void loadLevel() {
  uint8_t v = 0;
  if (store::load("level.bin", &v, 1) == 1 && v < static_cast<uint8_t>(c4::Level::Count_)) levelByte = v;
}

void saveLevel() {
  const uint8_t v = levelByte;
  store::save("level.bin", &v, 1);
}

// ---- Drawing -------------------------------------------------------------------

// Dark discs are solid black; light discs are white with a heavy black rim.
// An empty place is a white hole with a thin grey rim in the grey slab.
void drawDisc(const int cx, const int cy, const int radius, const uint8_t side) {
  if (side == c4::kDark) {
    circleFill(cx, cy, radius, DSN_COLOR_BLACK);
    return;
  }
  circleFill(cx, cy, radius, DSN_COLOR_WHITE);
  int ring = radius / 6;
  if (ring < 2) ring = 2;
  circleFrame(cx, cy, radius, DSN_COLOR_BLACK, static_cast<uint8_t>(ring));
}

void drawHole(const int cx, const int cy, const int radius) {
  circleFill(cx, cy, radius, DSN_COLOR_WHITE);
  circleFrame(cx, cy, radius, DSN_COLOR_DARK_GRAY, 1);
}

// The waiting disc in the lip: the colour whose turn it is. A full column keeps
// its slot and dims it rather than losing the place in the row.
void drawSlot(const int cx, const int cy, const int radius, const bool active, const uint8_t side) {
  if (!active) {
    circleFill(cx, cy, radius, DSN_COLOR_DARK_GRAY);
    return;
  }
  if (side == c4::kDark) {
    circleFill(cx, cy, radius, DSN_COLOR_BLACK);
  } else {
    circleFill(cx, cy, radius, DSN_COLOR_WHITE);
    circleFrame(cx, cy, radius, DSN_COLOR_BLACK, 2);
  }
}

void drawBoard(const int left, const int lipTop, const int gridTop, const int cell, const int lip, const bool showLip,
               const uint8_t waitingMask, const uint8_t waitingSide, const int* markLine, const bool showLastDot) {
  constexpr int kFrame = 3;
  const int topY = showLip ? lipTop : gridTop;
  const int totalH = (showLip ? lip : 0) + c4::kRows * cell;
  const int totalW = c4::kColumns * cell;

  ui::frame(ui::Rect{left - kFrame, topY - kFrame, totalW + 2 * kFrame, totalH + 2 * kFrame}, DSN_COLOR_BLACK,
            kFrame, 0);
  ui::fill(ui::Rect{left, topY, totalW, totalH}, DSN_COLOR_LIGHT_GRAY);

  if (showLip) {
    const int lipMid = lipTop + lip / 2;
    int slotRadius = cell / 4;
    if (slotRadius > lip / 2 - 4) slotRadius = lip / 2 - 4;
    if (slotRadius < 4) slotRadius = 4;
    for (int column = 0; column < c4::kColumns; ++column) {
      const int cx = left + column * cell + cell / 2;
      const bool active = (waitingMask & (1u << column)) != 0;
      drawSlot(cx, lipMid, slotRadius, active, waitingSide);
    }
    // A rule under the lip, so it is not mistaken for a seventh row.
    const int ruleH = cell / 32 + 1;
    ui::fill(ui::Rect{left, gridTop - ruleH, totalW, ruleH}, DSN_COLOR_BLACK);
  }

  const int discRadius = cell * 26 / 64;
  for (int column = 0; column < c4::kColumns; ++column) {
    for (int row = 0; row < c4::kRows; ++row) {
      const int drawRow = c4::kRows - 1 - row;
      const int cx = left + column * cell + cell / 2;
      const int cy = gridTop + drawRow * cell + cell / 2;
      const uint8_t cellSide = game.cell[column][row];
      if (cellSide == c4::kEmpty) {
        drawHole(cx, cy, discRadius);
      } else {
        drawDisc(cx, cy, discRadius, cellSide);
      }
    }
  }

  // A dot inside the last disc played, in the opposite ink.
  if (showLastDot && game.lastColumn != c4::kNoColumn && game.lastRow >= 0) {
    const int column = game.lastColumn;
    const int row = game.lastRow;
    const int cx = left + column * cell + cell / 2;
    const int cy = gridTop + (c4::kRows - 1 - row) * cell + cell / 2;
    const bool solid = game.cell[column][row] == c4::kDark;
    circleFill(cx, cy, cell / 8, solid ? DSN_COLOR_WHITE : DSN_COLOR_BLACK);
  }

  // A line through the centres of the four that won, in the opposite ink.
  if (markLine != nullptr && markLine[0] >= 0 && markLine[c4::kLine - 1] >= 0) {
    const int firstColumn = markLine[0] / c4::kRows;
    const int firstRow = markLine[0] % c4::kRows;
    const int lastColumn = markLine[c4::kLine - 1] / c4::kRows;
    const int lastRow = markLine[c4::kLine - 1] % c4::kRows;
    const bool solid = game.cell[firstColumn][firstRow] == c4::kDark;
    const int x0 = left + firstColumn * cell + cell / 2;
    const int y0 = gridTop + (c4::kRows - 1 - firstRow) * cell + cell / 2;
    const int x1 = left + lastColumn * cell + cell / 2;
    const int y1 = gridTop + (c4::kRows - 1 - lastRow) * cell + cell / 2;
    int weight = cell / 10;
    if (weight < 3) weight = 3;
    dsn_line(static_cast<int16_t>(x0), static_cast<int16_t>(y0), static_cast<int16_t>(x1), static_cast<int16_t>(y1),
             static_cast<uint8_t>(weight), solid ? DSN_COLOR_WHITE : DSN_COLOR_BLACK);
  }
}

void layoutPlay() {
  const int w = ui::width();
  const int statusH = ui::lineHeight(DSN_FONT_BODY) * 2 + 12;
  const int areaTop = top() + statusH;
  const int areaBottom = bottom();
  int cell = (w - 32) / c4::kColumns;
  if (cell > 64) cell = 64;
  const int avail = areaBottom - areaTop;
  // Keep the grid and lip inside the room when the screen is short.
  const int cellFromHeight = avail > 12 ? (avail - 6) * 3 / 20 : 16;
  if (cell > cellFromHeight) cell = cellFromHeight;
  if (cell < 12) cell = 12;
  int lip = cell * 2 / 3;
  int blockH = lip + c4::kRows * cell + 6;
  int boardTop = areaTop + (avail - blockH) / 2;
  if (boardTop < areaTop) boardTop = areaTop;
  boardCell = cell;
  boardLip = lip;
  boardLeft = (w - c4::kColumns * cell) / 2;
  boardLipTop = boardTop + 3;
  boardGridTop = boardLipTop + lip;
}

void drawPlay() {
  layoutPlay();
  const bool buttons = !ui::hasTouch();
  dsn_clear();
  title("CONNECT FOUR");
  ui::Str<96> status;
  if (mode() == Mode::Device) {
    if (lastDeviceCol >= 0) {
      status.add("DEVICE DROPPED IN COLUMN ").add(lastDeviceCol + 1).add(". YOUR DROP.");
    } else {
      status.add("YOUR DROP. DARK DISCS ARE THE DEVICE'S.");
    }
  } else {
    status.add(game.turn == c4::kLight ? "LIGHT TO DROP (OUTLINED)" : "DARK TO DROP (SOLID)");
  }
  ui::text(ui::Rect{0, top(), ui::width(), ui::lineHeight(DSN_FONT_BODY) * 2 + 4}, status.c_str(), DSN_FONT_BODY,
           DSN_ALIGN_CENTER, 2, 0);
  drawBoard(boardLeft, boardLipTop, boardGridTop, boardCell, boardLip, true, c4::openColumns(game), game.turn, nullptr,
            true);
  if (buttons) {
    const int cx = boardLeft + curCol * boardCell;
    ui::frame(ui::Rect{cx + 4, boardLipTop + 3, boardCell - 8, boardLip - 6}, DSN_COLOR_BLACK, 3, 6);
  }
  ui::hints("Menu\nDrop\nPrev\nNext");
  dsn_refresh();
}

void drawMenu() {
  dsn_clear();
  title("CONNECT FOUR");
  const int w = ui::width();
  const int rowH = ui::lineHeight(DSN_FONT_BODY) + 28;
  const int gap = 14;
  const int total = kMenuRows * rowH + (kMenuRows - 1) * gap;
  int y = top() + (bottom() - top() - total) / 2;
  for (int i = 0; i < kMenuRows; ++i) {
    const ui::Rect r{24, y, w - 48, rowH};
    menuRows[i] = r;
    const bool sel = i == menuSelected;
    if (sel) {
      dsn_fill_round(static_cast<int16_t>(r.x), static_cast<int16_t>(r.y), static_cast<int16_t>(r.w),
                     static_cast<int16_t>(r.h), DSN_COLOR_LIGHT_GRAY, 12, 15);
    }
    ui::frame(r, DSN_COLOR_BLACK, sel ? 3 : 2, 12);
    ui::Str<48> label;
    switch (i) {
      case 0: label.add("PLAY THE DEVICE"); break;
      case 1: label.add("TWO PLAYERS"); break;
      case 2: label.add("LEVEL: ").add(c4::levelLabel(level())); break;
      default: label.add("HOW TO PLAY"); break;
    }
    ui::text(r, label.c_str(), DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
    y += rowH + gap;
  }
  ui::hints("Exit\nSelect\nUp\nDown");
  dsn_refresh();
}

void drawResult() {
  dsn_clear();
  title("CONNECT FOUR");
  const c4::Outcome o = game.outcome;
  const bool lightWon = o == c4::Outcome::LightWins;
  const char* headline = "A DRAW";
  if (o != c4::Outcome::Draw) {
    if (mode() == Mode::Device) {
      headline = lightWon ? "YOU WIN!" : "THE DEVICE WINS";
    } else {
      headline = lightWon ? "LIGHT WINS!" : "DARK WINS!";
    }
  }
  const int w = ui::width();
  const int titleH = ui::lineHeight(DSN_FONT_TITLE);
  const int bodyH = ui::lineHeight(DSN_FONT_BODY);
  int y = top();
  ui::text(ui::Rect{24, y, w - 48, titleH}, headline, DSN_FONT_TITLE, DSN_ALIGN_CENTER, 1, 0);
  y += titleH + 4;
  const char* line = o == c4::Outcome::Draw ? "THE BOARD IS FULL WITH NO FOUR." : "FOUR IN A LINE.";
  ui::text(ui::Rect{24, y, w - 48, bodyH * 2}, line, DSN_FONT_BODY, DSN_ALIGN_CENTER, 2, 0);
  y += bodyH * 2 + 10;

  int cell = (w - 32) / c4::kColumns;
  if (cell > 64) cell = 64;
  const int availH = bottom() - y;
  const int cellFromHeight = availH > 12 ? (availH - 6) / c4::kRows : 12;
  if (cell > cellFromHeight) cell = cellFromHeight;
  if (cell < 8) cell = 8;
  const int gridH = c4::kRows * cell;
  const int left = (w - c4::kColumns * cell) / 2;
  int gridTop = y + (availH - gridH - 6) / 2;
  if (gridTop < y + 3) gridTop = y + 3;

  int markLine[c4::kLine] = {-1, -1, -1, -1};
  if (o == c4::Outcome::LightWins) {
    c4::winningLine(game, c4::kLight, markLine);
  } else if (o == c4::Outcome::DarkWins) {
    c4::winningLine(game, c4::kDark, markLine);
  }
  drawBoard(left, gridTop, gridTop, cell, 0, false, 0, c4::kLight, markLine, false);
  ui::hints("Menu\nAgain\n\n");
  dsn_refresh();
}

void drawHowTo() {
  dsn_clear();
  title("HOW TO PLAY");
  ui::text(ui::Rect{24, top() + 20, ui::width() - 48, bottom() - top() - 80}, kHowTo[howToPage], DSN_FONT_BODY,
           DSN_ALIGN_CENTER, 12, 0);
  ui::Str<16> page;
  page.add(howToPage + 1).add(" / ").add(kHowToCount);
  ui::text(ui::Rect{0, bottom() - 50, ui::width(), 40}, page.c_str(), DSN_FONT_SMALL);
  ui::hints("Menu\nNext\nBack\nNext");
  dsn_refresh();
}

// ---- Input ---------------------------------------------------------------------

void deviceTurn() {
  if (mode() != Mode::Device || c4::over(game) || game.turn != c4::kDark) return;
  const int column = c4::chooseColumn(game, level(), dice);
  if (column == c4::kNoColumn) return;
  if (!c4::drop(game, column)) return;
  lastDeviceCol = column;
}

bool dropColumn(const int column) {
  if (!c4::canDrop(game, column)) return false;
  if (mode() == Mode::Device && game.turn != c4::kLight) return false;
  c4::drop(game, column);
  lastDeviceCol = -1;
  deviceTurn();
  if (c4::over(game)) screen = Screen::Result;
  return true;
}

void newGame(const Mode m) {
  c4::start(game);
  modeByte = static_cast<uint8_t>(m);
  curCol = 3;
  lastDeviceCol = -1;
  screen = Screen::Play;
}

bool playTap(const int x, const int y) {
  if (x < boardLeft || x >= boardLeft + c4::kColumns * boardCell) return false;
  if (y < boardLipTop || y >= boardGridTop + c4::kRows * boardCell) return false;
  const int column = (x - boardLeft) / boardCell;
  if (column < 0 || column >= c4::kColumns) return false;
  if (!dropColumn(column)) return false;
  curCol = column;
  return true;
}

bool playKey(const uint32_t ev) {
  const uint32_t type = DSN_EV_TYPE(ev);
  if (type == DSN_EV_CONFIRM) return dropColumn(curCol);
  if (type == DSN_EV_PREV || type == DSN_EV_NEXT) {
    const int step = type == DSN_EV_NEXT ? 1 : c4::kColumns - 1;
    curCol = (curCol + step) % c4::kColumns;
    return true;
  }
  return false;
}

void menuChoose(const int row) {
  menuSelected = row;
  switch (row) {
    case 0: newGame(Mode::Device); break;
    case 1: newGame(Mode::Pass); break;
    case 2:
      levelByte = static_cast<uint8_t>((static_cast<int>(levelByte) + 1) % static_cast<int>(c4::Level::Count_));
      saveLevel();
      break;
    default:
      howToPage = 0;
      screen = Screen::HowTo;
      break;
  }
}

}  // namespace

int main() {
  dsn_random_bytes(&dice, sizeof dice);
  loadLevel();
  bool redraw = true;
  for (;;) {
    if (redraw) {
      switch (screen) {
        case Screen::Menu: drawMenu(); break;
        case Screen::Play: drawPlay(); break;
        case Screen::Result: drawResult(); break;
        case Screen::HowTo: drawHowTo(); break;
      }
    }
    redraw = true;
    const uint32_t ev = dsn_wait_event();
    const uint32_t type = DSN_EV_TYPE(ev);
    const int x = static_cast<int>(DSN_EV_X(ev));
    const int y = static_cast<int>(DSN_EV_Y(ev));
    switch (screen) {
      case Screen::Menu:
        if (type == DSN_EV_BACK) return 0;
        if (type == DSN_EV_PREV) {
          menuSelected = (menuSelected + kMenuRows - 1) % kMenuRows;
        } else if (type == DSN_EV_NEXT) {
          menuSelected = (menuSelected + 1) % kMenuRows;
        } else if (type == DSN_EV_CONFIRM) {
          menuChoose(menuSelected);
        } else if (type == DSN_EV_TAP) {
          redraw = false;
          for (int i = 0; i < kMenuRows; ++i) {
            if (menuRows[i].contains(x, y)) {
              menuChoose(i);
              redraw = true;
              break;
            }
          }
        } else {
          redraw = false;
        }
        break;
      case Screen::HowTo:
        if (type == DSN_EV_BACK) {
          screen = Screen::Menu;
        } else if (type == DSN_EV_PREV) {
          if (howToPage > 0) {
            --howToPage;
          } else {
            redraw = false;
          }
        } else if (type == DSN_EV_NEXT || type == DSN_EV_CONFIRM || type == DSN_EV_TAP) {
          if (++howToPage >= kHowToCount) screen = Screen::Menu;
        } else {
          redraw = false;
        }
        break;
      case Screen::Result:
        if (type == DSN_EV_BACK) {
          screen = Screen::Menu;
        } else if (type == DSN_EV_CONFIRM || type == DSN_EV_TAP) {
          newGame(mode());
        } else {
          redraw = false;
        }
        break;
      case Screen::Play:
        if (type == DSN_EV_BACK) {
          screen = Screen::Menu;
        } else if (type == DSN_EV_TAP) {
          redraw = playTap(x, y);
        } else if (type == DSN_EV_CONFIRM || type == DSN_EV_PREV || type == DSN_EV_NEXT) {
          redraw = playKey(ev);
        } else {
          redraw = false;
        }
        break;
    }
  }
}
