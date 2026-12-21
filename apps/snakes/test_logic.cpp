// Host test for Snakes and Ladders' rules, from CrossRetro's host-tests/kids.
// GPL-3.0-or-later.
#include <cstdio>
#include <cstring>

#include "logic.h"

static int failures = 0;

#define CHECK(cond)                                               \
  do {                                                            \
    if (!(cond)) {                                                \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      ++failures;                                                 \
    }                                                             \
  } while (0)

static void testSnakes() {
  const kids::Level levels[3] = {kids::Level::Easy, kids::Level::Normal, kids::Level::Hard};
  for (const kids::Level level : levels) {
    const int side = snakes::sideFor(level);
    int count = 0;
    const snakes::Jump* jumps = snakes::jumps(side, count);
    bool from[101] = {};
    for (int i = 0; i < count; ++i) {
      CHECK(jumps[i].from > 1 && jumps[i].from < side * side);
      CHECK(jumps[i].to >= 1 && jumps[i].to < side * side);
      CHECK(!from[jumps[i].from]);
      from[jumps[i].from] = true;
    }
    // No jump lands on another jump's start.
    for (int i = 0; i < count; ++i) CHECK(!from[jumps[i].to]);
  }
  kids::Rng rng;
  rng.seed(11);
  long rolls = 0;
  int faces[7] = {};
  for (int g = 0; g < 300; ++g) {
    snakes::Game game;
    snakes::deal(game, levels[g % 3], rng);
    int guard = 0;
    while (!snakes::over(game) && guard++ < 2000) {
      CHECK(snakes::roll(game));
      ++rolls;
      ++faces[game.lastRoll];
      CHECK(snakes::plausible(game));
    }
    CHECK(snakes::over(game));
    CHECK(game.at[game.won] == snakes::squares(game));
    // A copy rolls the same: both devices agree.
    snakes::Game a;
    snakes::deal(a, kids::Level::Normal, rng);
    snakes::Game b = a;
    for (int i = 0; i < 10; ++i) {
      snakes::roll(a);
      snakes::roll(b);
    }
    CHECK(std::memcmp(&a, &b, sizeof(a)) == 0);
  }
  for (int f = 1; f <= 6; ++f) CHECK(faces[f] * 6 > rolls * 8 / 10 && faces[f] * 6 < rolls * 12 / 10);
}

int main() {
  testSnakes();
  if (failures != 0) {
    std::printf("snakes: %d failures\n", failures);
    return 1;
  }
  std::printf("snakes logic: ok\n");
  return 0;
}
