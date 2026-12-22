#pragma once

// From CrossRetro's ShogiBrain.h. GPL-3.0-or-later.
// the Shogi computer player. Freestanding, like the
// rules.
//
// Alpha-beta on material, counting a piece in hand a little above the same
// piece on the board (it can be dropped anywhere). Three levels:
//
// - EASY plays a random legal move three times in four and its best one-move
//   reply otherwise, so a hanging rook is taken sometimes, not always. Written
//   for the six-year-old who lost every game of Chess to a one-ply search.
// - NORMAL searches two plies and breaks ties with the die.
// - HARD deepens to four plies inside a node budget, keeping the deepest
//   search it finished, so a move never takes long on the device.
//
// The search keeps its move lists in SearchBuffers, which the caller owns:
// about 12KB, far too big for a stack frame on the X4's chip.

#include <cstdint>

#include "ShogiCore.h"

namespace shogi {

constexpr int kMaxDepth = 4;

struct SearchBuffers {
  Move ply[kMaxDepth + 1][kMaxMoves];
  Move tied[kMaxMoves];  // the root's equal best moves
};

struct Choice {
  Move move;
  bool found = false;
  int depth = 0;  // the deepest search that finished
  uint32_t nodes = 0;
};

const char* levelLabel(Level level);

uint32_t rollDie(uint32_t& state);

// The value of `game` for `side`, in centipawns.
int evaluate(const Game& game, uint8_t side);

// The move for game.turn: always legal, found false only when there is none.
// `dice` is the caller's, so a seeded replay reproduces a game.
Choice chooseMove(const Game& game, Level level, uint32_t& dice, SearchBuffers& buffers);

// A fixed-depth search, for the tests: the best move at `depth` plies, ties
// broken by the die, stopping when `budget` nodes are spent (0: no limit).
Choice searchMove(const Game& game, int depth, uint32_t budget, uint32_t& dice, SearchBuffers& buffers);

}  // namespace shogi
