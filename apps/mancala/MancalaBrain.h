#pragma once

// FORK CHANGE (CrossRetro): Mancala's computer player. Freestanding, like
// MancalaCore.
//
//   EASY    mostly a random pit; sometimes the pit that ends in its store.
//   NORMAL  looks two moves ahead (its own and the reply).
//   HARD    a deeper alpha-beta search, deepening until a node budget runs
//           out, so its time per move is bounded on the device.
//
// A move that ends in the store is another move by the same side, so the
// search keeps maximising after one rather than handing over.

#include "MancalaCore.h"

namespace mancala {

struct Choice {
  bool found = false;
  uint8_t pit = kNoHole;
  int depth = 0;
  uint32_t nodes = 0;
};

namespace brain {

constexpr int kWin = 10000;
constexpr int kInfinity = 1000000;
// HARD's search: deepen to this depth while the budget lasts.
constexpr int kHardMaxDepth = 16;
constexpr uint32_t kHardBudget = 15000;  // CrossDeck: a tenth, a wait of seconds in the runtime
constexpr int kNormalDepth = 2;

inline uint32_t nextRandom(uint32_t& dice) {
  // xorshift32; a zero seed would stick at zero.
  if (dice == 0) dice = 0x9E3779B9u;
  dice ^= dice << 13;
  dice ^= dice >> 17;
  dice ^= dice << 5;
  return dice;
}

inline int evaluate(const Game& game, const uint8_t me) {
  const int mine = game.holes[storeOf(me)];
  const int theirs = game.holes[storeOf(other(me))];
  if (over(game)) {
    if (mine == theirs) return 0;
    return mine > theirs ? kWin + mine - theirs : -kWin + mine - theirs;
  }
  // The stores, and a little for the seeds still on each side, which are
  // likelier to end up in that side's store.
  return (mine - theirs) * 4 + (seedsOnSide(game, me) - seedsOnSide(game, other(me)));
}

struct Budget {
  uint32_t nodes = 0;
  uint32_t limit = 0;
  bool spent = false;
};

inline int search(const Game& game, const int depth, int alpha, int beta, const uint8_t me, Budget& budget) {
  ++budget.nodes;
  if (budget.limit != 0 && budget.nodes >= budget.limit) budget.spent = true;
  if (depth <= 0 || over(game) || budget.spent) return evaluate(game, me);
  uint8_t moves[kPits];
  const int n = legalMoves(game, moves);
  const bool maximising = game.turn == me;
  int best = maximising ? -kInfinity : kInfinity;
  for (int i = 0; i < n; ++i) {
    Game next = game;
    play(next, moves[i]);
    const int value = search(next, depth - 1, alpha, beta, me, budget);
    if (maximising) {
      if (value > best) best = value;
      if (best > alpha) alpha = best;
    } else {
      if (value < best) best = value;
      if (best < beta) beta = best;
    }
    if (alpha >= beta) break;
  }
  return best;
}

// The best pit at `depth`, ties broken by the dice. Returns false if the budget
// ran out before every pit was searched, so a half-searched depth is not used.
inline bool bestAt(const Game& game, const int depth, Budget& budget, uint32_t& dice, uint8_t& out) {
  uint8_t moves[kPits];
  const int n = legalMoves(game, moves);
  const uint8_t me = game.turn;
  int best = -kInfinity;
  uint8_t ties[kPits];
  int tieCount = 0;
  for (int i = 0; i < n; ++i) {
    Game next = game;
    play(next, moves[i]);
    // CrossDeck: a move that cannot reach the best so far is dropped early. One
    // that ties it is still scored exactly, so the choice does not change.
    const int value = search(next, depth - 1, tieCount == 0 ? -kInfinity : best - 1, kInfinity, me, budget);
    if (budget.spent) return false;
    if (value > best) {
      best = value;
      tieCount = 0;
    }
    if (value == best) ties[tieCount++] = moves[i];
  }
  if (tieCount == 0) return false;
  out = ties[nextRandom(dice) % static_cast<uint32_t>(tieCount)];
  return true;
}

}  // namespace brain

// The device's pit for the side to move. `dice` is the caller's random state,
// stepped here.
inline Choice chooseMove(const Game& game, const Level level, uint32_t& dice) {
  Choice choice;
  uint8_t moves[kPits];
  const int n = legalMoves(game, moves);
  if (n == 0) return choice;
  choice.found = true;

  if (level == Level::Easy) {
    // One time in three it takes a pit that ends in its store, if it has one;
    // otherwise any pit at all.
    if (brain::nextRandom(dice) % 3 == 0) {
      for (int i = 0; i < n; ++i) {
        const int pit = moves[i];
        if (pit + game.holes[pit] == storeOf(game.turn)) {
          choice.pit = static_cast<uint8_t>(pit);
          choice.depth = 1;
          return choice;
        }
      }
    }
    choice.pit = moves[brain::nextRandom(dice) % static_cast<uint32_t>(n)];
    return choice;
  }

  if (level == Level::Normal) {
    brain::Budget budget;
    brain::bestAt(game, brain::kNormalDepth, budget, dice, choice.pit);
    choice.depth = brain::kNormalDepth;
    choice.nodes = budget.nodes;
    return choice;
  }

  // HARD: deepen while the budget lasts, keeping the last depth finished.
  brain::Budget budget;
  budget.limit = brain::kHardBudget;
  choice.pit = moves[0];
  for (int depth = 1; depth <= brain::kHardMaxDepth; ++depth) {
    uint8_t pit = kNoHole;
    if (!brain::bestAt(game, depth, budget, dice, pit)) break;
    choice.pit = pit;
    choice.depth = depth;
  }
  choice.nodes = budget.nodes;
  return choice;
}

}  // namespace mancala
