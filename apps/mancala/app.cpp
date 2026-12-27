// Mancala for CrossDeck. The rules and the three-strength opponent are
// CrossRetro's MancalaCore and MancalaBrain, unchanged; this file draws the
// board and reads taps and buttons. GPL-3.0-or-later.
#include "deckpp.h"
#include "emblem.h"
#include "logic.h"

namespace m = mancala;

namespace {

enum class Screen : uint8_t { Menu, Play, Result, HowTo };

constexpr int kMenuRows = 6;
constexpr int kHowToPages = 2;
// The most seeds a pit draws as dots; past this, the number alone.
constexpr int kMaxDots = 15;
constexpr int kGap = 8;

const char* const kHowTo[kHowToPages] = {
    "EACH SIDE HAS SIX PITS AND A STORE. YOUR PITS ARE THE ONES NEAREST YOU, AND YOUR STORE IS AT THE END OF THEM. "
    "TAP ONE OF YOUR PITS. ITS SEEDS ARE SOWN ONE AT A TIME INTO THE NEXT PITS, GOING ROUND THE BOARD: INTO YOUR "
    "STORE, BUT NEVER INTO THE OTHER ONE. THE NUMBER IN A PIT IS HOW MANY SEEDS IT HAS, AND SMALL SEEDS ARE SHOWN "
    "AS DOTS UP TO FIFTEEN.",
    "IF YOUR LAST SEED LANDS IN YOUR STORE, YOU GO AGAIN. IF IT LANDS IN AN EMPTY PIT OF YOURS, YOU TAKE IT AND "
    "EVERY SEED IN THE PIT ACROSS, INTO YOUR STORE. WHEN ONE SIDE HAS NO SEEDS LEFT, THE GAME ENDS AND THE OTHER "
    "SIDE KEEPS ITS OWN. THE MOST SEEDS IN A STORE WINS. WITH THE BUTTONS: PREV AND NEXT PICK A PIT, SELECT SOWS.",
};

m::State state;
Screen screen = Screen::Menu;
int menuSelected = 0;
int howToPage = 0;
// Button cursor: own pit 0 to 5, left to right from the viewer's seat.
int cursor = 0;
// Seeds the player's own last move captured, kept beside the device's reply.
int humanNoteCapture = 0;
uint32_t dice = 0;
ui::Rect menuRows[kMenuRows];

int top() { return 12 + ui::lineHeight(DSN_FONT_TITLE) + 8; }
int bottom() { return ui::height() - ui::hintBand() - 8; }

void title(const char* text) {
  ui::text(ui::Rect{0, 12, ui::width(), ui::lineHeight(DSN_FONT_TITLE)}, text, DSN_FONT_TITLE);
}

void round(const ui::Rect& r, const uint8_t color, const uint8_t radius) {
  dsn_fill_round(static_cast<int16_t>(r.x), static_cast<int16_t>(r.y), static_cast<int16_t>(r.w),
                 static_cast<int16_t>(r.h), color, radius, 15);
}

void saveGame() {
  uint8_t bytes[m::kSaveBytes];
  m::encode(state, bytes);
  store::save("mancala.sav", bytes, sizeof bytes);
}

void loadAll() {
  state = m::State{};
  m::start(state.game);
  uint8_t bytes[m::kSaveBytes];
  if (store::load("mancala.sav", bytes, sizeof bytes) == static_cast<int>(sizeof bytes)) {
    m::State loaded;
    if (m::decode(bytes, loaded)) state = loaded;
  }
  humanNoteCapture = 0;
  cursor = 0;
  menuSelected = 0;
}

const char* levelName() {
  switch (state.level) {
    case m::Level::Easy: return "EASY";
    case m::Level::Hard: return "HARD";
    default: return "NORMAL";
  }
}

const char* sideName(const uint8_t side) {
  if (state.twoPlayers) return side == 0 ? "PLAYER 1" : "PLAYER 2";
  return side == state.human ? "YOU" : "DEVICE";
}

uint8_t viewer() { return state.twoPlayers ? state.game.turn : state.human; }

void fixCursor() {
  cursor = ((cursor % m::kPits) + m::kPits) % m::kPits;
  for (int tries = 0; tries < m::kPits; ++tries) {
    if (m::legal(state.game, m::pitOf(state.game.turn, cursor))) return;
    cursor = (cursor + 1) % m::kPits;
  }
}

// The device plays all its go, including any extra turns, before the board is
// shown again. The search reads a copy, as in CrossRetro.
void deviceTurn() {
  for (int guard = 0; guard < 200; ++guard) {
    if (state.twoPlayers || m::over(state.game) || state.game.turn == state.human) break;
    const m::Game position = state.game;
    const m::Choice choice = m::chooseMove(position, state.level, dice);
    if (!choice.found || !m::play(state.game, choice.pit)) break;
  }
}

void enterPlay() {
  if (!state.twoPlayers && !m::over(state.game) && state.game.turn != state.human) {
    deviceTurn();
    saveGame();
  }
  if (m::over(state.game)) {
    saveGame();
    screen = Screen::Result;
    return;
  }
  cursor = 0;
  fixCursor();
  screen = Screen::Play;
}

void newGame(const bool twoPlayers) {
  {
    m::start(state.game);
    state.twoPlayers = twoPlayers;
    state.human = twoPlayers ? 0 : state.nextHuman;
  }
  humanNoteCapture = 0;
  cursor = 0;
  saveGame();
  enterPlay();
}

void playPit(const int pit) {
  if (!m::play(state.game, pit)) return;
  humanNoteCapture = state.game.lastEvent == m::Event::Capture ? state.game.lastTaken : 0;
  if (m::over(state.game)) {
    saveGame();
    screen = Screen::Result;
    return;
  }
  if (!state.twoPlayers && state.game.turn != state.human) {
    deviceTurn();
  }
  if (m::over(state.game)) {
    saveGame();
    screen = Screen::Result;
    return;
  }
  cursor = 0;
  fixCursor();
  saveGame();
  screen = Screen::Play;
}

// ---- Board drawing ------------------------------------------------------------

// The board shape follows the space it is given, as in CrossRetro:
//   tall  your six pits down the left, your store at the bottom;
//         theirs up the right, their store at the top.
//   wide  your pits along the bottom, your store on the right;
//         theirs along the top, their store on the left.
ui::Rect holeRect(const ui::Rect& board, const int hole, const uint8_t view) {
  const bool mine = m::sideOf(hole) == view;
  const int i = m::isStore(hole) ? -1 : hole % (m::kPits + 1);
  if (board.h > board.w) {
    const int storeH = board.h / 8;
    if (i < 0) {
      const int y = mine ? board.y + board.h - storeH : board.y;
      return ui::Rect{board.x, y, board.w, storeH};
    }
    const int pitsTop = board.y + storeH + kGap;
    const int pitsH = board.h - 2 * (storeH + kGap);
    const int rowH = (pitsH + kGap) / m::kPits;
    const int colW = (board.w - kGap) / 2;
    const int row = mine ? i : m::kPits - 1 - i;
    const int x = mine ? board.x : board.x + board.w - colW;
    return ui::Rect{x, pitsTop + row * rowH, colW, rowH - kGap};
  }
  const int storeW = board.w / 9;
  if (i < 0) {
    const int x = mine ? board.x + board.w - storeW : board.x;
    return ui::Rect{x, board.y, storeW, board.h};
  }
  const int pitsLeft = board.x + storeW + kGap;
  const int pitsW = board.w - 2 * (storeW + kGap);
  const int colW = (pitsW + kGap) / m::kPits;
  const int rowH = (board.h - kGap) / 2;
  const int col = mine ? i : m::kPits - 1 - i;
  const int y = mine ? board.y + board.h - rowH : board.y;
  return ui::Rect{pitsLeft + col * colW, y, colW - kGap, rowH};
}

// Up to kMaxDots seeds as dots, five to a row, centred in the area.
void drawDots(const ui::Rect& area, const int seeds) {
  if (seeds <= 0 || seeds > kMaxDots) return;
  const int columns = 5;
  const int rows = (seeds + columns - 1) / columns;
  int pitch = area.w / columns;
  const int byHeight = area.h / rows;
  if (byHeight < pitch) pitch = byHeight;
  if (pitch > 24) pitch = 24;
  int radius = pitch * 3 / 10;
  if (radius < 2) radius = 2;
  const int blockH = rows * pitch;
  const int topY = area.y + (area.h - blockH) / 2;
  for (int i = 0; i < seeds; ++i) {
    const int row = i / columns;
    const int inRow = row == rows - 1 ? seeds - row * columns : columns;
    const int col = i % columns;
    const int rowW = inRow * pitch;
    const int left = area.x + (area.w - rowW) / 2;
    const int cx = left + col * pitch + pitch / 2;
    const int cy = topY + row * pitch + pitch / 2;
    const int d = radius * 2;
    dsn_fill_round(static_cast<int16_t>(cx - radius), static_cast<int16_t>(cy - radius), static_cast<int16_t>(d),
                   static_cast<int16_t>(d), DSN_COLOR_BLACK, static_cast<uint8_t>(radius), 15);
  }
}

void cornerBrackets(const ui::Rect& r) {
  const int in = 8;
  int len = (r.w < r.h ? r.w : r.h) / 4;
  if (len < 6) len = 6;
  const int x0 = r.x + in;
  const int y0 = r.y + in;
  const int x1 = r.x + r.w - in;
  const int y1 = r.y + r.h - in;
  dsn_line(static_cast<int16_t>(x0), static_cast<int16_t>(y0), static_cast<int16_t>(x0 + len),
           static_cast<int16_t>(y0), 4, DSN_COLOR_BLACK);
  dsn_line(static_cast<int16_t>(x0), static_cast<int16_t>(y0), static_cast<int16_t>(x0),
           static_cast<int16_t>(y0 + len), 4, DSN_COLOR_BLACK);
  dsn_line(static_cast<int16_t>(x1), static_cast<int16_t>(y0), static_cast<int16_t>(x1 - len),
           static_cast<int16_t>(y0), 4, DSN_COLOR_BLACK);
  dsn_line(static_cast<int16_t>(x1), static_cast<int16_t>(y0), static_cast<int16_t>(x1),
           static_cast<int16_t>(y0 + len), 4, DSN_COLOR_BLACK);
  dsn_line(static_cast<int16_t>(x0), static_cast<int16_t>(y1), static_cast<int16_t>(x0 + len),
           static_cast<int16_t>(y1), 4, DSN_COLOR_BLACK);
  dsn_line(static_cast<int16_t>(x0), static_cast<int16_t>(y1), static_cast<int16_t>(x0),
           static_cast<int16_t>(y1 - len), 4, DSN_COLOR_BLACK);
  dsn_line(static_cast<int16_t>(x1), static_cast<int16_t>(y1), static_cast<int16_t>(x1 - len),
           static_cast<int16_t>(y1), 4, DSN_COLOR_BLACK);
  dsn_line(static_cast<int16_t>(x1), static_cast<int16_t>(y1), static_cast<int16_t>(x1),
           static_cast<int16_t>(y1 - len), 4, DSN_COLOR_BLACK);
}

void drawPit(const ui::Rect& r, const int seeds, const bool last) {
  ui::frame(r, DSN_COLOR_BLACK, 3, 12);
  if (last) cornerBrackets(r);
  ui::Str<12> count;
  count.add(seeds);
  const ui::Rect inner{r.x + 8, r.y + 6, r.w - 16, r.h - 12};
  if (r.w >= r.h) {
    // A wide pit: the number on the left, the dots on the right.
    const int numW = inner.w * 2 / 5;
    ui::text(ui::Rect{inner.x, inner.y, numW, inner.h}, count.c_str(), DSN_FONT_TITLE);
    drawDots(ui::Rect{inner.x + numW, inner.y, inner.w - numW, inner.h}, seeds);
  } else {
    // A tall pit: the number above, the dots below.
    const int numH = inner.h * 2 / 5;
    ui::text(ui::Rect{inner.x, inner.y, inner.w, numH}, count.c_str(), DSN_FONT_TITLE);
    drawDots(ui::Rect{inner.x, inner.y + numH, inner.w, inner.h - numH}, seeds);
  }
}

void drawStore(const ui::Rect& r, const int seeds, const char* label, const bool last) {
  ui::frame(r, DSN_COLOR_BLACK, 4, 16);
  if (last) cornerBrackets(r);
  ui::Str<12> count;
  count.add(seeds);
  const ui::Rect inner{r.x + 8, r.y + 6, r.w - 16, r.h - 12};
  if (r.w >= r.h) {
    // Wide: the name on the left, the count on the right.
    const int half = inner.w / 2;
    ui::text(ui::Rect{inner.x, inner.y, half, inner.h}, label, DSN_FONT_BODY);
    ui::text(ui::Rect{inner.x + half, inner.y, inner.w - half, inner.h}, count.c_str(), DSN_FONT_TITLE);
  } else {
    // Tall: the name above the count.
    const int third = inner.h / 3;
    ui::text(ui::Rect{inner.x, inner.y, inner.w, third}, label, DSN_FONT_BODY);
    ui::text(ui::Rect{inner.x, inner.y + third, inner.w, inner.h - third}, count.c_str(), DSN_FONT_TITLE);
  }
}

void drawBoard(const ui::Rect& board, const uint8_t view, const bool interactive) {
  const bool buttons = !ui::hasTouch();
  for (int hole = 0; hole < m::kHoles; ++hole) {
    const ui::Rect box = holeRect(board, hole, view);
    const bool last = state.game.moves > 0 && hole == state.game.lastHole;
    if (m::isStore(hole)) {
      drawStore(box, state.game.holes[hole], sideName(static_cast<uint8_t>(hole <= m::kPits ? 0 : 1)), last);
      continue;
    }
    drawPit(box, state.game.holes[hole], last);
    if (interactive && buttons && hole == m::pitOf(state.game.turn, cursor)) {
      ui::frame(ui::Rect{box.x - 3, box.y - 3, box.w + 6, box.h + 6}, DSN_COLOR_BLACK, 3, 14);
    }
  }
}

ui::Rect playBoardRect() {
  const int y = top() + ui::lineHeight(DSN_FONT_BODY) * 2 + 12;
  return ui::Rect{12, y, ui::width() - 24, bottom() - y - 4};
}

void buildStatus(ui::Str<128>& out) {
  const m::Game& g = state.game;
  const bool again = g.moves > 0 && g.lastEvent == m::Event::Again && g.lastMover == g.turn;
  const bool took = g.moves > 0 && g.lastEvent == m::Event::Capture;
  if (state.twoPlayers) {
    const int who = static_cast<int>(g.turn) + 1;
    if (again) {
      out.add("PLAYER ").add(who).add(", GO AGAIN!");
    } else if (took) {
      out.add(g.lastMover == 0 ? "P1" : "P2").add(" TOOK ").add(g.lastTaken).add(". PLAYER ").add(who).add(" TO MOVE");
    } else {
      out.add("PLAYER ").add(who).add(ui::say(": TAP A PIT", ": PICK A PIT"));
    }
    return;
  }
  if (again && g.lastMover == state.human) {
    out.add("GO AGAIN!");
    return;
  }
  const bool deviceLast = g.moves > 0 && g.lastMover != state.human;
  if (humanNoteCapture > 0 && deviceLast) out.add("YOU TOOK ").add(humanNoteCapture).add("! ");
  if (deviceLast && took) {
    out.add("DEVICE TOOK ").add(g.lastTaken).add(". ");
  } else if (deviceLast && !again) {
    out.add("DEVICE MOVED. ");
  }
  out.add(ui::say("YOUR TURN: TAP A PIT", "YOUR TURN: PICK A PIT"));
}

void drawPlay() {
  dsn_clear();
  title("MANCALA");
  ui::Str<128> status;
  buildStatus(status);
  ui::text(ui::Rect{0, top(), ui::width(), ui::lineHeight(DSN_FONT_BODY) * 2 + 4}, status.c_str(), DSN_FONT_BODY,
           DSN_ALIGN_CENTER, 2, 0);
  drawBoard(playBoardRect(), viewer(), true);
  ui::hints("Menu\nSow\nPrev\nNext");
  dsn_refresh();
}

void drawMenu() {
  dsn_clear();
  title("MANCALA");
  const int w = ui::width();
  const int rowH = ui::lineHeight(DSN_FONT_BODY) + 28;
  const int gap = 14;
  const int total = kMenuRows * rowH + (kMenuRows - 1) * gap;
  int y = emblem_above(top(), bottom(), total);
  for (int i = 0; i < kMenuRows; ++i) {
    const ui::Rect r{24, y, w - 48, rowH};
    menuRows[i] = r;
    const bool sel = i == menuSelected;
    if (sel) round(r, DSN_COLOR_LIGHT_GRAY, 12);
    ui::frame(r, DSN_COLOR_BLACK, sel ? 3 : 2, 12);
    ui::Str<48> label;
    switch (i) {
      case 0: label.add(m::inProgress(state) ? "CONTINUE" : "PLAY THE DEVICE"); break;
      case 1: label.add("NEW GAME"); break;
      case 2: label.add("TWO PLAYERS"); break;
      case 3: label.add("FIRST: ").add(state.nextHuman == 0 ? "YOU" : "DEVICE"); break;
      case 4: label.add("LEVEL: ").add(levelName()); break;
      default: label.add("HOW TO PLAY"); break;
    }
    ui::text(r, label.c_str(), DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
    y += rowH + gap;
  }
  ui::hints("Exit\nSelect\nUp\nDown");
  dsn_refresh();
}

const char* headline() {
  switch (state.game.outcome) {
    case m::Outcome::Side0Wins:
    case m::Outcome::Side1Wins: {
      const uint8_t winner = state.game.outcome == m::Outcome::Side0Wins ? 0 : 1;
      if (state.twoPlayers) return winner == 0 ? "PLAYER 1 WINS!" : "PLAYER 2 WINS!";
      return winner == state.human ? "YOU WIN!" : "THE DEVICE WINS";
    }
    case m::Outcome::Draw:
      return "A DRAW";
    default:
      return "MANCALA";
  }
}

void drawResult() {
  dsn_clear();
  title("MANCALA");
  const int w = ui::width();
  const int titleH = ui::lineHeight(DSN_FONT_TITLE);
  const int bodyH = ui::lineHeight(DSN_FONT_BODY);
  int y = top() + 4;
  ui::text(ui::Rect{24, y, w - 48, titleH}, headline(), DSN_FONT_TITLE);
  y += titleH + 6;
  const uint8_t seat = state.twoPlayers ? 0 : state.human;
  const uint8_t other = m::other(seat);
  ui::Str<64> score;
  score.add(sideName(seat)).add(" ").add(state.game.holes[m::storeOf(seat)]).add("  -  ").add(
      state.game.holes[m::storeOf(other)]).add(" ").add(sideName(other));
  ui::text(ui::Rect{24, y, w - 48, bodyH}, score.c_str(), DSN_FONT_BODY);
  y += bodyH + 6;
  ui::Str<80> note;
  if (state.game.moves > 0 && state.game.lastEvent == m::Event::Capture) {
    const uint8_t who = state.game.lastMover;
    note.add(sideName(who)).add(" TOOK ").add(state.game.lastTaken).add(" ON THE LAST MOVE.");
  } else if (state.game.moves > 0 && state.game.lastEvent == m::Event::Again) {
    note.add("THE LAST SEED LANDED IN THE STORE.");
  }
  if (note.n > 0) {
    ui::text(ui::Rect{24, y, w - 48, bodyH}, note.c_str(), DSN_FONT_BODY);
    y += bodyH + 6;
  }
  const int boardH = bottom() - y - 4;
  if (boardH > 120) drawBoard(ui::Rect{12, y, w - 24, boardH}, seat, false);
  ui::hints("Menu\nAgain\n\n");
  dsn_refresh();
}

void drawHowTo() {
  dsn_clear();
  title("HOW TO PLAY");
  ui::text(ui::Rect{24, top() + 16, ui::width() - 48, bottom() - top() - 70}, kHowTo[howToPage], DSN_FONT_BODY,
           DSN_ALIGN_CENTER, 12, 0);
  ui::Str<16> page;
  page.add(howToPage + 1).add(" / ").add(kHowToPages);
  ui::text(ui::Rect{0, bottom() - 40, ui::width(), ui::lineHeight(DSN_FONT_SMALL)}, page.c_str(), DSN_FONT_SMALL);
  ui::hints("Menu\nNext\nBack\nNext");
  dsn_refresh();
}

// ---- Input --------------------------------------------------------------------

bool playTap(const int x, const int y) {
  if (m::over(state.game)) return false;
  if (!state.twoPlayers && state.game.turn != state.human) return false;
  const ui::Rect board = playBoardRect();
  const uint8_t view = viewer();
  for (int i = 0; i < m::kPits; ++i) {
    const int pit = m::pitOf(state.game.turn, i);
    if (holeRect(board, pit, view).contains(x, y)) {
      if (!m::legal(state.game, pit)) return false;
      cursor = i;
      playPit(pit);
      return true;
    }
  }
  return false;
}

// Prev and Next step a linear cursor over the side's pits. Horizontal flags
// are ignored so the same two buttons work on every device.
void playKey(const uint32_t ev) {
  const uint32_t type = DSN_EV_TYPE(ev);
  if (type == DSN_EV_CONFIRM) {
    const int pit = m::pitOf(state.game.turn, cursor);
    if (m::legal(state.game, pit)) playPit(pit);
    return;
  }
  const int dir = type == DSN_EV_NEXT ? 1 : -1;
  for (int step = 0; step < m::kPits; ++step) {
    cursor = (cursor + dir + m::kPits) % m::kPits;
    if (m::legal(state.game, m::pitOf(state.game.turn, cursor))) return;
  }
}

void menuChoose(const int row) {
  menuSelected = row;
  switch (row) {
    case 0:
      if (m::inProgress(state)) {
        enterPlay();
      } else {
        newGame(false);
      }
      break;
    case 1:
      newGame(false);
      break;
    case 2:
      newGame(true);
      break;
    case 3:
      state.nextHuman = m::other(state.nextHuman);
      saveGame();
      break;
    case 4:
      state.level = static_cast<m::Level>((static_cast<int>(state.level) + 1) % 3);
      saveGame();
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
        }
        break;
      case Screen::HowTo:
        if (type == DSN_EV_BACK) {
          screen = Screen::Menu;
        } else if (type == DSN_EV_PREV) {
          if (howToPage > 0) --howToPage;
          else redraw = false;
        } else if (type == DSN_EV_NEXT || type == DSN_EV_CONFIRM || type == DSN_EV_TAP) {
          if (++howToPage >= kHowToPages) screen = Screen::Menu;
        } else {
          redraw = false;
        }
        break;
      case Screen::Result:
        if (type == DSN_EV_BACK) {
          screen = Screen::Menu;
        } else if (type == DSN_EV_CONFIRM || type == DSN_EV_TAP) {
          newGame(state.twoPlayers);
        } else {
          redraw = false;
        }
        break;
      case Screen::Play:
        if (type == DSN_EV_BACK) {
          saveGame();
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
