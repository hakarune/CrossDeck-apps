#pragma once

// From CrossRetro's MahjongKinds.h. GPL-3.0-or-later.
// The 34 Mahjong tile kinds, freestanding so the rules can be tested on a
// laptop without the screen code.
//
// Kinds 0..8 are dots 1-9, 9..17 bamboo 1-9, 18..26 characters 1-9, 27..30 the
// winds east, south, west, north, and 31..33 the red, green and white dragons.
// Every full set has four of each: 136 tiles.

#include <cstdint>

namespace mahjong {

constexpr int kKinds = 34;
constexpr uint8_t kNoKind = 0xFF;

enum class Suit : uint8_t { Dots, Bamboo, Characters, Wind, Dragon };

inline Suit suitOf(const uint8_t kind) {
  if (kind < 9) return Suit::Dots;
  if (kind < 18) return Suit::Bamboo;
  if (kind < 27) return Suit::Characters;
  if (kind < 31) return Suit::Wind;
  return Suit::Dragon;
}
// 1..9 for a suited tile, 1..4 for a wind (E S W N), 1..3 for a dragon.
inline int rankOf(const uint8_t kind) {
  if (kind < 27) return kind % 9 + 1;
  if (kind < 31) return kind - 27 + 1;
  return kind - 31 + 1;
}
inline bool isHonour(const uint8_t kind) { return kind >= 27 && kind < kKinds; }
inline bool isTerminal(const uint8_t kind) { return kind < 27 && (kind % 9 == 0 || kind % 9 == 8); }

}  // namespace mahjong
