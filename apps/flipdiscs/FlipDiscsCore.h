#pragma once

// Flip Discs's rules, opponent and save codec, freestanding: no Arduino, no
// renderer, no storage, so host-tests/flipdiscs can play whole games on a laptop.
// Ported from CrossNext's pocket games (MIT, manuelx900/CrossNext).
//
// Squares run 0..63 in reading order, 0 the top-left. A square holds 0 when
// empty, 1 for a black disc and 2 for a white one; black moves first.

#include <cstddef>
#include <cstdint>

namespace flipdiscs {

constexpr int kSide = 8;
constexpr int kSquares = kSide * kSide;
constexpr uint8_t kEmpty = 0;
constexpr uint8_t kBlack = 1;
constexpr uint8_t kWhite = 2;
constexpr int kNoSquare = -1;

inline uint8_t other(const uint8_t colour) { return static_cast<uint8_t>(3 - colour); }

struct Game {
  uint8_t board[kSquares]{};
  uint8_t turn = kBlack;
  // The side to move had no legal move, so the turn came straight back. Shown
  // to the player, because a turn that skips silently reads as a bug.
  bool passed = false;
  bool over = false;
  int lastSquare = kNoSquare;
};

enum class Level : uint8_t { Easy = 0, Normal = 1, Hard = 2 };

struct State {
  Game game;
  // The device's strength. Changing it applies to the game in progress too.
  Level level = Level::Normal;
  // Which colour the player has in THIS game, and which they asked for next.
  // Kept apart so changing the menu's colour never swaps sides mid-game.
  uint8_t human = kBlack;
  uint8_t nextHuman = kBlack;
  // FORK CHANGE (CrossRetro): two people passing the device. Neither colour is
  // the device's, so it never moves. Saved in byte 75, zero in older saves.
  bool twoPlayers = false;
};

// Whether a game has been started and not finished: the menu's CONTINUE.
inline bool inProgress(const State& state) {
  int placed = 0;
  for (const uint8_t cell : state.game.board) placed += cell != kEmpty;
  return !state.game.over && placed > 4;
}

void start(Game& game);
// How many discs a disc of `colour` at `square` would turn. Zero is illegal.
int flips(const Game& game, int square, int colour);
bool hasMove(const Game& game, int colour);
// Every legal square for the side to move, as a 64-bit mask.
uint64_t legalMoves(const Game& game);
bool play(Game& game, int square);
int discs(const Game& game, int colour);

// The device's choice for the side to move, or kNoSquare when it has none.
// Easy takes the most discs; Normal prizes corners and edges and avoids the
// squares that give corners away; Hard also subtracts the best reply.
int chooseMove(const Game& game, Level level);

constexpr size_t kSaveBytes = 96;
void encode(const State& state, uint8_t* out);
bool decode(const uint8_t* in, State& state);

}  // namespace flipdiscs
