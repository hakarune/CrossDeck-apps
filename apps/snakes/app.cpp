// Snakes and Ladders for CrossDeck. Ported from CrossRetro's kids Snakes and
// Ladders. GPL-3.0-or-later.
#include "deckpp.h"
#include "kids/kidsdeck.h"
#include "logic.h"

namespace {

const char* const kHowTo[] = {
    "TAP THE BOARD OR PRESS SELECT TO ROLL THE DIE. YOUR COUNTER MOVES THAT MANY SQUARES.",
    "LAND AT THE BOTTOM OF A LADDER AND YOU CLIMB UP IT. LAND ON A SNAKE'S HEAD AND YOU SLIDE DOWN TO ITS TAIL.",
    "THE SOLID COUNTER IS YOU OR PLAYER 1. THE RING IS THE DEVICE OR PLAYER 2.",
    "THE FIRST ONE TO THE TOP SQUARE WINS. THE LEVEL SETS HOW BIG THE BOARD IS.",
};

constexpr int kWave[8] = {0, 7, 10, 7, 0, -7, -10, -7};

snakes::Game game;
int rolls = 0;
// The player's own last roll, kept because the device answers straight away in
// a device game and would otherwise overwrite what just happened.
bool havePlayerRoll = false;
int playerRoll = 0;
int playerWhat = 0;

kidsdeck::State& st() { return kidsdeck::state(); }

void strokeLine(const int x0, const int y0, const int x1, const int y1, const int width) {
  dsn_line(static_cast<int16_t>(x0), static_cast<int16_t>(y0), static_cast<int16_t>(x1),
           static_cast<int16_t>(y1), static_cast<uint8_t>(width), DSN_COLOR_BLACK);
}

void disc(const int cx, const int cy, const int r, const uint8_t color) {
  if (r <= 0) return;
  dsn_fill_round(static_cast<int16_t>(cx - r), static_cast<int16_t>(cy - r), static_cast<int16_t>(r * 2),
                 static_cast<int16_t>(r * 2), color, static_cast<uint8_t>(r), 15);
}

// The centre of square `n` (1-based), snaking up from the bottom left.
void centre(const ui::Rect& board, const int side, const int n, int& x, int& y) {
  const int cell = board.w / side;
  const int i = n - 1;
  const int row = i / side;
  const int inRow = i % side;
  const int col = row % 2 == 0 ? inRow : side - 1 - inRow;
  x = board.x + col * cell + cell / 2;
  y = board.y + (side - 1 - row) * cell + cell / 2;
}

void layout(const ui::Rect& a, const int side, int& cell, ui::Rect& board) {
  const int span = a.w < a.h ? a.w : a.h;
  cell = span / side;
  if (cell < 1) cell = 1;
  const int size = cell * side;
  board = ui::Rect{a.x + (a.w - size) / 2, a.y + (a.h - size) / 2, size, size};
}

int distance(const int dx, const int dy) {
  const int d2 = dx * dx + dy * dy;
  int length = 0;
  while ((length + 1) * (length + 1) <= d2) ++length;
  return length;
}

void ladder(const int x0, const int y0, const int x1, const int y1, const int cell) {
  // Two rails a third of a cell apart, rungs every half cell.
  const int dx = x1 - x0;
  const int dy = y1 - y0;
  const int length = distance(dx, dy);
  if (length <= 0) return;
  int off = cell / 6;
  if (off < 4) off = 4;
  const int nx = -dy * off / length;
  const int ny = dx * off / length;
  strokeLine(x0 + nx, y0 + ny, x1 + nx, y1 + ny, 3);
  strokeLine(x0 - nx, y0 - ny, x1 - nx, y1 - ny, 3);
  int spacing = cell / 2;
  if (spacing < 10) spacing = 10;
  const int rungs = length / spacing + 1;
  for (int r = 1; r < rungs; ++r) {
    const int px = x0 + dx * r / rungs;
    const int py = y0 + dy * r / rungs;
    strokeLine(px + nx, py + ny, px - nx, py - ny, 3);
  }
}

void snake(const int hx, const int hy, const int tx, const int ty, const int cell) {
  // A thick wavy body from head to tail, and a head with two eyes.
  const int dx = tx - hx;
  const int dy = ty - hy;
  const int length = distance(dx, dy);
  if (length <= 0) return;
  const int steps = length / 6 + 2;
  const int amp = cell / 4;
  int px = hx;
  int py = hy;
  for (int s = 1; s <= steps; ++s) {
    const int w = kWave[s % 8] * amp / 10;
    const int x = hx + dx * s / steps + (-dy * w) / length;
    const int y = hy + dy * s / steps + (dx * w) / length;
    int weight = 9 - 5 * s / steps;
    if (weight < 3) weight = 3;
    strokeLine(px, py, x, y, weight);
    px = x;
    py = y;
  }
  int r = cell / 5;
  if (r < 7) r = 7;
  disc(hx, hy, r, DSN_COLOR_BLACK);
  int er = r / 4;
  if (er < 2) er = 2;
  disc(hx - r / 3, hy - r / 4, er, DSN_COLOR_WHITE);
  disc(hx + r / 3, hy - r / 4, er, DSN_COLOR_WHITE);
}

void piece(const int cx, const int cy, const int r, const int seat) {
  // A white halo keeps each counter clear of the snakes and ladders beneath.
  disc(cx, cy, r + 2, DSN_COLOR_WHITE);
  disc(cx, cy, r, DSN_COLOR_BLACK);
  if (seat == 1) disc(cx, cy, r - 3, DSN_COLOR_WHITE);
}

void newGame() {
  snakes::deal(game, st().level, st().rng);
  rolls = 0;
  havePlayerRoll = false;
  playerRoll = 0;
  playerWhat = 0;
}

bool over() { return snakes::over(game); }
int winner() { return snakes::winner(game); }
int toAct() { return game.turn; }

bool canRoll() {
  if (snakes::over(game)) return false;
  if (st().mode == kids::Mode::Device && game.turn != 0) return false;
  return true;
}

void deviceStep() {
  if (!snakes::over(game) && game.turn == 1 && snakes::roll(game)) ++rolls;
}

void drawPlay(const ui::Rect& r) {
  const int side = game.side < 1 ? 6 : game.side;
  int cell = 1;
  ui::Rect board;
  layout(r, side, cell, board);
  const int size = cell * side;
  // A chequer of white and light grey, numbered from the bottom left, so a
  // child can count the squares along each row.
  for (int n = 1; n <= side * side; ++n) {
    int cx = 0;
    int cy = 0;
    centre(board, side, n, cx, cy);
    const ui::Rect square{cx - cell / 2, cy - cell / 2, cell, cell};
    if (n % 2 == 0) ui::fill(square, DSN_COLOR_LIGHT_GRAY);
    ui::Str<8> number;
    number.add(n);
    const int lineH = ui::lineHeight(DSN_FONT_SMALL);
    const int boxH = lineH < cell - 2 ? lineH : cell - 2;
    if (boxH > 0) {
      ui::text(ui::Rect{square.x + 3, square.y + 1, cell - 6, boxH}, number.c_str(), DSN_FONT_SMALL,
               DSN_ALIGN_LEFT, 1, 0);
    }
  }
  for (int i = 1; i < side; ++i) {
    strokeLine(board.x + i * cell, board.y, board.x + i * cell, board.y + size - 1, 1);
    strokeLine(board.x, board.y + i * cell, board.x + size - 1, board.y + i * cell, 1);
  }
  ui::frame(board, DSN_COLOR_BLACK, 4);

  int count = 0;
  const snakes::Jump* list = snakes::jumps(side, count);
  for (int i = 0; i < count; ++i) {
    int x0 = 0;
    int y0 = 0;
    int x1 = 0;
    int y1 = 0;
    centre(board, side, list[i].from, x0, y0);
    centre(board, side, list[i].to, x1, y1);
    if (list[i].to > list[i].from) {
      ladder(x0, y0, x1, y1, cell);
    } else {
      snake(x0, y0, x1, y1, cell);
    }
  }

  // The counters: seat 0 a solid disc, seat 1 a ring, side by side on a shared
  // square. Off the board they wait below square 1.
  for (int seat = 0; seat < 2; ++seat) {
    int x = 0;
    int y = 0;
    if (game.at[seat] == 0) {
      centre(board, side, 1, x, y);
      y += cell / 2 + 14;
    } else {
      centre(board, side, game.at[seat], x, y);
    }
    x += seat == 0 ? -cell / 4 : cell / 4;
    int radius = cell / 5;
    if (radius < 5) radius = 5;
    if (radius > 10) radius = 10;
    piece(x, y, radius, seat);
  }
}

bool onTap(const int x, const int y) {
  (void)x;
  (void)y;
  if (!canRoll()) return false;
  if (!snakes::roll(game)) return false;
  ++rolls;
  havePlayerRoll = true;
  playerRoll = game.lastRoll;
  playerWhat = game.lastWhat;
  return true;
}

bool onKey(const uint32_t type) {
  // kidsdeck passes the key type with the horizontal flag already masked off.
  if (type == DSN_EV_CONFIRM) return onTap(0, 0);
  return false;
}

const char* whatText(const int what) {
  switch (static_cast<snakes::What>(what)) {
    case snakes::What::Ladder: return " UP A LADDER!";
    case snakes::What::Snake: return " DOWN A SNAKE!";
    case snakes::What::Home: return " TO THE TOP!";
    default: return ".";
  }
}

void positions(ui::Str<96>& out) {
  out.add("  ").add(kidsdeck::seatName(0)).add(": ").add(static_cast<int>(game.at[0]));
  out.add("  ").add(kidsdeck::seatName(1)).add(": ").add(static_cast<int>(game.at[1]));
}

void statusLine(ui::Str<96>& out) {
  if (game.lastRoll == 0) {
    out.add("TAP OR PRESS SELECT TO ROLL");
    return;
  }
  if (st().mode == kids::Mode::Device && havePlayerRoll) {
    out.add("YOU ROLLED ").add(playerRoll).add(whatText(playerWhat));
    if (game.lastSeat == 1) {
      out.add(" THE DEVICE ROLLED ").add(static_cast<int>(game.lastRoll)).add(whatText(game.lastWhat));
    }
  } else {
    out.add(kidsdeck::seatName(game.lastSeat)).add(" ROLLED ").add(static_cast<int>(game.lastRoll));
    out.add(whatText(game.lastWhat));
  }
  if (!snakes::over(game)) positions(out);
}

void resultLine(ui::Str<96>& out) {
  const int w = snakes::winner(game);
  out.add(kidsdeck::seatName(w < 0 ? 0 : w)).add(" REACHED THE TOP SQUARE IN ").add(rolls);
  out.add(rolls == 1 ? " ROLL" : " ROLLS");
}

}  // namespace

int main() {
  static const kidsdeck::Game g = {
      "SNAKES & LADDERS", kHowTo, 4, true, true, {"SMALL", "MEDIUM", "BIG"},
      "Menu\nRoll\n\n",
      newGame, over, winner, toAct, deviceStep, drawPlay, onTap, onKey, statusLine, resultLine,
  };
  return kidsdeck::run(g);
}
