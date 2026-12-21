// Host test for War's rules, from CrossRetro's host-tests/kids. GPL-3.0-or-later.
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
  rng.seed(5);
  const kids::Level levels[3] = {kids::Level::Easy, kids::Level::Normal, kids::Level::Hard};
  int wars = 0;
  for (int g = 0; g < 300; ++g) {
    war::Game game;
    const kids::Level level = levels[g % 3];
    war::deal(game, level, rng);
    const int cards = war::lengthFor(level).cards;
    CHECK(game.count[0] + game.count[1] == cards);
    int guard = 0;
    while (!war::over(game) && guard++ < 2000) {
      CHECK(war::flip(game));
      if (game.lastResult == static_cast<uint8_t>(war::Result::War)) ++wars;
      CHECK(war::total(game, 0) + war::total(game, 1) == cards);
      CHECK(war::plausible(game));
    }
    CHECK(war::over(game));
    CHECK(game.battles <= game.battleCap);
  }
  CHECK(wars > 0);
  CHECK(war::lengthFor(kids::Level::Easy).cards == 20);
  CHECK(war::lengthFor(kids::Level::Normal).cards == 30);
  CHECK(war::lengthFor(kids::Level::Hard).cards == 40);
  war::Game undealt;
  CHECK(!war::over(undealt));
  CHECK(war::plausible(undealt));
  CHECK(!war::flip(undealt));
  if (failures != 0) {
    std::printf("war: %d failures\n", failures);
    return 1;
  }
  std::printf("war logic: ok\n");
  return 0;
}
