// Sudoku for CrossDeck. The rules, grader and hints are CrossRetro's SudokuCore
// and SudokuGame, unchanged; this file draws them and reads input. Puzzles come
// from a bank the same generator made on a computer (bank.h): generating a Hard
// puzzle takes seconds even on a desktop in the app runtime.
// GPL-3.0-or-later.
#include "deckpp.h"
#include "emblem.h"
#include "bank.h"
#include "logic.h"

namespace sk = sudoku;

namespace {

enum class Screen : uint8_t { Menu, Play, Solved, HowTo };

// Rows of the button cursor below the board: the digit pad and the tools.
constexpr int kPadRow = 9;
constexpr int kToolRow = 10;
constexpr int kTools = 3;  // PENCIL, UNDO, HINT

const char* const kHowTo[] = {
    "EVERY ROW, COLUMN AND BOX HOLDS 1 TO 9. NO DIGIT TWICE IN ANY OF THEM.",
    "PICK A DIGIT ON THE PAD, THEN TAP A CELL TO WRITE IT. EVERY COPY OF THAT DIGIT IS SHADED.",
    "TAP YOUR OWN DIGIT AGAIN TO CLEAR IT. TAP A CLUE TO PICK ITS DIGIT UP.",
    "HOLD A CELL, OR TURN ON PENCIL, TO PENCIL A DIGIT IN. DO IT AGAIN TO RUB IT OUT.",
    "A DIGIT THAT CLASHES TURNS BLACK. HINT NAMES A CELL YOU CAN SOLVE AND THE RULE THAT PROVES IT.",
    "WITH THE BUTTONS: THE ARROWS MOVE AROUND THE BOARD, THE PAD AND THE TOOLS. SELECT WRITES; HOLD SELECT TO PENCIL.",
};
constexpr int kHowToCount = 6;

sk::Game game;
sk::Record record;
sk::Workspace work;
sk::Puzzle fresh;
bool hasGame = false;
sk::Level menuLevel = sk::Level::Easy;
Screen screen = Screen::Menu;
int menuSelected = 0;
int howToPage = 0;
bool pencil = false;
int curRow = 0;  // 0..8 board, kPadRow, kToolRow
int curCol = 0;
const char* notice = "";
uint32_t rng = 0;
int32_t lastTick = 0;  // dsn_time() at the last event, 0 when the clock is unset

// Layout, worked out on each draw and kept for taps.
int cell = 50;
int boardX = 0;
int boardY = 0;
ui::Rect padRect;
ui::Rect toolRect;
ui::Rect menuRows[3];

int top() { return 12 + ui::lineHeight(DSN_FONT_TITLE) + 8; }
int bottom() { return ui::height() - ui::hintBand() - 8; }

void title(const char* text) {
  ui::text(ui::Rect{0, 12, ui::width(), ui::lineHeight(DSN_FONT_TITLE)}, text, DSN_FONT_TITLE);
}

// ---- Saves -------------------------------------------------------------------

void saveGame() {
  if (hasGame) store::save("game.bin", &game, sizeof game);
}

void loadAll() {
  hasGame = store::load("game.bin", &game, sizeof game) == static_cast<int>(sizeof game);
  if (hasGame) {
    // A save from a different build or a damaged card: start clean.
    int clues = 0;
    for (int i = 0; i < sk::kCells; ++i) {
      if (game.puzzle.solution[i] < 1 || game.puzzle.solution[i] > 9 || game.puzzle.given[i] > 9 || game.entry[i] > 9) {
        hasGame = false;
        break;
      }
      if (game.puzzle.given[i] != 0) ++clues;
    }
    if (clues < 17 || static_cast<int>(game.puzzle.level) >= sk::kLevelCount) hasGame = false;
  }
  if (!hasGame) game = sk::Game{};
  if (store::load("record.bin", &record, sizeof record) != static_cast<int>(sizeof record)) record = sk::Record{};
  uint8_t level = 0;
  if (store::load("level.bin", &level, 1) == 1 && level < sk::kLevelCount) menuLevel = static_cast<sk::Level>(level);
  if (hasGame) menuLevel = game.puzzle.level;
}

void saveLevel() {
  const uint8_t level = static_cast<uint8_t>(menuLevel);
  store::save("level.bin", &level, 1);
}

// ---- Clock -------------------------------------------------------------------

// Play time is the sum of the gaps between events, each capped, so a game left
// open overnight does not count the night.
void tick() {
  const int32_t now = dsn_time();
  if (now != 0 && lastTick != 0 && screen == Screen::Play && game.solvedFlag == 0) {
    int32_t gap = now - lastTick;
    if (gap < 0) gap = 0;
    if (gap > 120) gap = 120;
    game.elapsedMs += static_cast<uint32_t>(gap) * 1000u;
  }
  lastTick = now;
}

void addTime(ui::Str<96>& out, const uint32_t ms) {
  const uint32_t s = ms / 1000u;
  out.add(static_cast<int>(s / 60u)).add(":");
  if (s % 60u < 10u) out.add("0");
  out.add(static_cast<int>(s % 60u));
}

// ---- Menu ----------------------------------------------------------------------

const char* offerLabel() {
  switch (sk::menuOffer(game, hasGame, menuLevel)) {
    case sk::MenuOffer::Resume: return "CONTINUE";
    default: return "NEW PUZZLE";
  }
}

void drawMenu() {
  dsn_clear();
  title("SUDOKU");
  const int w = ui::width();
  const int rowH = ui::lineHeight(DSN_FONT_BODY) + 28;
  int y = emblem_above(top(), bottom() - 48, 3 * (rowH + 14) + ui::lineHeight(DSN_FONT_BODY) + 8);
  for (int i = 0; i < 3; ++i) {
    const ui::Rect r{24, y, w - 48, rowH};
    menuRows[i] = r;
    if (i == menuSelected) {
      dsn_fill_round(static_cast<int16_t>(r.x), static_cast<int16_t>(r.y), static_cast<int16_t>(r.w),
                     static_cast<int16_t>(r.h), DSN_COLOR_LIGHT_GRAY, 12, 15);
    }
    ui::frame(r, DSN_COLOR_BLACK, i == menuSelected ? 3 : 2, 12);
    ui::Str<48> label;
    if (i == 0) label.add(offerLabel());
    if (i == 1) label.add("LEVEL: ").add(sk::levelName(menuLevel));
    if (i == 2) label.add("HOW TO PLAY");
    ui::text(r, label.c_str(), DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
    y += rowH + 14;
  }
  // What the first row will do to a saved game, said before it happens.
  const sk::MenuOffer offer = sk::menuOffer(game, hasGame, menuLevel);
  ui::Str<96> caption;
  if (offer == sk::MenuOffer::OtherLevel) {
    caption.add("REPLACES YOUR ").add(sk::levelName(game.puzzle.level)).add(" GAME");
  } else if (offer == sk::MenuOffer::Resume) {
    caption.add(sk::emptyCount(game)).add(" CELLS LEFT");
  }
  ui::text(ui::Rect{24, y, w - 48, ui::lineHeight(DSN_FONT_BODY) + 8}, caption.c_str(), DSN_FONT_SMALL);
  ui::Str<96> solved;
  solved.add("SOLVED: ").add(sk::totalSolved(record));
  const int index = static_cast<int>(menuLevel);
  if (record.bestMs[index] != 0) {
    solved.add("   BEST ").add(sk::levelName(menuLevel)).add(": ");
    addTime(solved, record.bestMs[index]);
  }
  ui::text(ui::Rect{24, bottom() - 40, w - 48, 32}, solved.c_str(), DSN_FONT_SMALL);
  ui::hints("Exit\nSelect\nUp\nDown");
  dsn_refresh();
}

void startNew() {
  // The host test proves every bank puzzle deals; the guard is for a damaged image.
  for (int tries = 0; tries < 8 && !sk::pickFromBank(fresh, menuLevel, rng, work); ++tries) {
  }
  sk::startGame(game, fresh);
  hasGame = true;
  pencil = false;
  notice = "";
  curRow = 0;
  curCol = 0;
  saveGame();
  screen = Screen::Play;
}

void menuChoose(const int row) {
  menuSelected = row;
  if (row == 0) {
    if (sk::canResume(game, hasGame, menuLevel)) {
      notice = "";
      screen = Screen::Play;
    } else {
      startNew();
    }
  } else if (row == 1) {
    menuLevel = static_cast<sk::Level>((static_cast<int>(menuLevel) + 1) % sk::kLevelCount);
    saveLevel();
  } else {
    howToPage = 0;
    screen = Screen::HowTo;
  }
}

// ---- Board ---------------------------------------------------------------------

void layout() {
  const int w = ui::width();
  const int bodyH = ui::lineHeight(DSN_FONT_BODY);
  const int keyH = bodyH + 24;
  const int statusH = bodyH + 12;
  const int availH = bottom() - top() - statusH - 2 * keyH - 24;
  int size = w - 24;
  if (size > availH) size = availH;
  cell = size / sk::kSize;
  const int board = cell * sk::kSize;
  boardX = (w - board) / 2;
  boardY = top() + statusH;
  padRect = ui::Rect{boardX, boardY + board + 12, board, keyH};
  toolRect = ui::Rect{boardX, padRect.y + keyH + 10, board, keyH};
}

void drawDigit(const ui::Rect& r, const int digit, const uint8_t font, const uint8_t flags) {
  char s[2] = {static_cast<char>('0' + digit), 0};
  ui::text(r, s, font, DSN_ALIGN_CENTER, 1, flags);
}

void drawBoard() {
  const int board = cell * sk::kSize;
  const bool buttons = !ui::hasTouch();
  for (int i = 0; i < sk::kCells; ++i) {
    const ui::Rect r{boardX + sk::columnOf(i) * cell, boardY + sk::rowOf(i) * cell, cell, cell};
    const uint8_t value = sk::valueAt(game, i);
    const bool clash = sk::isClashing(game, i);
    if (clash) {
      ui::fill(r, DSN_COLOR_BLACK);
    } else if (value != 0 && value == game.armed) {
      ui::fill(ui::Rect{r.x + 2, r.y + 2, r.w - 4, r.h - 4}, DSN_COLOR_LIGHT_GRAY);
    }
    if (value != 0) {
      uint8_t flags = sk::isGiven(game, i) ? DSN_TEXT_BOLD : 0;
      if (clash) flags = static_cast<uint8_t>(flags | DSN_TEXT_INVERTED);
      drawDigit(r, value, DSN_FONT_TITLE, flags);
    } else {
      const sk::Mask notes = sk::visibleNotes(game, i);
      if (notes != 0) {
        const int third = cell / 3;
        for (int d = 1; d <= sk::kSize; ++d) {
          if ((notes & sk::bitFor(d)) == 0) continue;
          const ui::Rect n{r.x + ((d - 1) % 3) * third, r.y + ((d - 1) / 3) * third, third, third};
          drawDigit(n, d, DSN_FONT_SMALL, 0);
        }
      }
    }
    if (game.hintCell == i) ui::frame(ui::Rect{r.x + 3, r.y + 3, r.w - 6, r.h - 6}, DSN_COLOR_BLACK, 3, 0);
  }
  // Thin lines between cells, thick between boxes.
  for (int k = 0; k <= sk::kSize; ++k) {
    const int width = k % 3 == 0 ? 3 : 1;
    dsn_fill(static_cast<int16_t>(boardX + k * cell - width / 2), static_cast<int16_t>(boardY),
             static_cast<int16_t>(width), static_cast<int16_t>(board), DSN_COLOR_BLACK);
    dsn_fill(static_cast<int16_t>(boardX), static_cast<int16_t>(boardY + k * cell - width / 2),
             static_cast<int16_t>(board), static_cast<int16_t>(width), DSN_COLOR_BLACK);
  }
  if (buttons && curRow < sk::kSize) {
    ui::frame(ui::Rect{boardX + curCol * cell - 2, boardY + curRow * cell - 2, cell + 4, cell + 4}, DSN_COLOR_BLACK, 4,
              0);
  }
}

void drawPad() {
  const bool buttons = !ui::hasTouch();
  const int keyW = padRect.w / sk::kSize;
  for (int d = 1; d <= sk::kSize; ++d) {
    const ui::Rect r{padRect.x + (d - 1) * keyW + 2, padRect.y, keyW - 4, padRect.h};
    const bool armed = game.armed == d;
    const bool done = sk::placedCount(game, d) >= sk::kSize;
    if (armed) {
      dsn_fill_round(static_cast<int16_t>(r.x), static_cast<int16_t>(r.y), static_cast<int16_t>(r.w),
                     static_cast<int16_t>(r.h), DSN_COLOR_BLACK, 8, 15);
    } else if (done) {
      dsn_fill_round(static_cast<int16_t>(r.x), static_cast<int16_t>(r.y), static_cast<int16_t>(r.w),
                     static_cast<int16_t>(r.h), DSN_COLOR_LIGHT_GRAY, 8, 15);
    }
    ui::frame(r, DSN_COLOR_BLACK, 2, 8);
    drawDigit(r, d, DSN_FONT_TITLE, armed ? DSN_TEXT_INVERTED : 0);
    if (buttons && curRow == kPadRow && curCol == d - 1) {
      ui::frame(ui::Rect{r.x - 3, r.y - 3, r.w + 6, r.h + 6}, DSN_COLOR_BLACK, 3, 10);
    }
  }
  static const char* const kToolNames[kTools] = {"PENCIL", "UNDO", "HINT"};
  const int toolW = toolRect.w / kTools;
  for (int t = 0; t < kTools; ++t) {
    const ui::Rect r{toolRect.x + t * toolW + 4, toolRect.y, toolW - 8, toolRect.h};
    const bool on = t == 0 && pencil;
    const bool idle = (t == 1 && !sk::canUndo(game)) || (t == 2 && game.solvedFlag != 0);
    if (on) {
      dsn_fill_round(static_cast<int16_t>(r.x), static_cast<int16_t>(r.y), static_cast<int16_t>(r.w),
                     static_cast<int16_t>(r.h), DSN_COLOR_BLACK, 10, 15);
    } else if (idle) {
      dsn_fill_round(static_cast<int16_t>(r.x), static_cast<int16_t>(r.y), static_cast<int16_t>(r.w),
                     static_cast<int16_t>(r.h), DSN_COLOR_LIGHT_GRAY, 10, 15);
    }
    ui::frame(r, DSN_COLOR_BLACK, 2, 10);
    ui::text(r, kToolNames[t], DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, on ? DSN_TEXT_INVERTED | DSN_TEXT_BOLD : DSN_TEXT_BOLD);
    if (buttons && curRow == kToolRow && curCol / 3 == t) {
      ui::frame(ui::Rect{r.x - 3, r.y - 3, r.w + 6, r.h + 6}, DSN_COLOR_BLACK, 3, 12);
    }
  }
}

void drawPlay() {
  layout();
  dsn_clear();
  title("SUDOKU");
  ui::Str<96> status;
  status.add(sk::levelName(game.puzzle.level)).add("   ").add(sk::emptyCount(game)).add(" LEFT");
  if (notice[0] != '\0') status.add("   ").add(notice);
  ui::text(ui::Rect{0, top(), ui::width(), ui::lineHeight(DSN_FONT_BODY) + 4}, status.c_str(), DSN_FONT_BODY);
  drawBoard();
  drawPad();
  ui::hints("Menu\nWrite\nPrev\nNext");
  dsn_refresh();
}

void drawSolved() {
  dsn_clear();
  title("SUDOKU");
  const int mid = (top() + bottom()) / 2;
  const int titleH = ui::lineHeight(DSN_FONT_TITLE);
  ui::text(ui::Rect{24, mid - titleH * 2, ui::width() - 48, titleH}, "SOLVED!", DSN_FONT_TITLE);
  ui::Str<96> line;
  line.add(sk::levelName(game.puzzle.level));
  if (game.elapsedMs != 0) {
    line.add(" IN ");
    addTime(line, game.elapsedMs);
  }
  if (game.hintsUsed != 0) line.add(", ").add(game.hintsUsed).add(game.hintsUsed == 1 ? " HINT" : " HINTS");
  ui::text(ui::Rect{24, mid - titleH / 2, ui::width() - 48, ui::lineHeight(DSN_FONT_BODY) * 2}, line.c_str(),
           DSN_FONT_BODY, DSN_ALIGN_CENTER, 2, 0);
  ui::Str<96> total;
  total.add("PUZZLES SOLVED: ").add(sk::totalSolved(record));
  ui::text(ui::Rect{24, mid + titleH * 2, ui::width() - 48, ui::lineHeight(DSN_FONT_BODY) + 4}, total.c_str(),
           DSN_FONT_BODY);
  ui::hints("Menu\nNew\n\n");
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

// ---- Actions -------------------------------------------------------------------

void takeHint() {
  // A wrong digit that clashes with nothing yet is the one thing the board
  // will not tell you, so the hint checks it first.
  const int wrong = sk::firstWrong(game);
  if (wrong != sk::kNoCell) {
    game.hintCell = static_cast<uint8_t>(wrong);
    game.hintDigit = 0;
    notice = "WRONG DIGIT";
    ++game.hintsUsed;
    return;
  }
  uint8_t board[sk::kCells];
  for (int i = 0; i < sk::kCells; ++i) board[i] = sk::valueAt(game, i);
  const sk::Hint hint = sk::nextHint(board, sk::ceilingFor(sk::Level::Expert));
  if (!hint.found) {
    notice = "NOTHING YET";
    return;
  }
  // The cell and the rule, never the digit.
  game.hintCell = static_cast<uint8_t>(hint.cell);
  game.hintDigit = static_cast<uint8_t>(hint.digit);
  game.hintTechnique = static_cast<uint8_t>(hint.technique);
  ++game.hintsUsed;
  notice = sk::techniqueName(hint.technique);
}

void afterMove() {
  if (game.solvedFlag != 0 && screen == Screen::Play) {
    sk::recordSolve(record, game.puzzle.level, game.elapsedMs, game.hintsUsed);
    store::save("record.bin", &record, sizeof record);
    screen = Screen::Solved;
  }
  saveGame();
}

void cellAction(const int i, const bool hold) {
  notice = "";
  if (hold != pencil) {
    sk::holdCell(game, i);
  } else {
    sk::tapCell(game, i);
  }
  afterMove();
}

void toolAction(const int t) {
  notice = "";
  if (t == 0) pencil = !pencil;
  if (t == 1) sk::undoOnce(game);
  if (t == 2 && game.solvedFlag == 0) takeHint();
  saveGame();
}

bool playTap(const int x, const int y, const bool hold) {
  const int board = cell * sk::kSize;
  if (ui::Rect{boardX, boardY, board, board}.contains(x, y)) {
    curRow = (y - boardY) / cell;
    curCol = (x - boardX) / cell;
    cellAction(sk::cellAt(curRow, curCol), hold);
    return true;
  }
  if (padRect.contains(x, y)) {
    const int d = (x - padRect.x) / (padRect.w / sk::kSize) + 1;
    if (d >= 1 && d <= sk::kSize) game.armed = static_cast<uint8_t>(d);
    return true;
  }
  if (toolRect.contains(x, y)) {
    const int t = (x - toolRect.x) / (toolRect.w / kTools);
    if (t >= 0 && t < kTools) toolAction(t);
    return true;
  }
  return false;
}

void playKey(const uint32_t ev) {
  const uint32_t type = DSN_EV_TYPE(ev);
  if (type == DSN_EV_CONFIRM) {
    const bool hold = (ev & DSN_EV_LONG_PRESS_FLAG) != 0;
    if (curRow < sk::kSize) {
      cellAction(sk::cellAt(curRow, curCol), hold);
    } else if (curRow == kPadRow) {
      game.armed = static_cast<uint8_t>(curCol + 1);
    } else {
      toolAction(curCol / 3);
    }
    return;
  }
  const int step = type == DSN_EV_NEXT ? 1 : -1;
  if ((ev & DSN_EV_HORIZONTAL) != 0) {
    if (curRow == kToolRow) {
      curCol = ((curCol / 3 + step + kTools) % kTools) * 3 + 1;
    } else {
      curCol = (curCol + step + sk::kSize) % sk::kSize;
    }
  } else {
    curRow = (curRow + step + kToolRow + 1) % (kToolRow + 1);
    if (curRow == kToolRow) curCol = (curCol / 3) * 3 + 1;
  }
}

}  // namespace

int main() {
  dsn_random_bytes(&rng, sizeof rng);
  loadAll();
  bool redraw = true;
  for (;;) {
    if (redraw) {
      switch (screen) {
        case Screen::Menu: drawMenu(); break;
        case Screen::Play: drawPlay(); break;
        case Screen::Solved: drawSolved(); break;
        case Screen::HowTo: drawHowTo(); break;
      }
    }
    redraw = true;
    const uint32_t ev = dsn_wait_event();
    tick();
    const uint32_t type = DSN_EV_TYPE(ev);
    const int x = static_cast<int>(DSN_EV_X(ev));
    const int y = static_cast<int>(DSN_EV_Y(ev));
    switch (screen) {
      case Screen::Menu:
        if (type == DSN_EV_BACK) return 0;
        if (type == DSN_EV_PREV) menuSelected = (menuSelected + 2) % 3;
        if (type == DSN_EV_NEXT) menuSelected = (menuSelected + 1) % 3;
        if (type == DSN_EV_CONFIRM) menuChoose(menuSelected);
        if (type == DSN_EV_TAP) {
          redraw = false;
          for (int i = 0; i < 3; ++i) {
            if (menuRows[i].contains(x, y)) {
              menuChoose(i);
              redraw = true;
            }
          }
        }
        break;
      case Screen::HowTo:
        if (type == DSN_EV_BACK) {
          screen = Screen::Menu;
        } else if (type == DSN_EV_PREV) {
          if (howToPage > 0) --howToPage;
        } else if (++howToPage >= kHowToCount) {
          screen = Screen::Menu;
        }
        break;
      case Screen::Solved:
        if (type == DSN_EV_BACK) {
          screen = Screen::Menu;
        } else if (type == DSN_EV_CONFIRM || type == DSN_EV_TAP) {
          startNew();
        } else {
          redraw = false;
        }
        break;
      case Screen::Play:
        if (type == DSN_EV_BACK) {
          saveGame();
          screen = Screen::Menu;
        } else if (type == DSN_EV_TAP || type == DSN_EV_LONG_PRESS) {
          redraw = playTap(x, y, type == DSN_EV_LONG_PRESS);
        } else if (type == DSN_EV_CONFIRM || type == DSN_EV_PREV || type == DSN_EV_NEXT) {
          playKey(ev);
        } else {
          redraw = false;
        }
        break;
    }
  }
}
