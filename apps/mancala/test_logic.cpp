// FORK CHANGE (CrossRetro): Mancala's rules and computer player, on a laptop.

#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <utility>

#include "MancalaBrain.h"
#include "MancalaCore.h"

using namespace mancala;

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

int total(const Game& game) {
  int n = 0;
  for (int h = 0; h < kHoles; ++h) n += game.holes[h];
  return n;
}

// An empty board with the given seeds, side 0 to move. Seeds left over go to
// the stores so the total stays 48 and the game is plausible.
void board(Game& game, std::initializer_list<std::pair<int, int>> seeds) {
  game = Game{};
  int placed = 0;
  for (const auto& s : seeds) {
    game.holes[s.first] = static_cast<uint8_t>(s.second);
    placed += s.second;
  }
  const int rest = kTotalSeeds - placed;
  game.holes[storeOf(0)] = static_cast<uint8_t>(game.holes[storeOf(0)] + rest / 2);
  game.holes[storeOf(1)] = static_cast<uint8_t>(game.holes[storeOf(1)] + rest - rest / 2);
}

void testTheStart() {
  Game game;
  start(game);
  CHECK(total(game) == kTotalSeeds);
  CHECK(total(game) == 48);
  for (uint8_t side = 0; side < 2; ++side) {
    for (int i = 0; i < kPits; ++i) CHECK(game.holes[pitOf(side, i)] == 4);
    CHECK(game.holes[storeOf(side)] == 0);
  }
  CHECK(game.turn == 0);
  CHECK(!over(game));
  CHECK(plausible(game));
  uint8_t moves[kPits];
  CHECK(legalMoves(game, moves) == 6);
  // Nearest the store first.
  CHECK(moves[0] == 5 && moves[5] == 0);
}

void testTheNumbering() {
  CHECK(storeOf(0) == 6 && storeOf(1) == 13);
  CHECK(pitOf(1, 0) == 7 && pitOf(1, 5) == 12);
  CHECK(across(0) == 12 && across(5) == 7 && across(7) == 5 && across(12) == 0);
  CHECK(isStore(6) && isStore(13) && !isStore(5) && !isStore(7));
  CHECK(sideOf(0) == 0 && sideOf(6) == 0 && sideOf(7) == 1 && sideOf(13) == 1);
}

void testSowingAndTheExtraTurn() {
  Game game;
  start(game);
  // Pit 2's four seeds land in 3, 4, 5 and the store: another go.
  CHECK(play(game, 2));
  CHECK(game.holes[2] == 0 && game.holes[3] == 5 && game.holes[4] == 5 && game.holes[5] == 5);
  CHECK(game.holes[storeOf(0)] == 1);
  CHECK(game.turn == 0);
  CHECK(game.lastEvent == Event::Again);
  CHECK(game.lastHole == storeOf(0));
  CHECK(game.lastMover == 0);
  CHECK(game.moves == 1);
  // Pit 0's four end in pit 4: no store, no capture, the turn passes.
  CHECK(play(game, 0));
  CHECK(game.lastHole == 4);
  CHECK(game.lastEvent == Event::None);
  CHECK(game.turn == 1);
  CHECK(total(game) == 48);
  CHECK(plausible(game));
}

void testIllegalMovesChangeNothing() {
  Game game;
  start(game);
  const Game before = game;
  CHECK(!play(game, 7));   // the other side's pit
  CHECK(!play(game, 6));   // a store
  CHECK(!play(game, -1));  // off the board
  CHECK(!play(game, 14));  // off the board
  game.holes[3] = 0;
  game.holes[storeOf(0)] = 4;
  const Game emptied = game;
  CHECK(!play(game, 3));  // an empty pit
  CHECK(std::memcmp(&game, &emptied, sizeof(Game)) == 0);
  CHECK(before.holes[3] == 4);
}

void testTheOtherStoreIsSkipped() {
  Game game;
  board(game, {{5, 10}, {8, 1}});
  const int theirStore = game.holes[storeOf(1)];
  // Ten seeds from pit 5: the store, pits 7 to 12, past their store, then 0, 1, 2.
  CHECK(play(game, 5));
  CHECK(game.holes[storeOf(1)] == theirStore);
  CHECK(game.lastHole == 2);
  CHECK(game.holes[0] == 1 && game.holes[1] == 1);
  CHECK(game.holes[8] == 2);
  // Pit 2 was empty and 10 across just got a seed: that is a capture of two.
  CHECK(game.lastEvent == Event::Capture && game.lastTaken == 2);
  CHECK(game.holes[2] == 0 && game.holes[10] == 0);
  CHECK(total(game) == 48);
}

void testALoneSeedInAnEmptyPitCaptures() {
  Game game;
  // Pit 1's two land in 2 and 3; 3 was empty.
  board(game, {{1, 2}, {9, 6}, {10, 1}});
  const int before = game.holes[storeOf(0)];
  CHECK(play(game, 1));
  // Pit 3 is across from 9: 6 + 1 go to the store.
  CHECK(game.lastEvent == Event::Capture);
  CHECK(game.lastTaken == 7);
  CHECK(game.holes[3] == 0 && game.holes[9] == 0);
  CHECK(game.holes[storeOf(0)] == before + 7);
  CHECK(game.turn == 1);
  CHECK(total(game) == 48);
}

void testNoCaptureFromAnEmptyPitAcross() {
  Game game;
  board(game, {{1, 2}, {10, 3}});
  // Pit 3 is empty and so is 9 across: the seed just stays.
  CHECK(play(game, 1));
  CHECK(game.lastEvent == Event::None);
  CHECK(game.holes[3] == 1);
}

void testNoCaptureOnTheOtherSide() {
  Game game;
  board(game, {{5, 3}, {3, 1}, {12, 2}});
  // Pit 5's three: the store, 7 and 8. 8 was empty but is not ours.
  CHECK(play(game, 5));
  CHECK(game.lastHole == 8);
  CHECK(game.lastEvent == Event::None);
  CHECK(game.holes[8] == 1);
}

void testAnEmptySideEndsItAndTheRestGoHome() {
  Game game;
  board(game, {{5, 1}, {7, 3}, {12, 2}});
  game.holes[storeOf(0)] = 20;
  game.holes[storeOf(1)] = 22;
  // Side 0's last seed goes to its store; its side is empty, so side 1 keeps
  // its five.
  CHECK(play(game, 5));
  CHECK(over(game));
  CHECK(game.holes[storeOf(0)] == 21);
  CHECK(game.holes[storeOf(1)] == 27);
  CHECK(game.outcome == Outcome::Side1Wins);
  CHECK(seedsOnSide(game, 0) == 0 && seedsOnSide(game, 1) == 0);
  CHECK(plausible(game));
  uint8_t moves[kPits];
  CHECK(legalMoves(game, moves) == 0);
  CHECK(!play(game, 7));

  board(game, {{5, 1}, {7, 1}});
  game.holes[storeOf(0)] = 23;
  game.holes[storeOf(1)] = 23;
  CHECK(play(game, 5));
  CHECK(game.outcome == Outcome::Draw);
  CHECK(game.holes[storeOf(0)] == 24 && game.holes[storeOf(1)] == 24);
}

void testPlausibleRefusesTheImpossible() {
  Game game;
  start(game);
  CHECK(plausible(game));
  Game bad = game;
  bad.holes[0] = 5;  // 49 seeds
  CHECK(!plausible(bad));
  bad = game;
  bad.turn = 2;
  CHECK(!plausible(bad));
  bad = game;
  bad.outcome = Outcome::Side0Wins;  // over with seeds on both sides
  CHECK(!plausible(bad));
  bad = game;
  bad.lastHole = 20;
  CHECK(!plausible(bad));
}

void testTheSaveRoundTrips() {
  State state;
  start(state.game);
  play(state.game, 2);
  play(state.game, 0);
  state.twoPlayers = true;
  state.human = 1;
  state.nextHuman = 1;
  state.level = Level::Hard;
  uint8_t bytes[kSaveBytes];
  encode(state, bytes);
  State back;
  CHECK(decode(bytes, back));
  CHECK(std::memcmp(back.game.holes, state.game.holes, kHoles) == 0);
  CHECK(back.game.turn == state.game.turn);
  CHECK(back.game.moves == 2);
  CHECK(back.game.lastHole == state.game.lastHole);
  CHECK(back.game.lastEvent == state.game.lastEvent);
  CHECK(back.twoPlayers && back.human == 1 && back.nextHuman == 1 && back.level == Level::Hard);
  CHECK(inProgress(back));

  // Every byte flipped, one at a time, either decodes to something plausible or
  // is refused and leaves the state alone.
  for (size_t i = 0; i < kSaveBytes; ++i) {
    uint8_t broken[kSaveBytes];
    std::memcpy(broken, bytes, kSaveBytes);
    broken[i] ^= 0x5A;
    State out;
    out.level = Level::Easy;
    if (decode(broken, out)) {
      CHECK(plausible(out.game));
    } else {
      CHECK(out.level == Level::Easy);
    }
  }
  uint8_t wrong[kSaveBytes];
  std::memcpy(wrong, bytes, kSaveBytes);
  wrong[3] = kSaveVersion + 1;
  State out;
  CHECK(!decode(wrong, out));
  std::memcpy(wrong, bytes, kSaveBytes);
  wrong[4] = static_cast<uint8_t>(wrong[4] + 1);  // a seed from nowhere
  CHECK(!decode(wrong, out));
}

// Thousands of random games: the seeds are never lost or made, every state is
// plausible, and every game ends.
void testRandomGamesKeepTheirSeeds() {
  uint32_t dice = 12345;
  int ended = 0;
  int extraTurns = 0;
  int captures = 0;
  for (int g = 0; g < 3000; ++g) {
    Game game;
    start(game);
    int steps = 0;
    while (!over(game) && steps < 400) {
      uint8_t moves[kPits];
      const int n = legalMoves(game, moves);
      CHECK(n > 0);
      if (n == 0) break;
      CHECK(play(game, moves[brain::nextRandom(dice) % static_cast<uint32_t>(n)]));
      if (game.lastEvent == Event::Again) ++extraTurns;
      if (game.lastEvent == Event::Capture) ++captures;
      if (total(game) != 48 || !plausible(game)) {
        CHECK(total(game) == 48);
        CHECK(plausible(game));
        break;
      }
      ++steps;
    }
    if (over(game)) ++ended;
  }
  CHECK(ended == 3000);
  CHECK(extraTurns > 1000);
  CHECK(captures > 1000);
}

int playOut(const Level side0, const Level side1, uint32_t seed) {
  Game game;
  start(game);
  uint32_t dice = seed;
  while (!over(game)) {
    const Choice c = chooseMove(game, game.turn == 0 ? side0 : side1, dice);
    if (!c.found || !legal(game, c.pit)) return -99;
    play(game, c.pit);
  }
  return game.holes[storeOf(0)] - game.holes[storeOf(1)];
}

// Each level beats the one below it, from either seat, nearly always.
int winsFor(const Level strong, const Level weak, const int games) {
  int wins = 0;
  for (int g = 0; g < games; ++g) {
    const uint32_t seed = 1000u + static_cast<uint32_t>(g) * 7919u;
    const bool strongFirst = g % 2 == 0;
    const int diff = strongFirst ? playOut(strong, weak, seed) : -playOut(weak, strong, seed);
    CHECK(diff != 99 && diff != -99);
    if (diff > 0) ++wins;
  }
  return wins;
}

void testTheLevelsAreInOrder() {
  const int normalOverEasy = winsFor(Level::Normal, Level::Easy, 40);
  const int hardOverNormal = winsFor(Level::Hard, Level::Normal, 20);
  const int hardOverEasy = winsFor(Level::Hard, Level::Easy, 20);
  std::printf("NORMAL beat EASY %d/40, HARD beat NORMAL %d/20, HARD beat EASY %d/20\n", normalOverEasy, hardOverNormal,
              hardOverEasy);
  CHECK(normalOverEasy >= 30);
  CHECK(hardOverNormal >= 15);
  CHECK(hardOverEasy >= 19);
}

void testTheDeviceAlwaysPicksALegalPit() {
  uint32_t dice = 99;
  for (int g = 0; g < 200; ++g) {
    Game game;
    start(game);
    while (!over(game)) {
      for (const Level level : {Level::Easy, Level::Normal, Level::Hard}) {
        if (g % 10 != 0 && level == Level::Hard) continue;  // HARD is the slow one
        const Choice c = chooseMove(game, level, dice);
        CHECK(c.found && legal(game, c.pit));
        if (level == Level::Hard) CHECK(c.nodes <= brain::kHardBudget + kPits * brain::kHardMaxDepth);
      }
      uint8_t moves[kPits];
      const int n = legalMoves(game, moves);
      play(game, moves[brain::nextRandom(dice) % static_cast<uint32_t>(n)]);
    }
    const Choice none = chooseMove(game, Level::Hard, dice);
    CHECK(!none.found);
  }
}

void testHardTakesTheFreeMoveAndTheCapture() {
  uint32_t dice = 7;
  // From the start, pit 2 ends in the store: HARD, seeing deeper, still takes
  // a move that keeps the turn.
  Game game;
  start(game);
  const Choice first = chooseMove(game, Level::Hard, dice);
  CHECK(first.found);
  CHECK(first.depth >= 6);

  // A capture of ten is on the board and nothing else matters much.
  board(game, {{1, 2}, {9, 10}, {12, 1}, {7, 1}});
  const Choice take = chooseMove(game, Level::Hard, dice);
  CHECK(take.pit == 1);
  const Choice normal = chooseMove(game, Level::Normal, dice);
  CHECK(normal.pit == 1);
}

}  // namespace

int main() {
  testTheStart();
  testTheNumbering();
  testSowingAndTheExtraTurn();
  testIllegalMovesChangeNothing();
  testTheOtherStoreIsSkipped();
  testALoneSeedInAnEmptyPitCaptures();
  testNoCaptureFromAnEmptyPitAcross();
  testNoCaptureOnTheOtherSide();
  testAnEmptySideEndsItAndTheRestGoHome();
  testPlausibleRefusesTheImpossible();
  testTheSaveRoundTrips();
  testRandomGamesKeepTheirSeeds();
  testTheDeviceAlwaysPicksALegalPit();
  testHardTakesTheFreeMoveAndTheCapture();
  testTheLevelsAreInOrder();
  if (failures != 0) {
    std::printf("mancala: %d failed of %d checks\n", failures, checks);
    return 1;
  }
  std::printf("mancala logic: ok\n");
  return 0;
}
