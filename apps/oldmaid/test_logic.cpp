// Host test for Old Maid's rules, from CrossRetro's host-tests/kids. GPL-3.0-or-later.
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

int main() {
  kids::Rng rng;
  rng.seed(7);
  const kids::Level levels[3] = {kids::Level::Easy, kids::Level::Normal, kids::Level::Hard};
  int maidWins[2] = {};
  for (int g = 0; g < 600; ++g) {
    oldmaid::Game game;
    oldmaid::deal(game, levels[g % 3], rng);
    CHECK(oldmaid::plausible(game));
    CHECK(game.pairsInDeck == oldmaid::pairsFor(levels[g % 3]));
    int guard = 0;
    while (!oldmaid::over(game) && guard++ < 400) {
      const int other = 1 - game.turn;
      CHECK(game.count[other] > 0);
      if (!oldmaid::take(game, rng.below(game.count[other]), rng)) break;
      CHECK(oldmaid::plausible(game));
    }
    CHECK(oldmaid::over(game));
    CHECK(oldmaid::cardsLeft(game) == 1);
    CHECK(oldmaid::holderOfMaid(game) >= 0);
    const int w = oldmaid::winner(game);
    CHECK(w == 0 || w == 1);
    if (w >= 0) ++maidWins[w];
  }
  // Pure luck: neither seat should win nearly every game.
  CHECK(maidWins[0] > 150 && maidWins[1] > 150);
  if (failures != 0) {
    std::printf("oldmaid: %d failures\n", failures);
    return 1;
  }
  std::printf("oldmaid logic: ok\n");
  return 0;
}
