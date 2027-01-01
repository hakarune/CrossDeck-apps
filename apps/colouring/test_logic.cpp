// Host test for Colouring's rules. GPL-3.0-or-later.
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

static uint8_t page[colouring::kPageBytes];
static uint8_t again[colouring::kPageBytes];

static bool inkAt(const int x, const int y) { return (page[y * colouring::kStride + (x >> 3)] >> (7 - (x & 7))) & 1; }

int main() {
  using namespace colouring;
  CHECK(kLevels[0] == 0 && kLevels[3] == kPictureCount);
  for (int p = 0; p < kPictureCount; ++p) {
    const Picture& picture = colouring::kPictures[p];
    CHECK(picture.spaces >= 15);
    static int area[256];
    std::memset(area, 0, sizeof area);
    for (int y = 0; y < kSide; ++y) {
      int end = 0;
      eachRun(picture, y, [&](const uint8_t number, const int x0, const int x1) {
        CHECK(x0 == end && x1 > x0 && x1 <= kSide);
        CHECK(number <= picture.spaces || number == kTiny);
        if (number != kLine && number != kTiny) CHECK(y >= picture.tops[number - 1] && y < picture.ends[number - 1]);
        area[number] += x1 - x0;
        end = x1;
        return true;
      });
      CHECK(end == kSide);
    }
    CHECK(area[kLine] * 5 < kSide * kSide);  // most of it is there to fill
    Game game;
    start(game, p);
    drawPage(game, page);
    for (int space = 1; space <= picture.spaces; ++space) {
      CHECK(area[space] > 0);
      const Mark mark = picture.marks[space - 1];
      CHECK(numberAt(picture, mark.x, mark.y) == space);
      CHECK(spaceNear(picture, mark.x, mark.y) == space);
      game.brush = static_cast<uint8_t>(space % kShades);
      CHECK(fill(game, space) == (game.brush != 0));
      CHECK(!fill(game, space));
      drawSpace(game, page, space);
    }
    // Space by space gives the same page as all at once.
    drawPage(game, again);
    CHECK(std::memcmp(page, again, sizeof page) == 0);
    for (int y = 0; y < kSide; y += 7) {
      for (int x = 0; x < kSide; x += 5) {
        const uint8_t number = numberAt(picture, x, y);
        const bool ink = number == kLine ? true
                         : number == kTiny ? false
                                           : ((kTiles[game.shades[number]][y & 7] >> (7 - (x & 7))) & 1) != 0;
        CHECK(inkAt(x, y) == ink);
      }
    }
    // Back again, as far as it remembers.
    int undone = 0;
    while (undo(game) > 0) ++undone;
    CHECK(undone == (picture.spaces - picture.spaces / kShades < kUndo ? picture.spaces - picture.spaces / kShades : kUndo));
    int filled = 0;
    for (const uint8_t shade : game.shades) filled += shade != 0;
    CHECK(filled == game.filled);
    game.done = 1;
    CHECK(!fill(game, 1) && undo(game) == 0);
  }
  for (int turn = 0; turn < 30; ++turn) {
    CHECK(pictureFor(kids::Level::Easy, turn) < kLevels[1]);
    CHECK(pictureFor(kids::Level::Hard, turn) >= kLevels[2] && pictureFor(kids::Level::Hard, turn) < kPictureCount);
  }
  if (failures != 0) {
    std::printf("colouring: %d failures\n", failures);
    return 1;
  }
  std::printf("colouring logic: ok\n");
  return 0;
}
