// Calendar for CrossDeck: what is coming up in the calendars you subscribe
// to, by day or by month. It only reads them. GPL-3.0-or-later.
#include "kit.h"
#include "logic.h"

namespace {

enum : int {
  kUpdate = 1, kMonth, kToday, kSetup, kAdd, kPlace, kWeek, kClock, kShow, kRemove,
  kEvent = 100, kDayCell = 1000, kCalendar = 1100, kPlaceRow = 1200
};

constexpr uint32_t kMagic = 0x314C4143u;
constexpr uint32_t kWindowMagic = 0x324C4143u;
constexpr int kMaxCalendars = 8;
constexpr int kMaxEvents = 420;
constexpr int kTextMax = 12 * 1024;
constexpr int kPiece = 2048;
constexpr int kSpan = 110;  // days read at once
constexpr int kAhead = 45;  // and the fewest there should be ahead

struct Calendar {
  char url[cal::kUrl];  // empty for a file put on the card by hand
  char name[60];
  char file[80];
  uint32_t id;
  bool other;  // which of its two files is the good one
  bool failed;
  bool hidden;
};
struct Settings {
  uint32_t magic;
  int8_t place;  // -1 to go by the reader's clock
  bool sunday;
  bool halfDay;
  uint32_t hidden[kMaxCalendars];
};
struct Window {
  uint32_t magic;
  uint32_t calendars;  // what it was read from
  int32_t from;
  int32_t to;
  int32_t updated;  // minutes, on the owner's clock
  cal::Zone home;
  char hint[48];  // the zone the calendars say they are in
  bool full;
  bool titles;  // which of the two files has them
  int count;
  cal::Event events[kMaxEvents];
};

Calendar calendars[kMaxCalendars];
int calendarCount = 0;
Settings settings = {kMagic, -1, false, false, {}};
Window all;
cal::Zone home;
int32_t now = 0;  // minutes, on the owner's clock; 0 when it is not set
// The one reads calendars, the other an event's words: never both.
union Room {
  cal::Reader reader;
  cal::Words words;
  Room() {}
} room;
cal::Reader& reader = room.reader;
cal::Words& words = room.words;
char text[kTextMax];
int textSize = 0;
char piece[kPiece];
kit::Pages pages;
kit::List list;

int32_t today() { return now / cal::kDay; }

// ---- Words -----------------------------------------------------------------------

constexpr const char* kDays[] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
constexpr const char* kMonths[] = {"January", "February", "March",     "April",   "May",      "June",
                                   "July",    "August",   "September", "October", "November", "December"};

template <unsigned N>
void addShort(ui::Str<N>& s, const char* word) {
  const char three[4] = {word[0], word[1], word[2], '\0'};
  s.add(three);
}
template <unsigned N>
void addDay(ui::Str<N>& s, const int32_t day, const bool whole = true) {
  const cal::Date d = cal::date(day);
  if (whole) {
    s.add(kDays[cal::weekday(day)]).add(" ").add(d.d).add(" ").add(kMonths[d.m - 1]);
  } else {
    addShort(s, kDays[cal::weekday(day)]);
    s.add(" ").add(d.d).add(" ");
    addShort(s, kMonths[d.m - 1]);
  }
  if (now > 0 && d.y != cal::date(today()).y) s.add(" ").add(d.y);
}
template <unsigned N>
void addTime(ui::Str<N>& s, const int32_t minute) {
  const int m = static_cast<int>(minute % cal::kDay);
  int h = m / 60;
  if (settings.halfDay) h = h % 12 == 0 ? 12 : h % 12;
  if (h < 10 && !settings.halfDay) s.add("0");
  s.add(h).add(m % 60 < 10 ? ":0" : ":").add(m % 60);
  if (settings.halfDay) s.add(m < 720 ? " am" : " pm");
}

// ---- Files -----------------------------------------------------------------------

template <class Eat>
bool readFile(const char* name, uint32_t at, uint32_t size, Eat eat) {
  char path[240];
  if (!store::path(path, sizeof path, name)) return false;
  while (size > 0) {
    const uint32_t want = size < kPiece ? size : static_cast<uint32_t>(kPiece);
    const int n = dsn_fs_read_at(path, ui::len(path), at, piece, want);
    if (n < 0) return false;
    if (n == 0 || !eat(piece, n)) break;
    at += static_cast<uint32_t>(n);
    size -= static_cast<uint32_t>(n);
  }
  return true;
}
bool exists(const char* name) {
  return readFile(name, 0, 1, [](const char*, int) { return false; });
}

// A calendar from an address has two files, so that a bad answer never takes
// the place of a good one.
void nameFile(char* out, const unsigned cap, const uint32_t id, const bool other) {
  int n = deck_copy(out, cap, "cal-");
  for (int shift = 28; shift >= 0; shift -= 4) {
    const char digit[2] = {"0123456789abcdef"[id >> shift & 15], '\0'};
    n = deck_append(out, n, cap, digit);
  }
  deck_append(out, n, cap, other ? "-b.ics" : "-a.ics");
}

// The events' titles are on the card, in one of two files: the days kept for
// the next start go on having theirs while others are looked at.
constexpr int kTogether = 16;
char titles[kTogether][cal::kTitle];
uint32_t titlesAt = 0;  // the number of the first
int titlesHeld = 0;
const char* titleFile() { return all.titles ? "titles-b.dat" : "titles-a.dat"; }

void writeTitles() {
  char path[240];
  if (titlesHeld > 0 && store::path(path, sizeof path, titleFile())) {
    if (titlesAt == 0) store::remove(titleFile());
    dsn_fs_write_at(path, ui::len(path), titlesAt * cal::kTitle, titles, static_cast<uint32_t>(titlesHeld * cal::kTitle));
  }
  titlesAt += static_cast<uint32_t>(titlesHeld);
  titlesHeld = 0;
}
void keepTitle(uint16_t, const char* title) {
  deck_copy(titles[titlesHeld++], cal::kTitle, title);
  if (titlesHeld == kTogether) writeTitles();
}
// Good until the next one is asked for.
const char* titleOf(const cal::Event& e) {
  static char title[cal::kTitle];
  char path[240];
  title[0] = '\0';
  if (!store::path(path, sizeof path, titleFile()) ||
      dsn_fs_read_at(path, ui::len(path), static_cast<uint32_t>(e.title) * cal::kTitle, title, cal::kTitle) != cal::kTitle) {
    return "(no title)";
  }
  title[cal::kTitle - 1] = '\0';
  return title;
}

bool isHidden(const uint32_t id) {
  for (const uint32_t h : settings.hidden) {
    if (h == id) return true;
  }
  return false;
}

void saveSettings() {
  int n = 0;
  for (uint32_t& h : settings.hidden) h = 0;
  for (int i = 0; i < calendarCount; ++i) {
    if (calendars[i].hidden) settings.hidden[n++] = calendars[i].id;
  }
  store::save("settings.dat", &settings, sizeof settings);
}

void saveCalendars() {
  int n = 0;
  text[0] = '\0';
  for (int i = 0; i < calendarCount; ++i) {
    if (calendars[i].url[0] == '\0') continue;
    n = deck_append(text, n, kTextMax, calendars[i].url);
    n = deck_append(text, n, kTextMax, "\t");
    n = deck_append(text, n, kTextMax, calendars[i].name);
    n = deck_append(text, n, kTextMax, "\n");
  }
  store::save("calendars.txt", text, static_cast<unsigned>(n));
}

bool addAddress(const char* typed, const char* name) {
  if (calendarCount >= kMaxCalendars) return false;
  Calendar& c = calendars[calendarCount];
  c = Calendar{};
  if (!cal::address(typed, c.url)) return false;
  c.id = cal::hash(c.url);
  for (int i = 0; i < calendarCount; ++i) {
    if (calendars[i].id == c.id) return false;
  }
  deck_copy(c.name, sizeof c.name, name);
  nameFile(c.file, sizeof c.file, c.id, true);
  c.other = exists(c.file);
  nameFile(c.file, sizeof c.file, c.id, c.other);
  c.hidden = isHidden(c.id);
  ++calendarCount;
  return true;
}

// One address a line in calendars.txt, with a name after a tab or a space;
// and every .ics file somebody put in the app's folder.
void loadCalendars() {
  calendarCount = 0;
  int n = store::load("calendars.txt", text, kTextMax - 1);
  text[n > 0 ? n : 0] = '\0';
  for (char* p = text; *p != '\0';) {
    while (*p == ' ') ++p;
    char* end = p;
    char* gap = nullptr;
    while (*end != '\0' && *end != '\n') {
      if ((*end == '\t' || *end == ' ') && gap == nullptr) gap = end;
      ++end;
    }
    char* next = *end != '\0' ? end + 1 : end;
    if (end > p && end[-1] == '\r') --end;
    *end = '\0';
    if (gap != nullptr) *gap = '\0';
    addAddress(p, gap != nullptr && gap < end ? gap + 1 : "");
    p = next;
  }
  char dir[160];
  if (dsn_fs_app_dir(dir, sizeof dir) <= 0) return;
  n = dsn_fs_list(dir, ui::len(dir), text, kTextMax - 1);
  text[n > 0 ? n : 0] = '\0';
  for (char* p = text; *p != '\0' && calendarCount < kMaxCalendars;) {
    char* end = p;
    while (*end != '\0' && *end != '\n') ++end;
    char* next = *end != '\0' ? end + 1 : end;
    *end = '\0';
    const int size = static_cast<int>(end - p);
    const bool ics = size > 4 && size < 76 && end[-4] == '.' && cal::lower(end[-3]) == 'i' && cal::lower(end[-2]) == 'c' &&
                     cal::lower(end[-1]) == 's';
    if (ics && p[0] != '.' && !cal::starts(p, "cal-")) {
      Calendar& c = calendars[calendarCount++];
      c = Calendar{};
      deck_copy(c.file, sizeof c.file, p);
      end[-4] = '\0';
      deck_copy(c.name, sizeof c.name, p);
      c.id = cal::hash(c.file);
      c.hidden = isHidden(c.id);
    }
    p = next;
  }
}

uint32_t allIds() {
  uint32_t h = 7;
  for (int i = 0; i < calendarCount; ++i) h = h * 31 + calendars[i].id;
  return h;
}

// ---- The clock -------------------------------------------------------------------

// Where the owner is: the place chosen, or the one that fits the reader's
// clock, or, when that was never set to a place, the calendars' own.
void setClock() {
  const int32_t unix = dsn_time();
  if (unix <= 0) {
    now = 0;
    return;
  }
  const int32_t utc = unix / 60;
  if (settings.place >= 0 && settings.place < cal::kKnownCount) {
    home = cal::known(settings.place);
  } else {
    int32_t offset = 0;
    DsnClock clock;
    if (dsn_clock(&clock, sizeof clock) >= 0 && clock.year >= 2020) {
      offset = cal::days(clock.year, clock.month, clock.day) * cal::kDay + clock.hour * 60 + clock.minute - utc;
      // The two clocks were not read in the same second.
      offset = cal::floorDiv(offset + 7, 15) * 15;
    }
    const int hint = cal::find(all.hint);
    const int place = offset == 0 && hint >= 0 ? hint : cal::placeOf(static_cast<int>(offset), utc, all.hint);
    if (place >= 0) {
      home = cal::known(place);
    } else {
      home = cal::Zone{};
      home.standard = home.summer = static_cast<int16_t>(offset);
    }
  }
  now = home.toWall(utc);
}

bool sameZone(const cal::Zone& a, const cal::Zone& b) { return cal::same(a.name, b.name) && a.standard == b.standard; }

// ---- Reading the calendars -------------------------------------------------------

bool savedTitles = false;  // the file the saved days have theirs in

void saveWindow() {
  savedTitles = all.titles;
  store::save("agenda.dat", &all, static_cast<unsigned>(reinterpret_cast<char*>(all.events + all.count) - reinterpret_cast<char*>(&all)));
}

// Fills the window with the days from the week before `day`'s month on.
void readAll(const int32_t day) {
  if (calendarCount > 0) kit::busy("CALENDAR", "Reading your calendars...");
  const cal::Date d = cal::date(day);
  bool learned = false;
  all.titles = !savedTitles;
  for (int pass = 0; pass < 2; ++pass) {
    all.magic = kWindowMagic;
    all.calendars = allIds();
    all.from = cal::days(d.y, d.m, 1) - 7;
    all.to = all.from + kSpan;
    all.home = home;
    titlesAt = 0;
    titlesHeld = 0;
    cal::Store store(all.events, kMaxEvents, keepTitle);
    for (int i = 0; i < calendarCount; ++i) {
      Calendar& c = calendars[i];
      reader.open(&store, &home, all.from, all.to, static_cast<uint8_t>(i));
      const bool there = readFile(c.file, 0, 0x7FFFFFFF, [](const char* p, const int n) {
        reader.feed(p, n);
        return true;
      });
      reader.close();
      if (there) c.failed = c.failed || !reader.isCalendar;
      if (!there && c.url[0] == '\0') c.failed = true;
      if (c.name[0] == '\0' && reader.name[0] != '\0') {
        deck_copy(c.name, sizeof c.name, reader.name);
        learned = true;
      }
      if (all.hint[0] == '\0' && cal::find(reader.zoneName) >= 0) deck_copy(all.hint, sizeof all.hint, reader.zoneName);
    }
    writeTitles();
    all.count = store.count;
    all.full = store.full;
    // The calendars may have told where the owner is.
    setClock();
    if (sameZone(home, all.home)) break;
  }
  if (learned) saveCalendars();
  if (now > 0 && all.from <= today() && today() + kAhead <= all.to) saveWindow();
}

void need(const int32_t day) {
  if (day < all.from || day + kAhead > all.to || !sameZone(home, all.home)) readAll(day);
}

// Fetches one calendar into its spare file, and keeps that if it is one.
// Answers what the fetch did, or 0 for something that is not a calendar.
int fetchOne(Calendar& c) {
  char spare[80];
  char path[240];
  nameFile(spare, sizeof spare, c.id, !c.other);
  if (!store::path(path, sizeof path, spare)) return DSN_ERR_INVALID;
  const int got = kit::fetch(c.url, path);
  if (got <= 0) return got == 0 ? DSN_ERR_IO : got;
  static bool good;
  good = false;
  readFile(spare, 0, 400, [](const char* p, const int n) {
    static const char kStart[] = "BEGIN:VCALENDAR";
    for (int i = 0; i + 15 <= n && !good; ++i) {
      int k = 0;
      while (k < 15 && p[i + k] == kStart[k]) ++k;
      good = k == 15;
    }
    return false;
  });
  if (!good) {
    store::remove(spare);
    return 0;
  }
  if (exists(c.file)) store::remove(c.file);
  c.other = !c.other;
  deck_copy(c.file, sizeof c.file, spare);
  return got;
}

const char* nameOf(const int i) { return calendars[i].name[0] != '\0' ? calendars[i].name : "Calendar"; }

void update() {
  int links = 0;
  for (int i = 0; i < calendarCount; ++i) links += calendars[i].url[0] != '\0';
  if (links > 0 && !kit::online("CALENDAR")) return;
  int bad = 0;
  int last = 0;
  bool stopped = false;
  for (int i = 0; i < calendarCount && !stopped; ++i) {
    Calendar& c = calendars[i];
    c.failed = false;
    if (c.url[0] == '\0') continue;
    ui::Str<120> s;
    s.add("Fetching ").add(nameOf(i)).add("...");
    kit::busy("CALENDAR", s.c_str());
    const int got = fetchOne(c);
    stopped = got == DSN_ERR_CANCELLED;
    c.failed = got <= 0 && !stopped;
    if (c.failed) {
      ++bad;
      last = i;
    }
  }
  setClock();
  if (now > 0) {
    readAll(today());
    if (!stopped && bad < links) {
      // Only now is it certain where the owner is.
      all.updated = now;
      saveWindow();
    }
  }
  kit::finish = true;
  if (bad > 0) {
    ui::Str<200> s;
    s.add(nameOf(last)).add(bad > 1 ? " and others" : "").add(" could not be fetched. What was read before is still here.");
    kit::tell("CALENDAR", s.c_str());
  }
}

bool addCalendar() {
  if (calendarCount >= kMaxCalendars) {
    kit::tell("CALENDARS", "There is room for eight calendars. Remove one first.");
    return false;
  }
  static char typed[cal::kUrl];
  if (!kit::type("The calendar's iCal address", typed, sizeof typed)) return false;
  const int at = calendarCount;
  if (!addAddress(typed, "")) {
    kit::tell("CALENDARS", "That is not an address, or it is already here. It should start with https:// or webcal://.");
    return false;
  }
  if (!kit::online("CALENDARS")) {
    --calendarCount;
    return false;
  }
  kit::busy("CALENDARS", "Fetching the calendar...");
  const int got = fetchOne(calendars[at]);
  if (got <= 0) {
    --calendarCount;
    if (got == DSN_ERR_CANCELLED) return false;
    kit::tell("CALENDARS", got == 0 ? "That address gives a web page and not a calendar. Look for one called iCal or ICS."
                                    : "The address did not answer. Check it letter by letter.");
    return false;
  }
  saveCalendars();
  setClock();
  if (now > 0) readAll(today());
  return true;
}

void removeCalendar(const int i) {
  Calendar& c = calendars[i];
  store::remove(c.file);
  for (int k = i; k + 1 < calendarCount; ++k) calendars[k] = calendars[k + 1];
  --calendarCount;
  saveCalendars();
  saveSettings();
  if (now > 0) readAll(today());
}

// ---- One event -------------------------------------------------------------------

int shown = 0;

bool on(const cal::Event& e, const int32_t day) {
  const int32_t a = day * cal::kDay;
  if (calendars[e.calendar].hidden || e.start >= a + cal::kDay) return false;
  return e.end > a || (e.start == e.end && e.start >= a);
}

void drawEvent() {
  const cal::Event& e = all.events[shown];
  kit::begin(nameOf(e.calendar));
  int y = kit::kBarH + 14;
  ui::text(ui::Rect{kit::kMargin, y, kit::inner(), 108}, titleOf(e), DSN_FONT_TITLE, DSN_ALIGN_LEFT, 3);
  y += 116;
  ui::Str<100> s;
  const int32_t first = cal::floorDiv(e.start, cal::kDay);
  const int32_t lastMinute = e.end > e.start ? e.end - 1 : e.end;
  const int32_t last = cal::floorDiv(lastMinute, cal::kDay);
  addDay(s, first, first == last);
  if (last != first) {
    if (!e.allDay) {
      s.add(" ");
      addTime(s, e.start);
    }
    s.add(" to ");
    addDay(s, last, false);
    if (!e.allDay) {
      s.add(" ");
      addTime(s, e.end);
    }
  }
  ui::text(ui::Rect{kit::kMargin, y, kit::inner(), 34}, s.c_str(), DSN_FONT_BODY, DSN_ALIGN_LEFT);
  y += 36;
  if (e.allDay || first == last) {
    s.clear();
    if (e.allDay) {
      s.add("All day");
    } else {
      addTime(s, e.start);
      if (e.end > e.start) {
        s.add(" to ");
        addTime(s, e.end);
      }
    }
    ui::text(ui::Rect{kit::kMargin, y, kit::inner(), 34}, s.c_str(), DSN_FONT_BODY, DSN_ALIGN_LEFT);
    y += 36;
  }
  if (words.place[0] != '\0') {
    ui::text(ui::Rect{kit::kMargin, y + 4, kit::inner(), 56}, words.place, DSN_FONT_SMALL, DSN_ALIGN_LEFT, 2);
    y += 62;
  }
  if (textSize == 0) return;
  y += 6;
  ui::fill(ui::Rect{kit::kMargin, y, kit::inner(), 1}, DSN_COLOR_BLACK);
  const int foot = kit::bottom() - 34;
  pages.draw(text, textSize, ui::Rect{kit::kMargin, y + 10, kit::inner(), foot - y - 14}, DSN_FONT_BODY);
  if (pages.at > 0 || pages.next < textSize) {
    s.clear().add("Page ").add(pages.at + 1);
    if (pages.next >= textSize) s.add(", the last");
    ui::text(ui::Rect{kit::kMargin, foot, kit::inner(), 26}, s.c_str(), DSN_FONT_SMALL);
  }
}

// Some programs write their notes as a web page: takes the tags out.
int untag(char* s, const int size) {
  bool html = false;
  for (int i = 0; i + 1 < size && !html; ++i) {
    html = s[i] == '<' && (cal::starts(s + i, "<br") || cal::starts(s + i, "<p") || cal::starts(s + i, "<a ") || cal::starts(s + i, "</") ||
                           cal::starts(s + i, "<html") || cal::starts(s + i, "<b>") || cal::starts(s + i, "<ul") || cal::starts(s + i, "<div") ||
                           cal::starts(s + i, "<span"));
  }
  if (!html) return size;
  int n = 0;
  for (int i = 0; i < size; ++i) {
    if (s[i] == '<') {
      const bool line = cal::starts(s + i, "<br") || cal::starts(s + i, "</p") || cal::starts(s + i, "</div") || cal::starts(s + i, "</li");
      while (i < size && s[i] != '>') ++i;
      if (line && n > 0) s[n++] = '\n';
      continue;
    }
    if (s[i] == '&') {
      static const char* const kNames[] = {"&nbsp;", "&amp;", "&lt;", "&gt;", "&quot;", "&#39;"};
      static const char kChars[] = " &<>\"'";
      int k = 0;
      while (k < 6 && !cal::starts(s + i, kNames[k])) ++k;
      if (k < 6) {
        s[n++] = kChars[k];
        i += cal::length(kNames[k]) - 1;
        continue;
      }
    }
    s[n++] = s[i];
  }
  while (n > 0 && (s[n - 1] == '\n' || s[n - 1] == ' ')) --n;
  s[n] = '\0';
  return n;
}

void openEvent(const int i) {
  shown = i;
  const cal::Event& e = all.events[i];
  words.open(text, kTextMax);
  readFile(calendars[e.calendar].file, e.at, 256 * 1024, [](const char* p, const int n) {
    words.feed(p, n);
    return !words.done;
  });
  textSize = untag(text, words.size);
  pages.open();
  kit::focus = 0;
  for (;;) {
    const int a = kit::ask(drawEvent);
    if (a == kit::kBack) return;
    pages.turn(a, textSize);
  }
}

// ---- The days --------------------------------------------------------------------

struct Place {
  int32_t day;
  int event;  // -1 for the day's own line
};
constexpr int kMaxPages = 100;
Place starts[kMaxPages];
int pageAt = 0;
Place nextPage;
bool more = false;

// The next line of the list from `p` on; false at the end of what was read.
bool settle(Place& p) {
  for (; p.day < all.to; ++p.day, p.event = -1) {
    int i = p.event < 0 ? 0 : p.event;
    while (i < all.count && !on(all.events[i], p.day)) {
      if (all.events[i].start >= (p.day + 1) * cal::kDay) i = all.count;
      else ++i;
    }
    if (i >= all.count) {
      // An empty first day still says so.
      if (p.event < 0 && p.day == starts[0].day) return true;
      continue;
    }
    if (p.event >= 0) p.event = i;
    return true;
  }
  return false;
}
bool anyOn(const int32_t day) {
  for (int i = 0; i < all.count; ++i) {
    if (on(all.events[i], day)) return true;
  }
  return false;
}

void drawDays() {
  ui::Str<60> s;
  addDay(s, now > 0 ? today() : 0, false);
  if (now > 0) {
    s.add(", ");
    addTime(s, now);
  }
  kit::begin(now > 0 ? s.c_str() : "CALENDAR", "SETUP", kSetup);
  const int foot = kit::footerTop() - 8;
  int y = kit::kBarH + 6;
  const kit::Choice c[] = {{"UPDATE", kUpdate, true}, {"MONTH", kMonth, false}, {"TODAY", kToday, false}};
  const bool elsewhere = now > 0 && (starts[0].day != today() || pageAt > 0);
  more = false;
  if (calendarCount == 0 || now == 0) {
    ui::text(ui::Rect{kit::kMargin, y, kit::inner(), foot - y},
             calendarCount == 0 ? "No calendars yet. SETUP says how to add yours."
                                : "The reader does not know the time yet. UPDATE sets it over Wi-Fi.",
             DSN_FONT_BODY, DSN_ALIGN_CENTER, 5);
    if (calendarCount > 0) kit::footer(c, 1);
    return;
  }
  Place p = starts[pageAt];
  int multi = 0;
  for (int i = 0; i < calendarCount; ++i) multi += !calendars[i].hidden;
  bool first = true;
  const int end = foot - 30;
  constexpr int kHead = 44;
  constexpr int kLineH = 70;
  while (settle(p)) {
    if (p.event < 0 || first) {
      const bool none = !anyOn(p.day);
      if (y + kHead + (none ? 40 : kLineH) > end) break;
      s.clear();
      if (p.day == today()) s.add("Today, ");
      if (p.day == today() + 1) s.add("Tomorrow, ");
      addDay(s, p.day, p.day != today() && p.day != today() + 1);
      ui::text(ui::Rect{kit::kMargin, y + 6, kit::inner(), kHead - 8}, s.c_str(), DSN_FONT_BODY, DSN_ALIGN_LEFT, 1, DSN_TEXT_BOLD);
      y += kHead;
      ui::fill(ui::Rect{kit::kMargin, y - 2, kit::inner(), 2}, DSN_COLOR_BLACK);
      first = false;
      if (p.event < 0) {
        p.event = 0;
        if (none) {
          ui::text(ui::Rect{kit::kMargin + 8, y + 4, kit::inner(), 32}, "Nothing planned", DSN_FONT_SMALL, DSN_ALIGN_LEFT);
          y += 40;
          ++p.day;
          p.event = -1;
        }
        continue;
      }
    }
    if (y + kLineH > end) break;
    const cal::Event& e = all.events[p.event];
    const ui::Rect r{kit::kMargin, y, kit::inner(), kLineH};
    const int32_t a = p.day * cal::kDay;
    ui::Str<20> t;
    ui::Str<20> u;
    const int timeW = settings.halfDay ? 104 : 84;
    if (e.allDay || (e.start < a && e.end >= a + cal::kDay)) {
      t.add("All day");
    } else {
      if (e.start < a) {
        t.add("until");
      } else {
        addTime(t, e.start);
      }
      if (e.end > e.start && e.end <= a + cal::kDay) addTime(u, e.end);
    }
    const bool two = u.n > 0;
    ui::text(ui::Rect{r.x + 10, r.y + (two ? 8 : 4), timeW, two ? 26 : kLineH - 10}, t.c_str(), DSN_FONT_SMALL, DSN_ALIGN_LEFT);
    if (two) ui::text(ui::Rect{r.x + 10, r.y + 35, timeW, 26}, u.c_str(), DSN_FONT_SMALL, DSN_ALIGN_LEFT);
    const int x = r.x + 10 + timeW + 6;
    const int w = r.x + r.w - 6 - x;
    // What is going on now stands out.
    const bool isNow = !e.allDay && e.start <= now && e.end > now;
    const uint8_t flags = isNow ? DSN_TEXT_BOLD : 0;
    // A long title takes the calendar's line too.
    const char* title = titleOf(e);
    if (multi > 1 && ui::textWidth(title, ui::len(title), DSN_FONT_BODY, flags) <= w) {
      ui::text(ui::Rect{x, r.y + 5, w, 34}, title, DSN_FONT_BODY, DSN_ALIGN_LEFT, 1, flags);
      ui::text(ui::Rect{x, r.y + 39, w, 25}, nameOf(e.calendar), DSN_FONT_SMALL, DSN_ALIGN_LEFT);
    } else {
      ui::text(ui::Rect{x, r.y + 3, w, kLineH - 8}, title, DSN_FONT_BODY, DSN_ALIGN_LEFT, 2, flags);
    }
    ui::fill(ui::Rect{r.x, r.y + r.h - 1, r.w, 1}, DSN_COLOR_BLACK);
    kit::pick(r, kEvent + p.event);
    y += kLineH;
    ++p.event;
  }
  more = settle(p);
  nextPage = p;
  s.clear();
  if (!more) {
    s.add("Nothing more until ");
    addDay(s, all.full && all.count > 0 ? all.events[all.count - 1].start / cal::kDay : all.to - 1, false);
  } else if (all.updated > 0) {
    s.add("Updated ");
    addDay(s, all.updated / cal::kDay, false);
    s.add(", ");
    addTime(s, all.updated);
  }
  kit::pages = true;
  ui::text(ui::Rect{kit::kMargin, foot - 28, kit::inner(), 26}, s.c_str(), DSN_FONT_SMALL);
  kit::footer(c, elsewhere ? 3 : 2);
}

void goTo(const int32_t day) {
  need(day);
  starts[0] = Place{day, -1};
  pageAt = 0;
  kit::focus = 0;
}

// ---- A month ---------------------------------------------------------------------

int32_t monthOf = 0;  // its first day
int32_t gridStart = 0;

void drawMonth() {
  const cal::Date d = cal::date(monthOf);
  ui::Str<40> s;
  s.add(kMonths[d.m - 1]).add(" ").add(d.y);
  kit::begin(s.c_str());
  const int first = settings.sunday ? 0 : 1;
  gridStart = monthOf - (cal::weekday(monthOf) - first + 7) % 7;
  const int w = kit::inner() / 7;
  const int left = kit::kMargin + (kit::inner() - w * 7) / 2;
  int y = kit::kBarH + 8;
  for (int i = 0; i < 7; ++i) {
    s.clear();
    addShort(s, kDays[(first + i) % 7]);
    ui::text(ui::Rect{left + i * w, y, w, 28}, s.c_str(), DSN_FONT_SMALL);
  }
  y += 32;
  const int all_ = cal::monthDays(d.y, d.m);
  const int weeks = static_cast<int>((monthOf - gridStart + all_ + 6) / 7);
  const int h = (kit::bottom() - 10 - y) / weeks < 104 ? (kit::bottom() - 10 - y) / weeks : 104;
  for (int k = 0; k < all_; ++k) {
    const int32_t day = monthOf + k;
    const int cell = static_cast<int>(day - gridStart);
    const ui::Rect r{left + cell % 7 * w, y + cell / 7 * h, w, h};
    const bool isToday = now > 0 && day == today();
    ui::frame(ui::Rect{r.x + 1, r.y + 1, r.w - 2, r.h - 2}, DSN_COLOR_BLACK, 1, 4);
    if (isToday) ui::fill(ui::Rect{r.x + 1, r.y + 1, r.w - 2, 38}, DSN_COLOR_BLACK);
    s.clear().add(k + 1);
    ui::text(ui::Rect{r.x, r.y + 4, r.w, 32}, s.c_str(), DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, isToday ? DSN_TEXT_INVERTED : 0);
    // A bar for each thing that day, up to four.
    int n = 0;
    for (int i = 0; i < all.count && all.events[i].start < (day + 1) * cal::kDay; ++i) n += on(all.events[i], day);
    for (int i = 0; i < n && i < 4; ++i) ui::fill(ui::Rect{r.x + 12, r.y + 44 + i * 11, r.w - 24, 5}, DSN_COLOR_BLACK);
    kit::pick(r, kDayCell + k);
  }
  kit::pages = true;
}

// Answers the day picked, or -1.
int32_t month(const int32_t day) {
  const cal::Date d = cal::date(day);
  monthOf = cal::days(d.y, d.m, 1);
  kit::focus = d.d - 1;
  for (;;) {
    need(monthOf);
    const int a = kit::ask(drawMonth);
    if (a == kit::kBack) return -1;
    if (a >= kDayCell && a < kDayCell + 31) return monthOf + a - kDayCell;
    if (a == kit::kPageDown) monthOf += cal::monthDays(cal::date(monthOf).y, cal::date(monthOf).m);
    if (a == kit::kPageUp) {
      const cal::Date last = cal::date(monthOf - 1);
      monthOf = cal::days(last.y, last.m, 1);
    }
  }
}

// ---- Setup -----------------------------------------------------------------------

const char* rowName(const int i) {
  if (i < calendarCount) return nameOf(i);
  static const char* const kNames[] = {"Your place", "Week starts on", "Times"};
  return kNames[i - calendarCount];
}
const char* rowValue(const int i) {
  if (i < calendarCount) return calendars[i].failed ? "FAILED" : calendars[i].hidden ? "HIDDEN" : calendars[i].url[0] == '\0' ? "FILE" : "SHOWN";
  if (i == calendarCount) {
    if (settings.place >= 0) return cal::kKnown[settings.place].title;
    const int f = cal::find(home.name);
    static ui::Str<50> s;
    return s.clear().add("Auto").add(f >= 0 && now > 0 ? ": " : "").add(f >= 0 && now > 0 ? cal::kKnown[f].title : "").c_str();
  }
  if (i == calendarCount + 1) return settings.sunday ? "Sunday" : "Monday";
  return settings.halfDay ? "2:30 pm" : "14:30";
}

void drawSetup() {
  kit::begin("SETUP");
  list.count = calendarCount + 3;
  const int foot = kit::footerTop() - 8;
  const int h = calendarCount > 4 ? 52 : kit::kRowH;
  list.draw(kit::kBarH + 8, foot, rowName, rowValue, kCalendar, h);
  const int y = kit::kBarH + 8 + list.count * h + 10;
  if (foot - y > 150) {
    ui::text(ui::Rect{kit::kMargin, y, kit::inner(), foot - y},
             "Add a calendar by its private iCal address. Those are long: it is easier to put them in calendars.txt in this "
             "app's folder on the SD card, one a line, or to put an .ics file there. The app's page says where to find yours.",
             DSN_FONT_SMALL, DSN_ALIGN_LEFT, 9);
  }
  const kit::Choice c[] = {{"ADD A CALENDAR", kAdd, true}};
  kit::footer(c, 1);
}

void drawPlaces() {
  kit::begin("YOUR PLACE");
  list.count = cal::kKnownCount + 1;
  list.draw(kit::kBarH + 8, kit::bottom() - 4,
            [](const int i) { return i == 0 ? "Go by the reader's clock" : cal::kKnown[i - 1].title; }, nullptr, kPlaceRow, 56);
}

int chosen = 0;
void drawCalendar() {
  const Calendar& c = calendars[chosen];
  kit::begin(nameOf(chosen));
  int n = 0;
  for (int i = 0; i < all.count; ++i) n += all.events[i].calendar == chosen;
  ui::Str<300> s;
  if (c.failed) {
    s.add("The last update did not work. ");
  }
  s.add(c.url[0] != '\0' ? "Fetched from its address when you press UPDATE. " : "A file on the SD card. ");
  s.add(n).add(n == 1 ? " event" : " events").add(" in the three months that are read.");
  ui::text(ui::Rect{kit::kMargin, kit::kBarH + 16, kit::inner(), 300}, s.c_str(), DSN_FONT_BODY, DSN_ALIGN_CENTER, 8);
  const kit::Choice b[] = {{c.hidden ? "SHOW" : "HIDE", kShow, true}, {"REMOVE", kRemove, false}};
  kit::footer(b, 2);
}

void setup() {
  list.top = 0;
  kit::focus = 0;
  for (;;) {
    int a = kit::ask(drawSetup);
    if (a == kit::kBack) return;
    if (list.turn(a)) continue;
    if (a == kAdd) addCalendar();
    if (a < kCalendar) continue;
    a -= kCalendar;
    const int focus = kit::focus;
    if (a < calendarCount) {
      chosen = a;
      kit::focus = 0;
      const int b = kit::ask(drawCalendar);
      if (b == kShow) {
        calendars[a].hidden = !calendars[a].hidden;
        saveSettings();
      }
      if (b == kRemove && kit::tell(nameOf(a),
                                    calendars[a].url[0] != '\0' ? "Remove this calendar from the reader? The calendar itself is not touched."
                                                                : "Delete this file from the SD card?",
                                    "REMOVE", "KEEP") == 0) {
        removeCalendar(a);
      }
    } else if (a == calendarCount) {
      list.top = 0;
      kit::focus = 0;
      for (;;) {
        const int b = kit::ask(drawPlaces);
        if (list.turn(b)) continue;
        if (b >= kPlaceRow) {
          settings.place = static_cast<int8_t>(b - kPlaceRow - 1);
          saveSettings();
          setClock();
          if (now > 0) need(today());
        }
        if (b == kit::kBack || b >= kPlaceRow) break;
      }
      list.top = 0;
    } else {
      bool& b = a == calendarCount + 1 ? settings.sunday : settings.halfDay;
      b = !b;
      saveSettings();
    }
    kit::focus = focus;
  }
}

}  // namespace

int main() {
  Settings read;
  if (store::load("settings.dat", &read, sizeof read) == static_cast<int>(sizeof read) && read.magic == kMagic) settings = read;
  loadCalendars();
  const int n = store::load("agenda.dat", &all, sizeof all);
  const int head = static_cast<int>(reinterpret_cast<char*>(all.events) - reinterpret_cast<char*>(&all));
  if (n < head || all.magic != kWindowMagic || all.count < 0 || all.count > kMaxEvents || all.calendars != allIds() ||
      n != head + all.count * static_cast<int>(sizeof(cal::Event))) {
    all.count = 0;
    all.from = all.to = 0;
    all.titles = false;
    all.updated = 0;
    all.hint[0] = '\0';
  }
  savedTitles = all.titles;
  setClock();
  if (now > 0) {
    if (calendarCount > 0) need(today());
    goTo(today());
  }
  for (;;) {
    const int a = kit::ask(drawDays);
    if (a == kit::kBack) {
      if (now == 0 || (pageAt == 0 && starts[0].day == today())) return 0;
      goTo(today());
      continue;
    }
    if (a == kUpdate) {
      update();
      if (now > 0) goTo(today());
    }
    if (a == kSetup) {
      setup();
      if (now > 0) goTo(today());
    }
    if (a == kToday) goTo(today());
    if (a == kit::kPageDown && more && pageAt + 1 < kMaxPages) {
      starts[++pageAt] = nextPage;
      kit::focus = 0;
    }
    if (a == kit::kPageUp && pageAt > 0) {
      --pageAt;
      kit::focus = 0;
    }
    if (a == kMonth) {
      const int32_t day = month(starts[pageAt].day);
      if (day >= 0) {
        goTo(day);
      } else {
        need(starts[pageAt].day);
        kit::focus = 0;
      }
    }
    if (a >= kEvent && a < kEvent + kMaxEvents) {
      const int focus = kit::focus;
      openEvent(a - kEvent);
      kit::focus = focus;
    }
  }
}
