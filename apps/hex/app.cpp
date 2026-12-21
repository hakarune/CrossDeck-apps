// Hex for CrossDeck. The rules, the three-strength opponent and the save
// codec are CrossRetro's HexCore, HexBrain, HexFlow and HexSave, unchanged;
// this file draws the rhombus board and reads taps and buttons.
// GPL-3.0-or-later.
#include "deckpp.h"
#include "logic.h"

namespace hx = hex;
namespace hb = hexbrain;

namespace {

enum class Screen : uint8_t { Menu, Play, Result, HowTo };

constexpr int kMenuRows = 5;
constexpr int kHowToCount = 3;
constexpr int kMaxStrips = 96;
// About 24 KB of static storage: enough for several trees at the lower levels
// and keeps the app inside the default 64 KB block with room for the stack.
constexpr int kPoolNodes = static_cast<int>(hexapp::kPoolNodes);

// Zero-initialised static storage, so start-up runs no constructor.
hb::Node gPool[kPoolNodes];

const char* const kHowTo[kHowToCount] = {
    "HEX IS PLAYED ON AN 11 BY 11 RHOMBUS OF HEXAGONS. BLACK JOINS THE TOP EDGE TO THE BOTTOM, WHITE JOINS THE "
    "LEFT EDGE TO THE RIGHT. TAP AN EMPTY HEXAGON TO PLACE A STONE.",
    "STONES NEVER MOVE AND ARE NEVER CAPTURED. THE FIRST PLAYER TO MAKE ONE UNBROKEN CHAIN BETWEEN THEIR TWO EDGES "
    "WINS. A FULL BOARD ALWAYS HAS EXACTLY ONE WINNER.",
    "WITH THE BUTTONS: PREV AND NEXT MOVE THE CURSOR ALONG THE BOARD AND SELECT PLACES A STONE. ON THE MENU, "
    "OPPONENT CHOOSES THE DEVICE OR TWO PLAYERS, LEVEL SETS THE DEVICE'S STRENGTH, AND YOU PLAY PICKS YOUR COLOUR.",
};

const char* const kLegend = "BLACK: TOP TO BOTTOM  WHITE: LEFT TO RIGHT";

// Board geometry. `a` is half a hexagon's width across the points and `h` is
// half its height across the flats, with h about sqrt(3) * a.
struct Layout {
  int left = 0;
  int top = 0;
  int a = 12;
  int h = 21;
};

struct Strip {
  int fx = 0;
  int fy = 0;
  int tx = 0;
  int ty = 0;
  int fromX = 0;
  int fromY = 0;
  int toX = 0;
  int toY = 0;
  int ox = 0;
  int oy = 0;
  uint8_t owner = 0;
};

// Everything mutable lives here, on the stack in main: no global constructors.
struct App {
  hx::Game game;
  hx::Level level;
  hx::Opponent opponent;
  Screen screen;
  int menuSelected;
  int howToPage;
  int cursor;
  int wins;
  int losses;
  uint8_t playAs;
  uint8_t seat;
  bool inProgress;
  bool hasHistory;
  bool lastWon;
  bool resultRecorded;
  bool thinking;
  bool saveFailed;
  uint8_t lastCells[hx::kCellBytes];
  uint8_t chain[hx::kMaskBytes];
  uint32_t seed;
  hb::Search search;
  Layout layout;
  ui::Rect menuRows[kMenuRows];
};

int top() { return 12 + ui::lineHeight(DSN_FONT_TITLE) + 8; }
int bottom() { return ui::height() - ui::hintBand() - 8; }

void title(const char* text) {
  ui::text(ui::Rect{0, 12, ui::width(), ui::lineHeight(DSN_FONT_TITLE)}, text, DSN_FONT_TITLE);
}

bool sharedDevice(const App& a) { return a.opponent == hx::Opponent::Human; }
bool myTurn(const App& a) { return sharedDevice(a) || a.game.toMove == a.seat; }
bool computerToMove(const App& a) {
  return !sharedDevice(a) && !hx::over(a.game) && a.game.toMove != a.seat;
}
bool awaiting(const App& a) {
  return a.screen == Screen::Play && !a.thinking && !hx::over(a.game) && myTurn(a);
}

bool hasButtons() {
  DsnDevice dev;
  if (dsn_device(&dev, static_cast<uint32_t>(sizeof dev)) > 0) return dev.has_buttons != 0;
  return !ui::hasTouch();
}

void circleFill(const int cx, const int cy, const int r, const uint8_t color) {
  if (r < 1) return;
  dsn_fill_round(static_cast<int16_t>(cx - r), static_cast<int16_t>(cy - r), static_cast<int16_t>(2 * r),
                 static_cast<int16_t>(2 * r), color, static_cast<uint8_t>(r), 15);
}

void circleFrame(const int cx, const int cy, const int r, const uint8_t color, const uint8_t width) {
  if (r < 1) return;
  dsn_stroke(static_cast<int16_t>(cx - r), static_cast<int16_t>(cy - r), static_cast<int16_t>(2 * r),
             static_cast<int16_t>(2 * r), color, width, static_cast<uint8_t>(r), 15);
}

// ---- Saves -------------------------------------------------------------------

void writeSave(App& a) {
  hexsave::Save save;
  save.wins = a.wins;
  save.losses = a.losses;
  save.opponent = a.opponent;
  save.level = a.level;
  save.playAs = a.playAs;
  save.hasHistory = a.hasHistory;
  save.lastWon = a.lastWon;
  for (int i = 0; i < hx::kCellBytes; ++i) save.lastCells[i] = a.lastCells[i];
  save.inProgress = a.inProgress;
  save.game = a.game;
  save.seat = a.seat;

  char line[hexsave::kMaxLineBytes];
  const int bytes = hexsave::pack(save, line, static_cast<int>(sizeof line));
  if (bytes <= 0) {
    a.saveFailed = true;
    return;
  }
  a.saveFailed = !store::save("hex.sav", line, static_cast<unsigned>(bytes));
}

void loadSave(App& a) {
  a.search.reset();
  char buffer[hexsave::kMaxLineBytes + 1] = {};
  const int bytes = store::load("hex.sav", buffer, static_cast<unsigned>(hexsave::kMaxLineBytes));
  if (bytes <= 0) return;
  buffer[bytes] = '\0';

  hexsave::Save save;
  if (!hexsave::unpack(buffer, save)) return;
  a.wins = save.wins;
  a.losses = save.losses;
  a.hasHistory = save.hasHistory;
  a.lastWon = save.lastWon;
  for (int i = 0; i < hx::kCellBytes; ++i) a.lastCells[i] = save.lastCells[i];
  a.opponent = save.opponent;
  a.level = save.level;
  a.playAs = save.playAs;
  a.seat = a.playAs;
  a.inProgress = save.inProgress;
  if (a.inProgress) {
    a.game = save.game;
    a.seat = save.seat;
    a.resultRecorded = false;
    if (hx::over(a.game)) {
      hx::winningChain(a.game, a.chain);
    }
  }
}

// ---- Game flow ---------------------------------------------------------------

void recordResult(App& a) {
  if (a.resultRecorded) return;
  a.resultRecorded = true;
  const uint8_t won = a.game.winner;
  a.lastWon = sharedDevice(a) ? won == hx::kBlack : won == a.seat;
  if (a.lastWon) {
    ++a.wins;
  } else {
    ++a.losses;
  }
  for (int i = 0; i < hx::kCellBytes; ++i) a.lastCells[i] = a.game.cell[i];
  a.hasHistory = true;
}

void noteFinished(App& a) {
  hx::winningChain(a.game, a.chain);
  a.inProgress = false;
}

void finishGame(App& a) {
  noteFinished(a);
  recordResult(a);
  a.thinking = false;
  writeSave(a);
  a.screen = Screen::Result;
}

void fixCursor(App& a) {
  if (hx::over(a.game)) {
    a.cursor = -1;
    return;
  }
  if (a.cursor >= 0 && a.cursor < hx::kCells && hx::legal(a.game, a.cursor)) return;
  int start = a.cursor;
  if (start < 0 || start >= hx::kCells) start = 0;
  a.cursor = -1;
  for (int i = 0; i < hx::kCells; ++i) {
    const int cell = (start + i) % hx::kCells;
    if (hx::legal(a.game, cell)) {
      a.cursor = cell;
      return;
    }
  }
}

bool stepCursor(App& a, const int dir) {
  if (!awaiting(a)) return false;
  int start = a.cursor;
  if (start < 0 || start >= hx::kCells) start = dir > 0 ? -1 : hx::kCells;
  int found = -1;
  for (int i = 0; i < hx::kCells; ++i) {
    const int cell = ((start + dir * (i + 1)) % hx::kCells + hx::kCells) % hx::kCells;
    if (hx::legal(a.game, cell)) {
      found = cell;
      break;
    }
  }
  if (found < 0 || found == a.cursor) return false;
  a.cursor = found;
  return true;
}

void beginSoloGame(App& a) {
  hx::reset(a.game);
  a.search.reset();
  for (int i = 0; i < hx::kMaskBytes; ++i) a.chain[i] = 0;
  // Black moves first and there is no swap rule, so the colour the player
  // chose is the advantage they chose with it.
  a.seat = sharedDevice(a) ? hx::kBlack : a.playAs;
  a.resultRecorded = false;
  a.inProgress = true;
  a.thinking = false;
  a.cursor = hx::cellAt(hx::kSize / 2, hx::kSize / 2);
  fixCursor(a);
  a.thinking = computerToMove(a);
  writeSave(a);
  a.screen = Screen::Play;
}

void resumeGame(App& a) {
  a.thinking = computerToMove(a);
  fixCursor(a);
  a.screen = Screen::Play;
}

void takeComputerTurn(App& a) {
  a.thinking = false;
  if (!computerToMove(a)) return;
  // The search runs on a copy, as in CrossRetro.
  const hx::Game snapshot = a.game;
  const hb::Settings settings = hexapp::settingsFor(a.level);
  // No clock is lent: the runtime's clock is in seconds, so the search is
  // bounded by its simulation budget and stays deterministic.
  const int move = a.search.choose(snapshot, settings, a.seed, nullptr);
  if (!hx::play(a.game, move)) {
    for (int cell = 0; cell < hx::kCells; ++cell) {
      if (hx::play(a.game, cell)) break;
    }
  }
  if (hx::over(a.game)) {
    finishGame(a);
    return;
  }
  a.inProgress = true;
  fixCursor(a);
  writeSave(a);
}

bool activateCell(App& a, const int cell) {
  if (!awaiting(a)) return false;
  if (hx::tapMeaning(a.game, cell, myTurn(a)) != hx::Tap::Place) return false;
  if (!hx::play(a.game, cell)) return false;
  a.inProgress = true;
  a.cursor = cell;
  if (hx::over(a.game)) {
    finishGame(a);
    return true;
  }
  a.thinking = computerToMove(a);
  fixCursor(a);
  writeSave(a);
  return true;
}

bool chooseRow(App& a, const int row) {
  if (row < 0 || row >= kMenuRows) return false;
  a.menuSelected = row;
  switch (row) {
    case 0:
      if (a.inProgress && !hx::over(a.game)) {
        resumeGame(a);
      } else {
        beginSoloGame(a);
      }
      return true;
    case 1:
      a.opponent = sharedDevice(a) ? hx::Opponent::Computer : hx::Opponent::Human;
      a.inProgress = false;
      writeSave(a);
      return true;
    case 2:
      if (sharedDevice(a)) return false;
      a.level = hx::nextLevel(a.level);
      a.inProgress = false;
      writeSave(a);
      return true;
    case 3:
      if (sharedDevice(a)) return false;
      a.playAs = hx::other(a.playAs);
      a.seat = a.playAs;
      a.inProgress = false;
      writeSave(a);
      return true;
    default:
      a.howToPage = 0;
      a.screen = Screen::HowTo;
      return true;
  }
}

// ---- Coordinates and board geometry -------------------------------------------

void cellCentre(const Layout& layout, const int cell, int& cx, int& cy) {
  const int row = hx::rowOf(cell);
  const int col = hx::colOf(cell);
  cx = layout.left + layout.a * 2 + layout.a * 3 * col;
  cy = layout.top + layout.h + layout.h * 2 * row + layout.h * col;
}

void hexVertices(const Layout& layout, const int cx, const int cy, int vx[6], int vy[6]) {
  const int a = layout.a;
  const int h = layout.h;
  vx[0] = cx + 2 * a;
  vy[0] = cy;
  vx[1] = cx + a;
  vy[1] = cy + h;
  vx[2] = cx - a;
  vy[2] = cy + h;
  vx[3] = cx - 2 * a;
  vy[3] = cy;
  vx[4] = cx - a;
  vy[4] = cy - h;
  vx[5] = cx + a;
  vy[5] = cy - h;
}

void fillHex(const int vx[6], const int vy[6], const uint8_t color) {
  for (int i = 1; i + 1 < 6; ++i) {
    dsn_triangle(static_cast<int16_t>(vx[0]), static_cast<int16_t>(vy[0]), static_cast<int16_t>(vx[i]),
                 static_cast<int16_t>(vy[i]), static_cast<int16_t>(vx[i + 1]), static_cast<int16_t>(vy[i + 1]),
                 color);
  }
}

void outlineHex(const int vx[6], const int vy[6], const uint8_t width, const uint8_t color) {
  for (int i = 0; i < 6; ++i) {
    const int next = (i + 1) % 6;
    dsn_line(static_cast<int16_t>(vx[i]), static_cast<int16_t>(vy[i]), static_cast<int16_t>(vx[next]),
             static_cast<int16_t>(vy[next]), width, color);
  }
}

int floorDiv(const int value, const int divisor) {
  int q = value / divisor;
  const int r = value % divisor;
  if (r != 0 && ((r < 0) != (divisor < 0))) --q;
  return q;
}

int roundDiv(const int value, const int divisor) {
  if (divisor < 0) return roundDiv(-value, -divisor);
  return floorDiv(value + divisor / 2, divisor);
}

long long roundDiv64(const long long value, const long long divisor) {
  long long n = value;
  long long d = divisor;
  if (d < 0) {
    n = -n;
    d = -d;
  }
  if (n >= 0) return (n + d / 2) / d;
  return -((-n + d / 2) / d);
}

// Integer cube rounding: the exact inverse of cellCentre, so a tap lands in the
// hexagon it is actually inside.
bool cellAt(const Layout& layout, const int x, const int y, int& cell) {
  const int a = layout.a;
  const int h = layout.h;
  const int px = x - (layout.left + a * 2);
  const int py = y - (layout.top + h);
  const int den = 6 * a * h;
  const int qNum = 2 * h * px;
  const int rNum = 3 * a * py - h * px;
  const int sNum = -qNum - rNum;
  int rq = roundDiv(qNum, den);
  int rr = roundDiv(rNum, den);
  const int rs = roundDiv(sNum, den);
  int dq = qNum - rq * den;
  if (dq < 0) dq = -dq;
  int dr = rNum - rr * den;
  if (dr < 0) dr = -dr;
  int ds = sNum - rs * den;
  if (ds < 0) ds = -ds;
  if (dq > dr && dq > ds) {
    rq = -rr - rs;
  } else if (dr > ds) {
    rr = -rq - rs;
  }
  if (!hx::onBoard(rr, rq)) return false;
  cell = hx::cellAt(rr, rq);
  return true;
}

int isqrt(const int value) {
  if (value <= 0) return 0;
  int root = 1;
  while ((root + 1) * (root + 1) <= value) ++root;
  return root;
}

int stoneRadius(const Layout& layout) {
  const int across = isqrt(9 * layout.a * layout.a + layout.h * layout.h) / 2;
  const int inscribed = layout.h < across ? layout.h : across;
  int radius = inscribed - 3;
  if (radius < 2) radius = 2;
  return radius;
}

int borderDepth(const int h) { return h / 4 + 2; }

uint8_t borderOwner(const int cell, const int dir) {
  const int row = hx::rowOf(cell) + hx::kNeighbourRow[dir];
  if (row < 0 || row >= hx::kSize) return hx::kBlack;
  return hx::kWhite;
}

void dirOffset(const Layout& layout, const int dir, const int depth, int& ox, int& oy) {
  const int diag = depth * 3 * layout.a / (2 * layout.h);
  switch (dir) {
    case 0:
      ox = diag;
      oy = depth / 2;
      break;
    case 1:
      ox = 0;
      oy = depth;
      break;
    case 2:
      ox = -diag;
      oy = depth / 2;
      break;
    case 3:
      ox = -diag;
      oy = -depth / 2;
      break;
    case 4:
      ox = 0;
      oy = -depth;
      break;
    default:
      ox = diag;
      oy = -depth / 2;
      break;
  }
}

int collectStrips(const Layout& layout, Strip out[kMaxStrips]) {
  const int depth = borderDepth(layout.h);
  int count = 0;
  for (int cell = 0; cell < hx::kCells && count < kMaxStrips; ++cell) {
    for (int dir = 0; dir < 6 && count < kMaxStrips; ++dir) {
      if (hx::neighbour(cell, dir) != hx::kNoCell) continue;
      int cx = 0;
      int cy = 0;
      cellCentre(layout, cell, cx, cy);
      int vx[6];
      int vy[6];
      hexVertices(layout, cx, cy, vx, vy);
      Strip& s = out[count];
      s.fx = vx[dir];
      s.fy = vy[dir];
      s.tx = vx[(dir + 1) % 6];
      s.ty = vy[(dir + 1) % 6];
      dirOffset(layout, dir, depth, s.ox, s.oy);
      s.fromX = s.fx + s.ox;
      s.fromY = s.fy + s.oy;
      s.toX = s.tx + s.ox;
      s.toY = s.ty + s.oy;
      s.owner = borderOwner(cell, dir);
      ++count;
    }
  }
  // Mitre each joint where one strip ends and the next begins, so the band is
  // one shape round the board instead of bars with a notch at every turn.
  for (int i = 0; i < count; ++i) {
    for (int j = 0; j < count; ++j) {
      if (j == i) continue;
      if (out[j].fx != out[i].tx || out[j].fy != out[i].ty) continue;
      const long long ax = static_cast<long long>(out[i].fx) + out[i].ox;
      const long long ay = static_cast<long long>(out[i].fy) + out[i].oy;
      const long long d1x = static_cast<long long>(out[i].tx) - out[i].fx;
      const long long d1y = static_cast<long long>(out[i].ty) - out[i].fy;
      const long long cx = static_cast<long long>(out[j].fx) + out[j].ox;
      const long long cy = static_cast<long long>(out[j].fy) + out[j].oy;
      const long long d2x = static_cast<long long>(out[j].tx) - out[j].fx;
      const long long d2y = static_cast<long long>(out[j].ty) - out[j].fy;
      const long long denom = d1x * d2y - d1y * d2x;
      long long px = static_cast<long long>(out[i].tx) + out[i].ox;
      long long py = static_cast<long long>(out[i].ty) + out[i].oy;
      if (denom != 0) {
        const long long tNum = (cx - ax) * d2y - (cy - ay) * d2x;
        px = ax + roundDiv64(tNum * d1x, denom);
        py = ay + roundDiv64(tNum * d1y, denom);
      }
      out[i].toX = static_cast<int>(px);
      out[i].toY = static_cast<int>(py);
      out[j].fromX = static_cast<int>(px);
      out[j].fromY = static_cast<int>(py);
      break;
    }
  }
  return count;
}

void fillStrip(const Strip& s, const uint8_t color) {
  dsn_triangle(static_cast<int16_t>(s.fx), static_cast<int16_t>(s.fy), static_cast<int16_t>(s.tx),
               static_cast<int16_t>(s.ty), static_cast<int16_t>(s.toX), static_cast<int16_t>(s.toY), color);
  dsn_triangle(static_cast<int16_t>(s.fx), static_cast<int16_t>(s.fy), static_cast<int16_t>(s.toX),
               static_cast<int16_t>(s.toY), static_cast<int16_t>(s.fromX), static_cast<int16_t>(s.fromY), color);
}

void computeLayout(App& a, const int boardTopY) {
  const int w = ui::width();
  const int availW = w - 16;
  const int availH = bottom() - boardTopY;
  int aa = availW / 34;
  if (aa < 2) aa = 2;
  int hh = (aa * 1732 + 500) / 1000;
  if (hh < 1) hh = 1;
  for (;;) {
    const int margin = borderDepth(hh) + 1;
    if (aa <= 2 || (aa * 34 + margin * 2 <= availW && hh * 32 + margin * 2 <= availH)) break;
    --aa;
    hh = (aa * 1732 + 500) / 1000;
    if (hh < 1) hh = 1;
  }
  const int margin = borderDepth(hh) + 1;
  a.layout.a = aa;
  a.layout.h = hh;
  a.layout.left = (w - aa * 34) / 2;
  const int boxH = hh * 32;
  const int areaTop = boardTopY + margin;
  const int areaBottom = bottom() - margin;
  int topPos = areaTop + (areaBottom - areaTop - boxH) / 2;
  if (topPos < areaTop) topPos = areaTop;
  a.layout.top = topPos;
}

// ---- Drawing -------------------------------------------------------------------

void drawStone(const int cx, const int cy, const int radius, const uint8_t colour) {
  if (colour == hx::kBlack) {
    circleFill(cx, cy, radius, DSN_COLOR_BLACK);
    return;
  }
  circleFill(cx, cy, radius, DSN_COLOR_WHITE);
  int ring = radius / 5;
  if (ring < 2) ring = 2;
  circleFrame(cx, cy, radius, DSN_COLOR_BLACK, static_cast<uint8_t>(ring));
}

// The ring on the stone just played, or on each stone of the winning chain.
void drawMark(const int cx, const int cy, const int radius, const uint8_t colour) {
  const uint8_t ink = colour == hx::kBlack ? DSN_COLOR_WHITE : DSN_COLOR_BLACK;
  int outer = radius * 8 / 22 + 2;
  int inner = radius * 5 / 22 + 1;
  if (outer < 2) outer = 2;
  if (inner < 1) inner = 1;
  if (inner >= outer) inner = outer - 1;
  circleFill(cx, cy, outer, ink);
  circleFill(cx, cy, inner, colour == hx::kBlack ? DSN_COLOR_BLACK : DSN_COLOR_WHITE);
}

void drawBoard(const App& a, const uint8_t* chain, const bool markLast) {
  Strip strips[kMaxStrips];
  const int stripCount = collectStrips(a.layout, strips);

  // White's border first: paper fill, knocked out by the cells drawn over it.
  for (int i = 0; i < stripCount; ++i) {
    if (strips[i].owner != hx::kWhite) continue;
    fillStrip(strips[i], DSN_COLOR_WHITE);
  }

  const int radius = stoneRadius(a.layout);
  for (int cell = 0; cell < hx::kCells; ++cell) {
    int cx = 0;
    int cy = 0;
    cellCentre(a.layout, cell, cx, cy);
    int vx[6];
    int vy[6];
    hexVertices(a.layout, cx, cy, vx, vy);
    fillHex(vx, vy, DSN_COLOR_WHITE);
    outlineHex(vx, vy, 1, DSN_COLOR_BLACK);
  }

  // Black's border goes on after the cells: every cell is filled white, so a
  // band drawn first would have its inner edge nibbled by the hexagons.
  for (int i = 0; i < stripCount; ++i) {
    if (strips[i].owner != hx::kBlack) continue;
    fillStrip(strips[i], DSN_COLOR_BLACK);
  }
  // White's outer rail, so its border reads as one line round the side.
  for (int i = 0; i < stripCount; ++i) {
    if (strips[i].owner != hx::kWhite) continue;
    dsn_line(static_cast<int16_t>(strips[i].fromX), static_cast<int16_t>(strips[i].fromY),
             static_cast<int16_t>(strips[i].toX), static_cast<int16_t>(strips[i].toY), 2, DSN_COLOR_BLACK);
  }

  for (int cell = 0; cell < hx::kCells; ++cell) {
    const uint8_t here = a.game.at(cell);
    if (!hx::isStone(here)) continue;
    int cx = 0;
    int cy = 0;
    cellCentre(a.layout, cell, cx, cy);
    drawStone(cx, cy, radius, here);
  }

  // Marks are drawn in a pass of their own, after every stone.
  for (int cell = 0; cell < hx::kCells; ++cell) {
    const uint8_t here = a.game.at(cell);
    if (!hx::isStone(here)) continue;
    const bool inChain = chain != nullptr && hx::marked(chain, cell);
    const bool isLast = markLast && chain == nullptr && a.game.lastMove == cell;
    if (!inChain && !isLast) continue;
    int cx = 0;
    int cy = 0;
    cellCentre(a.layout, cell, cx, cy);
    drawMark(cx, cy, radius, here);
  }

  if (chain == nullptr && awaiting(a) && a.cursor >= 0 && a.cursor < hx::kCells && hasButtons()) {
    int cx = 0;
    int cy = 0;
    cellCentre(a.layout, a.cursor, cx, cy);
    int vx[6];
    int vy[6];
    hexVertices(a.layout, cx, cy, vx, vy);
    fillHex(vx, vy, DSN_COLOR_LIGHT_GRAY);
    outlineHex(vx, vy, 3, DSN_COLOR_BLACK);
  }
}

void playStatus(const App& a, ui::Str<64>& out) {
  if (a.thinking) {
    out.add("THINKING");
    return;
  }
  if (sharedDevice(a)) {
    out.add(a.game.toMove == hx::kBlack ? "BLACK TO MOVE" : "WHITE TO MOVE");
    return;
  }
  if (a.game.toMove == a.seat) {
    out.add("YOUR MOVE - YOU PLAY ").add(a.seat == hx::kBlack ? "BLACK" : "WHITE");
    return;
  }
  out.add("THINKING");
}

int playBoardTop() {
  return top() + ui::lineHeight(DSN_FONT_BODY) + 4 + ui::lineHeight(DSN_FONT_SMALL) + 8;
}

void drawPlay(App& a) {
  computeLayout(a, playBoardTop());
  const int w = ui::width();
  const int bodyH = ui::lineHeight(DSN_FONT_BODY);
  const int smallH = ui::lineHeight(DSN_FONT_SMALL);
  dsn_clear();
  title("HEX");
  ui::Str<64> status;
  playStatus(a, status);
  ui::text(ui::Rect{0, top(), w, bodyH}, status.c_str(), DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
  ui::text(ui::Rect{0, top() + bodyH + 4, w, smallH},
           a.saveFailed ? "COULD NOT SAVE TO THE CARD" : kLegend, DSN_FONT_SMALL);
  drawBoard(a, nullptr, true);
  ui::hints("Menu\nPlace\nPrev\nNext");
  dsn_refresh();
}

void drawMenu(App& a) {
  const int w = ui::width();
  const int bodyH = ui::lineHeight(DSN_FONT_BODY);
  const int smallH = ui::lineHeight(DSN_FONT_SMALL);
  dsn_clear();
  title("HEX");
  ui::Str<64> record;
  if (a.wins + a.losses > 0) {
    record.add(a.wins).add(" WON   ").add(a.losses).add(" LOST");
  } else {
    record.add("NO GAMES PLAYED YET");
  }
  ui::text(ui::Rect{0, top(), w, smallH}, record.c_str(), DSN_FONT_SMALL);

  const int rowH = bodyH + 28;
  const int gap = 12;
  const int total = kMenuRows * rowH + (kMenuRows - 1) * gap;
  const int areaTop = top() + smallH + 12;
  int y = areaTop + (bottom() - areaTop - total) / 2;
  if (y < areaTop) y = areaTop;
  for (int i = 0; i < kMenuRows; ++i) {
    const ui::Rect r{24, y, w - 48, rowH};
    a.menuRows[i] = r;
    const bool sel = i == a.menuSelected;
    if (sel) {
      dsn_fill_round(static_cast<int16_t>(r.x), static_cast<int16_t>(r.y), static_cast<int16_t>(r.w),
                     static_cast<int16_t>(r.h), DSN_COLOR_LIGHT_GRAY, 12, 15);
    }
    ui::frame(r, DSN_COLOR_BLACK, sel ? 3 : 2, 12);
    ui::Str<48> label;
    switch (i) {
      case 0:
        label.add(a.inProgress && !hx::over(a.game) ? "RESUME GAME" : "PLAY");
        break;
      case 1:
        label.add("OPPONENT: ").add(sharedDevice(a) ? "2 PLAYERS" : "COMPUTER");
        break;
      case 2:
        label.add("LEVEL: ").add(sharedDevice(a) ? "--" : hx::levelName(a.level));
        break;
      case 3:
        label.add("YOU PLAY: ").add(sharedDevice(a) ? "--" : (a.playAs == hx::kBlack ? "BLACK" : "WHITE"));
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

const char* resultHeadline(const App& a) {
  if (sharedDevice(a)) return a.game.winner == hx::kBlack ? "BLACK WINS" : "WHITE WINS";
  return a.game.winner == a.seat ? "YOU WIN" : "THEY WIN";
}

void drawResult(App& a) {
  const int w = ui::width();
  const int titleH = ui::lineHeight(DSN_FONT_TITLE);
  const int bodyH = ui::lineHeight(DSN_FONT_BODY);
  const int boardTopY = top() + 4 + titleH + 2 + bodyH + 8;
  computeLayout(a, boardTopY);
  dsn_clear();
  title("HEX");
  ui::text(ui::Rect{16, top() + 4, w - 32, titleH}, resultHeadline(a), DSN_FONT_TITLE, DSN_ALIGN_CENTER, 1,
           DSN_TEXT_BOLD);
  ui::Str<80> detail;
  detail.add(a.game.winner == hx::kBlack ? "BLACK JOINS TOP TO BOTTOM" : "WHITE JOINS LEFT TO RIGHT");
  detail.add(" IN ").add(static_cast<int>(a.game.moveNumber)).add(" MOVES");
  ui::text(ui::Rect{16, top() + 4 + titleH + 2, w - 32, bodyH}, detail.c_str(), DSN_FONT_BODY);
  drawBoard(a, a.chain, false);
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

void initApp(App& a) {
  hx::reset(a.game);
  a.search = hb::Search(gPool, kPoolNodes);
  a.level = hx::Level::Normal;
  a.opponent = hx::Opponent::Computer;
  a.screen = Screen::Menu;
  a.menuSelected = 0;
  a.howToPage = 0;
  a.cursor = hx::cellAt(hx::kSize / 2, hx::kSize / 2);
  a.wins = 0;
  a.losses = 0;
  a.playAs = hx::kBlack;
  a.seat = hx::kBlack;
  a.inProgress = false;
  a.hasHistory = false;
  a.lastWon = false;
  a.resultRecorded = false;
  a.thinking = false;
  a.saveFailed = false;
  for (int i = 0; i < hx::kCellBytes; ++i) a.lastCells[i] = 0;
  for (int i = 0; i < hx::kMaskBytes; ++i) a.chain[i] = 0;
  uint32_t seed = 0;
  if (dsn_random_bytes(&seed, sizeof seed) <= 0) seed = 0x9E3779B9u;
  if (seed == 0) seed = 0x9E3779B9u;
  a.seed = seed;
  loadSave(a);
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
    if (app.screen == Screen::Play && app.thinking) {
      takeComputerTurn(app);
      redraw = true;
      continue;
    }
    redraw = true;
    const uint32_t ev = dsn_wait_event();
    const uint32_t type = DSN_EV_TYPE(ev);
    const int x = static_cast<int>(DSN_EV_X(ev));
    const int y = static_cast<int>(DSN_EV_Y(ev));
    switch (app.screen) {
      case Screen::Menu: {
        if (type == DSN_EV_BACK) {
          writeSave(app);
          return 0;
        }
        if (type == DSN_EV_PREV) {
          app.menuSelected = (app.menuSelected + kMenuRows - 1) % kMenuRows;
        } else if (type == DSN_EV_NEXT) {
          app.menuSelected = (app.menuSelected + 1) % kMenuRows;
        } else if (type == DSN_EV_CONFIRM) {
          if (!chooseRow(app, app.menuSelected)) redraw = false;
        } else if (type == DSN_EV_TAP) {
          redraw = false;
          for (int i = 0; i < kMenuRows; ++i) {
            if (app.menuRows[i].contains(x, y)) {
              const int before = app.menuSelected;
              redraw = chooseRow(app, i) || before != i;
              break;
            }
          }
        } else {
          redraw = false;
        }
        break;
      }
      case Screen::Play: {
        if (type == DSN_EV_BACK) {
          writeSave(app);
          app.thinking = false;
          app.screen = Screen::Menu;
        } else if (type == DSN_EV_TAP) {
          int cell = -1;
          redraw = cellAt(app.layout, x, y, cell) && activateCell(app, cell);
        } else if (type == DSN_EV_CONFIRM) {
          redraw = awaiting(app) && app.cursor >= 0 && activateCell(app, app.cursor);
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
          beginSoloGame(app);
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
        } else if (type == DSN_EV_CONFIRM || type == DSN_EV_NEXT || type == DSN_EV_TAP) {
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
