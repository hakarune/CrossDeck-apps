#pragma once

// Dot to Dot: numbered dots round the outline of a picture; tap them in order
// and the picture appears. Freestanding.
//
// The dots come from the picture itself (tools_local/kids/gen_kids_art.py walks
// each big picture's outline and spaces forty points along it), and the level
// takes every fourth, every second or every one: 10, 20 or 40 dots.

#include <cstdint>

#include "kids/KidsArt.h"
#include "kids/KidsCommon.h"

namespace dottodot {

struct Game {
  uint8_t picture = 0;
  // Every `stride`th of the picture's kDots points.
  uint8_t stride = 4;
  // How many dots are joined so far (the next to tap is number next + 1).
  uint8_t next = 0;
  uint8_t done = 0;
};

constexpr int strideFor(const kids::Level level) {
  return level == kids::Level::Easy ? 4 : level == kids::Level::Normal ? 2 : 1;
}

inline int dotCount(const Game& game) { return kidsart::kDots / (game.stride < 1 ? 1 : game.stride); }

inline void dotAt(const Game& game, const int i, int& x, int& y) {
  const uint8_t* dots = kidsart::bigDots(game.picture);
  const int k = (i % dotCount(game)) * game.stride;
  x = dots == nullptr ? 0 : dots[k * 2];
  y = dots == nullptr ? 0 : dots[k * 2 + 1];
}

inline void start(Game& game, const kids::Level level, const int picture) {
  game = Game{};
  game.picture = static_cast<uint8_t>(picture);
  game.stride = static_cast<uint8_t>(strideFor(level));
}

// A tap at picture coordinates (x, y), in picture pixels: joins the next dot if
// the tap is within `reach` of it.
inline bool tap(Game& game, const int x, const int y, const int reach) {
  if (game.done) return false;
  int dx = 0;
  int dy = 0;
  dotAt(game, game.next, dx, dy);
  if ((x - dx) * (x - dx) + (y - dy) * (y - dy) > reach * reach) return false;
  ++game.next;
  if (game.next >= dotCount(game)) game.done = 1;
  return true;
}

}  // namespace dottodot
