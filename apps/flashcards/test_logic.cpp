// Host test of Flashcards' file reading and schedule. GPL-3.0-or-later.
#include "logic.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

using namespace flash;

static int checks = 0;
static int failures = 0;
#define CHECK(c) (++checks, (c) ? 0 : (++failures, std::printf("FAIL line %d: %s\n", __LINE__, #c)))

static bool near(const double a, const double b, const double part) { return std::fabs(a - b) <= part * std::fabs(b) + 1e-300; }

static std::vector<std::pair<std::string, std::string>> rows(const std::string& s) {
  static Rows r;
  r.open();
  std::vector<std::pair<std::string, std::string>> out;
  const auto take = [&] {
    if (r.card()) out.push_back({r.face[0], r.face[1]});
    r.clear();
  };
  for (const char c : s) {
    if (r.put(c)) take();
  }
  if (r.any && r.end()) take();
  return out;
}

int main() {
  for (double x = -40; x < 40; x += 0.37) CHECK(near(exponential(x), std::exp(x), 1e-11));
  for (double x = 0.0001; x < 40000; x *= 1.31) CHECK(std::fabs(logarithm(x) - std::log(x)) < 1e-11);
  for (double x = 0.01; x < 40000; x *= 1.7) CHECK(near(power(x, -0.1192), std::pow(x, -0.1192), 1e-11));

  // The first answers give Anki's own first waits, and a review at the end of
  // its wait grows it; checked against the formulas in full.
  Card c = {};
  const int today = 1000;
  const Outcome good = answer(c, Good, today, 600);
  CHECK(good.minutes == 10 && good.card.state == Learning && good.card.step == 1 && good.card.dueMinute == 610);
  CHECK(answer(c, Again, today, 600).minutes == 1 && answer(c, Hard, today, 600).minutes == 6);
  CHECK(answer(c, Easy, today, 600).days == 16);
  const Outcome done = answer(good.card, Good, today, 610);
  CHECK(done.card.state == Review && done.minutes == 0 && done.days == 4 && done.card.dueDay == today + 4);
  const Outcome late = answer(good.card, Again, today, 1439);
  CHECK(late.card.dueDay == today + 1 && late.card.dueMinute == 0 && late.card.step == 0);
  double s = done.card.memory.stability;
  const double d = done.card.memory.difficulty;
  const Outcome next = answer(done.card, Good, today + 4, 0);
  const double r = std::pow(1 + 19.0 / 81 * 4 / s, -0.5);
  s *= 1 + std::exp(1.54575) * (11 - d) * std::pow(s, -0.1192) * (std::exp((1 - r) * 1.01925) - 1);
  CHECK(near(next.card.memory.stability, s, 1e-5));
  const Outcome lapse = answer(next.card, Again, today + 4 + next.days, 0);
  CHECK(lapse.minutes == 10 && lapse.card.state == Relearning && lapse.card.memory.stability < next.card.memory.stability);
  CHECK(answer(lapse.card, Hard, today + 20, 0).minutes == 15);
  CHECK(answer(lapse.card, Good, today + 20, 0).card.state == Review);
  // The buttons are always in order, whatever the card has been through.
  uint32_t seed = 5;
  for (int life = 0; life < 300; ++life) {
    Card k = {};
    int day = today;
    for (int i = 0; i < 40; ++i) {
      Outcome o[4];
      for (int b = 0; b < 4; ++b) o[b] = answer(k, b + 1, day, 0);
      if (k.state == Review) CHECK(o[1].days <= o[2].days && o[2].days <= o[3].days);
      for (const Outcome& x : o) {
        CHECK((x.minutes > 0) != (x.days > 0));
        CHECK(x.card.memory.difficulty >= 1 && x.card.memory.difficulty <= 10 && x.card.memory.stability >= 0.01f);
      }
      seed = seed * 1664525u + 1013904223u;
      k = o[seed >> 28 & 3].card;
      day = k.dueDay > day ? k.dueDay + static_cast<int>(seed >> 20 & 3) : day;
      if (day > 200000) break;
    }
  }

  // A day with a deck: the limits hold and it comes to an end.
  std::vector<Card> deck(50);
  Day used{today, 0, 0};
  int minute = 600;
  int shown = 0;
  int last = -1;
  for (; shown < 500; ++shown, ++minute) {
    const int i = choose(deck.data(), 50, used, minute, 20, last);
    if (i < 0) break;
    if (deck[static_cast<size_t>(i)].state == New) ++used.fresh;
    deck[static_cast<size_t>(i)] = answer(deck[static_cast<size_t>(i)], shown % 5 == 0 ? Again : Good, today, minute).card;
    last = i;
  }
  CHECK(used.fresh == 20 && shown > 40 && shown < 200);
  CHECK(counts(deck.data(), 50, used, 20).learning == 0 && counts(deck.data(), 50, used, 20).fresh == 0);
  CHECK(counts(deck.data(), 50, Day{today + 30, 0, 0}, 20).due == 20);
  Card two[2] = {};
  two[0].state = two[1].state = Learning;
  two[0].dueDay = two[1].dueDay = today;
  two[0].dueMinute = 5;
  two[1].dueMinute = 9;
  CHECK(choose(two, 2, used, 10, 20, -1) == 0 && choose(two, 2, used, 10, 20, 0) == 1 && choose(two, 2, used, 10, 20, 1) == 0);
  CHECK(choose(two, 1, used, 0, 20, 0) == 0);

  auto t = rows("front,back\nuno,one\n\"a, b\",\"say \"\"hi\"\"\nthere\"\r\n\nonly\nx,\ndos,two,extra");
  CHECK(t.size() == 3);
  CHECK(t[1].first == "a, b" && t[1].second == "say \"hi\"\nthere" && t[2].second == "two");
  t = rows("#separator:tab\n#html:true\na, b\tc\n");
  CHECK(t.size() == 1 && t[0].first == "a, b" && t[0].second == "c");
  t = rows("a;b,c\nd;\"open");
  CHECK(t.size() == 2 && t[0].second == "b,c" && t[1].second == "open");
  CHECK(rows(std::string(5000, 'x') + ",y\nok,ok").size() == 2);
  CHECK(rows("").empty() && rows("\n\n,\n\"\"").empty());

  char out[100];
  words("<b>caf\xC3\xA9</b> &amp; tea[sound:x.mp3]\nsecond<br>third", out, 100);
  CHECK(std::strcmp(out, "caf\xC3\xA9 & tea\nsecond\nthird") == 0);
  const auto say = [&](const int m, const int days) {
    delay(Outcome{Card{}, m, days}, out);
    return std::string(out);
  };
  CHECK(say(10, 0) == "10m" && say(0, 30) == "30d" && say(0, 76) == "2.5mo" && say(0, 438) == "1.2y" && say(0, 36500) == "100y");
  std::printf("flashcards: %d checks, %d failed\n", checks, failures);
  return failures != 0;
}
