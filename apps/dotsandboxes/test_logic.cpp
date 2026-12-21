// Host test for Dots and Boxes' rules, from CrossRetro's host-tests/kids.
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

// How often `second` beats `first` on the 4 by 4 board, in percent.
static int brainWins(const kids::Level first, const kids::Level second, const int games) {
  kids::Rng rng;
  rng.seed(21);
  int won = 0;
  for (int g = 0; g < games; ++g) {
    dots::Game game;
    dots::deal(game, kids::Level::Normal);
    const kids::Level levels[2] = {first, second};
    int guard = 0;
    while (!dots::over(game) && guard++ < 200) {
      const dots::Line line = dots::choose(game, levels[game.turn], rng);
      CHECK(dots::play(game, line) >= 0);
      CHECK(dots::plausible(game));
    }
    CHECK(dots::over(game));
    CHECK(game.score[0] + game.score[1] == 16);
    if (dots::winner(game) == 1) ++won;
  }
  return won * 100 / games;
}

int main() {
  dots::Game game;
  dots::deal(game, kids::Level::Easy);
  // Close the top-left box: top, left, right, then bottom.
  CHECK(dots::play(game, dots::Line{1, 0}) == 0);
  CHECK(game.turn == 1);
  CHECK(dots::play(game, dots::Line{2, 0}) == 0);
  CHECK(dots::play(game, dots::Line{2, 1}) == 0);
  CHECK(game.turn == 1);
  CHECK(dots::play(game, dots::Line{1, 3}) == 1);
  CHECK(game.turn == 1 && game.score[1] == 1);
  CHECK(dots::play(game, dots::Line{1, 3}) == -1);
  const int easy = brainWins(kids::Level::Normal, kids::Level::Easy, 200);
  const int hard = brainWins(kids::Level::Normal, kids::Level::Hard, 200);
  std::printf("dots: the device wins %d%% (easy) / %d%% (hard) against a middling player\n", easy, hard);
  CHECK(easy + 20 < hard);
  if (failures != 0) {
    std::printf("dotsandboxes: %d failures\n", failures);
    return 1;
  }
  std::printf("dotsandboxes logic: ok\n");
  return 0;
}
