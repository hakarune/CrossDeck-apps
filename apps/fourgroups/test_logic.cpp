// Host test of Four Groups: the rules, and every puzzle. GPL-3.0-or-later.
#include <cstdio>
#include <cstring>
#include <initializer_list>

#include "puzzle.h"

using namespace fourgroups;

static int checks = 0;
static int failures = 0;
#define CHECK(c) (++checks, (c) ? 0 : (++failures, std::printf("FAIL line %d: %s\n", __LINE__, #c)))

static void choose(Game& g, const int group, const int from, const int howMany) {
  int seen = 0;
  for (int i = 0; i < g.tileCount(); ++i) {
    if (g.tileGroup(i) != group) continue;
    if (seen >= from && seen < from + howMany) g.toggleTile(i);
    ++seen;
  }
}

int main() {
  CHECK(kPuzzles >= 40);
  for (int p = 0; p < kPuzzles; ++p) {
    Puzzle puzzle;
    CHECK(load(p, puzzle));
    if (!isPlayable(puzzle)) std::printf("puzzle %d repeats a word\n", p + 1);
    CHECK(isPlayable(puzzle));
    for (int q = 0; q < p; ++q) CHECK(std::strcmp(kLines[p][0].name, kLines[q][0].name) != 0);

    Game g;
    g.start(puzzle, static_cast<uint32_t>(p) * 77u + 5u);
    CHECK(g.tileCount() == 16);
    // Three of one and one of another: one away, once.
    choose(g, 0, 0, 3);
    choose(g, 1, 0, 1);
    CHECK(g.canSubmit());
    CHECK(g.submit() == Guess::OneAway);
    CHECK(g.submit() == Guess::AlreadyGuessed);
    CHECK(g.mistakes() == 1);
    g.deselectAll();
    choose(g, 0, 0, 2);
    choose(g, 1, 0, 2);
    CHECK(g.submit() == Guess::Wrong);
    g.deselectAll();
    // A save keeps the board, the mistakes and what was tried.
    choose(g, 2, 0, 4);
    CHECK(g.submit() == Guess::Solved);
    CHECK(g.tileCount() == 12);
    const Game::Save saved = g.save();
    Game h;
    h.start(puzzle, 1);
    CHECK(h.restore(saved));
    CHECK(h.mistakes() == 2 && h.solvedCount() == 1 && h.tileCount() == 12);
    for (int i = 0; i < 12; ++i) CHECK(h.tileGroup(i) >= 0 && h.tileGroup(i) != 2);
    for (const int group : {0, 1, 3}) {
      choose(h, group, 0, 4);
      CHECK(h.submit() == Guess::Solved);
    }
    CHECK(h.result() == Result::Won);

    Game lost;
    lost.start(puzzle, 3);
    for (int k = 0; k < 4; ++k) {
      lost.deselectAll();
      choose(lost, 0, 0, 3);
      choose(lost, 1, k, 1);
      CHECK(lost.submit() == Guess::OneAway);
    }
    CHECK(lost.result() == Result::Lost);
    CHECK(lost.revealedCount() == 4);
  }
  std::printf("fourgroups: %d checks, %d failed\n", checks, failures);
  return failures != 0;
}
