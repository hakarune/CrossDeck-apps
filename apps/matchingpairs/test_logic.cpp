// Host test for the Matching Pairs rules, from CrossRetro's host-tests/kids.
// GPL-3.0-or-later.
#include <cstdio>

#include "logic.h"

static int failures = 0;

#define CHECK(cond)                                               \
  do {                                                            \
    if (!(cond)) {                                                \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      ++failures;                                                 \
    }                                                             \
  } while (0)

static void testMemoryDeal() {
  kids::Rng rng;
  rng.seed(7);
  const int expected[3] = {12, 16, 30};
  for (int l = 0; l < 3; ++l) {
    memory::Game game;
    memory::deal(game, static_cast<kids::Level>(l), rng);
    CHECK(game.count == expected[l]);
    CHECK(game.count == game.columns * game.rows);
    CHECK(game.count % 2 == 0 && game.count <= memory::kMaxCards);
    int seen[64] = {};
    for (int i = 0; i < game.count; ++i) ++seen[game.face[i]];
    for (int p = 0; p < 64; ++p) CHECK(seen[p] == 0 || seen[p] == 2);
    CHECK(memory::plausible(game));
    CHECK(!memory::over(game));
    CHECK(memory::remaining(game) == game.count);
  }
  memory::Game undealt;
  CHECK(!memory::over(undealt));
  CHECK(memory::plausible(undealt));
}

static void testMemoryTurns() {
  kids::Rng rng;
  rng.seed(11);
  memory::Game game;
  memory::deal(game, kids::Level::Easy, rng);
  // Find a pair and a non-pair.
  int a = 0;
  int b = -1;
  int c = -1;
  for (int i = 1; i < game.count; ++i) {
    if (game.face[i] == game.face[a] && b < 0) b = i;
    if (game.face[i] != game.face[a] && c < 0) c = i;
  }
  CHECK(b >= 0 && c >= 0);
  CHECK(!memory::canFlip(game, -1));
  CHECK(!memory::canFlip(game, game.count));
  CHECK(memory::flip(game, a) == memory::Flip::First);
  CHECK(memory::isUp(game, a));
  CHECK(memory::flip(game, a) == memory::Flip::Refused);
  CHECK(memory::flip(game, c) == memory::Flip::Miss);
  CHECK(game.turn == 1);
  CHECK(memory::isPeek(game, a) && memory::isPeek(game, c));
  CHECK(memory::flip(game, a) == memory::Flip::First);
  CHECK(!memory::isPeek(game, c));
  CHECK(memory::flip(game, b) == memory::Flip::Match);
  CHECK(game.turn == 1);
  CHECK(game.pairs[1] == 1);
  CHECK(memory::flip(game, a) == memory::Flip::Refused);
  CHECK(game.taken[a] == 2 && game.taken[b] == 2);
  CHECK(memory::remaining(game) == game.count - 2);

  memory::Game corrupt = game;
  corrupt.face[0] = 200;
  CHECK(!memory::plausible(corrupt));
  corrupt = game;
  corrupt.up[0] = 40;
  CHECK(!memory::plausible(corrupt));
  corrupt = game;
  corrupt.count = 0;
  CHECK(!memory::plausible(corrupt));

  // A solo game keeps the turn after a miss.
  memory::Game solo;
  memory::deal(solo, kids::Level::Easy, rng, true);
  int sa = 0;
  int sc = -1;
  for (int i = 1; i < solo.count; ++i) {
    if (solo.face[i] != solo.face[sa]) {
      sc = i;
      break;
    }
  }
  CHECK(sc >= 0);
  CHECK(memory::flip(solo, sa) == memory::Flip::First);
  CHECK(memory::flip(solo, sc) == memory::Flip::Miss);
  CHECK(solo.turn == 0);
}

static void testMemoryFinish() {
  kids::Rng rng;
  rng.seed(17);
  memory::Game game;
  memory::deal(game, kids::Level::Easy, rng);
  int guard = 0;
  while (!memory::over(game) && guard++ < 100) {
    int first = -1;
    int match = -1;
    for (int i = 0; i < game.count; ++i) {
      if (!memory::canFlip(game, i)) continue;
      if (first < 0) {
        first = i;
      } else if (game.face[i] == game.face[first]) {
        match = i;
        break;
      }
    }
    CHECK(first >= 0 && match >= 0);
    CHECK(memory::flip(game, first) == memory::Flip::First);
    CHECK(memory::flip(game, match) == memory::Flip::Match);
    CHECK(memory::plausible(game));
  }
  CHECK(memory::over(game));
  CHECK(game.pairs[0] + game.pairs[1] == 6);
  CHECK(memory::winner(game) == 0);
}

// Two brains play; returns seat 1's share of games won, in per cent.
static int memoryBrainWins(const kids::Level first, const kids::Level second, const int games) {
  kids::Rng rng;
  rng.seed(1234);
  int won = 0;
  for (int g = 0; g < games; ++g) {
    memory::Game game;
    memory::deal(game, kids::Level::Normal, rng);
    memory::Brain brains[2];
    const kids::Level levels[2] = {first, second};
    int guard = 0;
    while (!memory::over(game) && guard++ < 2000) {
      const int seat = game.turn;
      const int at = brains[seat].choose(game, rng);
      if (memory::flip(game, at) == memory::Flip::Refused) break;
      for (int s = 0; s < 2; ++s) brains[s].see(game, at, levels[s], rng);
    }
    CHECK(memory::over(game));
    if (memory::winner(game) == 1) ++won;
  }
  return won * 100 / games;
}

static void testMemoryLevels() {
  // Against the same NORMAL child, a stronger device wins more.
  const int easy = memoryBrainWins(kids::Level::Normal, kids::Level::Easy, 400);
  const int normal = memoryBrainWins(kids::Level::Normal, kids::Level::Normal, 400);
  const int hard = memoryBrainWins(kids::Level::Normal, kids::Level::Hard, 400);
  CHECK(easy + 10 < normal);
  CHECK(normal + 10 < hard);
}

int main() {
  testMemoryDeal();
  testMemoryTurns();
  testMemoryFinish();
  testMemoryLevels();
  if (failures != 0) {
    std::printf("matchingpairs: %d failures\n", failures);
    return 1;
  }
  std::printf("matchingpairs logic: ok\n");
  return 0;
}
