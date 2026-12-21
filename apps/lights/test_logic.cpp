// Host test for Night Lights' rules, from CrossRetro's host-tests/kids.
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

// All cells are binary and fit the side's grid; the rest stay zero.
static bool plausible(const lights::Game& game) {
  if (game.side == 0) return game.made == 0;
  if (game.side < 3 || game.side > lights::kMaxSide) return false;
  const int n = game.side * game.side;
  if (game.made > n) return false;
  for (int i = 0; i < lights::kMaxSide * lights::kMaxSide; ++i) {
    if (game.on[i] > 1) return false;
    if (i >= n && game.on[i] != 0) return false;
  }
  return true;
}

// Solves the puzzle over GF(2): tapping is linear, so a press pattern exists
// exactly when the linear system does. Fills `taps` with one solution.
static bool solve(const lights::Game& game, uint32_t& taps) {
  taps = 0;
  const int side = game.side;
  const int n = side * side;
  if (n < 1 || n > 25) return false;
  uint32_t eq[25] = {};
  const int dx[5] = {0, 1, -1, 0, 0};
  const int dy[5] = {0, 0, 0, 1, -1};
  for (int y = 0; y < side; ++y) {
    for (int x = 0; x < side; ++x) {
      const int i = y * side + x;
      uint32_t mask = 0;
      for (int k = 0; k < 5; ++k) {
        const int px = x + dx[k];
        const int py = y + dy[k];
        if (px >= 0 && py >= 0 && px < side && py < side) mask |= 1u << (py * side + px);
      }
      eq[i] = mask | (static_cast<uint32_t>(game.on[i] ? 1 : 0) << n);
    }
  }
  int pivotCol[25] = {};
  int rank = 0;
  for (int col = 0; col < n && rank < n; ++col) {
    int pivot = -1;
    for (int r = rank; r < n; ++r) {
      if ((eq[r] >> col) & 1u) {
        pivot = r;
        break;
      }
    }
    if (pivot < 0) continue;
    const uint32_t t = eq[rank];
    eq[rank] = eq[pivot];
    eq[pivot] = t;
    for (int r = 0; r < n; ++r) {
      if (r != rank && ((eq[r] >> col) & 1u)) eq[r] ^= eq[rank];
    }
    pivotCol[rank] = col;
    ++rank;
  }
  const uint32_t vars = (1u << n) - 1u;
  for (int r = 0; r < n; ++r) {
    if ((eq[r] & vars) == 0 && ((eq[r] >> n) & 1u)) return false;
  }
  for (int r = 0; r < rank; ++r) {
    if ((eq[r] >> n) & 1u) taps |= 1u << pivotCol[r];
  }
  return true;
}

int main() {
  CHECK(lights::sideFor(kids::Level::Easy) == 3);
  CHECK(lights::sideFor(kids::Level::Normal) == 4);
  CHECK(lights::sideFor(kids::Level::Hard) == 5);
  lights::Game empty;
  CHECK(plausible(empty));
  CHECK(!lights::solved(empty));
  CHECK(lights::lit(empty) == 0);

  kids::Rng rng;
  rng.seed(31);
  const kids::Level levels[3] = {kids::Level::Easy, kids::Level::Normal, kids::Level::Hard};
  const int sides[3] = {3, 4, 5};
  for (int g = 0; g < 300; ++g) {
    lights::Game game;
    lights::start(game, levels[g % 3], rng);
    CHECK(game.side == sides[g % 3]);
    CHECK(plausible(game));
    CHECK(!lights::solved(game));
    CHECK(lights::lit(game) > 0);
    // Made by tapping distinct windows from dark, so tapping the same ones
    // again solves it: a toggle is its own undo.
    CHECK(game.made > 0 && game.made <= game.side * game.side);
    CHECK(game.moves == 0);
    uint32_t solution = 0;
    CHECK(solve(game, solution));
    lights::Game copy = game;
    for (int i = 0; i < game.side * game.side; ++i) {
      if (((solution >> i) & 1u) == 0) continue;
      if (lights::solved(copy)) break;
      CHECK(lights::tap(copy, i % game.side, i / game.side));
      CHECK(plausible(copy));
    }
    CHECK(lights::solved(copy));
    CHECK(lights::lit(copy) == 0);
  }

  lights::Game game;
  game.side = 3;
  lights::toggle(game, 1, 1);
  CHECK(lights::lit(game) == 5);
  lights::toggle(game, 0, 0);
  CHECK(lights::lit(game) == 4);
  CHECK(lights::tap(game, 0, 0));
  CHECK(game.moves == 1);
  CHECK(lights::tap(game, 1, 1));
  CHECK(lights::solved(game));
  CHECK(game.moves == 2);
  CHECK(!lights::tap(game, 0, 0));
  CHECK(game.moves == 2);
  CHECK(plausible(game));

  lights::Game bounds;
  bounds.side = 3;
  CHECK(!lights::tap(bounds, -1, 0));
  CHECK(!lights::tap(bounds, 3, 0));
  CHECK(!lights::tap(bounds, 0, -1));
  CHECK(!lights::tap(bounds, 0, 3));
  CHECK(bounds.moves == 0 && lights::lit(bounds) == 0);
  CHECK(plausible(bounds));

  if (failures != 0) {
    std::printf("lights: %d failures\n", failures);
    return 1;
  }
  std::printf("lights logic: ok\n");
  return 0;
}
