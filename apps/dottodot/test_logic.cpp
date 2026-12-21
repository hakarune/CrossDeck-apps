// Host test for Dot to Dot's rules, from CrossRetro's host-tests/kids.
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

static int dist2(const int ax, const int ay, const int bx, const int by) {
  return (ax - bx) * (ax - bx) + (ay - by) * (ay - by);
}

int main() {
  CHECK(kidsart::bigCount() > 0);
  CHECK(dottodot::strideFor(kids::Level::Easy) == 4);
  CHECK(dottodot::strideFor(kids::Level::Normal) == 2);
  CHECK(dottodot::strideFor(kids::Level::Hard) == 1);

  const kids::Level levels[3] = {kids::Level::Easy, kids::Level::Normal, kids::Level::Hard};
  const int expect[3] = {10, 20, 40};
  for (int p = 0; p < kidsart::bigCount(); ++p) {
    for (int l = 0; l < 3; ++l) {
      dottodot::Game game;
      dottodot::start(game, levels[l], p);
      CHECK(game.picture == p);
      CHECK(game.stride == dottodot::strideFor(levels[l]));
      const int n = dottodot::dotCount(game);
      CHECK(n == expect[l]);

      int x0 = 0;
      int y0 = 0;
      int x1 = 0;
      int y1 = 0;
      dottodot::dotAt(game, 0, x0, y0);
      dottodot::dotAt(game, 1, x1, y1);
      CHECK(x0 >= 0 && x0 < kidsart::kBigSide && y0 >= 0 && y0 < kidsart::kBigSide);
      CHECK(x1 >= 0 && x1 < kidsart::kBigSide && y1 >= 0 && y1 < kidsart::kBigSide);
      // dotAt wraps round at the dot count.
      int wx = 0;
      int wy = 0;
      dottodot::dotAt(game, n, wx, wy);
      CHECK(wx == x0 && wy == y0);

      // A tap on the wrong dot does nothing.
      if (dist2(x1, y1, x0, y0) > 25) CHECK(!dottodot::tap(game, x1, y1, 4));
      // Just outside the reach fails; exactly at the reach succeeds.
      CHECK(!dottodot::tap(game, x0 + 5, y0, 4));
      CHECK(game.next == 0 && game.done == 0);
      CHECK(dottodot::tap(game, x0 + 4, y0, 4));
      CHECK(game.next == 1 && game.done == 0);

      for (int i = 1; i < n; ++i) {
        int x = 0;
        int y = 0;
        dottodot::dotAt(game, i, x, y);
        CHECK(dottodot::tap(game, x, y, 4));
        CHECK(game.next == i + 1);
      }
      CHECK(game.done == 1);
      CHECK(!dottodot::tap(game, x0, y0, 4));
    }
  }

  // A generous reach joins from anywhere, and start resets an old game.
  dottodot::Game game;
  dottodot::start(game, kids::Level::Hard, 2);
  CHECK(dottodot::tap(game, -1000, -1000, 2000));
  CHECK(game.next == 1);
  dottodot::start(game, kids::Level::Easy, 5);
  CHECK(game.picture == 5 && game.next == 0 && game.done == 0);
  CHECK(dottodot::dotCount(game) == 10);

  if (failures != 0) {
    std::printf("dottodot: %d failures\n", failures);
    return 1;
  }
  std::printf("dottodot logic: ok\n");
  return 0;
}
