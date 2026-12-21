// Battleship for CrossDeck. The rules and the three-strength gunner are
// CrossRetro's BattleshipCore, unchanged; this file draws the menus, the
// placement grid and the firing board, and reads taps and buttons.
// GPL-3.0-or-later.
#include "deckpp.h"
#include "logic.h"

namespace bs = bship;

namespace {

enum class Screen : uint8_t { Menu, Place, Play, Result, HowTo };
enum class Mode : uint8_t { Device = 0, Pass = 1 };

constexpr int kMenuRowsMax = 5;
constexpr int kHowToCount = 4;
constexpr int kPlaceSlots = bs::kCells + 2;
constexpr int kPlaceShuffle = bs::kCells;
constexpr int kPlaceReady = bs::kCells + 1;
constexpr uint8_t kSaveVersion = 1;

const char* const kHowTo[kHowToCount] = {
    "SINK ALL FIVE SHIPS OF THE OTHER FLEET BEFORE THEY SINK YOURS. EACH TURN YOU FIRE ONE SHOT AT ONE CELL. A HIT "
    "DOES NOT BUY ANOTHER SHOT.",
    "ARRANGE YOUR FLEET ANYWHERE ON THE GRID. TAP A SHIP TO PICK IT UP, THEN TAP A CELL TO MOVE IT. TAP THE PICKED "
    "SHIP AGAIN TO TURN IT. SHUFFLE DEALS A NEW FLEET AND READY STARTS THE GAME.",
    "IN PLAY, TAP A CELL TO AIM AND TAP IT AGAIN, OR TAP THE STATUS BAR, TO FIRE. WITH THE BUTTONS, PREV AND NEXT "
    "MOVE THE CURSOR AND SELECT FIRES. BACK LEAVES THE GAME.",
    "A HOLLOW RING IS A MISS, A BLACK DOT IS A HIT, AND A SOLID BLACK CELL WITH A WHITE CROSS IS A SUNK SHIP. ON "
    "THE MENU, LEVEL SETS THE DEVICE'S STRENGTH AND TWO PLAYERS PASSES THE READER BETWEEN YOU.",
};

// Everything mutable lives here, on the stack in main: no global constructors.
struct SavedGame {
  uint8_t version;
  uint8_t pad[3];
  bs::Game game;
};

struct Stats {
  uint8_t version;
  uint8_t pad;
  uint16_t played;
  uint16_t won;
  uint16_t streak;
};

struct App {
  bs::Game game;
  bs::Fleet myFleet;
  uint32_t seed;
  Screen screen;
  Mode mode;
  bs::Level level;
  int menuSelected;
  int howToPage;
  bool hasSavedGame;
  bool saveFailed;
  int played;
  int won;
  int streak;
  int placeSide;
  int selectedShip;
  int placeCursor;
  int cursor;
  int aimCell;
  bool buttonNav;
  char report[96];
  ui::Rect menuRows[kMenuRowsMax];
};

struct PlaceLayout {
  int gridX;
  int gridY;
  int cell;
  ui::Rect roster;
  ui::Rect shuffle;
  ui::Rect ready;
};

struct BoardLayout {
  ui::Rect report;
  ui::Rect capsule;
  int targetX;
  int targetY;
  int targetCell;
  int fleetX;
  int fleetY;
  int fleetCell;
  ui::Rect roster;
};

int top() { return 12 + ui::lineHeight(DSN_FONT_TITLE) + 8; }
int bottom() { return ui::height() - ui::hintBand() - 8; }

void title(const char* text) {
  ui::text(ui::Rect{0, 12, ui::width(), ui::lineHeight(DSN_FONT_TITLE)}, text, DSN_FONT_TITLE);
}

bool buttonsOnly() { return !ui::hasTouch(); }

void setReport(App& a, const char* s) {
  deck_copy(a.report, static_cast<unsigned>(sizeof a.report), s);
}

void setPlaceReport(App& a, const char* s) {
  ui::Str<96> line;
  if (a.mode == Mode::Pass) line.add(a.placeSide == 0 ? "P1: " : "P2: ");
  line.add(s);
  setReport(a, line.c_str());
}

void disc(const int cx, const int cy, const int diameter, const uint8_t color) {
  if (diameter <= 0) return;
  dsn_fill_round(static_cast<int16_t>(cx - diameter / 2), static_cast<int16_t>(cy - diameter / 2),
                 static_cast<int16_t>(diameter), static_cast<int16_t>(diameter), color,
                 static_cast<uint8_t>(diameter / 2), 15);
}

void roundRect(const ui::Rect& r, const uint8_t color, const uint8_t radius) {
  dsn_fill_round(static_cast<int16_t>(r.x), static_cast<int16_t>(r.y), static_cast<int16_t>(r.w),
                 static_cast<int16_t>(r.h), color, radius, 15);
}

void cornerMarks(const ui::Rect& r, const uint8_t weight) {
  const int in = 2;
  int len = (r.w < r.h ? r.w : r.h) / 4;
  if (len < 5) len = 5;
  const int x0 = r.x + in;
  const int y0 = r.y + in;
  const int x1 = r.x + r.w - in;
  const int y1 = r.y + r.h - in;
  dsn_line(static_cast<int16_t>(x0), static_cast<int16_t>(y0), static_cast<int16_t>(x0 + len),
           static_cast<int16_t>(y0), weight, DSN_COLOR_BLACK);
  dsn_line(static_cast<int16_t>(x0), static_cast<int16_t>(y0), static_cast<int16_t>(x0),
           static_cast<int16_t>(y0 + len), weight, DSN_COLOR_BLACK);
  dsn_line(static_cast<int16_t>(x1), static_cast<int16_t>(y0), static_cast<int16_t>(x1 - len),
           static_cast<int16_t>(y0), weight, DSN_COLOR_BLACK);
  dsn_line(static_cast<int16_t>(x1), static_cast<int16_t>(y0), static_cast<int16_t>(x1),
           static_cast<int16_t>(y0 + len), weight, DSN_COLOR_BLACK);
  dsn_line(static_cast<int16_t>(x0), static_cast<int16_t>(y1), static_cast<int16_t>(x0 + len),
           static_cast<int16_t>(y1), weight, DSN_COLOR_BLACK);
  dsn_line(static_cast<int16_t>(x0), static_cast<int16_t>(y1), static_cast<int16_t>(x0),
           static_cast<int16_t>(y1 - len), weight, DSN_COLOR_BLACK);
  dsn_line(static_cast<int16_t>(x1), static_cast<int16_t>(y1), static_cast<int16_t>(x1 - len),
           static_cast<int16_t>(y1), weight, DSN_COLOR_BLACK);
  dsn_line(static_cast<int16_t>(x1), static_cast<int16_t>(y1), static_cast<int16_t>(x1),
           static_cast<int16_t>(y1 - len), weight, DSN_COLOR_BLACK);
}

// ---- Saves -------------------------------------------------------------------

void saveLevel(const App& a) {
  const uint8_t v = static_cast<uint8_t>(a.level);
  store::save("level.bin", &v, 1);
}

void loadLevel(App& a) {
  uint8_t v = 0;
  if (store::load("level.bin", &v, 1) == 1 && v < static_cast<uint8_t>(bs::Level::Count_)) {
    a.level = static_cast<bs::Level>(v);
  }
}

void saveStats(App& a) {
  Stats st{};
  st.version = kSaveVersion;
  st.played = static_cast<uint16_t>(a.played > 65535 ? 65535 : a.played);
  st.won = static_cast<uint16_t>(a.won > 65535 ? 65535 : a.won);
  st.streak = static_cast<uint16_t>(a.streak > 65535 ? 65535 : a.streak);
  if (!store::save("stats.bin", &st, static_cast<unsigned>(sizeof st))) a.saveFailed = true;
}

void loadStats(App& a) {
  Stats st{};
  if (store::load("stats.bin", &st, static_cast<unsigned>(sizeof st)) != static_cast<int>(sizeof st)) return;
  if (st.version != kSaveVersion) return;
  a.played = st.played;
  a.won = st.won;
  a.streak = st.streak;
}

void saveGame(App& a) {
  if (a.mode != Mode::Device || !bs::bothPlaced(a.game) || bs::over(a.game)) return;
  SavedGame s{};
  s.version = kSaveVersion;
  s.game = a.game;
  if (!store::save("game.bin", &s, static_cast<unsigned>(sizeof s))) {
    a.saveFailed = true;
    return;
  }
  a.saveFailed = false;
  a.hasSavedGame = true;
}

void clearSave(App& a) {
  store::remove("game.bin");
  a.hasSavedGame = false;
}

bool loadSavedGame(App& a, bs::Game& out) {
  (void)a;
  SavedGame s{};
  if (store::load("game.bin", &s, static_cast<unsigned>(sizeof s)) != static_cast<int>(sizeof s)) return false;
  if (s.version != kSaveVersion) return false;
  if (s.game.turn > 1 || !bs::bothPlaced(s.game) || bs::over(s.game)) return false;
  for (int side = 0; side < 2; ++side) {
    for (int i = 0; i < bs::kShipCount; ++i) {
      if (!bs::canPlace(s.game.side[side].fleet, i, s.game.side[side].fleet.ships[i])) return false;
    }
  }
  out = s.game;
  return true;
}

// ---- Game state --------------------------------------------------------------

bool canAct(const App& a) {
  if (bs::over(a.game) || !bs::bothPlaced(a.game)) return false;
  if (a.mode == Mode::Pass) return true;
  return (a.game.turn & 1) == 0;
}

void shotPhrase(App& a, const int shooter, char* out, const unsigned cap) {
  if (a.game.lastShot == 0) {
    deck_copy(out, cap, "");
    return;
  }
  char where[4] = {};
  bs::cellName(a.game.lastShot - 1, where);
  const int sank = bs::lastShotSank(a.game);
  const bool hit = bs::lastShotHit(a.game);
  ui::Str<64> s;
  if (a.mode == Mode::Pass) {
    s.add(shooter == 0 ? "P1 " : "P2 ");
    if (sank >= 0) {
      s.add("SANK THE ").add(bs::shipName(sank));
    } else {
      s.add(where).add(hit ? ": HIT" : ": MISS");
    }
  } else if (shooter == 0) {
    if (sank >= 0) {
      s.add("YOU SANK THEIR ").add(bs::shipName(sank));
    } else {
      s.add(where).add(hit ? ": HIT" : ": MISS");
    }
  } else {
    if (sank >= 0) {
      s.add("THEY SANK YOUR ").add(bs::shipName(sank));
    } else {
      s.add("DEVICE ").add(hit ? "HIT AT " : "MISSED AT ").add(where);
    }
  }
  deck_copy(out, cap, s.c_str());
}

void finishGame(App& a) {
  if (a.mode == Mode::Device) {
    ++a.played;
    if (bs::winner(a.game) == 0) {
      ++a.won;
      ++a.streak;
    } else {
      a.streak = 0;
    }
    saveStats(a);
  }
  clearSave(a);
  a.aimCell = -1;
  a.screen = Screen::Result;
}

int menuRowCount(const App& a) { return a.hasSavedGame ? 5 : 4; }

// -1 CONTINUE, 0 dev, 1 pass, 2 level, 3 how to.
int menuAction(const App& a, const int row) { return a.hasSavedGame ? row - 1 : row; }

void startNew(App& a, const Mode m) {
  bs::reset(a.game);
  a.mode = m;
  a.placeSide = 0;
  a.selectedShip = -1;
  a.placeCursor = 0;
  a.cursor = 0;
  a.aimCell = -1;
  a.buttonNav = false;
  clearSave(a);
  bs::randomFleet(a.myFleet, a.seed);
  a.screen = Screen::Place;
  if (m == Mode::Pass) {
    setReport(a, ui::say("PLAYER 1: TAP A SHIP TO MOVE IT", "PLAYER 1: PICK A SHIP TO MOVE"));
  } else {
    setReport(a, ui::say("TAP A SHIP TO MOVE IT", "PICK A SHIP TO MOVE IT"));
  }
}

void resumeSaved(App& a) {
  bs::Game g;
  if (!loadSavedGame(a, g)) {
    a.hasSavedGame = false;
    return;
  }
  a.game = g;
  a.mode = Mode::Device;
  a.aimCell = -1;
  a.cursor = 0;
  a.buttonNav = false;
  setReport(a, "YOUR MOVE");
  a.screen = Screen::Play;
  if (!bs::over(a.game) && (a.game.turn & 1) == 1) {
    const int cell = bs::chooseShot(a.game.side[0], a.seed, a.level);
    if (cell >= 0 && bs::fire(a.game, cell)) {
      char phrase[64] = {};
      shotPhrase(a, 1, phrase, static_cast<unsigned>(sizeof phrase));
      setReport(a, phrase);
      if (bs::over(a.game)) finishGame(a);
    }
  }
}

void chooseMenu(App& a, const int row) {
  a.menuSelected = row;
  switch (menuAction(a, row)) {
    case -1:
      resumeSaved(a);
      break;
    case 0:
      startNew(a, Mode::Device);
      break;
    case 1:
      startNew(a, Mode::Pass);
      break;
    case 2:
      a.level = static_cast<bs::Level>((static_cast<int>(a.level) + 1) % static_cast<int>(bs::Level::Count_));
      saveLevel(a);
      break;
    default:
      a.howToPage = 0;
      a.screen = Screen::HowTo;
      break;
  }
}

// ---- Placement ---------------------------------------------------------------

void shuffleFleet(App& a) {
  bs::randomFleet(a.myFleet, a.seed);
  a.selectedShip = -1;
  setPlaceReport(a, ui::say("TAP A SHIP TO MOVE IT", "PICK A SHIP TO MOVE IT"));
}

void selectShip(App& a, const int shipIndex) {
  a.selectedShip = shipIndex;
  setPlaceReport(a, ui::say("TAP A CELL, OR THE SHIP TO TURN", "PICK A CELL, OR THE SHIP TO TURN"));
}

void rotateSelected(App& a) {
  if (a.selectedShip < 0) return;
  const bs::Ship current = a.myFleet.ships[a.selectedShip];
  bs::Ship candidate = current;
  candidate.horizontal = static_cast<uint8_t>(current.horizontal != 0 ? 0 : 1);
  if (bs::canPlace(a.myFleet, a.selectedShip, candidate)) {
    a.myFleet.ships[a.selectedShip] = candidate;
    return;
  }
  const int length = bs::kShipLength[a.selectedShip];
  for (int back = 1; back < length; ++back) {
    bs::Ship shifted = candidate;
    const int row = bs::rowOf(current.bow) - (candidate.horizontal != 0 ? 0 : back);
    const int col = bs::colOf(current.bow) - (candidate.horizontal != 0 ? back : 0);
    if (row < 0 || col < 0) break;
    shifted.bow = static_cast<uint8_t>(bs::cellOf(row, col));
    if (!bs::canPlace(a.myFleet, a.selectedShip, shifted)) continue;
    a.myFleet.ships[a.selectedShip] = shifted;
    return;
  }
  setPlaceReport(a, "IT WILL NOT TURN THERE");
}

void moveSelected(App& a, const int cell) {
  if (a.selectedShip < 0) return;
  bs::Ship candidate = a.myFleet.ships[a.selectedShip];
  candidate.bow = static_cast<uint8_t>(cell);
  if (!bs::canPlace(a.myFleet, a.selectedShip, candidate)) {
    setPlaceReport(a, "IT WILL NOT FIT THERE");
    return;
  }
  a.myFleet.ships[a.selectedShip] = candidate;
  setPlaceReport(a, ui::say("TAP A CELL, OR IT AGAIN TO TURN", "PICK A CELL, OR IT AGAIN TO TURN"));
}

void handlePlaceTap(App& a, const int cell) {
  const int ship = bs::shipAt(a.myFleet, cell);
  if (ship >= 0) {
    if (ship == a.selectedShip) {
      rotateSelected(a);
      return;
    }
    selectShip(a, ship);
    return;
  }
  if (a.selectedShip < 0) {
    setPlaceReport(a, ui::say("TAP A SHIP TO MOVE IT", "PICK A SHIP TO MOVE IT"));
    return;
  }
  moveSelected(a, cell);
}

void commitFleet(App& a) {
  if (bs::over(a.game) || bs::bothPlaced(a.game)) return;
  if (a.placeSide == 0) {
    if (!bs::place(a.game, 0, a.myFleet)) {
      setPlaceReport(a, "FLEET REFUSED");
      return;
    }
    if (a.mode == Mode::Device) {
      bs::Fleet theirs;
      bs::randomFleet(theirs, a.seed);
      if (!bs::place(a.game, 1, theirs)) {
        setPlaceReport(a, "FLEET REFUSED");
        return;
      }
      a.cursor = 0;
      a.aimCell = -1;
      a.buttonNav = false;
      setReport(a, "YOUR MOVE");
      a.screen = Screen::Play;
      saveGame(a);
    } else {
      a.placeSide = 1;
      a.selectedShip = -1;
      a.placeCursor = 0;
      bs::randomFleet(a.myFleet, a.seed);
      setReport(a, ui::say("PLAYER 2: TAP A SHIP TO MOVE IT", "PLAYER 2: PICK A SHIP TO MOVE"));
    }
  } else {
    if (!bs::place(a.game, 1, a.myFleet)) {
      setPlaceReport(a, "FLEET REFUSED");
      return;
    }
    a.cursor = 0;
    a.aimCell = -1;
    a.buttonNav = false;
    setReport(a, "PLAYER 1 TO FIRE");
    a.screen = Screen::Play;
  }
}

// ---- Geometry ----------------------------------------------------------------

PlaceLayout placeLayout() {
  const int w = ui::width();
  const int bodyH = ui::lineHeight(DSN_FONT_BODY);
  const int footerH = 44;
  const ui::Rect footer{16, bottom() - footerH, w - 32, footerH};
  const int gap = 12;
  const int half = (footer.w - gap) / 2;
  PlaceLayout l{};
  l.shuffle = ui::Rect{footer.x, footer.y, half, footerH};
  l.ready = ui::Rect{footer.x + half + gap, footer.y, half, footerH};
  const int statusBottom = top() + bodyH + 6;
  const int rosterReserve = 24 * bs::kShipCount + 8;
  const int availH = footer.y - 8 - statusBottom - rosterReserve;
  int cell = (w - 24) / bs::kSize;
  const int byH = availH / bs::kSize;
  if (byH < cell) cell = byH;
  if (cell > 44) cell = 44;
  if (cell < 8) cell = 8;
  l.cell = cell;
  l.gridX = (w - cell * bs::kSize) / 2;
  l.gridY = statusBottom;
  const int rosterTop = l.gridY + cell * bs::kSize + 8;
  l.roster = ui::Rect{16, rosterTop, w - 32, footer.y - 8 - rosterTop};
  return l;
}

BoardLayout boardLayout() {
  const int w = ui::width();
  const int smallH = ui::lineHeight(DSN_FONT_SMALL);
  const int capsuleH = 34;
  const int reportY = top();
  BoardLayout l{};
  l.report = ui::Rect{12, reportY, w - 24, smallH};
  l.capsule = ui::Rect{16, reportY + smallH + 4, w - 32, capsuleH};
  const int targetTop = l.capsule.y + l.capsule.h + 8;
  const int gap = 10;
  const int fleetCell = 16;
  const int avail = bottom() - targetTop;
  const int gridAvail = avail - fleetCell * bs::kSize - gap;
  int cell = (w - 24) / bs::kSize;
  const int byH = gridAvail / bs::kSize;
  if (byH < cell) cell = byH;
  if (cell > 44) cell = 44;
  if (cell < 8) cell = 8;
  const int side = cell * bs::kSize;
  l.targetCell = cell;
  l.targetX = (w - side) / 2;
  l.targetY = targetTop;
  const int bandTop = l.targetY + side + gap;
  l.fleetCell = fleetCell;
  l.fleetX = 16;
  l.fleetY = bandTop;
  const int rosterX = l.fleetX + fleetCell * bs::kSize + 12;
  l.roster = ui::Rect{rosterX, bandTop, w - 12 - rosterX, fleetCell * bs::kSize};
  return l;
}

int placeGridCell(const PlaceLayout& l, const int x, const int y) {
  if (l.cell <= 0) return -1;
  if (x < l.gridX || y < l.gridY) return -1;
  const int col = (x - l.gridX) / l.cell;
  const int row = (y - l.gridY) / l.cell;
  if (col < 0 || col >= bs::kSize || row < 0 || row >= bs::kSize) return -1;
  return bs::cellOf(row, col);
}

int placeRosterRow(const PlaceLayout& l, const int x, const int y) {
  if (!l.roster.contains(x, y) || l.roster.h <= 0) return -1;
  const int rowH = l.roster.h / bs::kShipCount;
  if (rowH <= 0) return -1;
  const int row = (y - l.roster.y) / rowH;
  if (row < 0 || row >= bs::kShipCount) return -1;
  return row;
}

int targetCellAt(const BoardLayout& l, const int x, const int y) {
  if (l.targetCell <= 0) return -1;
  if (x < l.targetX || y < l.targetY) return -1;
  const int col = (x - l.targetX) / l.targetCell;
  const int row = (y - l.targetY) / l.targetCell;
  if (col < 0 || col >= bs::kSize || row < 0 || row >= bs::kSize) return -1;
  return bs::cellOf(row, col);
}

ui::Rect gridCellRect(const int x, const int y, const int cell, const int index) {
  return ui::Rect{x + bs::colOf(index) * cell, y + bs::rowOf(index) * cell, cell, cell};
}

// ---- Drawing helpers ---------------------------------------------------------

void drawLattice(const int x, const int y, const int cell, const bool heavy) {
  const int side = cell * bs::kSize;
  for (int i = 1; i < bs::kSize; ++i) {
    ui::fill(ui::Rect{x + i * cell, y, 1, side}, DSN_COLOR_BLACK);
    ui::fill(ui::Rect{x, y + i * cell, side, 1}, DSN_COLOR_BLACK);
  }
  if (heavy) {
    ui::frame(ui::Rect{x - 3, y - 3, side + 6, side + 6}, DSN_COLOR_BLACK, 3, 0);
  } else {
    ui::frame(ui::Rect{x - 1, y - 1, side + 2, side + 2}, DSN_COLOR_BLACK, 1, 0);
  }
}

void drawMiss(const ui::Rect& box) {
  int outer = box.w * 2 / 3;
  if (outer > box.w - 2) outer = box.w - 2;
  if (outer < 4) return;
  const int cx = box.x + box.w / 2;
  const int cy = box.y + box.h / 2;
  int ringW = box.w / 10;
  if (ringW < 2) ringW = 2;
  if (ringW > 5) ringW = 5;
  disc(cx, cy, outer, DSN_COLOR_BLACK);
  const int inner = outer - 2 * ringW;
  if (inner > 0) disc(cx, cy, inner, DSN_COLOR_WHITE);
}

void drawHit(const ui::Rect& box) {
  int peg = box.w / 2;
  if (peg < 6) peg = 6;
  if (peg > box.w - 4) peg = box.w - 4;
  if (peg <= 0) return;
  disc(box.x + box.w / 2, box.y + box.h / 2, peg, DSN_COLOR_BLACK);
}

void drawSunk(const ui::Rect& box) {
  const int inset = box.w >= 14 ? 1 : 0;
  ui::fill(ui::Rect{box.x + inset, box.y + inset, box.w - 2 * inset, box.h - 2 * inset}, DSN_COLOR_BLACK);
  int pad = box.w / 4;
  if (pad < 4) pad = 4;
  if (box.w - 2 * pad < 3) return;
  int w = box.w / 8;
  if (w < 2) w = 2;
  if (w > 4) w = 4;
  const uint8_t weight = static_cast<uint8_t>(w);
  dsn_line(static_cast<int16_t>(box.x + pad), static_cast<int16_t>(box.y + pad),
           static_cast<int16_t>(box.x + box.w - pad), static_cast<int16_t>(box.y + box.h - pad), weight,
           DSN_COLOR_WHITE);
  dsn_line(static_cast<int16_t>(box.x + box.w - pad), static_cast<int16_t>(box.y + pad),
           static_cast<int16_t>(box.x + pad), static_cast<int16_t>(box.y + box.h - pad), weight,
           DSN_COLOR_WHITE);
}

void drawTargetGrid(const App& a, const BoardLayout& l, const int sideIndex, const bool reveal) {
  const bs::Side& side = a.game.side[sideIndex];
  for (int cell = 0; cell < bs::kCells; ++cell) {
    const ui::Rect box = gridCellRect(l.targetX, l.targetY, l.targetCell, cell);
    const bool shot = bs::shotAt(side, cell);
    if (!shot) {
      if (reveal && bs::shipAt(side.fleet, cell) >= 0) {
        ui::fill(ui::Rect{box.x + 2, box.y + 2, box.w - 4, box.h - 4}, DSN_COLOR_LIGHT_GRAY);
      }
      continue;
    }
    const int ship = bs::shipAt(side.fleet, cell);
    if (ship < 0) {
      drawMiss(box);
    } else if (bs::sunk(side, ship)) {
      drawSunk(box);
    } else {
      drawHit(box);
    }
  }
  drawLattice(l.targetX, l.targetY, l.targetCell, true);
}

void drawOwnFleet(const App& a, const BoardLayout& l, const int sideIndex) {
  const bs::Side& side = a.game.side[sideIndex];
  const int cellSize = l.fleetCell;
  for (int cell = 0; cell < bs::kCells; ++cell) {
    const ui::Rect box = gridCellRect(l.fleetX, l.fleetY, cellSize, cell);
    const int ship = bs::shipAt(side.fleet, cell);
    if (ship >= 0) ui::fill(ui::Rect{box.x + 1, box.y + 1, box.w - 2, box.h - 2}, DSN_COLOR_LIGHT_GRAY);
    if (!bs::shotAt(side, cell)) continue;
    if (ship < 0) {
      drawMiss(box);
    } else if (bs::sunk(side, ship)) {
      drawSunk(box);
    } else {
      drawHit(box);
    }
  }
  drawLattice(l.fleetX, l.fleetY, cellSize, false);
}

void drawRoster(const App& a, const BoardLayout& l, const int sideIndex) {
  const bs::Side& side = a.game.side[sideIndex];
  const int rows = bs::kShipCount + 1;
  const int rowH = l.roster.h / rows;
  if (rowH < 10) return;
  ui::text(ui::Rect{l.roster.x + 4, l.roster.y, l.roster.w - 8, rowH}, "THEIR FLEET", DSN_FONT_SMALL, DSN_ALIGN_LEFT,
           1, DSN_TEXT_BOLD);
  for (int i = 0; i < bs::kShipCount; ++i) {
    const int y = l.roster.y + (i + 1) * rowH;
    const bool down = bs::sunk(side, i);
    const ui::Rect r{l.roster.x, y, l.roster.w, rowH - 1};
    if (down) ui::fill(r, DSN_COLOR_BLACK);
    const uint8_t flags = down ? static_cast<uint8_t>(DSN_TEXT_INVERTED | DSN_TEXT_BOLD) : DSN_TEXT_BOLD;
    ui::text(ui::Rect{r.x + 4, r.y, r.w - 8, r.h}, bs::shipName(i), DSN_FONT_SMALL, DSN_ALIGN_LEFT, 1, flags);
  }
}

void drawButton(const ui::Rect& r, const char* label, const bool focused) {
  roundRect(r, focused ? DSN_COLOR_LIGHT_GRAY : DSN_COLOR_WHITE, 10);
  ui::frame(r, DSN_COLOR_BLACK, focused ? 3 : 2, 10);
  ui::text(r, label, DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
}

// ---- Screens -----------------------------------------------------------------

void drawMenu(App& a) {
  const int w = ui::width();
  const int smallH = ui::lineHeight(DSN_FONT_SMALL);
  const int bodyH = ui::lineHeight(DSN_FONT_BODY);
  dsn_clear();
  title("BATTLESHIP");
  ui::Str<64> record;
  record.add("PLAYED ").add(a.played).add("   WON ").add(a.won).add("   STREAK ").add(a.streak);
  if (a.saveFailed) record.add("   SAVE FAILED");
  ui::text(ui::Rect{24, top(), w - 48, smallH}, record.c_str(), DSN_FONT_SMALL, DSN_ALIGN_LEFT, 1, 0);
  ui::fill(ui::Rect{24, top() + smallH + 4, w - 48, 2}, DSN_COLOR_BLACK);

  const int rows = menuRowCount(a);
  if (a.menuSelected < 0 || a.menuSelected >= rows) a.menuSelected = 0;
  const int rowH = bodyH + 28;
  const int gap = 12;
  const int total = rows * rowH + (rows - 1) * gap;
  const int areaTop = top() + smallH + 14;
  int y = areaTop + (bottom() - areaTop - total) / 2;
  if (y < areaTop) y = areaTop;
  for (int i = 0; i < rows; ++i) {
    const ui::Rect r{24, y, w - 48, rowH};
    a.menuRows[i] = r;
    const bool sel = i == a.menuSelected;
    if (sel) roundRect(r, DSN_COLOR_LIGHT_GRAY, 12);
    ui::frame(r, DSN_COLOR_BLACK, sel ? 3 : 2, 12);
    const int action = menuAction(a, i);
    ui::Str<56> label;
    switch (action) {
      case -1:
        label.add("CONTINUE");
        break;
      case 0:
        label.add("PLAY THE DEVICE");
        break;
      case 1:
        label.add("TWO PLAYERS - PASS AND PLAY");
        break;
      case 2:
        label.add("LEVEL: ").add(bs::levelLabel(a.level));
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

void drawPlacement(App& a) {
  const PlaceLayout l = placeLayout();
  const bool showCursor = buttonsOnly() || a.buttonNav;
  const int w = ui::width();
  const int bodyH = ui::lineHeight(DSN_FONT_BODY);
  dsn_clear();
  if (a.mode == Mode::Pass) {
    title(a.placeSide == 0 ? "PLAYER 1 FLEET" : "PLAYER 2 FLEET");
  } else {
    title("YOUR FLEET");
  }
  ui::text(ui::Rect{12, top(), w - 24, bodyH}, a.report, DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, 0);

  drawLattice(l.gridX, l.gridY, l.cell, true);
  for (int i = 0; i < bs::kShipCount; ++i) {
    const bs::Ship& ship = a.myFleet.ships[i];
    const int length = bs::kShipLength[i];
    const ui::Rect bow = gridCellRect(l.gridX, l.gridY, l.cell, ship.bow);
    const ui::Rect hull{bow.x, bow.y, ship.horizontal != 0 ? l.cell * length : l.cell,
                        ship.horizontal != 0 ? l.cell : l.cell * length};
    ui::fill(ui::Rect{hull.x + 2, hull.y + 2, hull.w - 4, hull.h - 4}, DSN_COLOR_LIGHT_GRAY);
    const bool chosen = i == a.selectedShip;
    ui::frame(ui::Rect{hull.x + 2, hull.y + 2, hull.w - 4, hull.h - 4}, DSN_COLOR_BLACK, chosen ? 3 : 1, 2);
    if (chosen) cornerMarks(hull, 4);
  }

  const int rowH = l.roster.h / bs::kShipCount;
  if (rowH >= 10) {
    for (int i = 0; i < bs::kShipCount; ++i) {
      const ui::Rect r{l.roster.x, l.roster.y + i * rowH, l.roster.w, rowH - 2};
      const bool chosen = i == a.selectedShip;
      if (chosen) {
        roundRect(r, DSN_COLOR_LIGHT_GRAY, 6);
        ui::frame(r, DSN_COLOR_BLACK, 2, 6);
      }
      ui::text(ui::Rect{r.x + 8, r.y, r.w / 2, r.h}, bs::shipName(i), DSN_FONT_BODY, DSN_ALIGN_LEFT, 1, DSN_TEXT_BOLD);
      int pip = rowH - 10;
      if (pip > 18) pip = 18;
      if (pip < 6) pip = 6;
      const int gap = 4;
      const int length = bs::kShipLength[i];
      const int totalW = length * pip + (length - 1) * gap;
      int x = r.x + r.w - 8 - totalW;
      for (int j = 0; j < length; ++j) {
        const ui::Rect box{x, r.y + (r.h - pip) / 2, pip, pip};
        ui::fill(box, DSN_COLOR_LIGHT_GRAY);
        ui::frame(box, DSN_COLOR_BLACK, chosen ? 2 : 1, 0);
        x += pip + gap;
      }
    }
  }

  drawButton(l.shuffle, "SHUFFLE", showCursor && a.placeCursor == kPlaceShuffle);
  drawButton(l.ready, "READY", showCursor && a.placeCursor == kPlaceReady);
  if (showCursor && a.placeCursor >= 0 && a.placeCursor < bs::kCells) {
    cornerMarks(gridCellRect(l.gridX, l.gridY, l.cell, a.placeCursor), 4);
  }
  ui::hints("Menu\nSelect\nPrev\nNext");
  dsn_refresh();
}

void drawPlay(App& a) {
  const BoardLayout l = boardLayout();
  const bool showCursor = buttonsOnly() || a.buttonNav;
  const int viewSide = a.mode == Mode::Pass ? (a.game.turn & 1) : 0;
  const int targetSide = viewSide ^ 1;
  const bool active = canAct(a);
  dsn_clear();
  title("BATTLESHIP");
  ui::text(l.report, a.report, DSN_FONT_SMALL, DSN_ALIGN_LEFT, 1, 0);

  ui::Str<32> capsule;
  bool actionable = false;
  if (bs::over(a.game)) {
    capsule.add("PLAY AGAIN");
    actionable = true;
  } else if (!active) {
    capsule.add(a.mode == Mode::Device ? "INCOMING" : "WAIT");
  } else if (a.aimCell >= 0) {
    char where[4] = {};
    bs::cellName(a.aimCell, where);
    capsule.add("FIRE AT ").add(where);
    actionable = true;
  } else if (a.mode == Mode::Pass) {
    capsule.add(viewSide == 0 ? "P1: PICK A TARGET" : "P2: PICK A TARGET");
  } else {
    capsule.add(buttonsOnly() ? "PICK A TARGET" : "TAP A TARGET");
  }
  if (actionable) {
    roundRect(l.capsule, DSN_COLOR_BLACK, 10);
    ui::text(l.capsule, capsule.c_str(), DSN_FONT_BODY, DSN_ALIGN_CENTER, 1,
             static_cast<uint8_t>(DSN_TEXT_BOLD | DSN_TEXT_INVERTED));
  } else {
    roundRect(l.capsule, DSN_COLOR_WHITE, 10);
    ui::frame(l.capsule, DSN_COLOR_BLACK, 2, 10);
    ui::text(l.capsule, capsule.c_str(), DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
  }

  drawTargetGrid(a, l, targetSide, false);
  drawOwnFleet(a, l, viewSide);
  drawRoster(a, l, targetSide);

  if (active) {
    int marked = -1;
    if (a.aimCell >= 0) {
      marked = a.aimCell;
    } else if (showCursor) {
      marked = a.cursor;
    }
    if (marked >= 0 && marked < bs::kCells) {
      cornerMarks(gridCellRect(l.targetX, l.targetY, l.targetCell, marked), 4);
    }
  }
  ui::hints("Menu\nFire\nPrev\nNext");
  dsn_refresh();
}

void drawResult(App& a) {
  const int w = ui::width();
  const int titleH = ui::lineHeight(DSN_FONT_TITLE);
  const int bodyH = ui::lineHeight(DSN_FONT_BODY);
  dsn_clear();
  title("BATTLESHIP");
  const int winner = bs::winner(a.game);
  const int loser = winner >= 0 ? winner ^ 1 : 0;
  ui::Str<32> headline;
  if (a.mode == Mode::Pass) {
    headline.add(winner == 0 ? "PLAYER 1 WINS!" : "PLAYER 2 WINS!");
  } else {
    headline.add(winner == 0 ? "YOU WIN!" : "THE DEVICE WINS");
  }
  ui::text(ui::Rect{16, top() + 4, w - 32, titleH}, headline.c_str(), DSN_FONT_TITLE, DSN_ALIGN_CENTER, 1,
           DSN_TEXT_BOLD);
  ui::Str<48> detail;
  detail.add("IN ").add(bs::shotsTaken(a.game.side[loser])).add(" SHOTS");
  const int detailY = top() + 4 + titleH + 2;
  ui::text(ui::Rect{16, detailY, w - 32, bodyH}, detail.c_str(), DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, 0);

  const int gridTop = detailY + bodyH + 12;
  const int avail = bottom() - gridTop;
  int cell = (w - 24) / bs::kSize;
  const int byH = avail / bs::kSize;
  if (byH < cell) cell = byH;
  if (cell > 44) cell = 44;
  if (cell < 8) cell = 8;
  BoardLayout l{};
  l.targetCell = cell;
  l.targetX = (w - cell * bs::kSize) / 2;
  int y = gridTop + (avail - cell * bs::kSize) / 2;
  if (y < gridTop) y = gridTop;
  l.targetY = y;
  drawTargetGrid(a, l, loser, true);
  ui::hints("Menu\nAgain\n\n");
  dsn_refresh();
}

void drawHowTo(App& a) {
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

// ---- Firing ------------------------------------------------------------------

bool fireAtCell(App& a, const int cell) {
  if (bs::over(a.game) || !canAct(a)) return false;
  if (cell < 0 || cell >= bs::kCells) return false;
  const int viewSide = a.mode == Mode::Pass ? (a.game.turn & 1) : 0;
  const int targetSide = viewSide ^ 1;
  if (bs::shotAt(a.game.side[targetSide], cell)) {
    setReport(a, "ALREADY FIRED THERE");
    return true;
  }
  const int shooter = a.game.turn & 1;
  if (!bs::fire(a.game, cell)) return false;
  char phrase[64] = {};
  shotPhrase(a, shooter, phrase, static_cast<unsigned>(sizeof phrase));
  setReport(a, phrase);
  a.aimCell = -1;
  a.cursor = cell;
  if (bs::over(a.game)) {
    finishGame(a);
    return true;
  }
  if (a.mode == Mode::Device) {
    const int reply = bs::chooseShot(a.game.side[0], a.seed, a.level);
    if (reply >= 0 && bs::fire(a.game, reply)) {
      char replyPhrase[64] = {};
      shotPhrase(a, 1, replyPhrase, static_cast<unsigned>(sizeof replyPhrase));
      ui::Str<128> both;
      both.add(a.report).add(". ").add(replyPhrase);
      setReport(a, both.c_str());
      if (bs::over(a.game)) {
        finishGame(a);
        return true;
      }
    }
    saveGame(a);
  }
  return true;
}

bool handleTargetTap(App& a, const int cell) {
  if (!canAct(a)) return false;
  const int viewSide = a.mode == Mode::Pass ? (a.game.turn & 1) : 0;
  const int targetSide = viewSide ^ 1;
  if (bs::shotAt(a.game.side[targetSide], cell)) {
    setReport(a, "ALREADY FIRED THERE");
    return true;
  }
  if (a.aimCell == cell) {
    return fireAtCell(a, cell);
  }
  a.aimCell = cell;
  a.cursor = cell;
  return true;
}

void initApp(App& a) {
  a.screen = Screen::Menu;
  a.mode = Mode::Device;
  a.level = bs::Level::Normal;
  a.menuSelected = 0;
  a.howToPage = 0;
  a.hasSavedGame = false;
  a.saveFailed = false;
  a.played = 0;
  a.won = 0;
  a.streak = 0;
  a.placeSide = 0;
  a.selectedShip = -1;
  a.placeCursor = 0;
  a.cursor = 0;
  a.aimCell = -1;
  a.buttonNav = false;
  a.report[0] = '\0';
  dsn_random_bytes(&a.seed, static_cast<uint32_t>(sizeof a.seed));
  loadLevel(a);
  loadStats(a);
  bs::Game g;
  a.hasSavedGame = loadSavedGame(a, g);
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
        case Screen::Place: drawPlacement(app); break;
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
        const int rows = menuRowCount(app);
        if (app.menuSelected < 0 || app.menuSelected >= rows) app.menuSelected = 0;
        if (type == DSN_EV_BACK) return 0;
        if (type == DSN_EV_PREV) {
          app.menuSelected = (app.menuSelected + rows - 1) % rows;
        } else if (type == DSN_EV_NEXT) {
          app.menuSelected = (app.menuSelected + 1) % rows;
        } else if (type == DSN_EV_CONFIRM) {
          chooseMenu(app, app.menuSelected);
        } else if (type == DSN_EV_TAP) {
          redraw = false;
          for (int i = 0; i < rows && i < kMenuRowsMax; ++i) {
            if (app.menuRows[i].contains(x, y)) {
              chooseMenu(app, i);
              redraw = true;
              break;
            }
          }
        } else {
          redraw = false;
        }
        break;
      }
      case Screen::HowTo:
        if (type == DSN_EV_BACK) {
          app.screen = Screen::Menu;
        } else if (type == DSN_EV_PREV) {
          if (app.howToPage > 0) {
            --app.howToPage;
          } else {
            redraw = false;
          }
        } else if (type == DSN_EV_NEXT || type == DSN_EV_CONFIRM || type == DSN_EV_TAP) {
          if (++app.howToPage >= kHowToCount) app.screen = Screen::Menu;
        } else {
          redraw = false;
        }
        break;
      case Screen::Place: {
        if (type == DSN_EV_BACK) {
          app.screen = Screen::Menu;
          app.menuSelected = 0;
        } else if (type == DSN_EV_TAP) {
          redraw = false;
          app.buttonNav = false;
          const PlaceLayout l = placeLayout();
          if (l.shuffle.contains(x, y)) {
            shuffleFleet(app);
            redraw = true;
          } else if (l.ready.contains(x, y)) {
            commitFleet(app);
            redraw = true;
          } else {
            const int cell = placeGridCell(l, x, y);
            if (cell >= 0) {
              app.placeCursor = cell;
              handlePlaceTap(app, cell);
              redraw = true;
            } else {
              const int row = placeRosterRow(l, x, y);
              if (row >= 0) {
                selectShip(app, row);
                redraw = true;
              }
            }
          }
        } else if (type == DSN_EV_PREV || type == DSN_EV_NEXT) {
          const int step = type == DSN_EV_NEXT ? 1 : kPlaceSlots - 1;
          app.placeCursor = (app.placeCursor + step) % kPlaceSlots;
          app.buttonNav = true;
        } else if (type == DSN_EV_CONFIRM) {
          app.buttonNav = true;
          if (app.placeCursor < bs::kCells) {
            handlePlaceTap(app, app.placeCursor);
          } else if (app.placeCursor == kPlaceShuffle) {
            shuffleFleet(app);
          } else {
            commitFleet(app);
          }
        } else {
          redraw = false;
        }
        break;
      }
      case Screen::Play: {
        if (type == DSN_EV_BACK) {
          if (app.mode == Mode::Device) saveGame(app);
          app.aimCell = -1;
          app.screen = Screen::Menu;
          app.menuSelected = 0;
        } else if (type == DSN_EV_TAP) {
          redraw = false;
          app.buttonNav = false;
          const BoardLayout l = boardLayout();
          if (l.capsule.contains(x, y)) {
            if (bs::over(app.game)) {
              startNew(app, app.mode);
              redraw = true;
            } else if (canAct(app) && app.aimCell >= 0) {
              redraw = fireAtCell(app, app.aimCell);
            }
          } else {
            const int cell = targetCellAt(l, x, y);
            if (cell >= 0 && handleTargetTap(app, cell)) redraw = true;
          }
        } else if (type == DSN_EV_CONFIRM) {
          app.buttonNav = true;
          if (bs::over(app.game)) {
            startNew(app, app.mode);
          } else if (canAct(app)) {
            redraw = fireAtCell(app, app.cursor);
          } else {
            redraw = false;
          }
        } else if (type == DSN_EV_PREV || type == DSN_EV_NEXT) {
          if (canAct(app)) {
            const int step = type == DSN_EV_NEXT ? 1 : bs::kCells - 1;
            app.cursor = (app.cursor + step) % bs::kCells;
            app.aimCell = -1;
            app.buttonNav = true;
          } else {
            redraw = false;
          }
        } else {
          redraw = false;
        }
        break;
      }
      case Screen::Result:
        if (type == DSN_EV_BACK) {
          app.screen = Screen::Menu;
          app.menuSelected = 0;
        } else if (type == DSN_EV_CONFIRM || type == DSN_EV_TAP) {
          startNew(app, app.mode);
        } else {
          redraw = false;
        }
        break;
    }
  }
}
