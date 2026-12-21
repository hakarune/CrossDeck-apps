#pragma once

// Snakes & Ladders, the old race game: roll, move that many squares, climb a
// ladder's foot to its top, slide from a snake's head to its tail. First to the
// last square wins, and you need not land on it exactly. Freestanding.
//
// No decisions, so the level is the board: 6 by 6, 8 by 8 or the classic 10 by
// 10. The snakes and ladders are fixed per board, so a child learns where the
// good ladder is.

#include <cstdint>

#include "kids/KidsCommon.h"

namespace snakes {

struct Jump {
  uint8_t from;
  uint8_t to;
};

constexpr Jump kSmall[] = {{2, 15}, {8, 20}, {17, 27}, {14, 4}, {25, 13}, {33, 19}};
constexpr Jump kMedium[] = {{4, 18}, {9, 30},  {21, 42}, {36, 55}, {47, 58},
                            {17, 6}, {29, 11}, {44, 24}, {52, 33}, {62, 40}};
constexpr Jump kLarge[] = {{3, 22},  {8, 30},  {28, 54}, {36, 58}, {51, 72}, {71, 91}, {80, 97}, {17, 7},
                           {47, 26}, {62, 19}, {64, 45}, {87, 56}, {93, 73}, {95, 75}, {98, 79}};

constexpr int sideFor(const kids::Level level) {
  return level == kids::Level::Easy ? 6 : level == kids::Level::Normal ? 8 : 10;
}

inline const Jump* jumps(const int side, int& count) {
  if (side == 6) {
    count = static_cast<int>(sizeof(kSmall) / sizeof(kSmall[0]));
    return kSmall;
  }
  if (side == 8) {
    count = static_cast<int>(sizeof(kMedium) / sizeof(kMedium[0]));
    return kMedium;
  }
  count = static_cast<int>(sizeof(kLarge) / sizeof(kLarge[0]));
  return kLarge;
}

enum class What : uint8_t { Nothing = 0, Walked, Ladder, Snake, Home };

struct Game {
  uint8_t dealt = 0;
  uint8_t turn = 0;
  uint8_t side = 0;
  // 0 is off the board, 1 .. side*side the squares.
  uint8_t at[2] = {};
  uint8_t lastSeat = 0xFF;
  uint8_t lastRoll = 0;
  uint8_t lastFrom = 0;
  uint8_t lastWhat = 0;
  uint8_t won = 0xFF;
  // The die, kept in the state so both devices see the same roll. Four bytes,
  // not a uint32_t, so there is no padding.
  uint8_t die[4] = {};
};

inline int squares(const Game& game) { return game.side * game.side; }

inline void deal(Game& game, const kids::Level level, kids::Rng& rng) {
  game = Game{};
  game.side = static_cast<uint8_t>(sideFor(level));
  const uint32_t seed = rng.next();
  for (int i = 0; i < 4; ++i) game.die[i] = static_cast<uint8_t>(seed >> (i * 8));
  if (game.die[0] == 0 && game.die[1] == 0 && game.die[2] == 0 && game.die[3] == 0) game.die[0] = 1;
  game.dealt = 1;
}

inline bool over(const Game& game) { return game.dealt != 0 && game.won != 0xFF; }

inline int winner(const Game& game) { return game.won == 0xFF ? -1 : game.won; }

inline int rollDie(Game& game) {
  kids::Rng rng;
  rng.seed(static_cast<uint32_t>(game.die[0]) | (static_cast<uint32_t>(game.die[1]) << 8) |
           (static_cast<uint32_t>(game.die[2]) << 16) | (static_cast<uint32_t>(game.die[3]) << 24));
  const int roll = rng.below(6) + 1;
  for (int i = 0; i < 4; ++i) game.die[i] = static_cast<uint8_t>(rng.state >> (i * 8));
  return roll;
}

// The player to move rolls and moves. A six does not roll again: short turns
// suit short attention spans.
inline bool roll(Game& game) {
  if (over(game) || game.dealt == 0) return false;
  const int seat = game.turn;
  const int roll = rollDie(game);
  game.lastSeat = static_cast<uint8_t>(seat);
  game.lastRoll = static_cast<uint8_t>(roll);
  game.lastFrom = game.at[seat];
  int to = game.at[seat] + roll;
  game.lastWhat = static_cast<uint8_t>(What::Walked);
  if (to >= squares(game)) {
    game.at[seat] = static_cast<uint8_t>(squares(game));
    game.lastWhat = static_cast<uint8_t>(What::Home);
    game.won = static_cast<uint8_t>(seat);
    return true;
  }
  int count = 0;
  const Jump* list = jumps(game.side, count);
  for (int i = 0; i < count; ++i) {
    if (list[i].from == to) {
      game.lastWhat = static_cast<uint8_t>(list[i].to > to ? What::Ladder : What::Snake);
      to = list[i].to;
      break;
    }
  }
  game.at[seat] = static_cast<uint8_t>(to);
  game.turn = static_cast<uint8_t>(1 - seat);
  return true;
}

inline bool plausible(const Game& game) {
  if (game.dealt == 0) return true;
  if (game.side != 6 && game.side != 8 && game.side != 10) return false;
  if (game.turn > 1 || game.at[0] > squares(game) || game.at[1] > squares(game)) return false;
  return game.won == 0xFF || game.won <= 1;
}

}  // namespace snakes
