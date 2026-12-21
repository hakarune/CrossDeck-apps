// Host test for Nim's rules, from CrossRetro's host-tests/kids. GPL-3.0-or-later.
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
  rng.seed(3);
  int hardWins = 0;
  int easyWins = 0;
  for (int g = 0; g < 300; ++g) {
    for (int k = 0; k < 2; ++k) {
      nim::Game game;
      nim::deal(game, k == 0 ? kids::Level::Hard : kids::Level::Easy, rng);
      CHECK(nim::nimSum(game) != 0);
      // The device moves first here, so Hard must always win.
      int guard = 0;
      while (!nim::over(game) && guard++ < 100) {
        const kids::Level who = game.turn == 0 ? (k == 0 ? kids::Level::Hard : kids::Level::Easy) : kids::Level::Normal;
        const nim::Move move = nim::choose(game, who, rng);
        CHECK(nim::take(game, move.row, move.n));
        CHECK(nim::plausible(game));
      }
      CHECK(nim::over(game));
      if (nim::winner(game) == 0) ++(k == 0 ? hardWins : easyWins);
    }
  }
  CHECK(hardWins == 300);
  CHECK(easyWins < 250);
  nim::Game game;
  nim::deal(game, kids::Level::Easy, rng);
  CHECK(!nim::take(game, 0, 0));
  CHECK(!nim::take(game, 0, game.count[0] + 1));
  CHECK(!nim::take(game, 9, 1));
  if (failures != 0) {
    std::printf("nim: %d failures\n", failures);
    return 1;
  }
  std::printf("nim logic: ok\n");
  return 0;
}
