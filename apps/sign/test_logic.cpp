// Host test of Sign's texts and fitting. GPL-3.0-or-later.
#include "logic.h"

#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <string>

using namespace sign;

static int checks = 0;
static int failures = 0;
#define CHECK(c) (++checks, (c) ? 0 : (++failures, std::printf("FAIL line %d: %s\n", __LINE__, #c)))

int main() {
  char out[kMaxText + 1];
  normalise("  back   in\t5 min! ", out);
  CHECK(std::strcmp(out, "BACK IN5 MIN!") == 0);
  normalise("caf\xC3\xA9 {x}", out);
  CHECK(std::strcmp(out, "CAF X") == 0);
  CHECK(normalise(std::string(80, 'a').c_str(), out) == kMaxText);
  CHECK(normalise("", out) == 0);

  // Every text the app can show fits every way up, on the smallest screen.
  const char* texts[] = {"BUSY", "OPEN TO TALK", "A", "BACK AT 12:45 PM", "ABCDEFGHIJKLMNOPQRSTUVWXYZABCDEF",
                         "A B C D E F G H I J K L M N O P", "DO NOT DISTURB, PLEASE"};
  for (const char* t : texts) {
    for (int turn = 0; turn < 2; ++turn) {
      const int w = turn ? 700 : 440;
      const int h = turn ? 400 : 660;
      Line line[kMaxLines];
      int lines = 0;
      const int size = fit(t, w, h, line, lines);
      CHECK(size >= 2 && lines > 0);
      std::string joined;
      for (int i = 0; i < lines; ++i) {
        CHECK((line[i].length * 6 - 1) * size <= w);
        if (i) joined += ' ';
        joined += std::string(t + line[i].start, line[i].length);
      }
      CHECK(joined == t);
      CHECK((lines * 10 - 3) * size <= h);
    }
  }
  char at[24];
  backAt(14 * 60 + 5, false, at);
  CHECK(std::strcmp(at, "BACK AT 14:05") == 0);
  backAt(5, true, at);
  CHECK(std::strcmp(at, "BACK AT 12:05 AM") == 0);
  backAt(-15, true, at);
  CHECK(std::strcmp(at, "BACK AT 11:45 PM") == 0);

  char recent[kRecents][kMaxText + 1] = {};
  for (const char* t : {"ONE", "TWO", "THREE", "FOUR", "TWO", "BUSY"}) remember(recent, t);
  CHECK(std::strcmp(recent[0], "TWO") == 0 && std::strcmp(recent[1], "FOUR") == 0 && std::strcmp(recent[2], "THREE") == 0);
  std::printf("sign: %d checks, %d failed\n", checks, failures);
  return failures != 0;
}
