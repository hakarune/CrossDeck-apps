// From CrossRetro's ShogiCore.cpp. GPL-3.0-or-later.
// Shogi, the rules. See ShogiCore.h.

#include "ShogiCore.h"

#include <cstring>

namespace shogi {

namespace {

struct Step {
  int8_t r;  // rows, forward-relative: -1 is one row toward the opponent
  int8_t c;
};

constexpr Step kGoldSteps[] = {{-1, -1}, {-1, 0}, {-1, 1}, {0, -1}, {0, 1}, {1, 0}};
constexpr Step kSilverSteps[] = {{-1, -1}, {-1, 0}, {-1, 1}, {1, -1}, {1, 1}};
constexpr Step kKingSteps[] = {{-1, -1}, {-1, 0}, {-1, 1}, {0, -1}, {0, 1}, {1, -1}, {1, 0}, {1, 1}};
constexpr Step kPawnSteps[] = {{-1, 0}};
constexpr Step kKnightSteps[] = {{-2, -1}, {-2, 1}};
constexpr Step kOrthogonal[] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};
constexpr Step kDiagonal[] = {{-1, -1}, {-1, 1}, {1, -1}, {1, 1}};
constexpr Step kForward[] = {{-1, 0}};

struct Pattern {
  const Step* steps;
  int stepCount;
  const Step* slides;
  int slideCount;
};

template <size_t N>
constexpr int countOf(const Step (&)[N]) {
  return static_cast<int>(N);
}

Pattern patternOf(const uint8_t kind) {
  switch (kind) {
    case kPawn:
      return {kPawnSteps, countOf(kPawnSteps), nullptr, 0};
    case kLance:
      return {nullptr, 0, kForward, countOf(kForward)};
    case kKnight:
      return {kKnightSteps, countOf(kKnightSteps), nullptr, 0};
    case kSilver:
      return {kSilverSteps, countOf(kSilverSteps), nullptr, 0};
    case kGold:
    case kTokin:
    case kPLance:
    case kPKnight:
    case kPSilver:
      return {kGoldSteps, countOf(kGoldSteps), nullptr, 0};
    case kBishop:
      return {nullptr, 0, kDiagonal, countOf(kDiagonal)};
    case kRook:
      return {nullptr, 0, kOrthogonal, countOf(kOrthogonal)};
    case kKing:
      return {kKingSteps, countOf(kKingSteps), nullptr, 0};
    case kHorse:
      return {kOrthogonal, countOf(kOrthogonal), kDiagonal, countOf(kDiagonal)};
    case kDragon:
      return {kDiagonal, countOf(kDiagonal), kOrthogonal, countOf(kOrthogonal)};
    default:
      return {nullptr, 0, nullptr, 0};
  }
}

// Rows on the board for a forward-relative step of `side`.
inline int rowsFor(const uint8_t side, const int r) { return side == kBlack ? r : -r; }

inline bool onBoard(const int row, const int col) { return row >= 0 && row < kSide && col >= 0 && col < kSide; }

uint32_t fnv(uint32_t hash, const uint8_t* bytes, const size_t size) {
  for (size_t i = 0; i < size; ++i) {
    hash ^= bytes[i];
    hash *= 16777619u;
  }
  return hash;
}

// Whether `side` already has an unpromoted pawn on column `col` (nifu).
bool pawnOnFile(const Game& game, const uint8_t side, const int col) {
  for (int row = 0; row < kSide; ++row) {
    const uint8_t cell = game.board[row * kSide + col];
    if (cell != 0 && kindOf(cell) == kPawn && ownerOf(cell) == side) return true;
  }
  return false;
}

// Every move of game.turn's, legal or not as to check, handed to `visit`
// until it returns false. No list, so a "has any move" question costs no
// buffer: the device's stacks are small.
template <typename Visit>
bool forEachPseudo(const Game& game, Visit&& visit) {
  const uint8_t side = game.turn;
  for (int from = 0; from < kSquares; ++from) {
    const uint8_t cell = game.board[from];
    if (cell == 0 || ownerOf(cell) != side) continue;
    const uint8_t kind = kindOf(cell);
    const Pattern p = patternOf(kind);
    const int fromRow = rowOf(from);
    const int fromCol = colOf(from);
    auto offer = [&](const int to) -> bool {
      const int toRow = rowOf(to);
      Move move;
      move.from = static_cast<uint8_t>(from);
      move.to = static_cast<uint8_t>(to);
      if (canPromote(kind) && (inZone(side, fromRow) || inZone(side, toRow))) {
        move.promote = 1;
        if (!visit(move)) return false;
        if (isDead(kind, side, toRow)) return true;
      }
      move.promote = 0;
      return visit(move);
    };
    for (int i = 0; i < p.stepCount; ++i) {
      const int row = fromRow + rowsFor(side, p.steps[i].r);
      const int col = fromCol + p.steps[i].c;
      if (!onBoard(row, col)) continue;
      const int to = row * kSide + col;
      const uint8_t there = game.board[to];
      if (there != 0 && ownerOf(there) == side) continue;
      if (!offer(to)) return false;
    }
    for (int i = 0; i < p.slideCount; ++i) {
      const int dr = rowsFor(side, p.slides[i].r);
      const int dc = p.slides[i].c;
      for (int row = fromRow + dr, col = fromCol + dc; onBoard(row, col); row += dr, col += dc) {
        const int to = row * kSide + col;
        const uint8_t there = game.board[to];
        if (there != 0 && ownerOf(there) == side) break;
        if (!offer(to)) return false;
        if (there != 0) break;
      }
    }
  }
  for (uint8_t kind = kPawn; kind <= kRook; ++kind) {
    if (game.hand[side][kind] == 0) continue;
    for (int to = 0; to < kSquares; ++to) {
      if (game.board[to] != 0) continue;
      if (isDead(kind, side, rowOf(to))) continue;
      if (kind == kPawn && pawnOnFile(game, side, colOf(to))) continue;
      Move move;
      move.from = kDrop;
      move.to = static_cast<uint8_t>(to);
      move.kind = kind;
      if (!visit(move)) return false;
    }
  }
  return true;
}

// Whether the side to move has any move that does not leave its king in check.
bool hasLegalMove(const Game& game) {
  bool found = false;
  forEachPseudo(game, [&](const Move& move) {
    Game next = game;
    apply(next, move);
    if (!inCheck(next, game.turn)) {
      found = true;
      return false;
    }
    return true;
  });
  return found;
}

// The full legality test for one pseudo move.
bool legalAfter(const Game& game, const Move& move) {
  Game next = game;
  apply(next, move);
  if (inCheck(next, game.turn)) return false;
  // Uchifuzume: a pawn may not be DROPPED to give mate. Moving one up to mate
  // is fine, and so is a dropped pawn that checks without mating.
  if (isDrop(move) && move.kind == kPawn && inCheck(next, next.turn) && !hasLegalMove(next)) return false;
  return true;
}

constexpr int kStartCounts[kKing + 1] = {0, 18, 4, 4, 4, 4, 2, 2, 2};

}  // namespace

uint8_t promoted(const uint8_t kind) {
  switch (kind) {
    case kPawn:
      return kTokin;
    case kLance:
      return kPLance;
    case kKnight:
      return kPKnight;
    case kSilver:
      return kPSilver;
    case kBishop:
      return kHorse;
    case kRook:
      return kDragon;
    default:
      return kind;
  }
}

uint8_t unpromoted(const uint8_t kind) {
  switch (kind) {
    case kTokin:
      return kPawn;
    case kPLance:
      return kLance;
    case kPKnight:
      return kKnight;
    case kPSilver:
      return kSilver;
    case kHorse:
      return kBishop;
    case kDragon:
      return kRook;
    default:
      return kind;
  }
}

bool isDead(const uint8_t kind, const uint8_t side, const int row) {
  const int last = side == kBlack ? 0 : kSide - 1;
  const int secondLast = side == kBlack ? 1 : kSide - 2;
  if (kind == kPawn || kind == kLance) return row == last;
  if (kind == kKnight) return row == last || row == secondLast;
  return false;
}

void start(Game& game) {
  game = Game{};
  constexpr uint8_t kBack[kSide] = {kLance, kKnight, kSilver, kGold, kKing, kGold, kSilver, kKnight, kLance};
  for (int col = 0; col < kSide; ++col) {
    game.board[0 * kSide + col] = makeCell(kBack[col], kWhite);
    game.board[2 * kSide + col] = makeCell(kPawn, kWhite);
    game.board[6 * kSide + col] = makeCell(kPawn, kBlack);
    game.board[8 * kSide + col] = makeCell(kBack[col], kBlack);
  }
  // Each side's rook on its own right, bishop on its own left: from Black's
  // seat the bishop is on the second file from the left, the rook on the
  // second from the right, and White's are the mirror.
  game.board[7 * kSide + 1] = makeCell(kBishop, kBlack);
  game.board[7 * kSide + 7] = makeCell(kRook, kBlack);
  game.board[1 * kSide + 7] = makeCell(kBishop, kWhite);
  game.board[1 * kSide + 1] = makeCell(kRook, kWhite);
  game.turn = kBlack;
}

bool reaches(const Game& game, const int from, const int to) {
  if (from == to || from < 0 || to < 0 || from >= kSquares || to >= kSquares) return false;
  const uint8_t cell = game.board[from];
  if (cell == 0) return false;
  const uint8_t side = ownerOf(cell);
  const Pattern p = patternOf(kindOf(cell));
  const int dr = rowOf(to) - rowOf(from);
  const int dc = colOf(to) - colOf(from);
  for (int i = 0; i < p.stepCount; ++i) {
    if (rowsFor(side, p.steps[i].r) == dr && p.steps[i].c == dc) return true;
  }
  for (int i = 0; i < p.slideCount; ++i) {
    const int sr = rowsFor(side, p.slides[i].r);
    const int sc = p.slides[i].c;
    // `to` must lie on this ray, some whole number of steps out.
    int steps = 0;
    if (sr != 0) {
      if (dr % sr != 0) continue;
      steps = dr / sr;
    } else {
      if (dr != 0) continue;
    }
    if (sc != 0) {
      if (dc % sc != 0) continue;
      const int s = dc / sc;
      if (sr != 0 && s != steps) continue;
      steps = s;
    } else {
      if (dc != 0) continue;
    }
    if (steps <= 0) continue;
    bool clear = true;
    for (int k = 1; k < steps; ++k) {
      if (game.board[(rowOf(from) + sr * k) * kSide + colOf(from) + sc * k] != 0) {
        clear = false;
        break;
      }
    }
    if (clear) return true;
  }
  return false;
}

bool attacked(const Game& game, const int square, const uint8_t by) {
  const int row = rowOf(square);
  const int col = colOf(square);
  // The first piece out along each of the eight lines is the only one there
  // that can reach: anything behind it is blocked.
  for (const Step& d : kKingSteps) {
    for (int r = row + d.r, c = col + d.c; onBoard(r, c); r += d.r, c += d.c) {
      const int at = r * kSide + c;
      const uint8_t cell = game.board[at];
      if (cell == 0) continue;
      if (ownerOf(cell) == by && reaches(game, at, square)) return true;
      break;
    }
  }
  // Knights jump, so they are not on any line: they sit two rows behind the
  // square from their own side and one column across.
  const int knightRow = row - rowsFor(by, -2);
  const int knightCols[2] = {col - 1, col + 1};
  for (const int c : knightCols) {
    if (!onBoard(knightRow, c)) continue;
    const uint8_t cell = game.board[knightRow * kSide + c];
    if (cell != 0 && ownerOf(cell) == by && kindOf(cell) == kKnight) return true;
  }
  return false;
}

int kingSquare(const Game& game, const uint8_t side) {
  const uint8_t king = makeCell(kKing, side);
  for (int square = 0; square < kSquares; ++square) {
    if (game.board[square] == king) return square;
  }
  return kNoSquare;
}

bool inCheck(const Game& game, const uint8_t side) {
  const int king = kingSquare(game, side);
  return king != kNoSquare && attacked(game, king, other(side));
}

int pseudoMoves(const Game& game, Move* out, const int capacity) {
  int count = 0;
  forEachPseudo(game, [&](const Move& move) {
    if (count < capacity) out[count] = move;
    ++count;
    return true;
  });
  return count < capacity ? count : capacity;
}

int legalMoves(const Game& game, Move* out, const int capacity) {
  if (over(game)) return 0;
  int count = 0;
  forEachPseudo(game, [&](const Move& move) {
    if (!legalAfter(game, move)) return true;
    if (count < capacity) out[count] = move;
    ++count;
    return true;
  });
  return count < capacity ? count : capacity;
}

void apply(Game& game, const Move& move) {
  const uint8_t side = game.turn;
  if (isDrop(move)) {
    game.board[move.to] = makeCell(move.kind, side);
    if (game.hand[side][move.kind] > 0) --game.hand[side][move.kind];
    game.lastFrom = kNoSquare;
  } else {
    const uint8_t cell = game.board[move.from];
    const uint8_t captured = game.board[move.to];
    if (captured != 0) {
      const uint8_t back = unpromoted(kindOf(captured));
      // A king is never captured in a legal game; the search may reach one in
      // a position it is about to throw away, and the hand has no slot for it.
      if (back >= kPawn && back <= kRook) ++game.hand[side][back];
    }
    uint8_t kind = kindOf(cell);
    if (move.promote) kind = promoted(kind);
    game.board[move.to] = makeCell(kind, side);
    game.board[move.from] = 0;
    game.lastFrom = static_cast<int16_t>(move.from);
  }
  game.lastTo = static_cast<int16_t>(move.to);
  ++game.ply;
  game.turn = other(side);
}

bool play(Game& game, const Move& move) {
  if (over(game)) return false;
  bool listed = false;
  forEachPseudo(game, [&](const Move& candidate) {
    if (!sameMove(candidate, move)) return true;
    listed = legalAfter(game, candidate);
    return false;
  });
  if (!listed) return false;
  const uint8_t mover = game.turn;
  apply(game, move);
  if (!hasLegalMove(game)) {
    game.outcome = mover == kBlack ? Outcome::BlackWins : Outcome::WhiteWins;
  } else if (game.ply >= kMaxPlies) {
    game.outcome = Outcome::Draw;
  }
  return true;
}

uint32_t fingerprint(const Game& game) {
  uint32_t hash = 2166136261u;
  hash = fnv(hash, game.board, sizeof(game.board));
  hash = fnv(hash, &game.hand[0][0], sizeof(game.hand));
  return fnv(hash, &game.turn, 1);
}

void remember(History& history, const Game& game) {
  if (history.count == kHistory) {
    std::memmove(history.seen, history.seen + 1, sizeof(history.seen[0]) * (kHistory - 1));
    --history.count;
  }
  history.seen[history.count++] = fingerprint(game);
}

int timesSeen(const History& history, const Game& game) {
  const uint32_t mark = fingerprint(game);
  int times = 0;
  for (int i = 0; i < history.count; ++i) times += history.seen[i] == mark ? 1 : 0;
  return times;
}

bool play(Game& game, History& history, const Move& move) {
  if (!play(game, move)) return false;
  remember(history, game);
  if (!over(game) && timesSeen(history, game) >= 4) game.outcome = Outcome::Draw;
  return true;
}

namespace {
constexpr size_t kBoardAt = 4;
constexpr size_t kHandAt = kBoardAt + kSquares;       // 85
constexpr size_t kTurnAt = kHandAt + 2 * kHandKinds;  // 99
constexpr size_t kPlyAt = kTurnAt + 1;                // 100
constexpr size_t kLastAt = kPlyAt + 2;                // 102
constexpr size_t kOutcomeAt = kLastAt + 2;            // 104
constexpr size_t kLevelAt = kOutcomeAt + 1;           // 105
constexpr size_t kHumanAt = kLevelAt + 1;             // 106
constexpr size_t kNextHumanAt = kHumanAt + 1;         // 107
constexpr size_t kTwoAt = kNextHumanAt + 1;           // 108
constexpr size_t kHistoryCountAt = kTwoAt + 1;        // 109
constexpr size_t kHistoryAt = kHistoryCountAt + 1;    // 110
constexpr size_t kChecksumAt = kSaveBytes - 4;
static_assert(kHistoryAt + 4 * kHistory <= kChecksumAt, "save layout overflows");

void put32(uint8_t* out, const uint32_t value) {
  for (int n = 0; n < 4; ++n) out[n] = static_cast<uint8_t>(value >> (8 * n));
}
uint32_t get32(const uint8_t* in) {
  uint32_t value = 0;
  for (int n = 0; n < 4; ++n) value |= uint32_t{in[n]} << (8 * n);
  return value;
}
}  // namespace

void encode(const State& state, uint8_t* out) {
  std::memset(out, 0, kSaveBytes);
  std::memcpy(out, "SHG1", 4);
  const Game& g = state.game;
  std::memcpy(out + kBoardAt, g.board, kSquares);
  for (int side = 0; side < 2; ++side) {
    for (int kind = kPawn; kind <= kRook; ++kind) out[kHandAt + side * kHandKinds + kind - 1] = g.hand[side][kind];
  }
  out[kTurnAt] = g.turn;
  out[kPlyAt] = static_cast<uint8_t>(g.ply & 0xFF);
  out[kPlyAt + 1] = static_cast<uint8_t>(g.ply >> 8);
  out[kLastAt] = static_cast<uint8_t>(g.lastFrom + 1);
  out[kLastAt + 1] = static_cast<uint8_t>(g.lastTo + 1);
  out[kOutcomeAt] = static_cast<uint8_t>(g.outcome);
  out[kLevelAt] = static_cast<uint8_t>(state.level);
  out[kHumanAt] = state.human;
  out[kNextHumanAt] = state.nextHuman;
  out[kTwoAt] = state.twoPlayers ? 1 : 0;
  out[kHistoryCountAt] = state.history.count;
  for (int i = 0; i < state.history.count; ++i) put32(out + kHistoryAt + 4 * i, state.history.seen[i]);
  put32(out + kChecksumAt, fnv(2166136261u, out, kChecksumAt));
}

bool decode(const uint8_t* in, State& state) {
  if (std::memcmp(in, "SHG1", 4) != 0) return false;
  if (get32(in + kChecksumAt) != fnv(2166136261u, in, kChecksumAt)) return false;
  State next;
  Game& g = next.game;
  // Every piece is accounted for: on the board (in any form) or in a hand.
  int counts[kKing + 1] = {};
  for (int square = 0; square < kSquares; ++square) {
    const uint8_t cell = in[kBoardAt + square];
    if ((cell & ~(kOwnerBit | 0x0F)) != 0) return false;
    const uint8_t kind = kindOf(cell);
    if (kind > kDragon || (kind == kNone && cell != 0)) return false;
    if (kind != kNone) ++counts[unpromoted(kind)];
    g.board[square] = cell;
  }
  for (int side = 0; side < 2; ++side) {
    for (int kind = kPawn; kind <= kRook; ++kind) {
      const uint8_t n = in[kHandAt + side * kHandKinds + kind - 1];
      g.hand[side][kind] = n;
      counts[kind] += n;
    }
  }
  for (int kind = kPawn; kind <= kKing; ++kind) {
    if (counts[kind] != kStartCounts[kind]) return false;
  }
  if (kingSquare(g, kBlack) == kNoSquare || kingSquare(g, kWhite) == kNoSquare) return false;
  if (in[kTurnAt] > 1 || in[kOutcomeAt] > 3 || in[kLevelAt] > 2 || in[kHumanAt] > 1 || in[kNextHumanAt] > 1 ||
      in[kTwoAt] > 1 || in[kHistoryCountAt] > kHistory || in[kLastAt] > kSquares || in[kLastAt + 1] > kSquares) {
    return false;
  }
  g.turn = in[kTurnAt];
  g.ply = static_cast<uint16_t>(in[kPlyAt] | (in[kPlyAt + 1] << 8));
  g.lastFrom = static_cast<int16_t>(in[kLastAt] - 1);
  g.lastTo = static_cast<int16_t>(in[kLastAt + 1] - 1);
  g.outcome = static_cast<Outcome>(in[kOutcomeAt]);
  next.level = static_cast<Level>(in[kLevelAt]);
  next.human = in[kHumanAt];
  next.nextHuman = in[kNextHumanAt];
  next.twoPlayers = in[kTwoAt] != 0;
  next.history.count = in[kHistoryCountAt];
  for (int i = 0; i < next.history.count; ++i) next.history.seen[i] = get32(in + kHistoryAt + 4 * i);
  // A running game whose side to move cannot move is one play() never leaves.
  if (!over(g) && !hasLegalMove(g)) return false;
  state = next;
  return true;
}

}  // namespace shogi
