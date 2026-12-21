// Host test for Colouring's rules, from CrossRetro's host-tests/kids.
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

int main() {
  static uint8_t bits[kidsart::kBigBytes];
  static uint8_t mask[kidsart::kBigBytes];
  colouring::Game game;
  colouring::start(game, 8);
  CHECK(game.picture == 8 && game.brush == colouring::Light && game.count == 0 && game.done == 0);
  CHECK(kidsart::decodeBig(8, bits));
  // A tap on ink fills nothing; a tap in the corner fills the background.
  int inkX = -1;
  int inkY = -1;
  for (int i = 0; i < kidsart::kBigSide * kidsart::kBigSide && inkX < 0; ++i) {
    if (kidsart::inkAt(bits, i % kidsart::kBigSide, i / kidsart::kBigSide)) {
      inkX = i % kidsart::kBigSide;
      inkY = i / kidsart::kBigSide;
    }
  }
  CHECK(!colouring::paint(game, bits, inkX, inkY, mask));
  CHECK(colouring::paint(game, bits, 0, 0, mask));
  CHECK(game.count == 1);
  int filled = 0;
  for (int y = 0; y < kidsart::kBigSide; ++y) {
    for (int x = 0; x < kidsart::kBigSide; ++x) {
      if (colouring::maskAt(mask, x, y)) {
        ++filled;
        CHECK(!kidsart::inkAt(bits, x, y));
      }
    }
  }
  CHECK(filled > 4000);
  // The same space again replaces, white rubs out.
  game.brush = colouring::Dark;
  CHECK(colouring::paint(game, bits, 1, 1, mask));
  CHECK(game.count == 1 && game.fills[0].shade == colouring::Dark);
  game.brush = colouring::White;
  CHECK(colouring::paint(game, bits, 2, 0, mask));
  CHECK(game.count == 0);
  // A finished picture takes no more paint.
  game.brush = colouring::Black;
  game.done = 1;
  CHECK(!colouring::paint(game, bits, 0, 0, mask));
  colouring::start(game, 8);
  CHECK(game.done == 0 && game.count == 0 && game.brush == colouring::Light);
  // Every picture's every white pixel fills without overflowing the stack:
  // filling from each region's seed covers the whole region.
  for (int p = 0; p < kidsart::bigCount(); ++p) {
    CHECK(kidsart::decodeBig(p, bits));
    static uint8_t covered[kidsart::kBigBytes];
    std::memset(covered, 0, sizeof(covered));
    for (int y = 0; y < kidsart::kBigSide; ++y) {
      for (int x = 0; x < kidsart::kBigSide; ++x) {
        if (kidsart::inkAt(bits, x, y) || colouring::maskAt(covered, x, y)) continue;
        CHECK(colouring::region(bits, x, y, mask));
        for (int i = 0; i < kidsart::kBigBytes; ++i) covered[i] |= mask[i];
        // The region is closed: no white neighbour outside it.
        for (int yy = 0; yy < kidsart::kBigSide; ++yy) {
          for (int xx = 0; xx + 1 < kidsart::kBigSide; ++xx) {
            const bool a = colouring::maskAt(mask, xx, yy);
            const bool b = colouring::maskAt(mask, xx + 1, yy);
            if (a != b) CHECK(kidsart::inkAt(bits, a ? xx + 1 : xx, yy));
          }
        }
      }
    }
  }
  const kids::Level levels[3] = {kids::Level::Easy, kids::Level::Normal, kids::Level::Hard};
  for (const kids::Level level : levels) {
    for (int t = 0; t < 4; ++t) CHECK(colouring::pictureFor(level, t) < kidsart::bigCount());
  }
  if (failures != 0) {
    std::printf("colouring: %d failures\n", failures);
    return 1;
  }
  std::printf("colouring logic: ok\n");
  return 0;
}
