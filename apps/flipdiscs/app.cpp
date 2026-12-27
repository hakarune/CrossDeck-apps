// Flip Discs for CrossDeck. The rules, the three levels and the save codec are
// CrossRetro's, renamed; this file draws the board and reads taps and buttons.
// GPL-3.0-or-later.
#include "deckpp.h"
#include "emblem.h"
#include "logic.h"

namespace ot = flipdiscs;

namespace {

enum class Screen : uint8_t { Menu, Play, Result, HowTo };

constexpr int kMenuCount = 6;

const char* const kHowTo[] = {
    "TAP A SQUARE TO PLACE A DISC. A MOVE MUST TRAP A LINE OF YOUR OPPONENT'S DISCS BETWEEN THE NEW DISC AND ONE OF "
    "YOURS, ACROSS, DOWN OR DIAGONALLY. EVERY TRAPPED DISC TURNS TO YOUR COLOUR.",
    "DOTS SHOW WHERE YOU CAN PLAY. WITH THE BUTTONS: PREV AND NEXT PICK A DOT AND SELECT PLACES THE DISC. WITH NO "
    "MOVE YOU PASS. THE GAME ENDS WHEN NEITHER SIDE CAN MOVE, AND THE MOST DISCS WINS.",
    "BLACK MOVES FIRST. CORNERS CAN NEVER BE TAKEN BACK. ON THE MENU, YOUR COLOUR PICKS BLACK OR WHITE FOR THE NEXT "
    "GAME, LEVEL CHANGES THE DEVICE, AND 2 PLAYERS PASSES THE READER BETWEEN YOU.",
};
constexpr int kHowToCount = 3;

// Everything mutable lives here, on the stack in main: no global constructors.
struct App {
  ot::State state;
  Screen screen;
  int menuSelected;
  int howToPage;
  int cursor;
  int cell;
  int boardX;
  int boardY;
  bool saveFailed;
  ui::Rect menuRows[kMenuCount];
};

int top() { return 12 + ui::lineHeight(DSN_FONT_TITLE) + 8; }
int bottom() { return ui::height() - ui::hintBand() - 8; }

void title(const char* text) {
  ui::text(ui::Rect{0, 12, ui::width(), ui::lineHeight(DSN_FONT_TITLE)}, text, DSN_FONT_TITLE);
}

void round(const ui::Rect& r, const uint8_t color, const uint8_t radius) {
  dsn_fill_round(static_cast<int16_t>(r.x), static_cast<int16_t>(r.y), static_cast<int16_t>(r.w),
                 static_cast<int16_t>(r.h), color, radius, 15);
}

// ---- Saves -------------------------------------------------------------------

void save(App& a) {
  uint8_t bytes[ot::kSaveBytes];
  ot::encode(a.state, bytes);
  a.saveFailed = !store::save("game.bin", bytes, static_cast<unsigned>(sizeof bytes));
}

void load(App& a) {
  ot::start(a.state.game);
  a.state.level = ot::Level::Normal;
  a.state.human = ot::kBlack;
  a.state.nextHuman = ot::kBlack;
  a.state.twoPlayers = false;
  uint8_t bytes[ot::kSaveBytes];
  if (store::load("game.bin", bytes, static_cast<unsigned>(sizeof bytes)) == static_cast<int>(sizeof bytes)) {
    ot::State decoded;
    if (ot::decode(bytes, decoded)) a.state = decoded;
  }
}

// ---- Game state --------------------------------------------------------------

bool awaiting(const App& a) {
  return a.screen == Screen::Play && !a.state.game.over &&
         (a.state.twoPlayers || a.state.game.turn == a.state.human);
}

int firstLegal(const uint64_t mask) {
  for (int n = 0; n < ot::kSquares; ++n) {
    if ((mask >> n) & 1u) return n;
  }
  return ot::kNoSquare;
}

void fixCursor(App& a) {
  const uint64_t mask = ot::legalMoves(a.state.game);
  if (mask == 0) {
    a.cursor = ot::kNoSquare;
    return;
  }
  if (a.cursor < 0 || a.cursor >= ot::kSquares || ((mask >> a.cursor) & 1u) == 0) a.cursor = firstLegal(mask);
}

bool stepCursor(App& a, const int dir) {
  if (!awaiting(a)) return false;
  const uint64_t mask = ot::legalMoves(a.state.game);
  if (mask == 0) return false;
  int n = a.cursor;
  if (n < 0 || n >= ot::kSquares || ((mask >> n) & 1u) == 0) {
    a.cursor = firstLegal(mask);
    return true;
  }
  for (int k = 0; k < ot::kSquares; ++k) {
    n = (n + dir + ot::kSquares) % ot::kSquares;
    if ((mask >> n) & 1u) {
      a.cursor = n;
      return true;
    }
  }
  return false;
}

// The device answers at once, repeating while the player has no move to make.
void deviceTurn(App& a) {
  if (a.state.twoPlayers) return;
  for (int guard = 0; guard < ot::kSquares && !a.state.game.over; ++guard) {
    if (a.state.game.turn == a.state.human) break;
    const int square = ot::chooseMove(a.state.game, a.state.level);
    if (square == ot::kNoSquare || !ot::play(a.state.game, square)) break;
  }
}

bool playSquare(App& a, const int square) {
  if (!awaiting(a)) return false;
  if (square < 0 || square >= ot::kSquares) return false;
  if (!ot::play(a.state.game, square)) return false;
  if (!a.state.twoPlayers) deviceTurn(a);
  fixCursor(a);
  if (a.state.game.over) a.screen = Screen::Result;
  save(a);
  return true;
}

void startNew(App& a, const bool twoPlayers) {
  ot::start(a.state.game);
  a.state.twoPlayers = twoPlayers;
  a.state.human = a.state.nextHuman;
  a.screen = Screen::Play;
  if (!twoPlayers) deviceTurn(a);
  fixCursor(a);
  if (a.state.game.over) a.screen = Screen::Result;
  save(a);
}

int squareAt(const App& a, const int x, const int y) {
  const int size = a.cell * ot::kSide;
  if (a.cell <= 0 || x < a.boardX || y < a.boardY || x >= a.boardX + size || y >= a.boardY + size) {
    return ot::kNoSquare;
  }
  return ((y - a.boardY) / a.cell) * ot::kSide + (x - a.boardX) / a.cell;
}

const char* levelLabel(const ot::Level level) {
  switch (level) {
    case ot::Level::Easy: return "EASY";
    case ot::Level::Hard: return "HARD";
    default: return "NORMAL";
  }
}

const char* colourLabel(const uint8_t colour) { return colour == ot::kWhite ? "WHITE" : "BLACK"; }

const char* statusLabel(const App& a) {
  const ot::Game& game = a.state.game;
  if (a.state.twoPlayers) {
    if (game.turn == ot::kWhite) return game.passed ? "BLACK HAS NO MOVE. WHITE AGAIN" : "WHITE TO PLAY";
    return game.passed ? "WHITE HAS NO MOVE. BLACK AGAIN" : "BLACK TO PLAY";
  }
  if (game.turn == a.state.human) return game.passed ? "THE DEVICE PASSED. YOUR TURN" : "YOUR TURN";
  return game.passed ? "YOU HAVE NO MOVE. THE DEVICE PLAYS" : "THINKING";
}

const char* headline(const App& a) {
  const ot::Game& game = a.state.game;
  const int black = ot::discs(game, ot::kBlack);
  const int white = ot::discs(game, ot::kWhite);
  if (a.state.twoPlayers) {
    if (black > white) return "BLACK WINS";
    if (white > black) return "WHITE WINS";
    return "A DRAW";
  }
  const int mine = ot::discs(game, a.state.human);
  const int theirs = ot::discs(game, ot::other(a.state.human));
  if (mine > theirs) return "YOU WIN";
  if (theirs > mine) return "THE DEVICE WINS";
  return "A DRAW";
}

// ---- Layout and drawing ------------------------------------------------------

void layoutPlay(App& a) {
  const int w = ui::width();
  const int bodyH = ui::lineHeight(DSN_FONT_BODY);
  const int boardTop = top() + bodyH + 4 + bodyH + 10;
  const int avail = bottom() - boardTop;
  int size = w - 24;
  if (size > avail) size = avail;
  int cell = size / ot::kSide;
  if (cell < 1) cell = 1;
  size = cell * ot::kSide;
  a.cell = cell;
  a.boardX = (w - size) / 2;
  a.boardY = boardTop;
}

int resultCountY() { return top() + 8 + ui::lineHeight(DSN_FONT_TITLE) + 4; }
int resultBoardTop() { return resultCountY() + ui::lineHeight(DSN_FONT_BODY) + 10; }

void layoutResult(App& a) {
  const int w = ui::width();
  const int boardTop = resultBoardTop();
  const int avail = bottom() - boardTop;
  int size = w - 24;
  if (size > avail) size = avail;
  int cell = size / ot::kSide;
  if (cell < 1) cell = 1;
  size = cell * ot::kSide;
  a.cell = cell;
  a.boardX = (w - size) / 2;
  a.boardY = boardTop;
}

// One board drawing for play and result: discs, grid, last-move notch and the
// legal move dots (hints) or the button cursor.
void drawBoard(const App& a, const uint64_t hints) {
  const ot::Game& game = a.state.game;
  const int size = a.cell * ot::kSide;
  const ui::Rect board{a.boardX, a.boardY, size, size};
  ui::fill(board, DSN_COLOR_WHITE);
  for (int i = 1; i < ot::kSide; ++i) {
    const int at = i * a.cell;
    ui::fill(ui::Rect{a.boardX + at, a.boardY, 1, size}, DSN_COLOR_BLACK);
    ui::fill(ui::Rect{a.boardX, a.boardY + at, size, 1}, DSN_COLOR_BLACK);
  }
  const int radius = a.cell * 2 / 5;
  const int weight = a.cell / 12 < 2 ? 2 : a.cell / 12;
  const int dot = a.cell / 10 < 3 ? 3 : a.cell / 10;
  const int notch = a.cell / 5 < 4 ? 4 : a.cell / 5;
  for (int n = 0; n < ot::kSquares; ++n) {
    const int x = a.boardX + (n % ot::kSide) * a.cell;
    const int y = a.boardY + (n / ot::kSide) * a.cell;
    const int cx = x + a.cell / 2;
    const int cy = y + a.cell / 2;
    const ui::Rect disc{cx - radius, cy - radius, radius * 2, radius * 2};
    if (game.board[n] == ot::kBlack) {
      round(disc, DSN_COLOR_BLACK, static_cast<uint8_t>(radius));
    } else if (game.board[n] == ot::kWhite) {
      round(disc, DSN_COLOR_WHITE, static_cast<uint8_t>(radius));
      ui::frame(disc, DSN_COLOR_BLACK, static_cast<uint8_t>(weight), static_cast<uint8_t>(radius));
    } else if ((hints >> n) & 1u) {
      round(ui::Rect{cx - dot, cy - dot, dot * 2, dot * 2}, DSN_COLOR_BLACK, static_cast<uint8_t>(dot));
    }
    if (n == game.lastSquare) {
      ui::fill(ui::Rect{x + 3, y + 3, notch, weight + 1}, DSN_COLOR_BLACK);
      ui::fill(ui::Rect{x + 3, y + 3, weight + 1, notch}, DSN_COLOR_BLACK);
    }
  }
  ui::frame(ui::Rect{a.boardX - 2, a.boardY - 2, size + 4, size + 4}, DSN_COLOR_BLACK, 2, 0);
  if (!ui::hasTouch() && awaiting(a) && a.cursor >= 0 && a.cursor < ot::kSquares) {
    const int x = a.boardX + (a.cursor % ot::kSide) * a.cell;
    const int y = a.boardY + (a.cursor / ot::kSide) * a.cell;
    ui::frame(ui::Rect{x + 1, y + 1, a.cell - 2, a.cell - 2}, DSN_COLOR_BLACK, 4, 0);
  }
}

void drawPlay(App& a) {
  layoutPlay(a);
  const int w = ui::width();
  const int bodyH = ui::lineHeight(DSN_FONT_BODY);
  dsn_clear();
  title("FLIP DISCS");
  ui::Str<64> counts;
  counts.add("BLACK ").add(ot::discs(a.state.game, ot::kBlack)).add("    WHITE ").add(
      ot::discs(a.state.game, ot::kWhite));
  ui::text(ui::Rect{0, top(), w, bodyH}, counts.c_str(), DSN_FONT_BODY);
  ui::text(ui::Rect{0, top() + bodyH + 4, w, bodyH}, statusLabel(a), DSN_FONT_BODY, DSN_ALIGN_CENTER, 1,
           DSN_TEXT_BOLD);
  const uint64_t hints = awaiting(a) ? ot::legalMoves(a.state.game) : 0;
  drawBoard(a, hints);
  const int infoY = a.boardY + a.cell * ot::kSide + 10;
  if (a.state.twoPlayers) {
    ui::text(ui::Rect{0, infoY, w, 20}, "2 PLAYERS", DSN_FONT_SMALL);
  } else {
    ui::Str<32> meta;
    meta.add("LEVEL: ").add(levelLabel(a.state.level));
    ui::text(ui::Rect{0, infoY, w, 20}, meta.c_str(), DSN_FONT_SMALL);
  }
  if (a.saveFailed) ui::text(ui::Rect{0, infoY + 20, w, 20}, "COULD NOT SAVE TO THE CARD", DSN_FONT_SMALL);
  ui::hints("Menu\nPlace\nPrev\nNext");
  dsn_refresh();
}

void drawMenu(App& a) {
  const int w = ui::width();
  dsn_clear();
  title("FLIP DISCS");
  const int rowH = ui::lineHeight(DSN_FONT_BODY) + 28;
  const int gap = 14;
  const int total = kMenuCount * rowH + (kMenuCount - 1) * gap;
  int y = emblem_above(top(), bottom(), total);
  for (int i = 0; i < kMenuCount; ++i) {
    const ui::Rect r{24, y, w - 48, rowH};
    a.menuRows[i] = r;
    const bool sel = i == a.menuSelected;
    if (sel) round(r, DSN_COLOR_LIGHT_GRAY, 12);
    ui::frame(r, DSN_COLOR_BLACK, sel ? 3 : 2, 12);
    ui::Str<48> label;
    switch (i) {
      case 0:
        label.add(ot::inProgress(a.state) ? "CONTINUE" : "PLAY");
        break;
      case 1:
        label.add("NEW GAME - YOU PLAY ").add(colourLabel(a.state.nextHuman));
        break;
      case 2:
        label.add("2 PLAYERS - PASS AND PLAY");
        break;
      case 3:
        label.add("YOUR COLOUR: ").add(colourLabel(a.state.nextHuman));
        break;
      case 4:
        label.add("LEVEL: ").add(levelLabel(a.state.level));
        break;
      default:
        label.add("HOW TO PLAY");
        break;
    }
    ui::text(r, label.c_str(), DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
    y += rowH + gap;
  }
  ui::hints("Exit\nSelect\nPrev\nNext");
  dsn_refresh();
}

void drawResult(App& a) {
  layoutResult(a);
  const int w = ui::width();
  const int bodyH = ui::lineHeight(DSN_FONT_BODY);
  dsn_clear();
  title("FLIP DISCS");
  ui::text(ui::Rect{24, top() + 8, w - 48, ui::lineHeight(DSN_FONT_TITLE)}, headline(a), DSN_FONT_TITLE,
           DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
  ui::Str<48> counts;
  counts.add("BLACK ").add(ot::discs(a.state.game, ot::kBlack)).add("    WHITE ").add(
      ot::discs(a.state.game, ot::kWhite));
  ui::text(ui::Rect{0, resultCountY(), w, bodyH}, counts.c_str(), DSN_FONT_BODY);
  drawBoard(a, 0);
  ui::hints("Menu\nAgain\n\n");
  dsn_refresh();
}

void drawHowTo(const App& a) {
  const int w = ui::width();
  dsn_clear();
  title("HOW TO PLAY");
  ui::text(ui::Rect{24, top() + 20, w - 48, bottom() - top() - 80}, kHowTo[a.howToPage], DSN_FONT_BODY,
           DSN_ALIGN_CENTER, 12, 0);
  ui::Str<16> page;
  page.add(a.howToPage + 1).add(" / ").add(kHowToCount);
  ui::text(ui::Rect{0, bottom() - 50, w, 40}, page.c_str(), DSN_FONT_SMALL);
  ui::hints("Menu\nNext\nBack\nNext");
  dsn_refresh();
}

// ---- Menu and input ----------------------------------------------------------

void chooseRow(App& a, const int row) {
  a.menuSelected = row;
  switch (row) {
    case 0:
      if (ot::inProgress(a.state)) {
        a.screen = Screen::Play;
        if (!a.state.twoPlayers) deviceTurn(a);
        fixCursor(a);
        if (a.state.game.over) a.screen = Screen::Result;
        save(a);
      } else {
        startNew(a, false);
      }
      break;
    case 1:
      startNew(a, false);
      break;
    case 2:
      startNew(a, true);
      break;
    case 3:
      a.state.nextHuman = ot::other(a.state.nextHuman);
      save(a);
      break;
    case 4:
      a.state.level = static_cast<ot::Level>((static_cast<int>(a.state.level) + 1) % 3);
      save(a);
      break;
    default:
      a.howToPage = 0;
      a.screen = Screen::HowTo;
      break;
  }
}

void initApp(App& a) {
  a.screen = Screen::Menu;
  a.menuSelected = 0;
  a.howToPage = 0;
  a.cursor = ot::kNoSquare;
  a.cell = 0;
  a.boardX = 0;
  a.boardY = 0;
  a.saveFailed = false;
  load(a);
}

}  // namespace

int main() {
  App app{};
  initApp(app);
  bool redraw = true;
  for (;;) {
    if (redraw) {
      switch (app.screen) {
        case Screen::Menu: drawMenu(app); break;
        case Screen::Play: drawPlay(app); break;
        case Screen::Result: drawResult(app); break;
        case Screen::HowTo: drawHowTo(app); break;
      }
    }
    redraw = true;
    const uint32_t ev = dsn_wait_event();
    const uint32_t type = DSN_EV_TYPE(ev);
    const int x = static_cast<int>(DSN_EV_X(ev));
    const int y = static_cast<int>(DSN_EV_Y(ev));
    switch (app.screen) {
      case Screen::Menu: {
        if (app.menuSelected < 0 || app.menuSelected >= kMenuCount) app.menuSelected = 0;
        if (type == DSN_EV_BACK) {
          save(app);
          return 0;
        }
        if (type == DSN_EV_PREV) {
          app.menuSelected = (app.menuSelected + kMenuCount - 1) % kMenuCount;
        } else if (type == DSN_EV_NEXT) {
          app.menuSelected = (app.menuSelected + 1) % kMenuCount;
        } else if (type == DSN_EV_CONFIRM) {
          chooseRow(app, app.menuSelected);
        } else if (type == DSN_EV_TAP) {
          bool hit = false;
          for (int i = 0; i < kMenuCount; ++i) {
            if (app.menuRows[i].contains(x, y)) {
              chooseRow(app, i);
              hit = true;
              break;
            }
          }
          if (!hit) redraw = false;
        } else {
          redraw = false;
        }
        break;
      }
      case Screen::Play: {
        if (type == DSN_EV_BACK) {
          save(app);
          app.screen = Screen::Menu;
        } else if (!awaiting(app)) {
          redraw = false;
        } else if (type == DSN_EV_TAP) {
          const int square = squareAt(app, x, y);
          redraw = square != ot::kNoSquare && playSquare(app, square);
        } else if (type == DSN_EV_CONFIRM) {
          redraw = playSquare(app, app.cursor);
        } else if (type == DSN_EV_PREV) {
          redraw = stepCursor(app, -1);
        } else if (type == DSN_EV_NEXT) {
          redraw = stepCursor(app, 1);
        } else {
          redraw = false;
        }
        break;
      }
      case Screen::Result: {
        if (type == DSN_EV_BACK) {
          app.screen = Screen::Menu;
        } else if (type == DSN_EV_CONFIRM || type == DSN_EV_TAP) {
          const bool two = app.state.twoPlayers;
          startNew(app, two);
        } else {
          redraw = false;
        }
        break;
      }
      case Screen::HowTo: {
        if (type == DSN_EV_BACK) {
          app.screen = Screen::Menu;
        } else if (type == DSN_EV_PREV) {
          if (app.howToPage > 0) {
            --app.howToPage;
          } else {
            redraw = false;
          }
        } else if (type == DSN_EV_CONFIRM || type == DSN_EV_NEXT) {
          ++app.howToPage;
          if (app.howToPage >= kHowToCount) app.screen = Screen::Menu;
        } else {
          redraw = false;
        }
        break;
      }
    }
  }
}
