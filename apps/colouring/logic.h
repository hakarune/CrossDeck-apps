#pragma once

// Colouring: an outline picture; choose a shade and tap a space to fill it.
// Freestanding.
//
// A filled space is remembered as the point tapped and the shade, and found
// again by flood fill whenever the page is drawn, so the page costs a few bytes
// per fill instead of a second copy of the picture. Filling a space again
// replaces what was there.
//
// The level is the picture: Easy pages have few, big spaces; Hard ones many.

#include <cstdint>

#include "kids/KidsArt.h"
#include "kids/KidsCommon.h"

namespace colouring {

constexpr int kMaxFills = 64;
enum Shade : uint8_t { White = 0, Light, Dark, Black, ShadeCount };

struct Fill {
  uint8_t x;
  uint8_t y;
  uint8_t shade;
};

struct Game {
  uint8_t picture = 0;
  uint8_t brush = Light;
  uint8_t count = 0;
  uint8_t done = 0;
  Fill fills[kMaxFills] = {};
};

// Pictures by how many spaces they have (counted when the art was made).
constexpr uint8_t kEasy[] = {8, 10, 3, 5};
constexpr uint8_t kNormal[] = {7, 11, 4, 2};
constexpr uint8_t kHard[] = {1, 6, 9, 0};

inline int pictureFor(const kids::Level level, const int turn) {
  const uint8_t* list = level == kids::Level::Easy ? kEasy : level == kids::Level::Normal ? kNormal : kHard;
  return list[turn % 4];
}

inline void start(Game& game, const int picture) {
  game = Game{};
  game.picture = static_cast<uint8_t>(picture);
}

inline bool maskAt(const uint8_t* mask, const int x, const int y) {
  return (mask[y * (kidsart::kBigSide / 8) + (x >> 3)] >> (7 - (x & 7))) & 1;
}

inline void maskSet(uint8_t* mask, const int x, const int y) {
  mask[y * (kidsart::kBigSide / 8) + (x >> 3)] |= static_cast<uint8_t>(0x80 >> (x & 7));
}

// The white space containing (x, y), into `mask` (kBigBytes, cleared here).
// Scanline flood fill with a small fixed stack; false if (x, y) is ink.
inline bool region(const uint8_t* bits, const int x, const int y, uint8_t* mask) {
  for (int i = 0; i < kidsart::kBigBytes; ++i) mask[i] = 0;
  if (kidsart::inkAt(bits, x, y)) return false;
  constexpr int kStack = 600;
  uint8_t sx[kStack];
  uint8_t sy[kStack];
  int depth = 0;
  sx[depth] = static_cast<uint8_t>(x);
  sy[depth++] = static_cast<uint8_t>(y);
  constexpr int side = kidsart::kBigSide;
  while (depth > 0) {
    --depth;
    int px = sx[depth];
    const int py = sy[depth];
    if (maskAt(mask, px, py)) continue;
    while (px > 0 && !kidsart::inkAt(bits, px - 1, py) && !maskAt(mask, px - 1, py)) --px;
    bool upOpen = false;
    bool downOpen = false;
    for (; px < side && !kidsart::inkAt(bits, px, py) && !maskAt(mask, px, py); ++px) {
      maskSet(mask, px, py);
      for (int k = 0; k < 2; ++k) {
        const int ny = k == 0 ? py - 1 : py + 1;
        bool& open = k == 0 ? upOpen : downOpen;
        if (ny < 0 || ny >= side) continue;
        const bool fillable = !kidsart::inkAt(bits, px, ny) && !maskAt(mask, px, ny);
        if (fillable && !open) {
          if (depth < kStack) {
            sx[depth] = static_cast<uint8_t>(px);
            sy[depth++] = static_cast<uint8_t>(ny);
          }
          open = true;
        } else if (!fillable) {
          open = false;
        }
      }
    }
  }
  return true;
}

// Fill the space at (x, y) with the brush. Earlier fills of the same space are
// dropped. `mask` is scratch of kBigBytes.
inline bool paint(Game& game, const uint8_t* bits, const int x, const int y, uint8_t* mask) {
  if (game.done || !region(bits, x, y, mask)) return false;
  int kept = 0;
  for (int i = 0; i < game.count; ++i) {
    if (!maskAt(mask, game.fills[i].x, game.fills[i].y)) game.fills[kept++] = game.fills[i];
  }
  game.count = static_cast<uint8_t>(kept);
  if (game.brush == White) return true;
  if (game.count >= kMaxFills) {
    for (int i = 1; i < game.count; ++i) game.fills[i - 1] = game.fills[i];
    --game.count;
  }
  game.fills[game.count++] = Fill{static_cast<uint8_t>(x), static_cast<uint8_t>(y), game.brush};
  return true;
}

}  // namespace colouring
