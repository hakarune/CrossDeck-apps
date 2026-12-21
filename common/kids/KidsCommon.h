#pragma once

// What every kids game shares, and nothing that draws: the levels, who is
// playing, and a small random number source. Freestanding C++17, so each game's
// rules can be host-tested with no renderer and no device.
//
// The kids games are twelve small games for a young player: Memory, Go Fish,
// Old Maid, War, Snakes & Ladders, Dots & Boxes, Nim, Mazes, Dot to Dot,
// Colouring, the jigsaw and Night Lights. Each one's rules live in
// <Name>Core.h, and KidsActivity gives all of them the same menu, level row,
// how-to pages, pass-the-device screen, link play and result screen, so a child
// who has learnt one has learnt the rest.

#include <cstdint>

namespace kids {

// Three steps on every game, chosen by the game: the device's strength where
// there is an opponent, the size of the puzzle where there is not, and the
// length of the game where the rules leave nothing to decide (War).
enum class Level : uint8_t { Easy = 0, Normal, Hard, Count_ };

constexpr int levelIndex(const Level level) { return static_cast<int>(level); }

constexpr Level nextLevel(const Level level) {
  return static_cast<Level>((static_cast<int>(level) + 1) % static_cast<int>(Level::Count_));
}

// Who is in the other chair.
enum class Mode : uint8_t {
  Solo,    // a puzzle, one player
  Device,  // one player against the device; the player is seat 0
  Pass,    // two players, one device, taking turns
  Link,    // two players, two devices (PLAY NEARBY)
};

// xorshift32. Never zero: a zero state stays zero forever.
struct Rng {
  uint32_t state = 0x9E3779B9u;

  void seed(const uint32_t value) { state = value == 0 ? 0x9E3779B9u : value; }

  uint32_t next() {
    uint32_t x = state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    state = x;
    return x;
  }

  // 0 .. bound-1, and 0 for a bound of 0 or 1.
  int below(const int bound) { return bound <= 1 ? 0 : static_cast<int>(next() % static_cast<uint32_t>(bound)); }

  // True one time in `in`.
  bool oneIn(const int in) { return below(in) == 0; }
};

// A Fisher-Yates shuffle of `count` bytes.
inline void shuffle(uint8_t* items, const int count, Rng& rng) {
  for (int i = count - 1; i > 0; --i) {
    const int j = rng.below(i + 1);
    const uint8_t t = items[i];
    items[i] = items[j];
    items[j] = t;
  }
}

}  // namespace kids
