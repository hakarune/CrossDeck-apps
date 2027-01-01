// Host test for End Cards: the reader's event, what the log knows about a book,
// its highlights and the surprise. GPL-3.0-or-later.
#include <cstdio>
#include <cstring>
#include <string>

#include "logic.h"

static int checks = 0, failures = 0;
#define CHECK(c)                                       \
  do {                                                 \
    ++checks;                                          \
    if (!(c)) {                                        \
      ++failures;                                      \
      std::printf("FAIL line %d: %s\n", __LINE__, #c); \
    }                                                  \
  } while (0)

static std::string session(const int32_t day, const unsigned secs, const int from, const int to, const std::string& title,
                           const std::string& path) {
  return "{\"doc\":\"00\",\"start\":" + std::to_string(static_cast<long long>(day) * 86400 + 3600) + ",\"secs\":" +
         std::to_string(secs) + ",\"tz\":0,\"from\":" + std::to_string(from) + ",\"to\":" + std::to_string(to) +
         ",\"title\":\"" + title + "\",\"path\":\"" + path + "\"}";
}

static uint32_t id(const std::string& path) { return stats::detail::hash({path.data(), path.size()}); }

static void events() {
  const std::string line =
      "{\"e\":\"reader.end\",\"id\":\"0000a1b2-3\",\"ts\":1800000000,\"vars\":{\"book\":\"/Books/A \\\"book\\\": one.epub\"}}";
  stats::detail::Text t;
  CHECK(cards::member(line.data(), line.size(), "book", t));
  CHECK(std::string(t.at, t.n) == "/Books/A \\\"book\\\": one.epub");
  CHECK(cards::number(line.data(), line.size(), "ts") == 1800000000U);
  CHECK(!cards::member(line.data(), line.size(), "path", t) && cards::number(line.data(), line.size(), "from") == 0);
  CHECK(!cards::member("{\"book\":\"/cut", 13, "book", t));
  CHECK(!cards::member("", 0, "book", t));
}

static void lines() {
  cards::Lines<8> cut;
  std::string seen;
  const auto each = [&](const char* s, const size_t n, const bool over) {
    seen += std::string(s, n) + (over ? "!" : "") + "|";
  };
  cut.add("ab\r\ncd", 6, each);
  cut.add("ef\n0123456789\n\nlast", 19, each);
  CHECK(seen == "ab|cdef|01234567!||");
}

static void record() {
  const int32_t day = stats::daysFromCivil(2027, 2, 10);
  static cards::Record r;
  r = cards::Record();
  r.book = id("/b.epub");
  r.today = day + 3;
  const auto add = [&](const std::string& s) { r.add(s.data(), s.size()); };
  add(session(day - 60, 500, 0, 10000, "Last year", "/old.epub"));
  add(session(day - 9, 600, 0, 10000, "First", "/a.epub"));
  add(session(day, 3600, 120, 5000, "Second", "/b.epub"));
  add(session(day + 1, 60, 9000, 10000, "First", "/a.epub"));  // its end once more
  add("not a session");
  CHECK(r.count == 1 && r.number == 0 && r.seen && r.fromStart);
  add(session(day + 3, 1800, 5000, 10000, "Second", "/b.epub"));
  CHECK(r.count == 2 && r.number == 2 && r.seconds == 5400 && r.days() == 4);
  CHECK(r.rowCount == 2 && !std::strcmp(r.rows[1].title, "Second") && r.rows[1].day == day + 3);
  r.finishNow("Second");
  CHECK(r.count == 2);
  for (int i = 0; i < 30; ++i) add(session(day + 3, 60, 0, 10000, "B" + std::to_string(i), "/x" + std::to_string(i)));
  CHECK(r.count == 32 && r.rowCount == cards::kRows && !std::strcmp(r.rows[cards::kRows - 1].title, "B29"));

  r = cards::Record();  // the log missed its end, and it was opened in the middle
  r.book = id("/b.epub");
  r.today = day;
  add(session(day, 3600, 4000, 9000, "Second", "/b.epub"));
  CHECK(r.count == 0 && !r.fromStart);
  r.finishNow("The Second");
  CHECK(r.number == 1 && !std::strcmp(r.rows[0].title, "The Second"));
  r = cards::Record();  // no clock
  r.finishNow("Second");
  CHECK(r.count == 0 && r.rowCount == 0);
}

static void quotes() {
  const std::string file =
      "Dune (Frank Herbert)\n- Your Highlight on Page 1\nAnother book's highlight, not ours\n==========\n"
      "It (A Tale) (Jane (J.) Roe)\n- Your Highlight on Page 2 | One\nThe first highlight of them\n==========\n"
      "It (A Tale) (Jane (J.) Roe)\n- Your Note on Page 2\nOnly a note, and not a highlight\n==========\n"
      "It (A Tale) (Jane (J.) Roe)\r\n- Your Highlight on Page 3\r\n\r\nThe second,\r\nin two lines\r\n==========\r\n"
      "It (A Tale) (Jane (J.) Roe)\n- Your Highlight on Page 4\nshort\n==========\n"
      "It (A Tale) (Jane (J.) Roe)\n- Your Highlight on Page 5\n" + std::string(cards::kQuote + 1, 'x') + "\n==========\n"
      "It (A Tale) Again (X)\n- Your Highlight on Page 6\nA book whose title only begins alike\n==========\n";
  const auto read = [&](const char* title, const int want) {
    static cards::Quotes q;
    q = cards::Quotes();
    q.title = title;
    q.want = want;
    cards::Lines<1200> l;
    l.add(file.data(), file.size(), [&](const char* s, const size_t n, const bool cut) { q.add(s, n, cut); });
    return &q;
  };
  const cards::Quotes* q = read("It (A Tale)", -1);
  CHECK(q->count == 2 && q->text[0] == '\0' && !std::strcmp(q->author, "Jane (J.) Roe"));
  CHECK(!std::strcmp(read("It (A Tale)", 0)->text, "The first highlight of them"));
  CHECK(!std::strcmp(read("It (A Tale)", 1)->text, "The second, in two lines"));
  CHECK(read("It", -1)->count == 0 || !std::strcmp(read("It", -1)->author, "Jane (J.) Roe"));
  CHECK(read("Emma", -1)->count == 0 && read("", -1)->count == 0);
}

int main() {
  events();
  lines();
  record();
  quotes();
  bool with[cards::Kinds] = {}, without[cards::Kinds] = {};
  for (uint32_t i = 0; i < 100; ++i) {
    with[cards::surprise(i, true)] = true;
    without[cards::surprise(i, false)] = true;
  }
  CHECK(with[0] && with[1] && with[2] && with[3]);
  CHECK(without[0] && !without[cards::Highlight] && without[2] && without[3]);
  std::printf("endcards: %d checks, %d failed\n", checks, failures);
  return failures ? 1 : 0;
}
