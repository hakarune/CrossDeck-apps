#pragma once

// Mazes: a fresh maze every game, a friend at the top left and a star at the
// bottom right. Tap a square in a straight line from your friend with no wall
// in the way and they walk there. Freestanding.
//
// The level is the size: 5 by 7, 8 by 11 or 11 by 15 squares. Every maze has
// exactly one way through (a "perfect" maze, dug by a random depth-first walk).

#include <cstdint>

#include "kids/KidsCommon.h"

namespace maze {

constexpr int kMaxCols = 11;
constexpr int kMaxRows = 15;
constexpr int kMaxCells = kMaxCols * kMaxRows;
constexpr uint8_t kRight = 1;    // a wall on the square's right
constexpr uint8_t kBottom = 2;   // a wall under the square
constexpr uint8_t kVisited = 4;  // the walker has been here

struct Game {
  uint8_t cols = 0;
  uint8_t rows = 0;
  uint8_t cell[kMaxCells] = {};
  uint8_t x = 0;
  uint8_t y = 0;
  uint16_t steps = 0;
  // The walker's picture, a kidsart card index.
  uint8_t hero = 0;
};

struct Size {
  int cols;
  int rows;
};

constexpr Size sizeFor(const kids::Level level) {
  return level == kids::Level::Easy ? Size{5, 7} : level == kids::Level::Normal ? Size{8, 11} : Size{11, 15};
}

inline bool wall(const Game& game, const int x, const int y, const int dx, const int dy) {
  if (dx == 1) return x + 1 >= game.cols || (game.cell[y * game.cols + x] & kRight) != 0;
  if (dx == -1) return x == 0 || (game.cell[y * game.cols + x - 1] & kRight) != 0;
  if (dy == 1) return y + 1 >= game.rows || (game.cell[y * game.cols + x] & kBottom) != 0;
  if (dy == -1) return y == 0 || (game.cell[(y - 1) * game.cols + x] & kBottom) != 0;
  return true;
}

inline void generate(Game& game, const kids::Level level, kids::Rng& rng, const uint8_t hero) {
  game = Game{};
  const Size size = sizeFor(level);
  game.cols = static_cast<uint8_t>(size.cols);
  game.rows = static_cast<uint8_t>(size.rows);
  game.hero = hero;
  const int n = size.cols * size.rows;
  for (int i = 0; i < n; ++i) game.cell[i] = kRight | kBottom;
  bool dug[kMaxCells] = {};
  uint8_t stack[kMaxCells];
  int depth = 0;
  stack[depth++] = 0;
  dug[0] = true;
  while (depth > 0) {
    const int at = stack[depth - 1];
    const int x = at % size.cols;
    const int y = at / size.cols;
    int options[4];
    int count = 0;
    if (x + 1 < size.cols && !dug[at + 1]) options[count++] = 0;
    if (x > 0 && !dug[at - 1]) options[count++] = 1;
    if (y + 1 < size.rows && !dug[at + size.cols]) options[count++] = 2;
    if (y > 0 && !dug[at - size.cols]) options[count++] = 3;
    if (count == 0) {
      --depth;
      continue;
    }
    int next = at;
    switch (options[rng.below(count)]) {
      case 0:
        game.cell[at] &= static_cast<uint8_t>(~kRight);
        next = at + 1;
        break;
      case 1:
        game.cell[at - 1] &= static_cast<uint8_t>(~kRight);
        next = at - 1;
        break;
      case 2:
        game.cell[at] &= static_cast<uint8_t>(~kBottom);
        next = at + size.cols;
        break;
      default:
        game.cell[at - size.cols] &= static_cast<uint8_t>(~kBottom);
        next = at - size.cols;
        break;
    }
    dug[next] = true;
    stack[depth++] = static_cast<uint8_t>(next);
  }
  game.cell[0] |= kVisited;
}

inline bool solved(const Game& game) { return game.cols > 0 && game.x == game.cols - 1 && game.y == game.rows - 1; }

// Walk to (tx, ty) if it is in a straight, open line. Marks the squares passed.
inline bool walk(Game& game, const int tx, const int ty) {
  if (solved(game) || tx < 0 || ty < 0 || tx >= game.cols || ty >= game.rows) return false;
  if (tx != game.x && ty != game.y) return false;
  if (tx == game.x && ty == game.y) return false;
  const int dx = tx > game.x ? 1 : (tx < game.x ? -1 : 0);
  const int dy = ty > game.y ? 1 : (ty < game.y ? -1 : 0);
  int x = game.x;
  int y = game.y;
  while (x != tx || y != ty) {
    if (wall(game, x, y, dx, dy)) return false;
    x += dx;
    y += dy;
  }
  x = game.x;
  y = game.y;
  while (x != tx || y != ty) {
    x += dx;
    y += dy;
    game.cell[y * game.cols + x] |= kVisited;
    ++game.steps;
  }
  game.x = static_cast<uint8_t>(tx);
  game.y = static_cast<uint8_t>(ty);
  return true;
}

// The length of the one path through, in squares, for the tests.
inline int pathLength(const Game& game) {
  const int n = game.cols * game.rows;
  int16_t distance[kMaxCells];
  for (int i = 0; i < n; ++i) distance[i] = -1;
  uint8_t queue[kMaxCells];
  int head = 0;
  int tail = 0;
  queue[tail++] = 0;
  distance[0] = 0;
  while (head < tail) {
    const int at = queue[head++];
    const int x = at % game.cols;
    const int y = at / game.cols;
    const int dxs[4] = {1, -1, 0, 0};
    const int dys[4] = {0, 0, 1, -1};
    for (int d = 0; d < 4; ++d) {
      if (wall(game, x, y, dxs[d], dys[d])) continue;
      const int next = (y + dys[d]) * game.cols + x + dxs[d];
      if (distance[next] >= 0) continue;
      distance[next] = static_cast<int16_t>(distance[at] + 1);
      queue[tail++] = static_cast<uint8_t>(next);
    }
  }
  return distance[n - 1];
}

}  // namespace maze
