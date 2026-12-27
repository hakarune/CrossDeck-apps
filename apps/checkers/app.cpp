// Checkers for CrossDeck. The rules and the three-strength opponent are
// CrossRetro's CheckersCore, CheckersBrain and CheckersFlow, unchanged; this
// file draws the board and reads taps and buttons. GPL-3.0-or-later.
#include "deckpp.h"
#include "emblem.h"
#include "logic.h"

namespace ck = checkers;

namespace {

enum class Screen : uint8_t { Menu, Play, Result, HowTo };
enum class Mode : uint8_t { Device = 0, Pass = 1 };

const char* const kHowTo[] = {
    "MEN STEP DIAGONALLY FORWARD. REACH THE FAR ROW AND A MAN IS CROWNED.",
    "TAKING IS YOUR CHOICE. A CHAIN OF JUMPS IS ONE MOVE.",
    "A CROWNED PIECE SLIDES ANY DISTANCE. NO MOVES LEFT MEANS YOU HAVE LOST. FORTY MOVES EACH WITH NOTHING "
    "TAKEN IS A DRAW.",
    "TAP A PIECE, THEN WHERE IT GOES. WITH THE BUTTONS: THE ARROWS MOVE OVER THE BOARD, SELECT PICKS UP AND "
    "PUTS DOWN.",
};
constexpr int kHowToCount = 4;

// The save: the game and how it is being played.
struct Save {
  ck::Game game;
  uint8_t mode;
  uint8_t level;
  uint8_t live;
  uint8_t lastFrom;
  uint8_t lastTo;
  uint8_t pad[3];
};

Save s;
ck::SearchBuffers buffers;
Screen screen = Screen::Menu;
int menuSelected = 0;
int howToPage = 0;
int picked = ck::kNothingPicked;
uint8_t targets[ck::kMaxMoves];
uint64_t targetTaken[ck::kMaxMoves];
int targetCount = 0;
uint32_t dice = 0;
int curFile = 3;
int curRank = 5;
const char* said = "";
ui::Rect menuRows[4];
int boardX = 0;
int boardY = 0;
int sq = 56;

int top() { return 12 + ui::lineHeight(DSN_FONT_TITLE) + 8; }
int bottom() { return ui::height() - ui::hintBand() - 8; }

void title(const char* text) {
  ui::text(ui::Rect{0, 12, ui::width(), ui::lineHeight(DSN_FONT_TITLE)}, text, DSN_FONT_TITLE);
}

void round(const ui::Rect& r, const uint8_t color, const uint8_t radius) {
  dsn_fill_round(static_cast<int16_t>(r.x), static_cast<int16_t>(r.y), static_cast<int16_t>(r.w),
                 static_cast<int16_t>(r.h), color, radius, 15);
}

void save() { store::save("game.bin", &s, sizeof s); }

void loadAll() {
  if (store::load("game.bin", &s, sizeof s) != static_cast<int>(sizeof s) || s.mode > 1 ||
      s.level >= static_cast<uint8_t>(ck::Level::Count_) || s.game.turn > 1) {
    s = Save{};
    s.level = static_cast<uint8_t>(ck::Level::Normal);
  }
  if (s.live && ck::over(s.game)) s.live = 0;
}

ck::Level level() { return static_cast<ck::Level>(s.level); }
Mode mode() { return static_cast<Mode>(s.mode); }

void clearPick() {
  picked = ck::kNothingPicked;
  targetCount = 0;
}

void afterMove() {
  clearPick();
  if (ck::over(s.game)) {
    s.live = 0;
    screen = Screen::Result;
  }
  save();
}

// The device answers at once, so the board after your move shows its reply too.
void deviceTurn() {
  if (mode() != Mode::Device || ck::over(s.game) || s.game.turn != ck::kDarkSeat) return;
  ck::Move move;
  if (!ck::chooseMove(s.game, level(), dice, move, buffers)) return;
  const int took = ck::takenCountOf(move);
  ck::play(s.game, move);
  s.lastFrom = move.from;
  s.lastTo = move.to;
  said = took == 0 ? "THE DEVICE MOVED" : took == 1 ? "THE DEVICE TOOK ONE" : "THE DEVICE TOOK A CHAIN";
}

void newGame(const Mode m) {
  ck::start(s.game);
  s.mode = static_cast<uint8_t>(m);
  s.live = 1;
  s.lastFrom = ck::kCells;
  s.lastTo = ck::kCells;
  said = "";
  clearPick();
  curFile = 3;
  curRank = 5;
  save();
  screen = Screen::Play;
}

// ---- Drawing -------------------------------------------------------------------

void layout() {
  const int w = ui::width();
  const int statusH = ui::lineHeight(DSN_FONT_BODY) * 2 + 12;
  int size = w - 16;
  const int avail = bottom() - top() - statusH - 8;
  if (size > avail) size = avail;
  sq = size / ck::kSize;
  boardX = (w - sq * ck::kSize) / 2;
  boardY = top() + statusH;
}

void piece(const int index, const int x, const int y) {
  const int pad = sq / 8;
  const ui::Rect r{x + pad, y + pad, sq - 2 * pad, sq - 2 * pad};
  const bool dark = ck::isDark(s.game, index);
  round(r, dark ? DSN_COLOR_BLACK : DSN_COLOR_WHITE, static_cast<uint8_t>(r.w / 2));
  ui::frame(r, DSN_COLOR_BLACK, 2, static_cast<uint8_t>(r.w / 2));
  if (ck::isKing(s.game, index)) {
    // A crown: a ring inside the disc, in the other colour.
    const ui::Rect k{r.x + r.w / 4, r.y + r.h / 4, r.w / 2, r.h / 2};
    ui::frame(k, dark ? DSN_COLOR_WHITE : DSN_COLOR_BLACK, 3, static_cast<uint8_t>(k.w / 2));
  }
}

void drawPlay() {
  layout();
  const bool buttons = !ui::hasTouch();
  dsn_clear();
  title("CHECKERS");
  ui::Str<96> status;
  const bool whiteToMove = s.game.turn == ck::kLight;
  if (mode() == Mode::Device) {
    if (said[0] != '\0') status.add(said).add(". ");
    status.add("YOUR MOVE (WHITE)");
  } else {
    status.add(whiteToMove ? "WHITE TO MOVE" : "BLACK TO MOVE");
  }
  ui::text(ui::Rect{0, top(), ui::width(), ui::lineHeight(DSN_FONT_BODY) * 2 + 4}, status.c_str(), DSN_FONT_BODY,
           DSN_ALIGN_CENTER, 2, 0);
  uint64_t takenMarks = 0;
  for (int t = 0; t < targetCount; ++t) takenMarks |= targetTaken[t];
  for (int rank = 0; rank < ck::kSize; ++rank) {
    for (int file = 0; file < ck::kSize; ++file) {
      const int index = ck::indexOf(file, rank);
      const int x = boardX + file * sq;
      const int y = boardY + rank * sq;
      if (ck::playable(file, rank)) {
        dsn_fill(static_cast<int16_t>(x), static_cast<int16_t>(y), static_cast<int16_t>(sq), static_cast<int16_t>(sq),
                 DSN_COLOR_LIGHT_GRAY);
      }
      if (index == s.lastFrom || index == s.lastTo) {
        ui::frame(ui::Rect{x + 2, y + 2, sq - 4, sq - 4}, DSN_COLOR_DARK_GRAY, 2, 0);
      }
      if (ck::occupied(s.game, index)) piece(index, x, y);
      if ((takenMarks >> index) & 1u) {
        // A piece a picked move would take: crossed out.
        dsn_line(static_cast<int16_t>(x + sq / 4), static_cast<int16_t>(y + sq / 4),
                 static_cast<int16_t>(x + sq * 3 / 4), static_cast<int16_t>(y + sq * 3 / 4), 3, DSN_COLOR_DARK_GRAY);
        dsn_line(static_cast<int16_t>(x + sq * 3 / 4), static_cast<int16_t>(y + sq / 4),
                 static_cast<int16_t>(x + sq / 4), static_cast<int16_t>(y + sq * 3 / 4), 3, DSN_COLOR_DARK_GRAY);
      }
      if (index == picked) ui::frame(ui::Rect{x + 1, y + 1, sq - 2, sq - 2}, DSN_COLOR_BLACK, 4, 0);
    }
  }
  for (int t = 0; t < targetCount; ++t) {
    const int x = boardX + (targets[t] % ck::kSize) * sq;
    const int y = boardY + (targets[t] / ck::kSize) * sq;
    round(ui::Rect{x + sq / 2 - 7, y + sq / 2 - 7, 14, 14}, DSN_COLOR_BLACK, 7);
  }
  ui::frame(ui::Rect{boardX, boardY, sq * ck::kSize, sq * ck::kSize}, DSN_COLOR_BLACK, 2, 0);
  if (buttons) {
    ui::frame(ui::Rect{boardX + curFile * sq - 2, boardY + curRank * sq - 2, sq + 4, sq + 4}, DSN_COLOR_BLACK, 3, 4);
  }
  ui::hints("Menu\nSelect\nPrev\nNext");
  dsn_refresh();
}

const char* levelName() {
  switch (level()) {
    case ck::Level::Easy: return "EASY";
    case ck::Level::Hard: return "HARD";
    default: return "NORMAL";
  }
}

int menuRowCount() { return s.live ? 4 : 3; }

// Menu rows, top to bottom: [CONTINUE], PLAY THE DEVICE, TWO PLAYERS, LEVEL, HOW TO PLAY.
int menuAction(const int row) { return s.live ? row - 1 : row; }  // -1 continue

void drawMenu() {
  dsn_clear();
  title("CHECKERS");
  const int w = ui::width();
  const int rowH = ui::lineHeight(DSN_FONT_BODY) + 28;
  const int rows = menuRowCount() + 1;
  int y = emblem_above(top(), bottom(), rows * rowH + (rows - 1) * 14);
  for (int i = 0; i < rows; ++i) {
    const ui::Rect r{24, y, w - 48, rowH};
    if (i < 4) menuRows[i] = r;
    const bool sel = i == menuSelected;
    if (sel) round(r, DSN_COLOR_LIGHT_GRAY, 12);
    ui::frame(r, DSN_COLOR_BLACK, sel ? 3 : 2, 12);
    ui::Str<48> label;
    switch (menuAction(i)) {
      case -1: label.add("CONTINUE"); break;
      case 0: label.add("PLAY THE DEVICE"); break;
      case 1: label.add("TWO PLAYERS"); break;
      case 2: label.add("LEVEL: ").add(levelName()); break;
      default: label.add("HOW TO PLAY"); break;
    }
    ui::text(r, label.c_str(), DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
    y += rowH + 14;
  }
  ui::hints("Exit\nSelect\nUp\nDown");
  dsn_refresh();
}

void drawResult() {
  dsn_clear();
  title("CHECKERS");
  const ck::Outcome o = ck::outcome(s.game);
  const char* headline = "A DRAW";
  if (o != ck::Outcome::Draw) {
    const bool whiteWon = o == ck::Outcome::LightWins;
    if (mode() == Mode::Device) {
      headline = whiteWon ? "YOU WIN!" : "THE DEVICE WINS";
    } else {
      headline = whiteWon ? "WHITE WINS!" : "BLACK WINS!";
    }
  }
  const int mid = (top() + bottom()) / 2;
  const int titleH = ui::lineHeight(DSN_FONT_TITLE);
  ui::text(ui::Rect{24, mid - titleH * 2, ui::width() - 48, titleH}, headline, DSN_FONT_TITLE);
  const char* line = o == ck::Outcome::Draw ? "FORTY MOVES EACH WITH NOTHING TAKEN."
                                            : "THE OTHER SIDE HAS NO MOVE LEFT.";
  ui::text(ui::Rect{24, mid - titleH / 2, ui::width() - 48, ui::lineHeight(DSN_FONT_BODY) * 2}, line, DSN_FONT_BODY,
           DSN_ALIGN_CENTER, 2, 0);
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

bool square(const int index) {
  if (picked != ck::kNothingPicked) {
    ck::Move move;
    if (ck::moveBetween(s.game, picked, index, move)) {
      ck::play(s.game, move);
      s.lastFrom = move.from;
      s.lastTo = move.to;
      said = "";
      deviceTurn();
      afterMove();
      return true;
    }
    if (index == picked) {
      clearPick();
      return true;
    }
  }
  if (ck::canPick(s.game, index)) {
    picked = index;
    targetCount = ck::destinations(s.game, index, targets, targetTaken, ck::kMaxMoves);
    return true;
  }
  if (picked != ck::kNothingPicked) {
    clearPick();
    return true;
  }
  return false;
}

bool playTap(const int x, const int y) {
  if (x < boardX || y < boardY || x >= boardX + sq * ck::kSize || y >= boardY + sq * ck::kSize) return false;
  curFile = (x - boardX) / sq;
  curRank = (y - boardY) / sq;
  return square(ck::indexOf(curFile, curRank));
}

void playKey(const uint32_t ev) {
  const uint32_t type = DSN_EV_TYPE(ev);
  if (type == DSN_EV_CONFIRM) {
    square(ck::indexOf(curFile, curRank));
    return;
  }
  const int step = type == DSN_EV_NEXT ? 1 : -1;
  if ((ev & DSN_EV_HORIZONTAL) != 0) {
    curFile = (curFile + step + ck::kSize) % ck::kSize;
  } else {
    curRank = (curRank + step + ck::kSize) % ck::kSize;
  }
}

void menuChoose(const int row) {
  menuSelected = row;
  switch (menuAction(row)) {
    case -1:
      clearPick();
      screen = Screen::Play;
      break;
    case 0: newGame(Mode::Device); break;
    case 1: newGame(Mode::Pass); break;
    case 2:
      s.level = static_cast<uint8_t>((s.level + 1) % static_cast<int>(ck::Level::Count_));
      save();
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
  loadAll();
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
      case Screen::Menu: {
        const int rows = menuRowCount() + 1;
        if (menuSelected >= rows) menuSelected = 0;
        if (type == DSN_EV_BACK) return 0;
        if (type == DSN_EV_PREV) menuSelected = (menuSelected + rows - 1) % rows;
        if (type == DSN_EV_NEXT) menuSelected = (menuSelected + 1) % rows;
        if (type == DSN_EV_CONFIRM) menuChoose(menuSelected);
        if (type == DSN_EV_TAP) {
          redraw = false;
          for (int i = 0; i < rows && i < 4; ++i) {
            if (menuRows[i].contains(x, y)) {
              menuChoose(i);
              redraw = true;
            }
          }
          if (rows == 5) {
            // The fifth row (HOW TO PLAY) sits below the four kept above.
            const ui::Rect r{menuRows[3].x, menuRows[3].y + menuRows[3].h + 14, menuRows[3].w, menuRows[3].h};
            if (r.contains(x, y)) {
              menuChoose(4);
              redraw = true;
            }
          }
        }
        break;
      }
      case Screen::HowTo:
        if (type == DSN_EV_BACK) {
          screen = Screen::Menu;
        } else if (type == DSN_EV_PREV) {
          if (howToPage > 0) --howToPage;
        } else if (++howToPage >= kHowToCount) {
          screen = Screen::Menu;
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
          clearPick();
          save();
          screen = Screen::Menu;
        } else if (type == DSN_EV_TAP) {
          redraw = playTap(x, y);
        } else if (type == DSN_EV_CONFIRM || type == DSN_EV_PREV || type == DSN_EV_NEXT) {
          playKey(ev);
        } else {
          redraw = false;
        }
        break;
    }
  }
}
