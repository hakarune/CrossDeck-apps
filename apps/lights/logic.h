#pragma once

// Night Lights: a grid of windows, some lit (a sun) and some dark (a moon).
// Tapping a window switches it and the windows above, below, left and right of
// it. Put every light out so the town can sleep. Freestanding.
//
// The level is the grid: 3 by 3, 4 by 4 or 5 by 5. Every puzzle is made by
// tapping a solved grid at random, so it can always be solved, and Easy uses
// few taps so a child can find the way back.

#include <cstdint>

#include "kids/KidsCommon.h"

namespace lights {

constexpr int kMaxSide = 5;

struct Game {
  uint8_t side = 0;
  uint8_t on[kMaxSide * kMaxSide] = {};
  uint16_t moves = 0;
  // The fewest taps it was made with, for the result line.
  uint8_t made = 0;
};

constexpr int sideFor(const kids::Level level) {
  return level == kids::Level::Easy ? 3 : level == kids::Level::Normal ? 4 : 5;
}

inline void toggle(Game& game, const int x, const int y) {
  const int dx[5] = {0, 1, -1, 0, 0};
  const int dy[5] = {0, 0, 0, 1, -1};
  for (int k = 0; k < 5; ++k) {
    const int px = x + dx[k];
    const int py = y + dy[k];
    if (px < 0 || py < 0 || px >= game.side || py >= game.side) continue;
    game.on[py * game.side + px] ^= 1;
  }
}

inline int lit(const Game& game) {
  int n = 0;
  for (int i = 0; i < game.side * game.side; ++i) n += game.on[i];
  return n;
}

inline bool solved(const Game& game) { return game.side > 0 && lit(game) == 0; }

inline void start(Game& game, const kids::Level level, kids::Rng& rng) {
  game = Game{};
  game.side = static_cast<uint8_t>(sideFor(level));
  const int n = game.side * game.side;
  const int taps = level == kids::Level::Easy ? 3 : level == kids::Level::Normal ? 5 : 8;
  while (lit(game) == 0) {
    // Distinct squares, so none cancels another out.
    uint8_t order[kMaxSide * kMaxSide];
    for (int i = 0; i < n; ++i) order[i] = static_cast<uint8_t>(i);
    kids::shuffle(order, n, rng);
    for (int i = 0; i < n; ++i) game.on[i] = 0;
    for (int t = 0; t < taps; ++t) toggle(game, order[t] % game.side, order[t] / game.side);
  }
  game.made = static_cast<uint8_t>(taps);
}

inline bool tap(Game& game, const int x, const int y) {
  if (solved(game) || x < 0 || y < 0 || x >= game.side || y >= game.side) return false;
  toggle(game, x, y);
  ++game.moves;
  return true;
}

}  // namespace lights
