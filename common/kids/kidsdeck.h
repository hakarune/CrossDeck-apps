// The menu, levels, how-to pages, pass-the-device turns and result screen that
// every kids game shares, so a child who has learnt one has learnt the rest.
// Ported from CrossRetro's KidsActivity. GPL-3.0-or-later.
//
// A game fills in a Game table of plain functions (no constructors run in an
// app) and calls kidsdeck::run from main().
#pragma once

#include "deckpp.h"
#include "emblem.h"
#include "kids/KidsCommon.h"

namespace kidsdeck {

struct Game {
  const char* title;
  const char* const* howTo;  // pages of the how-to
  int howToCount;
  bool vsDevice;  // PLAY against the device
  bool pass;      // PASS AND PLAY for two
  const char* levels[3];
  const char* hints;  // play screen button hints, "Menu\n<action>\nPrev\nNext"

  // Rules hooks. `mode` and `level` are set before newGame.
  void (*newGame)();
  bool (*over)();
  int (*winner)();  // 0 or 1, -1 for a tie, ignored in solo games
  int (*toAct)();   // seat whose turn it is
  // The device's turn, called while toAct() == 1 in a device game.
  void (*deviceStep)();
  // Draws the board inside `area` and records whatever onTap needs.
  void (*drawPlay)(const ui::Rect& area);
  // A tap on the board; true when the game changed.
  bool (*onTap)(int x, int y);
  // PREV / NEXT / CONFIRM on the board, for button-only devices; true when changed.
  bool (*onKey)(uint32_t type);
  // One line above the board (what just happened), may be empty.
  void (*statusLine)(ui::Str<96>& out);
  // The result screen's second line.
  void (*resultLine)(ui::Str<96>& out);
  // One line above the board and nothing below it: all the room for the board.
  bool roomy = false;
  // Something to look at on the result screen, above its lines; may be null.
  void (*drawResult)(const ui::Rect& area) = nullptr;
};

// Shared state, readable by the game's hooks.
struct State {
  kids::Mode mode;
  kids::Level level;
  kids::Rng rng;
  uint32_t event;  // the whole event, for an onKey that tells the sideways keys apart
};

inline State& state() {
  static State s;
  return s;
}

// Whether a seat is spoken to as YOU, so its verb takes no S.
inline bool isYou(const int seat) { return state().mode != kids::Mode::Pass && seat == 0; }

inline const char* seatName(const int seat) {
  const State& s = state();
  if (s.mode == kids::Mode::Device) return seat == 0 ? "YOU" : "THE DEVICE";
  if (s.mode == kids::Mode::Pass) return seat == 0 ? "PLAYER 1" : "PLAYER 2";
  return "YOU";
}

namespace detail {

constexpr int kMargin = 24;

enum class Screen : uint8_t { Menu, HowTo, Play, Pass, Result };

enum MenuRow : int { RowPlay, RowPass, RowSolo, RowLevel, RowHowTo };

struct Ui {
  Screen screen;
  int selected;
  int howToPage;
  int rows[5];
  int rowCount;
  int shownSeat;  // pass and play: whose hands the screen last showed
  ui::Rect rowRects[5];
  ui::Rect playArea;
};

inline Ui& u() {
  static Ui x;
  return x;
}

inline int top() { return 12 + ui::lineHeight(DSN_FONT_TITLE) + 12; }
inline int bottom() { return ui::height() - ui::hintBand() - 8; }

inline void title(const char* text) {
  ui::text(ui::Rect{0, 12, ui::width(), ui::lineHeight(DSN_FONT_TITLE)}, text, DSN_FONT_TITLE);
}

inline void loadLevel() {
  uint8_t v = 0;
  if (store::load("level.bin", &v, 1) == 1 && v < 3) state().level = static_cast<kids::Level>(v);
}

inline void saveLevel() {
  const uint8_t v = static_cast<uint8_t>(state().level);
  store::save("level.bin", &v, 1);
}

inline void buildMenu(const Game& g) {
  Ui& x = u();
  x.rowCount = 0;
  if (g.vsDevice) x.rows[x.rowCount++] = RowPlay;
  if (g.pass) x.rows[x.rowCount++] = RowPass;
  if (!g.vsDevice && !g.pass) x.rows[x.rowCount++] = RowSolo;
  x.rows[x.rowCount++] = RowLevel;
  if (g.howToCount > 0) x.rows[x.rowCount++] = RowHowTo;
  if (x.selected >= x.rowCount) x.selected = 0;
}

inline void drawMenu(const Game& g) {
  Ui& x = u();
  dsn_clear();
  title(g.title);
  const int w = ui::width();
  const int rowH = ui::lineHeight(DSN_FONT_BODY) + 28;
  const int gap = 14;
  const int total = x.rowCount * rowH + (x.rowCount - 1) * gap;
  int y = emblem_above(top(), bottom(), total);
  for (int i = 0; i < x.rowCount; ++i) {
    const ui::Rect r{kMargin, y, w - 2 * kMargin, rowH};
    x.rowRects[i] = r;
    const bool sel = i == x.selected;
    if (sel) dsn_fill_round(static_cast<int16_t>(r.x), static_cast<int16_t>(r.y), static_cast<int16_t>(r.w),
                            static_cast<int16_t>(r.h), DSN_COLOR_LIGHT_GRAY, 12, 15);
    ui::frame(r, DSN_COLOR_BLACK, sel ? 3 : 2, 12);
    ui::Str<48> label;
    switch (x.rows[i]) {
      case RowPlay: label.add("PLAY"); break;
      case RowPass: label.add("PASS AND PLAY"); break;
      case RowSolo: label.add("PLAY"); break;
      case RowLevel: label.add("LEVEL: ").add(g.levels[kids::levelIndex(state().level)]); break;
      default: label.add("HOW TO PLAY"); break;
    }
    ui::text(r, label.c_str(), DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
    y += rowH + gap;
  }
  ui::hints("Exit\nSelect\nUp\nDown");
  dsn_refresh();
}

inline void drawHowTo(const Game& g) {
  Ui& x = u();
  dsn_clear();
  title("HOW TO PLAY");
  const ui::Rect body{kMargin, top() + 20, ui::width() - 2 * kMargin, bottom() - top() - 80};
  ui::text(body, g.howTo[x.howToPage], DSN_FONT_BODY, DSN_ALIGN_CENTER, 12, 0);
  ui::Str<16> page;
  page.add(x.howToPage + 1).add(" / ").add(g.howToCount);
  ui::text(ui::Rect{0, bottom() - 50, ui::width(), 40}, page.c_str(), DSN_FONT_SMALL);
  ui::hints("Menu\nNext\nBack\nNext");
  dsn_refresh();
}

inline void drawPass(const Game& g) {
  dsn_clear();
  title(g.title);
  ui::Str<48> who;
  who.add("PASS THE DEVICE TO ").add(seatName(g.toAct()));
  ui::text(ui::Rect{kMargin, top(), ui::width() - 2 * kMargin, bottom() - top()}, who.c_str(), DSN_FONT_TITLE,
           DSN_ALIGN_CENTER, 3, 0);
  ui::hints("Menu\nReady\n\n");
  dsn_refresh();
}

inline void drawPlay(const Game& g) {
  Ui& x = u();
  const State& s = state();
  dsn_clear();
  title(g.title);
  const int bodyH = ui::lineHeight(DSN_FONT_BODY);
  ui::Str<96> status;
  g.statusLine(status);
  const int lines = g.roomy ? 1 : 3;
  ui::text(ui::Rect{kMargin, top(), ui::width() - 2 * kMargin, bodyH * lines + 4}, status.c_str(), DSN_FONT_BODY,
           DSN_ALIGN_CENTER, static_cast<uint8_t>(lines), 0);
  ui::Str<48> turn;
  if (s.mode == kids::Mode::Pass) {
    turn.add(seatName(g.toAct())).add("'S TURN");
  } else if (s.mode == kids::Mode::Device) {
    turn.add("YOUR TURN");
  }
  const int pillH = bodyH + 16;
  const int pillY = bottom() - pillH;
  if (turn.n > 0) {
    const ui::Rect pill{ui::width() / 4, pillY, ui::width() / 2, pillH};
    dsn_fill_round(static_cast<int16_t>(pill.x), static_cast<int16_t>(pill.y), static_cast<int16_t>(pill.w),
                   static_cast<int16_t>(pill.h), DSN_COLOR_BLACK, static_cast<uint8_t>(pillH / 2), 15);
    ui::text(pill, turn.c_str(), DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, DSN_TEXT_INVERTED | DSN_TEXT_BOLD);
  }
  const int boardY = top() + bodyH * lines + (g.roomy ? 8 : 16);
  const int margin = g.roomy ? 16 : kMargin;
  x.playArea = ui::Rect{margin, boardY, ui::width() - 2 * margin, (g.roomy ? bottom() : pillY - 12) - boardY};
  g.drawPlay(x.playArea);
  ui::hints(g.hints);
  dsn_refresh();
}

inline void drawResult(const Game& g) {
  const State& s = state();
  dsn_clear();
  title(g.title);
  const char* headline = "YOU DID IT!";
  if (s.mode == kids::Mode::Device) {
    const int w = g.winner();
    headline = w == 0 ? "YOU WIN!" : w == 1 ? "THE DEVICE WINS" : "IT'S A TIE";
  } else if (s.mode == kids::Mode::Pass) {
    const int w = g.winner();
    headline = w == 0 ? "PLAYER 1 WINS!" : w == 1 ? "PLAYER 2 WINS!" : "IT'S A TIE";
  }
  const int titleH = ui::lineHeight(DSN_FONT_TITLE);
  int mid = (top() + bottom()) / 2;
  if (g.drawResult != nullptr) {
    mid = bottom() - ui::lineHeight(DSN_FONT_BODY) * 3 - 8;
    g.drawResult(ui::Rect{kMargin, top(), ui::width() - 2 * kMargin, mid - titleH * 2 - 8 - top()});
  }
  ui::text(ui::Rect{kMargin, mid - titleH * 2, ui::width() - 2 * kMargin, titleH * 2}, headline, DSN_FONT_TITLE,
           DSN_ALIGN_CENTER, 2, 0);
  ui::Str<96> line;
  g.resultLine(line);
  ui::text(ui::Rect{kMargin, mid + 8, ui::width() - 2 * kMargin, ui::lineHeight(DSN_FONT_BODY) * 3}, line.c_str(),
           DSN_FONT_BODY, DSN_ALIGN_CENTER, 3, 0);
  ui::hints("Menu\nAgain\n\n");
  dsn_refresh();
}

// After any move: let the device answer, then pick the next screen.
inline void settle(const Game& g) {
  Ui& x = u();
  State& s = state();
  if (s.mode == kids::Mode::Device) {
    for (int guard = 0; guard < 64 && !g.over() && g.toAct() == 1; ++guard) g.deviceStep();
  }
  if (g.over()) {
    x.screen = Screen::Result;
  } else if (s.mode == kids::Mode::Pass && g.toAct() != x.shownSeat) {
    x.shownSeat = g.toAct();
    x.screen = Screen::Pass;
  } else {
    x.screen = Screen::Play;
  }
}

inline void start(const Game& g, const kids::Mode mode) {
  Ui& x = u();
  State& s = state();
  s.mode = mode;
  g.newGame();
  x.shownSeat = g.toAct();
  settle(g);
  // The first player never needs to be handed the device.
  if (x.screen == Screen::Pass) x.screen = Screen::Play;
}

inline void menuChoose(const Game& g, const int i) {
  Ui& x = u();
  State& s = state();
  x.selected = i;
  switch (x.rows[i]) {
    case RowPlay: start(g, kids::Mode::Device); break;
    case RowPass: start(g, kids::Mode::Pass); break;
    case RowSolo: start(g, kids::Mode::Solo); break;
    case RowLevel:
      s.level = kids::nextLevel(s.level);
      saveLevel();
      break;
    default:
      x.howToPage = 0;
      x.screen = Screen::HowTo;
      break;
  }
}

}  // namespace detail

inline int run(const Game& g) {
  using namespace detail;
  Ui& x = u();
  State& s = state();
  uint32_t seed = 0;
  dsn_random_bytes(&seed, sizeof seed);
  s.rng.seed(seed);
  loadLevel();
  buildMenu(g);
  x.screen = Screen::Menu;
  bool redraw = true;
  for (;;) {
    if (redraw) switch (x.screen) {
      case Screen::Menu: drawMenu(g); break;
      case Screen::HowTo: drawHowTo(g); break;
      case Screen::Play: drawPlay(g); break;
      case Screen::Pass: drawPass(g); break;
      case Screen::Result: drawResult(g); break;
    }
    redraw = true;
    const uint32_t ev = dsn_wait_event();
    const uint32_t type = DSN_EV_TYPE(ev);
    const bool back = type == DSN_EV_BACK;
    switch (x.screen) {
      case Screen::Menu:
        if (back) return 0;
        if (type == DSN_EV_PREV) x.selected = (x.selected + x.rowCount - 1) % x.rowCount;
        if (type == DSN_EV_NEXT) x.selected = (x.selected + 1) % x.rowCount;
        if (type == DSN_EV_CONFIRM) menuChoose(g, x.selected);
        if (type == DSN_EV_TAP) {
          for (int i = 0; i < x.rowCount; ++i) {
            if (x.rowRects[i].contains(static_cast<int>(DSN_EV_X(ev)), static_cast<int>(DSN_EV_Y(ev)))) {
              menuChoose(g, i);
              break;
            }
          }
        }
        break;
      case Screen::HowTo:
        if (back) {
          x.screen = Screen::Menu;
        } else if (type == DSN_EV_PREV) {
          if (x.howToPage > 0) --x.howToPage;
        } else if (type == DSN_EV_CONFIRM || type == DSN_EV_NEXT || type == DSN_EV_TAP) {
          if (++x.howToPage >= g.howToCount) x.screen = Screen::Menu;
        }
        break;
      case Screen::Pass:
        if (back) {
          x.screen = Screen::Menu;
        } else if (type == DSN_EV_CONFIRM || type == DSN_EV_TAP) {
          x.screen = Screen::Play;
        } else {
          redraw = false;
        }
        break;
      case Screen::Result:
        if (back) {
          x.screen = Screen::Menu;
        } else if (type == DSN_EV_CONFIRM || type == DSN_EV_TAP) {
          start(g, s.mode);
        } else {
          redraw = false;
        }
        break;
      case Screen::Play: {
        if (back) {
          x.screen = Screen::Menu;
          break;
        }
        bool changed = false;
        if (type == DSN_EV_TAP) {
          changed = g.onTap(static_cast<int>(DSN_EV_X(ev)), static_cast<int>(DSN_EV_Y(ev)));
        } else if (type == DSN_EV_PREV || type == DSN_EV_NEXT || type == DSN_EV_CONFIRM) {
          s.event = ev;
          changed = g.onKey(type);
        }
        if (changed) {
          settle(g);
        } else {
          redraw = false;  // a tap on nothing: leave the panel alone
        }
        break;
      }
    }
  }
}

}  // namespace kidsdeck
