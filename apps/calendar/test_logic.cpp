// Host test for Calendar's rules. GPL-3.0-or-later.
#include <stdio.h>
#include <string.h>

#include <string>
#include <vector>

#include "logic.h"

static int checks = 0;
static int failures = 0;
static void check(const bool ok, const char* what, const int line) {
  ++checks;
  if (ok) return;
  ++failures;
  printf("FAILED line %d: %s\n", line, what);
}
#define CHECK(x) check(x, #x, __LINE__)

static cal::Event events[200];
static cal::Reader reader;

// Reads a calendar for `count` days from a date, `piece` bytes at a time.
static std::vector<std::string> titles;
static cal::Store read(const std::string& body, const char* place, const int32_t from, const int count, const int piece = 7, const int cap = 200) {
  static cal::Zone home;
  home = cal::known(cal::find(place));
  titles.clear();
  cal::Store store(events, cap, [](const uint16_t number, const char* title) {
    titles.resize(number + 1);
    titles[number] = title;
  });
  const std::string all = "BEGIN:VCALENDAR\r\n" + body + "END:VCALENDAR\r\n";
  reader.open(&store, &home, from, from + count, 3);
  for (size_t i = 0; i < all.size(); i += piece) reader.feed(all.data() + i, static_cast<int>(all.size() - i < static_cast<size_t>(piece) ? all.size() - i : piece));
  reader.close();
  return store;
}
static std::string event(const std::string& lines) { return "BEGIN:VEVENT\r\n" + lines + "END:VEVENT\r\n"; }
static int32_t at(const int y, const int m, const int d, const int hour = 0, const int minute = 0) {
  return cal::days(y, m, d) * cal::kDay + hour * 60 + minute;
}

int main() {
  // Days.
  CHECK(cal::days(1970, 1, 1) == 0 && cal::weekday(0) == 4);
  for (int32_t d = -30000; d < 90000; d += 17) {
    const cal::Date t = cal::date(d);
    if (cal::days(t.y, t.m, t.d) != d) CHECK(false);
  }
  CHECK(cal::weekday(cal::days(2026, 12, 23)) == 3);
  CHECK(cal::monthDays(2028, 2) == 29 && cal::monthDays(2100, 2) == 28);

  // Time zones, on both sides of their changes.
  const cal::Zone ny = cal::known(cal::find("America/New_York"));
  CHECK(ny.toUtc(at(2026, 1, 5, 9)) == at(2026, 1, 5, 14));
  CHECK(ny.toUtc(at(2026, 7, 5, 9)) == at(2026, 7, 5, 13));
  CHECK(ny.toWall(at(2026, 3, 8, 6, 59)) == at(2026, 3, 8, 1, 59));
  CHECK(ny.toWall(at(2026, 3, 8, 7)) == at(2026, 3, 8, 3));
  CHECK(ny.toWall(at(2026, 11, 1, 6)) == at(2026, 11, 1, 1));
  const cal::Zone sydney = cal::known(cal::find("Australia/Sydney"));
  CHECK(sydney.toWall(at(2026, 1, 1)) == at(2026, 1, 1, 11));
  CHECK(sydney.toWall(at(2026, 7, 1)) == at(2026, 7, 1, 10));
  CHECK(cal::find("/freeassociation.sourceforge.net/Europe/Berlin") == cal::find("Europe/Berlin"));
  CHECK(cal::find("Mars/Olympus") < 0);
  CHECK(cal::placeOf(60, at(2026, 1, 1), "Europe/Paris") == cal::find("Europe/Paris"));
  CHECK(cal::placeOf(-420, at(2026, 1, 1), "Europe/Paris") == cal::find("America/Denver"));
  CHECK(cal::placeOf(7, 0, "") < 0);

  // Plain events, cut into pieces anywhere, with long lines folded.
  for (int piece = 1; piece < 40; ++piece) {
    const cal::Store s = read(event("UID:a\r\nSUMMARY:Tea\\, cake\\nand a lo\r\n ng talk\r\nDTSTART:20261223T140000Z\r\nDTEND:20261223T153000Z\r\n"),
                              "Europe/Berlin", cal::days(2026, 12, 20), 7, piece);
    if (s.count != 1 || strcmp(titles[events[0].title].c_str(), "Tea, cake and a long talk") != 0 || events[0].start != at(2026, 12, 23, 15) ||
        events[0].end != at(2026, 12, 23, 16, 30) || events[0].calendar != 3) {
      CHECK(false);
    }
  }
  cal::Store s = read(event("UID:a\r\nDTSTART;VALUE=DATE:20261219\r\nDTEND;VALUE=DATE:20261221\r\n"), "UTC", cal::days(2026, 12, 20), 7);
  CHECK(s.count == 1 && events[0].allDay && strcmp(titles[events[0].title].c_str(), "(no title)") == 0);
  s = read(event("UID:a\r\nDTSTART;VALUE=DATE:20261219\r\n"), "UTC", cal::days(2026, 12, 20), 7);
  CHECK(s.count == 0);
  s = read(event("UID:a\r\nSTATUS:CANCELLED\r\nDTSTART:20261223T140000Z\r\n"), "UTC", cal::days(2026, 12, 20), 7);
  CHECK(s.count == 0);
  // An alarm inside an event has words of its own.
  s = read(event("UID:a\r\nSUMMARY:Mine\r\nDTSTART:20261223T140000\r\nBEGIN:VALARM\r\nSUMMARY:Alarm\r\nTRIGGER:-PT5M\r\nEND:VALARM\r\nDURATION:P1DT2H\r\n"),
           "Asia/Tokyo", cal::days(2026, 12, 20), 7);
  CHECK(s.count == 1 && strcmp(titles[events[0].title].c_str(), "Mine") == 0 && events[0].start == at(2026, 12, 23, 14) && events[0].end == at(2026, 12, 24, 16));

  // Repeats, with one left out, one moved and one cancelled.
  const std::string weekly = event("UID:w\r\nSUMMARY:Class\r\nDTSTART;TZID=America/New_York:20260105T090000\r\nDTEND;TZID=America/New_York:20260105T100000\r\n"
                                   "RRULE:FREQ=WEEKLY;BYDAY=MO,WE\r\nEXDATE;TZID=America/New_York:20260309T090000\r\n") +
                             event("UID:w\r\nSUMMARY:Class, later\r\nRECURRENCE-ID;TZID=America/New_York:20260311T090000\r\nDTSTART;TZID=America/New_York:20260312T110000\r\n") +
                             event("UID:w\r\nSTATUS:CANCELLED\r\nRECURRENCE-ID:20260316T130000Z\r\nDTSTART:20260316T130000Z\r\n");
  s = read(weekly, "Europe/London", cal::days(2026, 3, 1), 21);
  CHECK(s.count == 4);
  CHECK(events[0].start == at(2026, 3, 2, 14));
  CHECK(events[1].start == at(2026, 3, 4, 14));
  CHECK(events[2].start == at(2026, 3, 12, 15) && strcmp(titles[events[2].title].c_str(), "Class, later") == 0);
  // America has changed its clocks by now and Britain has not.
  CHECK(events[3].start == at(2026, 3, 18, 13));

  s = read(event("UID:m\r\nDTSTART:20200131T080000\r\nRRULE:FREQ=MONTHLY;BYMONTHDAY=-1\r\n"), "UTC", cal::days(2026, 1, 1), 90);
  CHECK(s.count == 3 && events[1].start == at(2026, 2, 28, 8));
  s = read(event("UID:m\r\nDTSTART:20200131T080000\r\nRRULE:FREQ=MONTHLY\r\n"), "UTC", cal::days(2026, 1, 1), 90);
  CHECK(s.count == 2);
  s = read(event("UID:y\r\nDTSTART;VALUE=DATE:20201126\r\nRRULE:FREQ=YEARLY;BYMONTH=11;BYDAY=4TH\r\n"), "UTC", cal::days(2026, 11, 1), 30);
  CHECK(s.count == 1 && events[0].start == at(2026, 11, 26));
  s = read(event("UID:l\r\nDTSTART;VALUE=DATE:20200229\r\nRRULE:FREQ=YEARLY\r\n"), "UTC", cal::days(2028, 1, 1), 90);
  CHECK(s.count == 1 && events[0].start == at(2028, 2, 29));
  s = read(event("UID:c\r\nDTSTART:20260101T080000\r\nRRULE:FREQ=DAILY;INTERVAL=2;COUNT=5\r\n"), "UTC", cal::days(2026, 1, 4), 90);
  CHECK(s.count == 3 && events[2].start == at(2026, 1, 9, 8));
  s = read(event("UID:u\r\nDTSTART:20260101T080000\r\nRRULE:FREQ=DAILY;UNTIL=20260103\r\n"), "UTC", cal::days(2026, 1, 1), 90);
  CHECK(s.count == 3);
  s = read(event("UID:p\r\nDTSTART:20260130T080000\r\nRRULE:FREQ=MONTHLY;BYDAY=MO,TU,WE,TH,FR;BYSETPOS=-1\r\n"), "UTC", cal::days(2026, 5, 1), 31);
  CHECK(s.count == 1 && events[0].start == at(2026, 5, 29, 8));
  s = read(event("UID:r\r\nDTSTART:20260101T080000\r\nRDATE:20260103T080000,20260105T090000\r\n"), "UTC", cal::days(2026, 1, 1), 9);
  CHECK(s.count == 3);
  // A rule that never comes true ends.
  s = read(event("UID:n\r\nDTSTART:20260101T080000\r\nRRULE:FREQ=MONTHLY;BYMONTH=2;BYMONTHDAY=31\r\n"), "UTC", cal::days(2026, 1, 1), 90);
  CHECK(s.count == 0);

  // A zone the file describes itself, under a name of its own.
  const std::string own = "BEGIN:VTIMEZONE\r\nTZID:Office\r\nBEGIN:STANDARD\r\nDTSTART:16010101T030000\r\nTZOFFSETFROM:+0200\r\nTZOFFSETTO:+0100\r\n"
                          "RRULE:FREQ=YEARLY;INTERVAL=1;BYDAY=-1SU;BYMONTH=10\r\nEND:STANDARD\r\nBEGIN:DAYLIGHT\r\nDTSTART:16010101T020000\r\n"
                          "TZOFFSETFROM:+0100\r\nTZOFFSETTO:+0200\r\nRRULE:FREQ=YEARLY;INTERVAL=1;BYDAY=-1SU;BYMONTH=3\r\nEND:DAYLIGHT\r\nEND:VTIMEZONE\r\n";
  s = read(own + event("UID:o\r\nDTSTART;TZID=\"Office\":20260701T090000\r\n"), "UTC", cal::days(2026, 7, 1), 1);
  CHECK(s.count == 1 && events[0].start == at(2026, 7, 1, 7));
  s = read(own + event("UID:o\r\nDTSTART;TZID=Office:20260201T090000\r\n"), "UTC", cal::days(2026, 2, 1), 1);
  CHECK(s.count == 1 && events[0].start == at(2026, 2, 1, 8));

  // Too many events: the first ones stay.
  s = read(event("UID:d\r\nDTSTART:20260101T080000\r\nRRULE:FREQ=DAILY\r\n") + event("UID:e\r\nDTSTART:20260102T070000\r\n"), "UTC",
           cal::days(2026, 1, 1), 90, 7, 5);
  CHECK(s.count == 5 && s.full && events[1].start == at(2026, 1, 2, 7) && events[4].start == at(2026, 1, 4, 8));

  // The words of one event.
  static cal::Words words;
  char out[200];
  words.open(out, sizeof out);
  const char* one = "BEGIN:VEVENT\r\nLOCATION;X=\"a:b\":Room 4\\, east\r\nBEGIN:VALARM\r\nDESCRIPTION:no\r\nEND:VALARM\r\nDESCRIPTION:One\\nT\r\n wo\r\nEND:VEVENT\r\nBEGIN:VEVENT\r\nDESCRIPTION:other\r\n";
  for (const char* p = one; *p != '\0'; ++p) words.feed(p, 1);
  CHECK(words.done && strcmp(out, "One\nTwo") == 0 && strcmp(words.place, "Room 4, east") == 0);

  // Addresses.
  char url[cal::kUrl];
  CHECK(cal::address("webcal://a.example/x.ics", url) && strcmp(url, "https://a.example/x.ics") == 0);
  CHECK(cal::address(" a.example/x.ics ", url) && strcmp(url, "https://a.example/x.ics") == 0);
  CHECK(cal::address("http://a.example/x", url) && strcmp(url, "http://a.example/x") == 0);
  CHECK(!cal::address("hello", url) && !cal::address("a.example/x y", url) && !cal::address("", url));

  printf("calendar: %d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
