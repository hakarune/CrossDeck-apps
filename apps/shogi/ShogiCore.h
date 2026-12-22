#pragma once

// From CrossRetro's ShogiCore.h. GPL-3.0-or-later.
// Shogi, the rules. Freestanding C++17: no Arduino,
// no renderer, no storage, so host-tests/shogi plays them on a laptop.
//
// The board is 81 squares, row 0 at the TOP. Black (sente) moves first and
// starts on rows 6 to 8, moving up the board; White (gote) starts on rows 0
// to 2 and moves down. Black is "the side at the bottom" only in the
// model; the screen turns the board so the player looking at it is at the
// bottom.
//
// A captured piece changes sides and goes to the captor's hand, unpromoted,
// and can be dropped back on an empty square instead of making a move.

#include <cstddef>
#include <cstdint>

namespace shogi {

constexpr int kSide = 9;
constexpr int kSquares = kSide * kSide;
constexpr int kNoSquare = -1;

constexpr uint8_t kBlack = 0;  // sente, moves first, starts at the bottom
constexpr uint8_t kWhite = 1;  // gote

inline uint8_t other(const uint8_t side) { return static_cast<uint8_t>(side ^ 1); }

// Piece kinds. 1 to 8 are as set up; 9 to 14 are the promoted forms.
enum Kind : uint8_t {
  kNone = 0,
  kPawn = 1,
  kLance = 2,
  kKnight = 3,
  kSilver = 4,
  kGold = 5,
  kBishop = 6,
  kRook = 7,
  kKing = 8,
  kTokin = 9,     // promoted pawn
  kPLance = 10,   // promoted lance
  kPKnight = 11,  // promoted knight
  kPSilver = 12,  // promoted silver
  kHorse = 13,    // promoted bishop
  kDragon = 14,   // promoted rook
};

// The kinds that can sit in a hand: pawn to rook, never the king.
constexpr int kHandKinds = 7;

// A square holds 0 for empty, or kind | owner << 4.
constexpr uint8_t kOwnerBit = 0x10;
inline uint8_t kindOf(const uint8_t cell) { return static_cast<uint8_t>(cell & 0x0F); }
inline uint8_t ownerOf(const uint8_t cell) { return static_cast<uint8_t>((cell >> 4) & 1); }
inline uint8_t makeCell(const uint8_t kind, const uint8_t owner) {
  return static_cast<uint8_t>(kind | (owner ? kOwnerBit : 0));
}

inline bool canPromote(const uint8_t kind) {
  return kind == kPawn || kind == kLance || kind == kKnight || kind == kSilver || kind == kBishop || kind == kRook;
}
inline bool isPromoted(const uint8_t kind) { return kind >= kTokin && kind <= kDragon; }
uint8_t promoted(uint8_t kind);
// What a captured piece becomes in the captor's hand.
uint8_t unpromoted(uint8_t kind);

enum class Outcome : uint8_t { Running, BlackWins, WhiteWins, Draw };

// The from square of a drop.
constexpr uint8_t kDrop = 0xFF;

struct Move {
  uint8_t from = kDrop;  // a square, or kDrop
  uint8_t to = 0;
  uint8_t kind = 0;  // for a drop: the kind dropped. Otherwise unused.
  uint8_t promote = 0;
};

inline bool isDrop(const Move& move) { return move.from == kDrop; }
inline bool sameMove(const Move& a, const Move& b) {
  return a.from == b.from && a.to == b.to && a.promote == b.promote && (a.from != kDrop || a.kind == b.kind);
}

// A position. Small and copied freely: the search copies one a node.
struct Game {
  uint8_t board[kSquares]{};
  // hand[side][kind], kind 1 to 7; [0] unused.
  uint8_t hand[2][kHandKinds + 1]{};
  uint8_t turn = kBlack;
  int16_t lastFrom = kNoSquare;  // kNoSquare for a drop or no move yet
  int16_t lastTo = kNoSquare;
  uint16_t ply = 0;
  Outcome outcome = Outcome::Running;
};

// The most moves any position can have is 593; a little headroom.
constexpr int kMaxMoves = 600;

// A draw by move count, a house rule: shogi has none, but a game between two
// pieces that will not fight has to end somewhere on a handheld. 400 plies is
// far past any real game.
constexpr int kMaxPlies = 400;

void start(Game& game);

inline int rowOf(const int square) { return square / kSide; }
inline int colOf(const int square) { return square % kSide; }

// Whether `side`'s pieces on `row` are in its promotion zone (the far three).
inline bool inZone(const uint8_t side, const int row) { return side == kBlack ? row <= 2 : row >= kSide - 3; }

// Whether a piece of `kind` for `side` on `row` could never move again: a pawn
// or lance on the last row, a knight on the last two. Such a move must promote
// and such a drop is illegal.
bool isDead(uint8_t kind, uint8_t side, int row);

// Whether the piece on `from` attacks `to`, as the board stands.
bool reaches(const Game& game, int from, int to);
bool attacked(const Game& game, int square, uint8_t by);
int kingSquare(const Game& game, uint8_t side);
bool inCheck(const Game& game, uint8_t side);

// Every move the rules allow the side to move, legal in full: the king is never
// left in check, and the two drop rules (no second unpromoted pawn on a file,
// no pawn drop that mates) hold. Returns the count; writes at most `capacity`.
int legalMoves(const Game& game, Move* out, int capacity);

// The moves of `game.turn` without the self-check test or the pawn-drop-mate
// rule: the search's own list, which it filters as it goes.
int pseudoMoves(const Game& game, Move* out, int capacity);

// Plays a move without checking it. Leaves `outcome` alone.
void apply(Game& game, const Move& move);

// Plays a legal move and settles the outcome: a side with no legal move has
// lost (shogi has no stalemate), and kMaxPlies is a draw. False and nothing
// changed for a move legalMoves() would not list.
bool play(Game& game, const Move& move);

inline bool over(const Game& game) { return game.outcome != Outcome::Running; }

// A position's fingerprint, for repetition.
uint32_t fingerprint(const Game& game);

// The four-fold repetition record (sennichite): the same position, with the
// same side to move and the same hands, four times is a draw.
constexpr int kHistory = 48;
struct History {
  uint32_t seen[kHistory]{};
  uint8_t count = 0;  // how many of seen[] are filled, oldest first
};
void remember(History& history, const Game& game);
int timesSeen(const History& history, const Game& game);
// play() plus the repetition rule.
bool play(Game& game, History& history, const Move& move);

// What the app keeps between sessions.
enum class Level : uint8_t { Easy = 0, Normal = 1, Hard = 2 };

struct State {
  Game game;
  History history;
  Level level = Level::Easy;
  uint8_t human = kBlack;
  uint8_t nextHuman = kBlack;
  bool twoPlayers = false;
};

inline bool inProgress(const State& state) { return !over(state.game) && state.game.ply > 0; }

constexpr size_t kSaveBytes = 320;
void encode(const State& state, uint8_t* out);
bool decode(const uint8_t* in, State& state);

}  // namespace shogi
