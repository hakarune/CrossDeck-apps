// From CrossRetro's ShogiBrain.cpp. GPL-3.0-or-later.
// the Shogi computer player. See ShogiBrain.h.

#include "ShogiBrain.h"

namespace shogi {

namespace {

// Rough piece values in centipawns, by kind. A promoted minor piece is worth a
// gold, which is how it moves.
constexpr int kValue[kDragon + 1] = {0, 100, 300, 350, 500, 550, 800, 1000, 0, 550, 550, 550, 550, 1050, 1250};
constexpr int kMate = 100000;

// Normal: two plies. Hard: up to four, within this many nodes.
constexpr int kNormalDepth = 2;
constexpr uint32_t kNormalBudget = 8000;
constexpr uint32_t kHardBudget = 12000;

int handValue(const uint8_t kind) { return kValue[kind] + kValue[kind] / 8; }

struct Search {
  SearchBuffers& buffers;
  uint32_t budget;
  uint32_t nodes = 0;
  bool stopped = false;
};

// Captures and promotions first, so alpha-beta cuts sooner. A partition, not a
// sort: the order within each half does not matter enough to pay for.
void orderMoves(const Game& game, Move* moves, const int count) {
  int front = 0;
  for (int i = 0; i < count; ++i) {
    const Move& m = moves[i];
    const bool loud = m.promote || (!isDrop(m) && game.board[m.to] != 0);
    if (!loud) continue;
    const Move keep = moves[front];
    moves[front] = moves[i];
    moves[i] = keep;
    ++front;
  }
}

int negamax(Search& s, const Game& game, const int depth, int alpha, const int beta, const int ply) {
  ++s.nodes;
  if (s.budget > 0 && s.nodes >= s.budget) s.stopped = true;
  if (depth == 0 || s.stopped) return evaluate(game, game.turn);
  Move* moves = s.buffers.ply[ply];
  const int count = pseudoMoves(game, moves, kMaxMoves);
  orderMoves(game, moves, count);
  bool any = false;
  int best = -kMate * 2;
  for (int i = 0; i < count; ++i) {
    Game next = game;
    apply(next, moves[i]);
    if (inCheck(next, game.turn)) continue;
    any = true;
    const int score = -negamax(s, next, depth - 1, -beta, -alpha, ply + 1);
    if (score > best) best = score;
    if (best > alpha) alpha = best;
    if (alpha >= beta || s.stopped) break;
  }
  // No move that keeps the king: mated (shogi has no stalemate). Sooner is
  // worse, so the search mates fast and is mated slowly.
  if (!any) return -kMate + ply;
  return best;
}

// One full search of the root at `depth`, ties broken by the die. False if the
// budget ran out before every root move was looked at.
bool searchRoot(Search& s, const Game& game, const Move* roots, const int count, const int depth, uint32_t& dice,
                Move& out) {
  Move* tied = s.buffers.tied;
  int tiedCount = 0;
  int best = -kMate * 2;
  for (int i = 0; i < count; ++i) {
    Game next = game;
    apply(next, roots[i]);
    const int score = -negamax(s, next, depth - 1, -kMate * 2, kMate * 2, 1);
    if (s.stopped) return false;
    if (score > best) {
      best = score;
      tiedCount = 0;
    }
    if (score == best) tied[tiedCount++] = roots[i];
  }
  if (tiedCount == 0) return false;
  out = tied[rollDie(dice) % static_cast<uint32_t>(tiedCount)];
  return true;
}

}  // namespace

const char* levelLabel(const Level level) {
  switch (level) {
    case Level::Easy:
      return "EASY";
    case Level::Normal:
      return "NORMAL";
    default:
      return "HARD";
  }
}

uint32_t rollDie(uint32_t& state) {
  if (state == 0) state = 0x9E3779B9u;
  state ^= state << 13;
  state ^= state >> 17;
  state ^= state << 5;
  return state;
}

int evaluate(const Game& game, const uint8_t side) {
  int score = 0;
  for (int square = 0; square < kSquares; ++square) {
    const uint8_t cell = game.board[square];
    if (cell == 0) continue;
    const int value = kValue[kindOf(cell)];
    score += ownerOf(cell) == side ? value : -value;
  }
  for (uint8_t kind = kPawn; kind <= kRook; ++kind) {
    score += game.hand[side][kind] * handValue(kind);
    score -= game.hand[other(side)][kind] * handValue(kind);
  }
  return score;
}

Choice searchMove(const Game& game, const int depth, const uint32_t budget, uint32_t& dice, SearchBuffers& buffers) {
  Choice choice;
  Move* roots = buffers.ply[0];
  const int count = legalMoves(game, roots, kMaxMoves);
  if (count == 0) return choice;
  orderMoves(game, roots, count);
  Search s{buffers, budget};
  // Deepening from one ply: when the budget runs out, the last search that
  // finished is the answer, never a half-finished deeper one.
  for (int d = 1; d <= depth && d <= kMaxDepth; ++d) {
    Move found;
    if (!searchRoot(s, game, roots, count, d, dice, found)) break;
    choice.move = found;
    choice.found = true;
    choice.depth = d;
  }
  // A budget so small that not even one ply finished: any legal move.
  if (!choice.found) {
    choice.move = roots[rollDie(dice) % static_cast<uint32_t>(count)];
    choice.found = true;
  }
  choice.nodes = s.nodes;
  return choice;
}

Choice chooseMove(const Game& game, const Level level, uint32_t& dice, SearchBuffers& buffers) {
  if (over(game)) return Choice{};
  if (level == Level::Easy && rollDie(dice) % 4 != 0) {
    Move* roots = buffers.ply[0];
    const int count = legalMoves(game, roots, kMaxMoves);
    Choice choice;
    if (count == 0) return choice;
    choice.move = roots[rollDie(dice) % static_cast<uint32_t>(count)];
    choice.found = true;
    return choice;
  }
  switch (level) {
    case Level::Easy:
      return searchMove(game, 1, 0, dice, buffers);
    case Level::Normal:
      return searchMove(game, kNormalDepth, kNormalBudget, dice, buffers);
    default:
      return searchMove(game, kMaxDepth, kHardBudget, dice, buffers);
  }
}

}  // namespace shogi
