// Host test of Tasks' rules. GPL-3.0-or-later.
#include "logic.h"
#include "sync.h"

#include <cstdio>
#include <algorithm>
#include <cstring>
#include <map>
#include <random>
#include <string>
#include <vector>

using namespace tasks;

static int checks = 0;
static int failures = 0;
#define CHECK(c) (++checks, (c) ? 0 : (++failures, std::printf("FAIL line %d: %s\n", __LINE__, #c)))

static Task task;
static Task other;
static File file;
static char text[8 * 1024];

static Task& read(const std::string& line) {
  parse(line.data(), static_cast<int>(line.size()), task);
  return task;
}
static std::string written(const Task& t) {
  char out[kLineMax];
  return std::string(out, static_cast<size_t>(write(t, out, sizeof out)));
}
static bool keeps(const std::string& line) { return written(read(line)) == line; }
static void load(const std::string& s) {
  std::memcpy(text, s.data(), s.size());
  file.s = text;
  file.cap = sizeof text;
  file.size = static_cast<int>(s.size());
  file.index(task);
}
static std::string now() { return std::string(text, static_cast<size_t>(file.size)); }
static std::string words(const int32_t day, const int32_t today) {
  char out[32];
  dayWords(day, today, out, sizeof out);
  return out;
}

#include "test_sync.inc"

int main() {
  testSync();

  // One line, and back.
  const std::string full = "(A) 2026-12-28 Call the dentist @phone +Health due:2026-12-30 t:14:05 rec:2w";
  read(full);
  CHECK(!task.done && task.priority == 'A' && task.made == days(2026, 12, 28) && task.due == days(2026, 12, 30));
  CHECK(task.minute == 845 && !std::strcmp(task.list, "Health") && !std::strcmp(task.repeat, "2w"));
  CHECK(!std::strcmp(task.text, "Call the dentist @phone"));
  CHECK(keeps(full) && keeps("Milk") && keeps("x Milk") && keeps("x 2026-12-29 2026-12-20 Milk +Shopping pri:B"));
  CHECK(written(read("due:2026-12-30 +Home Paint   the door")) == "Paint the door +Home due:2026-12-30");
  read("Pay 5+5 for +1 more url:http://a.b due:soon due:2026-02-30 rec:often t:99:00");
  CHECK(task.due == kNoDay && task.list[0] == '\0' && task.repeat[0] == '\0');
  CHECK(!std::strcmp(task.text, "Pay 5+5 for +1 more url:http://a.b due:soon due:2026-02-30 rec:often t:99:00"));

  // Words that look like something else stay words.
  const char* const hard[] = {"Learn +basics", "x ray", "(A) minor", "2026-01-01 party", "Say due:2026-01-01", "Meet t:10:00",
                              "Write rec:1w", "x 2026-01-01 y", "pri:A list", "+a +b +c", "sync:abcdefghij on", "rec:own"};
  for (const char* h : hard) {
    for (int done = 0; done < 2; ++done) {
      for (int with = 0; with < 2; ++with) {
        other.clear();
        copy(other.text, kTextMax, h);
        other.done = done != 0;
        if (with) {
          copy(other.list, kListMax, "Home");
          other.due = days(2027, 1, 2);
          other.minute = 60;
          other.priority = 'C';
        }
        const std::string line = written(other);
        read(line);
        const bool ok = !std::strcmp(task.text, h) && task.done == other.done && task.due == other.due &&
                        !std::strcmp(task.list, other.list) && task.minute == other.minute && task.repeat[0] == '\0' &&
                        task.priority == other.priority && written(task) == line;
        if (!ok) std::printf("  '%s' -> '%s' -> '%s'\n", h, line.c_str(), task.text);
        CHECK(ok);
      }
    }
  }
  read(std::string(3000, 'a'));
  CHECK(std::strlen(task.text) < static_cast<size_t>(kTextMax));

  // Lists and typed text.
  char out[kListMax];
  CHECK(listWord(" +Home & garden ", out) && !std::strcmp(out, "Home_&_garden"));
  CHECK(listWord("2027 plans", out) && !std::strcmp(out, "_2027_plans"));
  CHECK(!listWord(" + ", out));
  char name[kListMax];
  listName("_2027_plans", name, sizeof name);
  CHECK(!std::strcmp(name, "2027 plans"));
  char line[8];
  CHECK(oneLine("  a \n b\t", line, sizeof line) == 3 && !std::strcmp(line, "a b"));
  CHECK(oneLine("abcdef\xC3\xA9", line, sizeof line) == 6 && !std::strcmp(line, "abcdef"));

  // Days and repeats.
  const int32_t today = days(2026, 12, 29);  // a Tuesday
  CHECK(weekday(today) == 2 && date(today).y == 2026 && date(today).m == 12 && date(today).d == 29);
  CHECK(nextDay("1d", today, today) == today + 1 && nextDay("1w", today - 1, today) == today + 6);
  CHECK(nextDay("1w", today - 21, today) == today + 7 && nextDay("3d", today + 5, today) == today + 8);
  CHECK(nextDay("1m", days(2027, 1, 31), today) == days(2027, 2, 28) && nextDay("1y", days(2028, 2, 29), today) == days(2029, 2, 28));
  CHECK(nextDay("1m", days(2026, 8, 31), today) == days(2026, 12, 31) && nextDay("6m", days(2026, 9, 1), today) == days(2027, 3, 1));
  CHECK(nextDay("1b", days(2027, 1, 1), today) == days(2027, 1, 4) && nextDay("1b", today - 5, today) == today + 1);
  CHECK(nextDay("", today, today) == kNoDay && nextDay("1d", kNoDay, today) == kNoDay && nextDay("+1w", today, kNoDay) == today + 7);
  char every[32];
  repeatWords("2w", every, sizeof every);
  CHECK(!std::strcmp(every, "every 2 weeks"));
  repeatWords("1b", every, sizeof every);
  CHECK(!std::strcmp(every, "every weekday"));
  CHECK(step("0d").count == 0 && step("1").count == 0 && step("d").count == 0 && step("1dd").count == 0);
  CHECK(words(today, today) == "Today" && words(today + 1, today) == "Tomorrow" && words(today - 1, today) == "Yesterday");
  CHECK(words(today + 3, today) == "Friday" && words(today + 7, today) == "5 Jan 2027" && words(today - 9, today) == "20 Dec");
  CHECK(words(today, kNoDay) == "29 Dec 2026" && words(kNoDay, today).empty());

  // The file: nothing else in it changes.
  const std::string doc = "Milk +Shopping\r\n\n  \nCall Ann due:2026-12-29\n(B) Rent due:2026-12-29 rec:1m\nx Eggs +Shopping";
  load(doc);
  CHECK(file.count == 4 && file.listCount == 2 && file.items[0].list == 1 && file.items[1].list == 0 && !file.more);
  CHECK(before(file, 2, 1) && before(file, 1, 0) && !before(file, 0, 1));
  CHECK(toggle(file, 0, today, task) == -1 && now() == "x 2026-12-29 " + doc);
  CHECK(toggle(file, 0, today, task) == -1 && now() == doc);
  CHECK(toggle(file, 2, today, task) == 4 && file.count == 5);
  CHECK(now() == "Milk +Shopping\r\n\n  \nCall Ann due:2026-12-29\nx 2026-12-29 Rent due:2026-12-29 pri:B\n"
                 "x Eggs +Shopping\n(B) Rent due:2027-01-29 rec:1m\n");
  file.read(4, task);
  CHECK(!std::strcmp(task.text, "Rent") && task.due == days(2027, 1, 29));
  file.remove(1);
  file.read(1, task);
  CHECK(file.count == 4 && !std::strcmp(task.text, "Rent") && task.done);
  file.read(3, task);
  CHECK(!task.done && task.priority == 'B');
  // The server's twin goes on with the next time.
  load("Rent due:2026-12-29 rec:1m sync:abcdefghij");
  CHECK(toggle(file, 0, today, task) == 1 && now() == "x 2026-12-29 Rent due:2026-12-29\nRent due:2027-01-29 rec:1m sync:abcdefghij\n");
  load("Milk +Shopping\nCall\nx Rent\n(B) Rent due:2027-01-29 rec:1m\n");
  file.remove(3);
  file.remove(2);
  file.remove(1);
  file.remove(0);
  CHECK(file.count == 0 && now().empty());
  other.clear();
  copy(other.text, kTextMax, "First");
  load("");
  CHECK(file.append(other) == 0 && now() == "First\n");
  file.cap = 10;
  CHECK(file.append(other) == -1 && now() == "First\n");
  copy(other.text, kTextMax, "Something longer");
  CHECK(!file.put(0, other) && now() == "First\n");
  std::string many;
  for (int i = 0; i < kItems + 5; ++i) many += "t\n";
  load(many);
  CHECK(file.count == kItems && file.more);
  std::printf("tasks: %d checks, %d failed\n", checks, failures);
  return failures != 0;
}
