// Host test for Jigsaw's rules, from CrossRetro's host-tests/kids.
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

static void testJigsawPicture() {
  // A wallpaper loses its top and bottom down to 3 by 4, then fills the height.
  jigsaw::Fit f = jigsaw::fit(480, 800, 448, 381);
  CHECK(f.cropW == 480 && f.cropH == 640 && f.cropY == 80 && f.cropX == 0);
  CHECK(f.h == 381 && f.w == 285);
  // A square picture is as tall as the room.
  f = jigsaw::fit(200, 200, 448, 381);
  CHECK(f.w == 381 && f.h == 381 && f.cropW == 200);
  // A wide one loses its sides down to the room's shape.
  f = jigsaw::fit(1600, 900, 448, 381);
  CHECK(f.h == 381 && f.w <= 448 && f.w >= 446 && f.cropX > 0 && f.cropY == 0);
  CHECK(f.cropX + f.cropW <= 1600);

  // Every scene is whole, and draws the same dots at its own size as a plain
  // reading of its rows, also when it is smaller or loses its sides.
  static uint8_t tones[scenes::kHigh][scenes::kWide];
  static uint8_t bits[jigsaw::strideFor(jigsaw::kMaxWidth) * jigsaw::kMaxHeight];
  constexpr int kOrder[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
  constexpr int kRooms[4][2] = {{432, 380}, {432, 331}, {300, 380}, {500, 440}};
  for (const scenes::Scene& scene : scenes::kScenes) {
    uint32_t at = 0;
    for (int y = 0; y < scenes::kHigh; ++y) {
      if (scene.data[at] == 0xFF) {
        ++at;
        CHECK(y > 0);
        std::memcpy(tones[y], tones[y - 1], sizeof tones[y]);
        continue;
      }
      int x = 0;
      while (x < scenes::kWide && at < scene.bytes) {
        const int tone = scene.data[at] >> 4;
        int n = scene.data[at++] & 15;
        if (n == 0) n = scene.data[at++];
        else if (n == 15) n = 255 + scene.data[at++];
        CHECK(tone <= 8 && n > 0);
        for (int i = 0; i < n && x < scenes::kWide; ++i) tones[y][x++] = static_cast<uint8_t>(tone);
      }
      CHECK(x == scenes::kWide);
    }
    CHECK(at == scene.bytes);
    for (const auto& room : kRooms) {
      f = jigsaw::fit(scenes::kWide, scenes::kHigh, room[0], room[1]);
      CHECK(jigsaw::drawScene(f, scene.data, scene.bytes, bits));
      int wrong = 0;
      for (int y = 0; y < f.h; ++y) {
        for (int x = 0; x < f.w; ++x) {
          const int tone = tones[f.cropY + y * f.cropH / f.h][f.cropX + x * f.cropW / f.w];
          if (jigsaw::inkAt(bits, jigsaw::strideFor(f.w), x, y) != (tone * 2 > kOrder[y & 3][x & 3])) ++wrong;
        }
      }
      CHECK(wrong == 0);
    }
    CHECK(!jigsaw::drawScene(f, scene.data, scene.bytes / 2, bits));
  }
}

static void testJigsawCut() {
  CHECK(jigsaw::piecesFor(kids::Level::Easy) == 6);
  CHECK(jigsaw::piecesFor(kids::Level::Hard) == 24);
  int cols = 0;
  int rows = 0;
  jigsaw::gridFor(6, 285, 381, cols, rows);
  CHECK(cols == 2 && rows == 3);
  jigsaw::gridFor(12, 285, 381, cols, rows);
  CHECK(cols == 3 && rows == 4);
  jigsaw::gridFor(24, 285, 381, cols, rows);
  CHECK(cols == 4 && rows == 6);
  jigsaw::gridFor(24, 448, 300, cols, rows);
  CHECK(cols == 6 && rows == 4);

  kids::Rng rng;
  rng.seed(61);
  const kids::Level levels[3] = {kids::Level::Easy, kids::Level::Normal, kids::Level::Hard};
  const int sizes[4][2] = {{285, 381}, {381, 381}, {448, 381}, {200, 333}};
  static int16_t map[jigsaw::kMaxWidth * jigsaw::kMaxHeight];
  static int stack[jigsaw::kMaxWidth * jigsaw::kMaxHeight];
  for (int g = 0; g < 24; ++g) {
    jigsaw::Game game;
    const int w = sizes[g % 4][0];
    const int h = sizes[g % 4][1];
    jigsaw::start(game, levels[g % 3], rng, w, h);
    const int n = jigsaw::pieceCount(game);
    CHECK(n == jigsaw::piecesFor(levels[g % 3]));
    CHECK(game.trayCount == n && !jigsaw::solved(game));
    bool seen[jigsaw::kMaxPieces] = {};
    for (int i = 0; i < n; ++i) {
      CHECK(game.tray[i] < n && !seen[game.tray[i]]);
      seen[game.tray[i]] = true;
    }
    // Every pixel has one piece, inside that piece's box.
    int area[jigsaw::kMaxPieces] = {};
    for (int y = 0; y < h; ++y) {
      for (int x = 0; x < w; ++x) {
        const int p = jigsaw::owner(game, x, y);
        map[y * w + x] = static_cast<int16_t>(p);
        CHECK(p >= 0 && p < n);
        if (p < 0 || p >= n) continue;
        ++area[p];
        const jigsaw::Box b = jigsaw::pieceBox(game, p);
        CHECK(x >= b.x0 && x < b.x1 && y >= b.y0 && y < b.y1);
      }
    }
    CHECK(jigsaw::owner(game, -1, 0) == -1 && jigsaw::owner(game, w, 0) == -1);
    // The precomputed cuts the device draws with agree with owner() and
    // onCut() on every pixel and just off the picture.
    jigsaw::Cuts cuts;
    jigsaw::makeCuts(cuts, game);
    CHECK(jigsaw::cutsMatch(cuts, game));
    bool cutsAgree = true;
    for (int y = -2; y < h + 2 && cutsAgree; ++y) {
      for (int x = -2; x < w + 2; ++x) {
        const int p = jigsaw::owner(game, x, y);
        if (jigsaw::ownerAt(game, cuts, x, y) != p) {
          cutsAgree = false;
          break;
        }
        if (p < 0) continue;
        for (int width = 1; width <= 3; ++width) {
          if (jigsaw::onCutAt(game, cuts, p, x, y, width) != jigsaw::onCut(game, p, x, y, width)) cutsAgree = false;
        }
      }
    }
    CHECK(cutsAgree);
    // So do whole rows of it, and parts of rows.
    bool rowsAgree = true;
    static int8_t row[jigsaw::kMaxWidth + 8];
    for (int y = -2; y < h + 2; ++y) {
      const int from = y % 3 == 0 ? -2 : rng.below(w);
      const int to = y % 3 == 0 ? w + 2 : from + rng.below(w - from + 3);
      jigsaw::ownerRow(game, cuts, y, from, to, row);
      for (int x = from; x < to; ++x) {
        if (row[x - from] != jigsaw::owner(game, x, y)) rowsAgree = false;
      }
    }
    for (int y = 1; y < h; ++y) {
      if (jigsaw::rowKind(cuts, y) != jigsaw::rowKind(cuts, y - 1)) continue;
      for (int x = 0; x < w; ++x) rowsAgree = rowsAgree && map[y * w + x] == map[(y - 1) * w + x];
    }
    CHECK(rowsAgree);
    // Each piece is about a cell big and all in one part.
    const int cell = (w / game.cols) * (h / game.rows);
    for (int p = 0; p < n; ++p) {
      CHECK(area[p] * 100 > cell * 55 && area[p] * 100 < cell * 150);
      const int c = p % game.cols;
      const int r = p / game.cols;
      const int sx = (jigsaw::edgeX(game, c) + jigsaw::edgeX(game, c + 1)) / 2;
      const int sy = (jigsaw::edgeY(game, r) + jigsaw::edgeY(game, r + 1)) / 2;
      CHECK(map[sy * w + sx] == p);
      int top = 0;
      int reached = 0;
      stack[top++] = sy * w + sx;
      map[sy * w + sx] = -2;
      while (top > 0) {
        const int at = stack[--top];
        ++reached;
        const int x = at % w;
        const int y = at / w;
        const int next[4] = {x > 0 ? at - 1 : -1, x + 1 < w ? at + 1 : -1, y > 0 ? at - w : -1,
                             y + 1 < h ? at + w : -1};
        for (const int q : next) {
          if (q >= 0 && map[q] == p) {
            map[q] = -2;
            stack[top++] = q;
          }
        }
      }
      CHECK(reached == area[p]);
    }
    // Every inside edge has its tab, poking the way its sign says.
    const int off = jigsaw::knobRadius(game) * 4 / 5;
    for (int r = 0; r < game.rows; ++r) {
      for (int c = 0; c + 1 < game.cols; ++c) {
        const int s = game.across[r * jigsaw::kMaxSide + c];
        const int y = (jigsaw::edgeY(game, r) + jigsaw::edgeY(game, r + 1)) / 2;
        const int x = jigsaw::edgeX(game, c + 1) + (s > 0 ? off : -off - 1);
        CHECK(jigsaw::owner(game, x, y) == r * game.cols + (s > 0 ? c : c + 1));
      }
    }
    for (int r = 0; r + 1 < game.rows; ++r) {
      for (int c = 0; c < game.cols; ++c) {
        const int s = game.down[r * jigsaw::kMaxSide + c];
        const int x = (jigsaw::edgeX(game, c) + jigsaw::edgeX(game, c + 1)) / 2;
        const int y = jigsaw::edgeY(game, r + 1) + (s > 0 ? off : -off - 1);
        CHECK(jigsaw::owner(game, x, y) == (s > 0 ? r : r + 1) * game.cols + c);
      }
    }
  }
}

static void testJigsawPlay() {
  kids::Rng rng;
  rng.seed(5);
  for (int g = 0; g < 9; ++g) {
    const kids::Level level = g % 3 == 0 ? kids::Level::Easy : g % 3 == 1 ? kids::Level::Normal : kids::Level::Hard;
    const int slots = jigsaw::traySlots(level);
    jigsaw::Game game;
    jigsaw::start(game, level, rng, 285, 381);
    const int n = jigsaw::pieceCount(game);
    CHECK(jigsaw::morePieces(game, slots) == (n > slots));
    // Nothing picked up: a tap on the board does nothing.
    CHECK(jigsaw::drop(game, 10, 10) == jigsaw::Drop::Nothing);
    // MORE PIECES goes round and back to the start.
    if (jigsaw::morePieces(game, slots)) {
      int turns = 0;
      do {
        jigsaw::nextPieces(game, slots);
        ++turns;
      } while (game.trayStart != 0 && turns < 10);
      CHECK(turns == (n + slots - 1) / slots);
    }
    // Pick up, put down.
    CHECK(jigsaw::select(game, slots, 0));
    CHECK(game.selected == game.tray[0]);
    CHECK(jigsaw::select(game, slots, 0));
    CHECK(game.selected == -1);
    CHECK(!jigsaw::select(game, slots, slots));
    int placed = 0;
    while (!jigsaw::solved(game) && placed < 100) {
      const int slot = rng.below(slots);
      const int piece = jigsaw::trayPiece(game, slots, slot);
      if (piece < 0) {
        jigsaw::nextPieces(game, slots);
        continue;
      }
      CHECK(jigsaw::select(game, slots, slot));
      // Somewhere else first: no good, and counted.
      const int other = (piece + 1) % n;
      if (!game.placed[other]) {
        const int ox = (jigsaw::edgeX(game, other % game.cols) + jigsaw::edgeX(game, other % game.cols + 1)) / 2;
        const int oy = (jigsaw::edgeY(game, other / game.cols) + jigsaw::edgeY(game, other / game.cols + 1)) / 2;
        const int before = game.wrong;
        CHECK(jigsaw::drop(game, ox, oy) == jigsaw::Drop::Wrong);
        CHECK(game.wrong == before + 1 && game.selected == piece);
      }
      const int x = (jigsaw::edgeX(game, piece % game.cols) + jigsaw::edgeX(game, piece % game.cols + 1)) / 2;
      const int y = (jigsaw::edgeY(game, piece / game.cols) + jigsaw::edgeY(game, piece / game.cols + 1)) / 2;
      const int left = game.trayCount;
      CHECK(jigsaw::drop(game, x, y) == jigsaw::Drop::Placed);
      CHECK(game.trayCount == left - 1 && game.placed[piece] && game.selected == -1);
      for (int i = 0; i < game.trayCount; ++i) CHECK(game.tray[i] != piece);
      // A placed piece's place takes nothing more.
      if (!jigsaw::solved(game)) {
        jigsaw::select(game, slots, 0);
        CHECK(jigsaw::drop(game, x, y) == jigsaw::Drop::Nothing);
        game.selected = -1;
      }
      ++placed;
    }
    CHECK(jigsaw::solved(game) && placed == n);
  }
}

int main() {
  testJigsawPicture();
  testJigsawCut();
  testJigsawPlay();
  if (failures != 0) {
    std::printf("jigsaw: %d failures\n", failures);
    return 1;
  }
  std::printf("jigsaw logic: ok\n");
  return 0;
}
