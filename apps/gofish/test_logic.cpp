// Host test for Go Fish's rules, from CrossRetro's host-tests/kids.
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

// Two brains play Go Fish; returns seat 1's share of games won, in per cent.
static int goFishBrainWins(const kids::Level first, const kids::Level second, const int games) {
  kids::Rng rng;
  rng.seed(99);
  int won = 0;
  for (int g = 0; g < games; ++g) {
    gofish::Game game;
    gofish::deal(game, rng);
    CHECK(gofish::plausible(game));
    gofish::Brain brains[2];
    const kids::Level levels[2] = {first, second};
    int guard = 0;
    while (!gofish::over(game) && guard++ < 500) {
      const int seat = game.turn;
      const int rank = brains[seat].choose(game, seat, levels[seat], rng);
      if (rank < 0 || !gofish::ask(game, rank)) {
        CHECK(gofish::handSize(game, seat) == 0);
        break;
      }
      for (int s = 0; s < 2; ++s) brains[s].watch(game, s, levels[s], rng);
      CHECK(gofish::plausible(game));
    }
    CHECK(gofish::over(game));
    CHECK(game.pairs[0] + game.pairs[1] == gofish::kRanks * 2);
    if (gofish::winner(game) == 1) ++won;
  }
  return won * 100 / games;
}

int main() {
  const int easy = goFishBrainWins(kids::Level::Normal, kids::Level::Easy, 2000);
  const int hard = goFishBrainWins(kids::Level::Normal, kids::Level::Hard, 2000);
  std::printf("go fish: the device wins %d%% (easy) / %d%% (hard) against a middling player\n", easy, hard);
  // Go Fish is mostly luck: memory is worth a few games in a hundred.
  CHECK(easy + 2 < hard);
  if (failures != 0) {
    std::printf("gofish: %d failures\n", failures);
    return 1;
  }
  std::printf("gofish logic: ok\n");
  return 0;
}
