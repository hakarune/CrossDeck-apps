// Host test for Mazes' rules, from CrossRetro's host-tests/kids.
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

// Finds the one path from the top left to the bottom right with a small
// breadth-first search, as a list of cell indexes.
static int solvePath(const maze::Game& game, uint8_t* path) {
  const int n = game.cols * game.rows;
  int16_t from[maze::kMaxCells];
  for (int i = 0; i < n; ++i) from[i] = -1;
  uint8_t queue[maze::kMaxCells];
  int head = 0;
  int tail = 0;
  queue[tail++] = 0;
  from[0] = -2;
  while (head < tail) {
    const int at = queue[head++];
    if (at == n - 1) break;
    const int x = at % game.cols;
    const int y = at / game.cols;
    const int dxs[4] = {1, -1, 0, 0};
    const int dys[4] = {0, 0, 1, -1};
    for (int d = 0; d < 4; ++d) {
      if (maze::wall(game, x, y, dxs[d], dys[d])) continue;
      const int next = (y + dys[d]) * game.cols + x + dxs[d];
      if (from[next] != -1) continue;
      from[next] = static_cast<int16_t>(at);
      queue[tail++] = static_cast<uint8_t>(next);
    }
  }
  int count = 0;
  for (int at = n - 1; at >= 0; at = from[at]) {
    path[count++] = static_cast<uint8_t>(at);
    if (at == 0) break;
  }
  for (int i = 0; i < count / 2; ++i) {
    const uint8_t t = path[i];
    path[i] = path[count - 1 - i];
    path[count - 1 - i] = t;
  }
  return count > 0 && path[0] == 0 && path[count - 1] == n - 1 ? count : 0;
}

int main() {
  kids::Rng rng;
  rng.seed(17);
  const kids::Level levels[3] = {kids::Level::Easy, kids::Level::Normal, kids::Level::Hard};
  for (int g = 0; g < 300; ++g) {
    const kids::Level level = levels[g % 3];
    maze::Game game;
    maze::generate(game, level, rng, static_cast<uint8_t>(g % 40));
    const maze::Size size = maze::sizeFor(level);
    CHECK(game.cols == size.cols);
    CHECK(game.rows == size.rows);
    CHECK(game.hero == static_cast<uint8_t>(g % 40));
    CHECK(game.x == 0 && game.y == 0);
    CHECK(game.steps == 0);
    const int n = game.cols * game.rows;
    // Every square starts visited only at the top left.
    CHECK((game.cell[0] & maze::kVisited) != 0);
    for (int i = 1; i < n; ++i) CHECK((game.cell[i] & maze::kVisited) == 0);
    // A perfect maze: every square reachable, and n - 1 open walls exactly.
    int open = 0;
    for (int y = 0; y < game.rows; ++y) {
      for (int x = 0; x < game.cols; ++x) {
        if (!maze::wall(game, x, y, 1, 0)) ++open;
        if (!maze::wall(game, x, y, 0, 1)) ++open;
        // The two sides of every wall agree.
        if (x + 1 < game.cols) CHECK(maze::wall(game, x, y, 1, 0) == maze::wall(game, x + 1, y, -1, 0));
        if (y + 1 < game.rows) CHECK(maze::wall(game, x, y, 0, 1) == maze::wall(game, x, y + 1, 0, -1));
      }
    }
    CHECK(open == n - 1);
    const int path = maze::pathLength(game);
    CHECK(path >= game.cols + game.rows - 2);
    CHECK(path <= n - 1);
    CHECK(!maze::solved(game));
  }

  // Walking: no diagonals, no standing still, no going out, no walking through walls.
  maze::Game game;
  maze::generate(game, kids::Level::Easy, rng, 0);
  CHECK(!maze::walk(game, 1, 1));
  CHECK(!maze::walk(game, 0, 0));
  CHECK(!maze::walk(game, -1, 0));
  CHECK(!maze::walk(game, 0, -1));
  CHECK(!maze::walk(game, game.cols, 0));
  CHECK(!maze::walk(game, 0, game.rows));
  // Any neighbouring wall blocks the walk.
  const int dxs[4] = {1, -1, 0, 0};
  const int dys[4] = {0, 0, 1, -1};
  for (int d = 0; d < 4; ++d) {
    if (maze::wall(game, 0, 0, dxs[d], dys[d])) CHECK(!maze::walk(game, dxs[d], dys[d]));
  }
  const bool right = !maze::wall(game, 0, 0, 1, 0);
  const int startX = right ? 1 : 0;
  const int startY = right ? 0 : 1;
  CHECK(maze::walk(game, startX, startY));
  CHECK(game.x == startX && game.y == startY);
  CHECK(game.steps == 1);
  CHECK((game.cell[startY * game.cols + startX] & maze::kVisited) != 0);
  CHECK(!maze::solved(game));

  // Walk the whole way from the top left to the star, one square at a time.
  maze::generate(game, kids::Level::Easy, rng, 0);
  uint8_t path[maze::kMaxCells];
  const int count = solvePath(game, path);
  const int expected = maze::pathLength(game);
  CHECK(count == expected + 1);
  for (int i = 1; i < count; ++i) {
    const int tx = path[i] % game.cols;
    const int ty = path[i] / game.cols;
    CHECK(maze::walk(game, tx, ty));
    CHECK(game.x == tx && game.y == ty);
    CHECK((game.cell[path[i]] & maze::kVisited) != 0);
    if (i + 1 < count) {
      const int nx = path[i + 1] % game.cols;
      const int ny = path[i + 1] / game.cols;
      CHECK(nx != game.x || ny != game.y);
    }
  }
  CHECK(game.steps == expected);
  CHECK(maze::solved(game));
  const uint8_t endX = game.x;
  const uint8_t endY = game.y;
  CHECK(!maze::walk(game, 0, 0));
  CHECK(game.x == endX && game.y == endY);
  CHECK(game.steps == expected);

  // Walking in a straight line crosses the open run in one move.
  maze::Game line;
  maze::generate(line, kids::Level::Hard, rng, 3);
  line.x = 0;
  line.y = 0;
  line.steps = 0;
  for (int i = 0; i < maze::kMaxCells; ++i) line.cell[i] &= static_cast<uint8_t>(~maze::kVisited);
  int run = 0;
  while (!maze::wall(line, run, 0, 1, 0)) ++run;
  if (run > 0) {
    CHECK(maze::walk(line, run, 0));
    CHECK(line.x == run && line.y == 0);
    CHECK(line.steps == run);
    for (int x = 1; x <= run; ++x) CHECK((line.cell[x] & maze::kVisited) != 0);
  }

  if (failures != 0) {
    std::printf("mazes: %d failures\n", failures);
    return 1;
  }
  std::printf("mazes logic: ok\n");
  return 0;
}
