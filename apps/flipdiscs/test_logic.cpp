// Flip Discs's rules, the device's three levels and the save codec. Whole random
// games check that no level ever plays an illegal square and that every game
// ends with the board accounted for.

#include <cstdio>
#include <cstring>

#include "logic.h"

using namespace flipdiscs;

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

int popcount(uint64_t mask) {
  int n = 0;
  while (mask) {
    mask &= mask - 1;
    ++n;
  }
  return n;
}

void testTheOpeningHasFourMovesForBlack() {
  Game g;
  start(g);
  CHECK(g.turn == kBlack);
  CHECK(discs(g, kBlack) == 2 && discs(g, kWhite) == 2);
  const uint64_t moves = legalMoves(g);
  CHECK(popcount(moves) == 4);
  // d3, c4, f5, e6 in reading-order squares.
  CHECK((moves >> 19) & 1u);
  CHECK((moves >> 26) & 1u);
  CHECK((moves >> 37) & 1u);
  CHECK((moves >> 44) & 1u);
}

void testAMoveFlipsWhatItTraps() {
  Game g;
  start(g);
  CHECK(flips(g, 19, kBlack) == 1);
  CHECK(play(g, 19));
  CHECK(g.board[19] == kBlack && g.board[27] == kBlack);
  CHECK(discs(g, kBlack) == 4 && discs(g, kWhite) == 1);
  CHECK(g.turn == kWhite);
  CHECK(g.lastSquare == 19);
  // An occupied or non-trapping square is refused and changes nothing.
  const Game before = g;
  CHECK(!play(g, 19));
  CHECK(!play(g, 0));
  CHECK(std::memcmp(before.board, g.board, kSquares) == 0 && g.turn == before.turn);
}

void testTheGameEndsWhenNeitherSideCanMove() {
  // Black takes the last white disc, so neither side has a move left.
  Game g;
  std::memset(g.board, kBlack, sizeof(g.board));
  g.board[0] = kEmpty;
  g.board[1] = kWhite;
  g.board[63] = kEmpty;
  g.turn = kBlack;
  CHECK(play(g, 0));
  // White has no disc left, so neither side can move: the game is over.
  CHECK(g.over);
  CHECK(discs(g, kWhite) == 0);
  CHECK(legalMoves(g) == 0);
}

void testEveryLevelPlaysOnlyLegalSquaresToTheEnd() {
  const Level levels[] = {Level::Easy, Level::Normal, Level::Hard};
  for (const Level black : levels) {
    for (const Level white : levels) {
      Game g;
      start(g);
      int guard = 0;
      while (!g.over && guard++ < 70) {
        const int square = chooseMove(g, g.turn == kBlack ? black : white);
        CHECK(square != kNoSquare);
        CHECK(flips(g, square, g.turn) > 0);
        CHECK(play(g, square));
      }
      CHECK(g.over);
      CHECK(chooseMove(g, Level::Hard) == kNoSquare);
      CHECK(!hasMove(g, kBlack) && !hasMove(g, kWhite));
    }
  }
}

void testRandomGamesStayConsistent() {
  uint32_t pick = 12345;
  for (int game = 0; game < 400; ++game) {
    Game g;
    start(g);
    while (!g.over) {
      const uint64_t moves = legalMoves(g);
      CHECK(moves != 0);
      pick = pick * 1103515245u + 12345u;
      int nth = static_cast<int>((pick >> 16) % popcount(moves));
      int square = 0;
      for (; square < kSquares; ++square) {
        if (((moves >> square) & 1u) && nth-- == 0) break;
      }
      const int before = discs(g, kBlack) + discs(g, kWhite);
      CHECK(play(g, square));
      CHECK(discs(g, kBlack) + discs(g, kWhite) == before + 1);
      // The side to move always has a move unless the game is over.
      CHECK(g.over || hasMove(g, g.turn));
      State s;
      s.game = g;
      s.level = static_cast<Level>(game % 3);
      s.human = game % 2 ? kWhite : kBlack;
      s.nextHuman = game % 3 ? kWhite : kBlack;
      uint8_t bytes[kSaveBytes];
      encode(s, bytes);
      State back;
      CHECK(decode(bytes, back));
      CHECK(std::memcmp(back.game.board, g.board, kSquares) == 0);
      CHECK(back.game.turn == g.turn && back.game.over == g.over && back.game.passed == g.passed);
      CHECK(back.game.lastSquare == g.lastSquare && back.level == s.level && back.human == s.human &&
            back.nextHuman == s.nextHuman);
    }
  }
}

void testNormalTakesACornerWhenOffered() {
  // Black can take a1 (square 0) through b2; Normal and Hard must.
  Game g;
  start(g);
  std::memset(g.board, kEmpty, sizeof(g.board));
  g.board[9] = kWhite;
  g.board[18] = kBlack;
  g.board[20] = kWhite;
  g.board[21] = kBlack;
  g.turn = kBlack;
  CHECK(flips(g, 0, kBlack) == 1);
  CHECK(chooseMove(g, Level::Normal) == 0);
  CHECK(chooseMove(g, Level::Hard) == 0);
}

void testTheCodecRefusesDamageAndNonsense() {
  State s;
  start(s.game);
  uint8_t bytes[kSaveBytes];
  encode(s, bytes);
  State back;
  CHECK(decode(bytes, back));
  for (size_t n = 0; n < kSaveBytes; ++n) {
    uint8_t damaged[kSaveBytes];
    std::memcpy(damaged, bytes, kSaveBytes);
    damaged[n] ^= 0x04;
    CHECK(!decode(damaged, back));
  }
  // A board with the side to move stuck is a position play cannot reach.
  State stuck;
  std::memset(stuck.game.board, kBlack, sizeof(stuck.game.board));
  stuck.game.board[0] = kEmpty;
  stuck.game.turn = kBlack;
  encode(stuck, bytes);
  CHECK(!decode(bytes, back));
}

// FORK CHANGE (CrossRetro): pass and play survives a save, and EASY is easy.
void testATwoPlayerGameSurvivesASave() {
  State s;
  start(s.game);
  s.twoPlayers = true;
  uint8_t bytes[kSaveBytes];
  encode(s, bytes);
  State back;
  CHECK(decode(bytes, back));
  CHECK(back.twoPlayers);
  s.twoPlayers = false;
  encode(s, bytes);
  CHECK(decode(bytes, back));
  CHECK(!back.twoPlayers);
}

void testEasyLosesToNormalNearlyEveryGame() {
  // EASY plays a different square in different positions, so games differ
  // once the openings do. NORMAL is deterministic, so vary who opens and
  // start a few games from a random first move.
  int normalWins = 0;
  int games = 0;
  for (int first = 0; first < kSquares; ++first) {
    for (int easyIsBlack = 0; easyIsBlack < 2; ++easyIsBlack) {
      Game g;
      start(g);
      if (flips(g, first, g.turn) == 0) continue;
      play(g, first);
      for (int ply = 0; ply < 80 && !g.over; ++ply) {
        const bool easyMoves = (g.turn == kBlack) == (easyIsBlack == 1);
        const int square = chooseMove(g, easyMoves ? Level::Easy : Level::Normal);
        CHECK(square != kNoSquare && flips(g, square, g.turn) > 0);
        play(g, square);
      }
      CHECK(g.over);
      const uint8_t normal = easyIsBlack == 1 ? kWhite : kBlack;
      normalWins += discs(g, normal) > discs(g, other(normal)) ? 1 : 0;
      ++games;
    }
  }
  std::printf("  NORMAL beat EASY %d of %d\n", normalWins, games);
  CHECK(normalWins * 10 >= games * 8);
}

}  // namespace

int main() {
  testTheOpeningHasFourMovesForBlack();
  testAMoveFlipsWhatItTraps();
  testTheGameEndsWhenNeitherSideCanMove();
  testEveryLevelPlaysOnlyLegalSquaresToTheEnd();
  testRandomGamesStayConsistent();
  testNormalTakesACornerWhenOffered();
  testTheCodecRefusesDamageAndNonsense();
  testATwoPlayerGameSurvivesASave();
  testEasyLosesToNormalNearlyEveryGame();
  std::printf("%d checks, %d failed\n", checks, failures);
  if (failures != 0) return 1;
  std::printf("flipdiscs logic: ok\n");
  return 0;
}
