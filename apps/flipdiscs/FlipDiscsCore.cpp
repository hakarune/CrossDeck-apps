// Rules and opponent ported from CrossNext's PocketGamesCore (MIT,
// manuelx900/CrossNext). The save codec is this fork's own.
#include "FlipDiscsCore.h"

#include <cstring>

namespace flipdiscs {

namespace {

bool onBoard(const int x, const int y) { return x >= 0 && x < kSide && y >= 0 && y < kSide; }

bool corner(const int square) {
  const int x = square % kSide;
  const int y = square / kSide;
  return (x == 0 || x == kSide - 1) && (y == 0 || y == kSide - 1);
}

void afterMove(Game& game) {
  game.turn = other(game.turn);
  game.passed = false;
  if (hasMove(game, game.turn)) return;
  game.turn = other(game.turn);
  game.passed = true;
  game.over = !hasMove(game, game.turn);
}

uint32_t hash(const uint8_t* bytes, size_t size) {
  uint32_t value = 2166136261u;
  while (size--) value = (value ^ *bytes++) * 16777619u;
  return value;
}

}  // namespace

void start(Game& game) {
  game = Game{};
  game.board[27] = game.board[36] = kWhite;
  game.board[28] = game.board[35] = kBlack;
}

int flips(const Game& game, const int square, const int colour) {
  if (square < 0 || square >= kSquares || game.board[square] != kEmpty || colour < kBlack || colour > kWhite) return 0;
  int total = 0;
  for (int dy = -1; dy <= 1; ++dy) {
    for (int dx = -1; dx <= 1; ++dx) {
      if (dx == 0 && dy == 0) continue;
      int x = square % kSide + dx;
      int y = square / kSide + dy;
      int count = 0;
      while (onBoard(x, y) && game.board[y * kSide + x] == 3 - colour) {
        ++count;
        x += dx;
        y += dy;
      }
      if (onBoard(x, y) && game.board[y * kSide + x] == colour) total += count;
    }
  }
  return total;
}

bool hasMove(const Game& game, const int colour) {
  for (int n = 0; n < kSquares; ++n) {
    if (flips(game, n, colour) > 0) return true;
  }
  return false;
}

uint64_t legalMoves(const Game& game) {
  uint64_t mask = 0;
  if (game.over) return mask;
  for (int n = 0; n < kSquares; ++n) {
    if (flips(game, n, game.turn) > 0) mask |= uint64_t{1} << n;
  }
  return mask;
}

int discs(const Game& game, const int colour) {
  int count = 0;
  for (const uint8_t cell : game.board) count += cell == colour;
  return count;
}

bool play(Game& game, const int square) {
  if (game.over || flips(game, square, game.turn) == 0) return false;
  const int colour = game.turn;
  for (int dy = -1; dy <= 1; ++dy) {
    for (int dx = -1; dx <= 1; ++dx) {
      if (dx == 0 && dy == 0) continue;
      int x = square % kSide + dx;
      int y = square / kSide + dy;
      int count = 0;
      while (onBoard(x, y) && game.board[y * kSide + x] == 3 - colour) {
        ++count;
        x += dx;
        y += dy;
      }
      if (!onBoard(x, y) || game.board[y * kSide + x] != colour) continue;
      for (int n = 1; n <= count; ++n) {
        game.board[(square / kSide + dy * n) * kSide + square % kSide + dx * n] = static_cast<uint8_t>(colour);
      }
    }
  }
  game.board[square] = static_cast<uint8_t>(colour);
  game.lastSquare = square;
  afterMove(game);
  return true;
}

int chooseMove(const Game& game, const Level level) {
  if (game.over) return kNoSquare;
  // FORK CHANGE (CrossRetro): EASY plays any legal square. Taking the most
  // discs, which EASY used to do, still beat a six-year-old every game. The
  // pick comes from a hash of the position, so this stays a pure function and
  // a replay of the same taps plays the same game.
  if (level == Level::Easy) {
    int legal[kSquares];
    int count = 0;
    for (int n = 0; n < kSquares; ++n) {
      if (flips(game, n, game.turn) > 0) legal[count++] = n;
    }
    if (count == 0) return kNoSquare;
    uint8_t key[kSquares + 1];
    for (int n = 0; n < kSquares; ++n) key[n] = game.board[n];
    key[kSquares] = game.turn;
    return legal[hash(key, sizeof(key)) % static_cast<uint32_t>(count)];
  }
  const int colour = game.turn;
  int best = kNoSquare;
  int score = -100000;
  for (int n = 0; n < kSquares; ++n) {
    const int count = flips(game, n, colour);
    if (count == 0) continue;
    const int x = n % kSide;
    const int y = n / kSide;
    int value = count;
    if (level != Level::Easy) {
      if (corner(n)) value += 1000;
      // The squares diagonal to a corner hand it to the opponent.
      if ((x == 1 || x == 6) && (y == 1 || y == 6)) value -= 80;
      if (x == 0 || x == 7 || y == 0 || y == 7) value += 20;
    }
    if (level == Level::Hard) {
      Game after = game;
      play(after, n);
      int reply = 0;
      if (!after.over && after.turn != colour) {
        for (int at = 0; at < kSquares; ++at) {
          const int take = flips(after, at, after.turn);
          if (take == 0) continue;
          const int threat = take + (corner(at) ? 1000 : 0);
          if (threat > reply) reply = threat;
        }
      }
      value -= reply;
    }
    if (value > score) {
      score = value;
      best = n;
    }
  }
  return best;
}

void encode(const State& state, uint8_t* out) {
  std::memset(out, 0, kSaveBytes);
  std::memcpy(out, "OTH1", 4);
  std::memcpy(out + 4, state.game.board, kSquares);
  out[68] = state.game.turn;
  out[69] = state.game.passed ? 1 : 0;
  out[70] = state.game.over ? 1 : 0;
  out[71] = static_cast<uint8_t>(state.game.lastSquare + 1);
  out[72] = static_cast<uint8_t>(state.level);
  out[73] = state.human;
  out[74] = state.nextHuman;
  out[75] = state.twoPlayers ? 1 : 0;
  const uint32_t check = hash(out, kSaveBytes - 4);
  for (int n = 0; n < 4; ++n) out[kSaveBytes - 4 + n] = static_cast<uint8_t>(check >> (8 * n));
}

bool decode(const uint8_t* in, State& state) {
  if (std::memcmp(in, "OTH1", 4) != 0) return false;
  uint32_t check = 0;
  for (int n = 0; n < 4; ++n) check |= uint32_t{in[kSaveBytes - 4 + n]} << (8 * n);
  if (check != hash(in, kSaveBytes - 4)) return false;
  State next;
  for (int n = 0; n < kSquares; ++n) {
    if (in[4 + n] > kWhite) return false;
    next.game.board[n] = in[4 + n];
  }
  if (in[68] < kBlack || in[68] > kWhite || in[69] > 1 || in[70] > 1 || in[71] > kSquares || in[72] > 2 ||
      in[73] < kBlack || in[73] > kWhite || in[74] < kBlack || in[74] > kWhite || in[75] > 1) {
    return false;
  }
  next.game.turn = in[68];
  next.game.passed = in[69] != 0;
  next.game.over = in[70] != 0;
  next.game.lastSquare = static_cast<int>(in[71]) - 1;
  next.level = static_cast<Level>(in[72]);
  next.human = in[73];
  next.nextHuman = in[74];
  next.twoPlayers = in[75] != 0;
  // A position the rules could not have reached is refused rather than played.
  if (discs(next.game, kBlack) + discs(next.game, kWhite) < 4) return false;
  if (next.game.over != (!hasMove(next.game, kBlack) && !hasMove(next.game, kWhite))) return false;
  if (!next.game.over && !hasMove(next.game, next.game.turn)) return false;
  state = next;
  return true;
}

}  // namespace flipdiscs
