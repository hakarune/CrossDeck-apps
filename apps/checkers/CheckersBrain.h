#pragma once

// The built-in opponent. Freestanding, like the rules it plays by.
//
// Two ply with a material evaluation: play every legal move, let the opponent
// reply with their best, keep the move whose worst case is best. Checkers
// punishes one-ply greed badly -- a free capture is very often a trap, because
// the opponent's reply can be a multi-jump -- so one ply here would produce an
// opponent that hangs pieces constantly. That is a different judgement from
// Knucklebones, where one ply was right because the die makes deeper search
// worthless.
//
// It cannot cheat: `Game` holds no hidden state and no generator. That is a
// property of the design, not a promise -- there is nothing here to peek at.

#include <cstdint>

#include "CheckersCore.h"

namespace checkers {

// A king is worth more than a man, and pieces are worth more than position on a
// board this size. Kept deliberately crude: a heavier evaluation would make the
// opponent stronger and the search slower, and this one already sees traps.
constexpr int kManValue = 10;
constexpr int kKingValue = 18;

inline int material(const Game& game, const uint8_t seat) {
  int score = 0;
  for (int index = 0; index < kCells; ++index) {
    if (!occupied(game, index)) continue;
    const int value = isKing(game, index) ? kKingValue : kManValue;
    score += ownerOf(game, index) == seat ? value : -value;
  }
  return score;
}

// The opponent's best reply to a position, as a score for `seat`.
inline int worstReply(const Game& game, const uint8_t seat, Move* list) {
  const int count = moves(game, list);
  // They have nothing: this position wins for whoever is not to move.
  if (count == 0) return game.turn == seat ? -1000 : 1000;

  int worst = 2000;
  for (int i = 0; i < count; ++i) {
    Game trial = game;
    if (!play(trial, list[i])) continue;
    const int score = material(trial, seat);
    if (score < worst) worst = score;
  }
  return worst;
}

inline int worstReply(const Game& game, const uint8_t seat) {
  Move list[kMaxMoves];
  return worstReply(game, seat, list);
}

// The move the opponent would play, or false when it has none.
//
// Ties break toward the earlier move in generation order, which is
// deterministic: a random tiebreak would make the same position play
// differently on two devices, and a match has to stay reconstructible.
inline bool chooseMove(const Game& game, Move& out) {
  Move list[kMaxMoves];
  const int count = moves(game, list);
  if (count == 0) return false;

  const uint8_t seat = game.turn;
  int bestScore = -3000;
  int best = -1;
  for (int i = 0; i < count; ++i) {
    Game trial = game;
    if (!play(trial, list[i])) continue;
    const int score = worstReply(trial, seat);
    if (score > bestScore) {
      bestScore = score;
      best = i;
    }
  }
  if (best < 0) return false;
  out = list[best];
  return true;
}

// FORK CHANGE (CrossRetro): three strengths. NORMAL is chooseMove above, with
// its ties broken by the die so it does not play one game forever. EASY plays
// any legal move, so it walks into your captures. HARD looks four plies ahead.
// The die is the caller's, so a seeded replay reproduces a game.
enum class Level : uint8_t { Easy = 0, Normal, Hard, Count_ };

inline const char* levelLabel(const Level level) {
  switch (level) {
    case Level::Easy:
      return "EASY";
    case Level::Normal:
      return "NORMAL";
    default:
      return "HARD";
  }
}

inline uint32_t rollDie(uint32_t& state) {
  if (state == 0) state = 0x9E3779B9u;
  state ^= state << 13;
  state ^= state >> 17;
  state ^= state << 5;
  return state;
}

constexpr int kHardDepth = 4;
constexpr int kDecided = 1000;

// One move list per ply, ~1.5KB each. Too big for an ESP32-C3 stack frame, so
// the activity owns one as a member and the search borrows it, the same
// arrangement ChessEngine uses.
struct SearchBuffers {
  Move plies[kHardDepth + 1][kMaxMoves];
};

// Minimax on material from `seat`'s side, `depth` plies down.
inline int searchScore(const Game& game, const uint8_t seat, const int depth, const int ply, SearchBuffers& buffers) {
  if (game.idlePlies >= kIdleLimit) return 0;
  Move* list = buffers.plies[ply];
  const int count = moves(game, list);
  if (count == 0) return game.turn == seat ? -kDecided - depth : kDecided + depth;
  if (depth == 0) return material(game, seat);
  const bool mine = game.turn == seat;
  int best = mine ? -kDecided * 4 : kDecided * 4;
  for (int i = 0; i < count; ++i) {
    Game trial = game;
    if (!play(trial, list[i])) continue;
    const int score = searchScore(trial, seat, depth - 1, ply + 1, buffers);
    if (mine ? score > best : score < best) best = score;
  }
  return best;
}

inline bool chooseMove(const Game& game, const Level level, uint32_t& dice, Move& out, SearchBuffers& buffers) {
  Move* list = buffers.plies[0];
  const int count = moves(game, list);
  if (count == 0) return false;
  if (level == Level::Easy) {
    out = list[rollDie(dice) % static_cast<uint32_t>(count)];
    return true;
  }

  const uint8_t seat = game.turn;
  int tied[kMaxMoves];
  int tiedCount = 0;
  int bestScore = 0;
  for (int i = 0; i < count; ++i) {
    Game trial = game;
    if (!play(trial, list[i])) continue;
    const int score = level == Level::Hard ? searchScore(trial, seat, kHardDepth - 1, 1, buffers)
                                           : worstReply(trial, seat, buffers.plies[1]);
    if (tiedCount == 0 || score > bestScore) {
      bestScore = score;
      tiedCount = 0;
    }
    if (score == bestScore) tied[tiedCount++] = i;
  }
  if (tiedCount == 0) return false;
  out = list[tied[rollDie(dice) % static_cast<uint32_t>(tiedCount)]];
  return true;
}

// Host tests use this convenience overload; the firmware passes its own buffer.
inline bool chooseMove(const Game& game, const Level level, uint32_t& dice, Move& out) {
  SearchBuffers buffers;
  return chooseMove(game, level, dice, out, buffers);
}

}  // namespace checkers
