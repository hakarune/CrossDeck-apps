#pragma once

// Nim, as "who takes the last apple": rows of apples; on your turn take as many
// as you like from ONE row. Whoever takes the very last apple wins.
// Freestanding.
//
// There is a perfect way to play (make the rows' binary sizes cancel out), and
// the level is how often the device uses it: Easy never, Normal half the time,
// Hard always. Hard cannot be beaten from a losing start, so the rows are dealt
// so that whoever moves first can win; a child who learns the trick beats it.

#include <cstdint>

#include "kids/KidsCommon.h"

namespace nim {

constexpr int kMaxRows = 4;
constexpr int kMaxPerRow = 7;

struct Game {
  uint8_t dealt = 0;
  uint8_t turn = 0;
  uint8_t rows = 0;
  uint8_t count[kMaxRows] = {};
  uint8_t won = 0xFF;
  uint8_t lastSeat = 0xFF;
  uint8_t lastRow = 0;
  uint8_t lastTaken = 0;
  // The picture on every apple, a kidsart card index.
  uint8_t picture = 28;
};

inline int left(const Game& game) {
  int n = 0;
  for (int r = 0; r < game.rows; ++r) n += game.count[r];
  return n;
}

inline int nimSum(const Game& game) {
  int x = 0;
  for (int r = 0; r < game.rows; ++r) x ^= game.count[r];
  return x;
}

inline void deal(Game& game, const kids::Level level, kids::Rng& rng) {
  game = Game{};
  game.rows = static_cast<uint8_t>(level == kids::Level::Hard ? 4 : 3);
  const int most = level == kids::Level::Easy ? 4 : level == kids::Level::Normal ? 6 : kMaxPerRow;
  // Deal until the first player can win (a non-zero nim sum).
  for (int guard = 0; guard < 100; ++guard) {
    for (int r = 0; r < game.rows; ++r) game.count[r] = static_cast<uint8_t>(1 + rng.below(most));
    if (nimSum(game) != 0) break;
  }
  game.dealt = 1;
}

inline bool over(const Game& game) { return game.dealt != 0 && game.won != 0xFF; }

inline int winner(const Game& game) { return game.won == 0xFF ? -1 : game.won; }

inline bool take(Game& game, const int row, const int n) {
  if (over(game) || row < 0 || row >= game.rows || n < 1 || n > game.count[row]) return false;
  game.count[row] = static_cast<uint8_t>(game.count[row] - n);
  game.lastSeat = game.turn;
  game.lastRow = static_cast<uint8_t>(row);
  game.lastTaken = static_cast<uint8_t>(n);
  if (left(game) == 0) {
    game.won = game.turn;
  } else {
    game.turn = static_cast<uint8_t>(1 - game.turn);
  }
  return true;
}

struct Move {
  int row;
  int n;
};

inline Move choose(const Game& game, const kids::Level level, kids::Rng& rng) {
  const bool perfect = level == kids::Level::Hard || (level == kids::Level::Normal && rng.oneIn(2));
  if (perfect && nimSum(game) != 0) {
    const int x = nimSum(game);
    for (int r = 0; r < game.rows; ++r) {
      const int target = game.count[r] ^ x;
      if (target < game.count[r]) return Move{r, game.count[r] - target};
    }
  }
  // Otherwise a small random take from a random row that has some.
  int rows[kMaxRows];
  int n = 0;
  for (int r = 0; r < game.rows; ++r) {
    if (game.count[r] > 0) rows[n++] = r;
  }
  if (n == 0) return Move{-1, 0};
  const int row = rows[rng.below(n)];
  const int most = game.count[row] < 3 ? game.count[row] : 3;
  return Move{row, 1 + rng.below(most)};
}

inline bool plausible(const Game& game) {
  if (game.dealt == 0) return true;
  if (game.rows < 1 || game.rows > kMaxRows || game.turn > 1) return false;
  for (int r = 0; r < kMaxRows; ++r) {
    if (game.count[r] > kMaxPerRow) return false;
  }
  return game.won == 0xFF || game.won <= 1;
}

}  // namespace nim
