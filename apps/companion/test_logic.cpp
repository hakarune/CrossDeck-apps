// Host test for Companion: days, streaks, moods and pictures. GPL-3.0-or-later.
#include <cstdio>
#include <initializer_list>

#include "logic.h"
#include "sprites.h"

static int checks = 0, failures = 0;
#define CHECK(c)                                       \
  do {                                                 \
    ++checks;                                          \
    if (!(c)) {                                        \
      ++failures;                                      \
      std::printf("FAIL line %d: %s\n", __LINE__, #c); \
    }                                                  \
  } while (0)

using namespace companion;

int main() {
  static Days d;
  d.start(1000);
  CHECK(moodOf(d, true, 25) == Content);  // never read: nothing to be sad about
  CHECK(d.streak() == 0 && d.best() == 0 && d.since() == -1);
  d.add(1000, 60);
  CHECK(!d.counts(0) && moodOf(d, true, 25) == Content);
  d.add(1000, 60);  // two short sessions make a day
  CHECK(d.counts(0) && d.streak() == 1);
  d.add(1000, 24 * 60);
  CHECK(d.minutes() == 26 && moodOf(d, true, 25) == Thriving && moodOf(d, true, 45) == Content);
  CHECK(moodOf(d, false, 25) == Content);
  d.add(1001, 9999);  // tomorrow, from a clock since put back
  d.add(-9000, 9999);
  CHECK(d.best() == 1);
  d.add(1000, 4000000000U);  // no overflow
  CHECK(d.minutes() == 65535 / 60);

  d.start(1000);
  for (const int day : {999, 997, 998, 990, 991, 992, 993, 994}) d.add(day, 600);  // in any order
  CHECK(d.streak() == 3);  // today may still come
  CHECK(d.best() == 5 && d.since() == 1);
  CHECK(moodOf(d, true, 25) == Content);
  d.start(1000);
  d.add(998, 600);
  CHECK(moodOf(d, true, 25) == Peckish && d.streak() == 0);
  d.start(1000);
  d.add(997, 600);
  CHECK(moodOf(d, true, 25) == Neglected);

  d.start(1000);
  for (int day = 996; day <= 1000; ++day) d.add(day, 600);
  CHECK(isMilestone(d, 4) && !isMilestone(d, 5) && !isMilestone(d, 0) && !isMilestone(d, 1));
  d.start(1001);
  for (int day = 996; day <= 1000; ++day) d.add(day, 600);
  CHECK(!isMilestone(d, 4));  // not before today counts

  static uint8_t out[5000];
  const uint8_t cells[] = {0x1B, 0x40};  // nothing, ink, grey, faded, ink
  CHECK(enlarge(cells, 5, 1, 4, out) == 3);
  CHECK(out[0] == 0x0F && out[1] == 0xAA && out[2] == 0xF0);
  CHECK(out[3] == 0x0F && out[4] == 0x50 && out[5] == 0xF0);

  for (const Character& c : kCharacter) {
    for (const uint8_t* p : c.picture) {
      int ink = 0;
      for (int i = 0; i < kRowBytes * kSpriteH; ++i) ink += p[i] != 0;
      CHECK(ink > 30);
    }
    for (const Lines& l : c.says) CHECK(l.count >= 3);
  }
  std::printf("companion: %d checks, %d failures\n", checks, failures);
  return failures != 0;
}
