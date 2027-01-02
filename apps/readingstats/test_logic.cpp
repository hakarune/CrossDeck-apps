// Host test for Reading Stats: the reader's log lines, the day a session
// belongs to, the week, the streak and the year's finished books. After
// CrossRetro's host-tests/readingstats. GPL-3.0-or-later.
#include <cstdio>
#include <cstring>
#include <string>

#include "logic.h"

using namespace stats;

static int checks = 0, failures = 0;
#define CHECK(c)                                       \
  do {                                                 \
    ++checks;                                          \
    if (!(c)) {                                        \
      ++failures;                                      \
      std::printf("FAIL line %d: %s\n", __LINE__, #c); \
    }                                                  \
  } while (0)

static std::string line(const int32_t day, const int hh, const int mm, const int zone, const unsigned secs,
                        const int from, const int to, const std::string& title, const std::string& path) {
  const long long start = static_cast<long long>(day) * 86400 + hh * 3600 + mm * 60 - zone * 60;
  return "{\"doc\":\"0123456789abcdef0123456789abcdef\",\"start\":" + std::to_string(start) +
         ",\"secs\":" + std::to_string(secs) + ",\"tz\":" + std::to_string(zone) + ",\"from\":" + std::to_string(from) +
         ",\"to\":" + std::to_string(to) + ",\"title\":\"" + title + "\",\"path\":\"" + path + "\",\"clk\":1}";
}

static bool parse(const std::string& s, Session& out) { return parseLine(s.data(), s.size(), out); }

static void calendar() {
  CHECK(daysFromCivil(1970, 1, 1) == 0 && daysFromCivil(2000, 3, 1) == 11017);
  CHECK(weekday(0) == 4 && weekday(daysFromCivil(2026, 11, 15)) == 0);
  bool same = true;
  for (int32_t day = daysFromCivil(1970, 1, 1); day <= daysFromCivil(2110, 12, 31); ++day) {
    int y = 0, m = 0, d = 0;
    civilFromDays(day, y, m, d);
    if (daysFromCivil(y, m, d) != day) same = false;
  }
  CHECK(same);
}

static void lines() {
  Session s;
  const int32_t day = daysFromCivil(2026, 3, 9);
  // Ten to midnight belongs to the day it started, east and west of UTC.
  CHECK(parse(line(day, 23, 50, -300, 2400, 100, 200, "Dune", "/books/dune.epub"), s) && s.day == day);
  CHECK(s.seconds == 2400 && !s.finished && !strcmp(s.title, "Dune"));
  CHECK(parse(line(day, 0, 5, 120, 60, 100, 200, "Dune", "/d"), s) && s.day == day);
  CHECK(parse(line(day, 9, 0, 0, 60, 9000, 9950, "x", "/x"), s) && s.finished);
  CHECK(parse(line(day, 9, 0, 0, 60, 9000, 9950, "x", "/Read Later/x.epub"), s) && !s.finished);
  CHECK(parse(line(day, 9, 0, 0, 60, 10000, 10000, "x", "/x"), s) && !s.finished);  // opened at the end, no reading
  // Titles: escapes, control characters, other alphabets, no title.
  CHECK(parse(line(day, 9, 0, 0, 60, 0, 1, "Say \\\"hi\\\" \\\\ \\u00e9\\n  now", "/x"), s));
  CHECK(!strcmp(s.title, "Say \"hi\" \\ \xC3\xA9 now"));
  CHECK(parse(line(day, 9, 0, 0, 60, 0, 1, "\xD0\x96\xD0\xB8", "/x"), s) && !strcmp(s.title, "\xD0\x96\xD0\xB8"));
  CHECK(parse(line(day, 9, 0, 0, 60, 0, 1, "", "/books/The Trial.v2.epub"), s) && !strcmp(s.title, "The Trial.v2"));
  std::string longTitle;
  for (int i = 0; i < 100; ++i) longTitle += "\xC3\xA9";
  CHECK(parse(line(day, 9, 0, 0, 60, 0, 1, longTitle, "/x"), s) && strlen(s.title) == 128);
  // A title that looks like a field is not one.
  CHECK(parse(line(day, 9, 0, 0, 60, 0, 1, "\\\",\\\"secs\\\":999999", "/x"), s) && s.seconds == 60);
  // Not sessions.
  const std::string good = line(day, 9, 0, 0, 60, 0, 1, "x", "/x");
  bool refused = true;
  for (size_t n = 0; n < good.size(); ++n) refused = refused && !parseLine(good.data(), n, s);
  CHECK(refused);
  CHECK(!parse("{}", s) && !parse("", s) && !parse("[1]", s) && !parse("{\"secs\":60}", s));
  CHECK(!parse("{\"start\":99999999999999,\"secs\":60}", s));
  CHECK(parse("{ \"start\" : 1773050400 , \"secs\" : 60 , \"x\" : null }", s));
  // Any single damaged byte is survived.
  for (size_t i = 0; i < good.size(); ++i) {
    for (const char c : {'"', '\\', '{', '}', '\0', '\xFF', '9', '-'}) {
      std::string bad = good;
      bad[i] = c;
      parse(bad, s);
      CHECK(strlen(s.title) <= 128);
    }
  }
}

static Tally tally;
static Tally& fresh(const int32_t today) {
  tally = Tally();
  tally.today = today;
  return tally;
}

static Session on(const int32_t day, const uint32_t seconds, const uint32_t book = 1, const bool finished = false) {
  Session s;
  s.day = day;
  s.seconds = seconds;
  s.book = book;
  s.finished = finished;
  std::snprintf(s.title, sizeof s.title, "Book %u", book);
  return s;
}

static void sums() {
  const int32_t today = daysFromCivil(2026, 3, 11);  // a Wednesday
  Tally& t = fresh(today);
  CHECK(t.streak() == 0 && t.weekSeconds() == 0);
  t.add(on(today - 4, 6000));  // Saturday: last week
  t.add(on(today - 3, 600));   // Sunday
  t.add(on(today - 1, 300));
  t.add(on(today - 1, 300));
  CHECK(t.weekSeconds() == 1200 && t.secondsOn(today - 1) == 600);
  CHECK(t.streak() == 1);  // yesterday; today is not over
  t.add(on(today, 59));
  CHECK(t.streak() == 1);  // under a minute does not count
  t.add(on(today, 1));
  CHECK(t.streak() == 2);
  t.add(on(today - 2, 60));
  CHECK(t.streak() == 5);
  t.add(on(today + 1, 600));  // the clock was ahead: no day of ours
  CHECK(t.weekSeconds() == 1320 && t.sessions == 8);
  t.add(on(today, 200000));
  CHECK(t.secondsOn(today) == kSecondsPerDay);
  Tally& far = fresh(today);
  for (int i = 0; i < 1200; ++i) far.add(on(today - i, 60));
  CHECK(far.streak() == kStreakWindow);
}

static void finished() {
  const int32_t today = daysFromCivil(2026, 3, 11);
  Tally& t = fresh(today);
  t.add(on(daysFromCivil(2025, 12, 31), 60, 9, true));  // last year
  t.add(on(daysFromCivil(2026, 1, 1), 60, 1, true));
  t.add(on(daysFromCivil(2026, 2, 1), 60, 2, true));
  t.add(on(daysFromCivil(2026, 2, 2), 60, 1, true));   // again: the first date stands
  t.add(on(daysFromCivil(2026, 1, 31), 60, 3, true));  // a zone change put it a day back
  CHECK(t.bookCount == 3);
  CHECK(t.newest(0).book == 2 && t.newest(1).book == 3 && t.newest(2).book == 1);
  CHECK(t.newest(2).day == daysFromCivil(2026, 1, 1) && !strcmp(t.newest(0).title, "Book 2"));
  for (uint32_t i = 0; i < 400; ++i) t.add(on(today, 60, 100 + i, true));
  CHECK(t.bookCount == kMaxBooks && t.newest(0).book == 499);
}

static void pieces() {
  const int32_t today = daysFromCivil(2026, 3, 11);
  std::string file = line(today, 9, 0, 0, 600, 0, 1, "A", "/a") + "\n" + "garbage\n" + std::string(5000, 'x') + "\n\n" +
                     line(today, 10, 0, 0, 600, 0, 9999, "B", "/b") + "\r\n" + line(today, 11, 0, 0, 600, 0, 1, "C", "/c");
  for (const size_t step : {size_t{1}, size_t{7}, size_t{512}, file.size()}) {
    Tally& t = fresh(today);
    static Lines in;
    in = Lines();
    for (size_t at = 0; at < file.size(); at += step) in.add(file.data() + at, step < file.size() - at ? step : file.size() - at, t);
    CHECK(t.sessions == 2 && t.secondsOn(today) == 1200 && t.bookCount == 1);  // the last line has no end
  }
}

int main() {
  calendar();
  lines();
  sums();
  finished();
  pieces();
  std::printf("%d checks, %d failed\n", checks, failures);
  if (failures == 0) std::printf("readingstats logic: ok\n");
  return failures == 0 ? 0 : 1;
}
