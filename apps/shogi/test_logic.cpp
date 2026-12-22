// From CrossRetro's host tests. GPL-3.0-or-later.
// Shogi's rules and computer player, on a laptop.

#include <cstdio>
#include <cstring>
#include <initializer_list>

#include "ShogiBrain.h"
#include "ShogiCore.h"

using namespace shogi;

namespace {

int checks = 0;
int failures = 0;

#define CHECK(cond)                                               \
  do {                                                            \
    ++checks;                                                     \
    if (!(cond)) {                                                \
      ++failures;                                                 \
      std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); \
    }                                                             \
  } while (0)

Move gMoves[8][kMaxMoves];
SearchBuffers gBuffers;

// An empty board with only the two kings, Black's on row 8 and White's on
// row 0, both on the middle file unless placed.
void bare(Game& game, const int blackKing = 8 * kSide + 4, const int whiteKing = 4) {
  game = Game{};
  game.board[blackKing] = makeCell(kKing, kBlack);
  game.board[whiteKing] = makeCell(kKing, kWhite);
  game.turn = kBlack;
}

int sq(const int row, const int col) { return row * kSide + col; }

bool listed(const Game& game, const Move& wanted) {
  const int count = legalMoves(game, gMoves[0], kMaxMoves);
  for (int i = 0; i < count; ++i) {
    if (sameMove(gMoves[0][i], wanted)) return true;
  }
  return false;
}

Move step(const int from, const int to, const bool promote = false) {
  Move m;
  m.from = static_cast<uint8_t>(from);
  m.to = static_cast<uint8_t>(to);
  m.promote = promote ? 1 : 0;
  return m;
}

Move drop(const uint8_t kind, const int to) {
  Move m;
  m.from = kDrop;
  m.to = static_cast<uint8_t>(to);
  m.kind = kind;
  return m;
}

uint64_t perft(const Game& game, const int depth, const int level = 0) {
  const int count = legalMoves(game, gMoves[level], kMaxMoves);
  if (depth == 1) return static_cast<uint64_t>(count);
  uint64_t total = 0;
  for (int i = 0; i < count; ++i) {
    Game next = game;
    apply(next, gMoves[level][i]);
    total += perft(next, depth - 1, level + 1);
  }
  return total;
}

void testTheOpeningPosition() {
  Game game;
  start(game);
  int black = 0;
  int white = 0;
  for (const uint8_t cell : game.board) {
    if (cell == 0) continue;
    (ownerOf(cell) == kBlack ? black : white)++;
  }
  CHECK(black == 20 && white == 20);
  CHECK(kingSquare(game, kBlack) == sq(8, 4));
  CHECK(kingSquare(game, kWhite) == sq(0, 4));
  CHECK(game.board[sq(7, 1)] == makeCell(kBishop, kBlack));
  CHECK(game.board[sq(7, 7)] == makeCell(kRook, kBlack));
  CHECK(game.board[sq(1, 7)] == makeCell(kBishop, kWhite));
  CHECK(game.board[sq(1, 1)] == makeCell(kRook, kWhite));
  CHECK(game.turn == kBlack);
  CHECK(!inCheck(game, kBlack) && !inCheck(game, kWhite));
}

// The published move counts from the opening position. Every rule the
// generator has (promotion choices, the pieces' moves, check) is in these.
void testPerftFromTheOpening() {
  Game game;
  start(game);
  CHECK(perft(game, 1) == 30);
  CHECK(perft(game, 2) == 900);
  CHECK(perft(game, 3) == 25470);
  const uint64_t four = perft(game, 4);
  std::printf("  perft 4: %llu\n", static_cast<unsigned long long>(four));
  CHECK(four == 719731);
}

void testACaptureGoesToTheHandUnpromoted() {
  Game game;
  bare(game);
  game.board[sq(4, 4)] = makeCell(kRook, kBlack);
  game.board[sq(2, 4)] = makeCell(kDragon, kWhite);
  CHECK(play(game, step(sq(4, 4), sq(2, 4))));
  CHECK(game.hand[kBlack][kRook] == 1);
  CHECK(game.board[sq(2, 4)] == makeCell(kRook, kBlack));
}

void testPromotionIsOfferedAndSometimesForced() {
  Game game;
  bare(game);
  // A silver entering the zone may promote or not.
  game.board[sq(3, 0)] = makeCell(kSilver, kBlack);
  CHECK(listed(game, step(sq(3, 0), sq(2, 0), true)));
  CHECK(listed(game, step(sq(3, 0), sq(2, 0), false)));
  // A pawn reaching the last row must.
  bare(game);
  game.board[sq(1, 0)] = makeCell(kPawn, kBlack);
  CHECK(listed(game, step(sq(1, 0), sq(0, 0), true)));
  CHECK(!listed(game, step(sq(1, 0), sq(0, 0), false)));
  // A knight reaching either of the last two rows must.
  bare(game);
  game.board[sq(3, 2)] = makeCell(kKnight, kBlack);
  CHECK(listed(game, step(sq(3, 2), sq(1, 1), true)));
  CHECK(!listed(game, step(sq(3, 2), sq(1, 1), false)));
  // A gold never promotes.
  bare(game);
  game.board[sq(3, 0)] = makeCell(kGold, kBlack);
  CHECK(!listed(game, step(sq(3, 0), sq(2, 0), true)));
  // Moving OUT of the zone may promote too.
  bare(game);
  game.board[sq(2, 0)] = makeCell(kSilver, kBlack);
  CHECK(listed(game, step(sq(2, 0), sq(3, 1), true)));
  // White's zone is the bottom three rows.
  bare(game);
  game.turn = kWhite;
  game.board[sq(5, 0)] = makeCell(kSilver, kWhite);
  CHECK(listed(game, step(sq(5, 0), sq(6, 0), true)));
}

void testTheDropRules() {
  Game game;
  bare(game);
  game.hand[kBlack][kPawn] = 1;
  game.hand[kBlack][kKnight] = 1;
  game.hand[kBlack][kLance] = 1;
  CHECK(listed(game, drop(kPawn, sq(4, 0))));
  // Not onto a piece.
  game.board[sq(4, 1)] = makeCell(kGold, kWhite);
  CHECK(!listed(game, drop(kPawn, sq(4, 1))));
  // Nowhere it could never move from.
  CHECK(!listed(game, drop(kPawn, sq(0, 0))));
  CHECK(!listed(game, drop(kLance, sq(0, 0))));
  CHECK(!listed(game, drop(kKnight, sq(1, 0))));
  CHECK(listed(game, drop(kKnight, sq(2, 0))));
  // Nifu: not a second unpromoted pawn of yours on a file.
  game.board[sq(6, 3)] = makeCell(kPawn, kBlack);
  CHECK(!listed(game, drop(kPawn, sq(4, 3))));
  // A promoted pawn does not count.
  game.board[sq(6, 3)] = makeCell(kTokin, kBlack);
  CHECK(listed(game, drop(kPawn, sq(4, 3))));
  // Theirs does not count either.
  game.board[sq(6, 3)] = makeCell(kPawn, kWhite);
  CHECK(listed(game, drop(kPawn, sq(4, 3))));
}

void testAPawnDropMayCheckButNotMate() {
  // White's king in the corner, boxed in by its own pieces, with a Black gold
  // guarding the square in front of it: a dropped pawn there mates.
  Game game;
  bare(game, sq(8, 4), sq(0, 0));
  game.board[sq(0, 1)] = makeCell(kLance, kWhite);
  game.board[sq(1, 1)] = makeCell(kLance, kWhite);
  game.board[sq(2, 0)] = makeCell(kGold, kBlack);
  game.hand[kBlack][kPawn] = 1;
  CHECK(!listed(game, drop(kPawn, sq(1, 0))));
  // Moving a pawn up to give the same mate is fine.
  game.hand[kBlack][kPawn] = 0;
  game.board[sq(2, 0)] = makeCell(kPawn, kBlack);
  game.board[sq(3, 0)] = makeCell(kGold, kBlack);
  CHECK(listed(game, step(sq(2, 0), sq(1, 0), false)) || listed(game, step(sq(2, 0), sq(1, 0), true)));
  // A dropped pawn that checks but does not mate is fine.
  Game open;
  bare(open, sq(8, 4), sq(0, 4));
  open.hand[kBlack][kPawn] = 1;
  CHECK(listed(open, drop(kPawn, sq(1, 4))));
}

void testCheckMustBeAnswered() {
  Game game;
  bare(game);
  game.board[sq(4, 4)] = makeCell(kRook, kWhite);
  CHECK(inCheck(game, kBlack));
  const int count = legalMoves(game, gMoves[0], kMaxMoves);
  CHECK(count > 0);
  for (int i = 0; i < count; ++i) {
    Game next = game;
    apply(next, gMoves[0][i]);
    CHECK(!inCheck(next, kBlack));
  }
  // A pinned piece may not leave its line.
  bare(game);
  game.board[sq(6, 4)] = makeCell(kGold, kBlack);
  game.board[sq(2, 4)] = makeCell(kRook, kWhite);
  CHECK(!listed(game, step(sq(6, 4), sq(6, 3))));
  CHECK(listed(game, step(sq(6, 4), sq(5, 4))));
}

void testCheckmateEndsTheGame() {
  // Gold drop in front of a cornered king, supported: mate.
  Game game;
  bare(game, sq(8, 4), sq(0, 0));
  game.board[sq(2, 0)] = makeCell(kPawn, kBlack);    // supports the gold on (1,0)
  game.board[sq(0, 2)] = makeCell(kSilver, kBlack);  // covers (0,1)? no: covers (1,1)
  game.board[sq(2, 2)] = makeCell(kSilver, kBlack);  // covers (1,1)
  game.hand[kBlack][kGold] = 1;
  CHECK(play(game, drop(kGold, sq(1, 0))));
  // Gold on (1,0) attacks (0,0), (0,1), (1,1); the pawn on (2,0) guards it.
  CHECK(game.outcome == Outcome::BlackWins);
  CHECK(legalMoves(game, gMoves[0], kMaxMoves) == 0);
  // And play() refuses anything further.
  CHECK(!play(game, step(sq(0, 0), sq(0, 1))));
}

void testIllegalMovesAreRefused() {
  Game game;
  start(game);
  const Game before = game;
  CHECK(!play(game, step(sq(6, 0), sq(4, 0))));  // a pawn moves one
  CHECK(!play(game, step(sq(2, 0), sq(3, 0))));  // not White's turn
  CHECK(!play(game, drop(kGold, sq(4, 4))));     // nothing in hand
  CHECK(std::memcmp(&before, &game, sizeof(Game)) == 0);
  CHECK(play(game, step(sq(6, 2), sq(5, 2))));
  CHECK(game.turn == kWhite && game.ply == 1);
}

void testFourfoldRepetitionIsADraw() {
  Game game;
  start(game);
  History history;
  remember(history, game);
  // Both rooks step aside and back: the opening position returns each time.
  const Move shuffle[4] = {step(sq(7, 7), sq(7, 6)), step(sq(1, 1), sq(1, 2)), step(sq(7, 6), sq(7, 7)),
                           step(sq(1, 2), sq(1, 1))};
  int moves = 0;
  while (!over(game) && moves < 40) {
    CHECK(play(game, history, shuffle[moves % 4]));
    ++moves;
  }
  CHECK(game.outcome == Outcome::Draw);
  CHECK(moves == 12);  // the start, then three returns: four times seen
}

void testTheSaveRoundTripsAndRefusesDamage() {
  State state;
  start(state.game);
  remember(state.history, state.game);
  CHECK(play(state.game, state.history, step(sq(6, 2), sq(5, 2))));
  CHECK(play(state.game, state.history, step(sq(2, 6), sq(3, 6))));
  CHECK(play(state.game, state.history, step(sq(7, 1), sq(1, 7), true)));  // bishop takes bishop, promotes
  state.level = Level::Hard;
  state.human = kWhite;
  state.nextHuman = kWhite;
  state.twoPlayers = true;
  uint8_t bytes[kSaveBytes];
  encode(state, bytes);
  State back;
  CHECK(decode(bytes, back));
  CHECK(std::memcmp(back.game.board, state.game.board, kSquares) == 0);
  CHECK(back.game.hand[kBlack][kBishop] == 1);
  CHECK(back.game.turn == state.game.turn && back.game.ply == state.game.ply);
  CHECK(back.game.lastTo == state.game.lastTo && back.game.lastFrom == state.game.lastFrom);
  CHECK(back.level == Level::Hard && back.human == kWhite && back.twoPlayers);
  CHECK(back.history.count == state.history.count);
  for (size_t n = 0; n < kSaveBytes; ++n) {
    uint8_t damaged[kSaveBytes];
    std::memcpy(damaged, bytes, kSaveBytes);
    damaged[n] ^= 0x04;
    State ignored;
    CHECK(!decode(damaged, ignored));
  }
  // A board missing a piece is refused even with a good checksum.
  State missing = state;
  missing.game.board[sq(8, 0)] = 0;
  encode(missing, bytes);
  State ignored;
  CHECK(!decode(bytes, ignored));
}

void testTheComputerPlaysOnlyLegalMoves() {
  uint32_t dice = 0x5EED5EEDu;
  for (const Level level : {Level::Easy, Level::Normal}) {
    Game game;
    start(game);
    for (int ply = 0; ply < 60 && !over(game); ++ply) {
      const Choice choice = chooseMove(game, level, dice, gBuffers);
      CHECK(choice.found);
      CHECK(listed(game, choice.move));
      CHECK(play(game, choice.move));
    }
  }
}

void testTheComputerTakesAFreeRookAndMatesInOne() {
  uint32_t dice = 7;
  Game game;
  bare(game);
  game.board[sq(4, 4)] = makeCell(kRook, kWhite);
  game.board[sq(5, 3)] = makeCell(kSilver, kBlack);  // silver takes diagonally forward
  // Black is in check from the rook on the file; taking it answers the check.
  const Choice take = searchMove(game, 2, 0, dice, gBuffers);
  CHECK(take.found && take.move.from == sq(5, 3) && take.move.to == sq(4, 4));

  // Mate in one with a gold drop, as in testCheckmateEndsTheGame.
  bare(game, sq(8, 4), sq(0, 0));
  game.board[sq(2, 0)] = makeCell(kPawn, kBlack);
  game.board[sq(2, 2)] = makeCell(kSilver, kBlack);
  game.hand[kBlack][kGold] = 1;
  for (const Level level : {Level::Normal, Level::Hard}) {
    const Choice mate = chooseMove(game, level, dice, gBuffers);
    Game after = game;
    CHECK(mate.found && play(after, mate.move));
    CHECK(after.outcome == Outcome::BlackWins);
  }
}

void testASeededGameReplays() {
  for (const Level level : {Level::Easy, Level::Normal}) {
    uint32_t a = 99;
    uint32_t b = 99;
    Game one;
    Game two;
    start(one);
    start(two);
    for (int ply = 0; ply < 30 && !over(one); ++ply) {
      const Choice x = chooseMove(one, level, a, gBuffers);
      const Choice y = chooseMove(two, level, b, gBuffers);
      CHECK(sameMove(x.move, y.move));
      play(one, x.move);
      play(two, y.move);
    }
  }
}

// Who is ahead when a game stops: the winner, or else material.
int verdict(const Game& game, const uint8_t side) {
  if (game.outcome == Outcome::BlackWins) return side == kBlack ? 1 : -1;
  if (game.outcome == Outcome::WhiteWins) return side == kWhite ? 1 : -1;
  const int score = evaluate(game, side);
  return score > 300 ? 1 : (score < -300 ? -1 : 0);
}

int match(const Level strong, const Level weak, const int games, const int plies) {
  uint32_t dice = 0xABCD1234u;
  int wins = 0;
  for (int i = 0; i < games; ++i) {
    const uint8_t strongSide = (i % 2) == 0 ? kBlack : kWhite;
    Game game;
    start(game);
    History history;
    remember(history, game);
    for (int ply = 0; ply < plies && !over(game); ++ply) {
      const Choice c = chooseMove(game, game.turn == strongSide ? strong : weak, dice, gBuffers);
      if (!c.found) break;
      play(game, history, c.move);
    }
    wins += verdict(game, strongSide) > 0 ? 1 : 0;
  }
  return wins;
}

void testTheLevelsAreOrdered() {
  const int normalOverEasy = match(Level::Normal, Level::Easy, 6, 160);
  std::printf("  NORMAL ahead of EASY in %d of 6\n", normalOverEasy);
  CHECK(normalOverEasy >= 5);
  const int hardOverNormal = match(Level::Hard, Level::Normal, 4, 120);
  std::printf("  HARD ahead of NORMAL in %d of 4\n", hardOverNormal);
  CHECK(hardOverNormal >= 3);
}

void testHardStaysInsideItsBudget() {
  uint32_t dice = 3;
  Game game;
  start(game);
  const Choice c = chooseMove(game, Level::Hard, dice, gBuffers);
  CHECK(c.found);
  CHECK(c.nodes <= 12000);
  CHECK(c.depth >= 2);
  std::printf("  HARD from the opening: depth %d, %u nodes\n", c.depth, static_cast<unsigned>(c.nodes));
}

}  // namespace

int main() {
  testTheOpeningPosition();
  testPerftFromTheOpening();
  testACaptureGoesToTheHandUnpromoted();
  testPromotionIsOfferedAndSometimesForced();
  testTheDropRules();
  testAPawnDropMayCheckButNotMate();
  testCheckMustBeAnswered();
  testCheckmateEndsTheGame();
  testIllegalMovesAreRefused();
  testFourfoldRepetitionIsADraw();
  testTheSaveRoundTripsAndRefusesDamage();
  testTheComputerPlaysOnlyLegalMoves();
  testTheComputerTakesAFreeRookAndMatesInOne();
  testASeededGameReplays();
  testHardStaysInsideItsBudget();
  testTheLevelsAreOrdered();
  std::printf("%d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
