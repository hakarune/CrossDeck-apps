// Calendar's reading of iCalendar files (RFC 5545), a piece of a file at a
// time: time zones, repeats and changed repeats. GPL-3.0-or-later.
#pragma once

#include <stdint.h>

namespace cal {

// ---- Text -------------------------------------------------------------------------

inline char lower(const char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; }
inline bool isDigit(const char c) { return c >= '0' && c <= '9'; }
inline int length(const char* s) {
  int n = 0;
  while (s[n] != '\0') ++n;
  return n;
}
inline bool same(const char* a, const char* b) {
  while (*a != '\0' && *a == *b) ++a, ++b;
  return *a == *b;
}
inline bool starts(const char* s, const char* with) {
  while (*with != '\0') {
    if (*s++ != *with++) return false;
  }
  return true;
}
inline uint32_t hash(const char* s) {
  uint32_t h = 2166136261u;
  for (; *s != '\0'; ++s) h = (h ^ static_cast<uint8_t>(*s)) * 16777619u;
  return h;
}
inline int copy(char* out, const int cap, const char* s) {
  int n = 0;
  while (s[n] != '\0' && n + 1 < cap) {
    out[n] = s[n];
    ++n;
  }
  if (s[n] != '\0') {
    while (n > 0 && (s[n] & 0xC0) == 0x80) --n;
  }
  out[n] = '\0';
  return n;
}
// iCalendar's own escapes undone. `lines` keeps new lines; else they are spaces.
inline int plain(char* out, const int cap, const char* s, const bool lines) {
  int n = 0;
  for (; *s != '\0' && n + 1 < cap; ++s) {
    char c = *s;
    if (c == '\\' && s[1] != '\0') {
      c = *++s;
      if (c == 'n' || c == 'N') c = '\n';
    }
    if (c == '\t' || (c == '\n' && !lines)) c = ' ';
    if (static_cast<uint8_t>(c) < 32 && c != '\n') continue;
    out[n++] = c;
  }
  if (*s != '\0') {
    while (n > 0 && (*s & 0xC0) == 0x80) {
      --n;
      --s;
    }
  }
  out[n] = '\0';
  return n;
}

// ---- Days ------------------------------------------------------------------------------

inline int32_t days(int y, const int m, const int d) {
  y -= m <= 2;
  const int era = y / 400;
  const int yoe = y - era * 400;
  const int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  return era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
}
struct Date {
  int y;
  int m;
  int d;
};
inline Date date(int32_t z) {
  z += 719468;
  const int era = z / 146097;
  const int doe = z - era * 146097;
  const int yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  const int doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  const int mp = (5 * doy + 2) / 153;
  const int m = mp + (mp < 10 ? 3 : -9);
  return Date{yoe + era * 400 + (m <= 2), m, doy - (153 * mp + 2) / 5 + 1};
}
inline int weekday(const int32_t day) { return static_cast<int>((day % 7 + 11) % 7); }  // 0 is Sunday
inline int monthDays(const int y, const int m) { return static_cast<int>(m == 12 ? 31 : days(y, m + 1, 1) - days(y, m, 1)); }
inline int32_t floorDiv(const int32_t a, const int32_t b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }

// ---- Time zones ----------------------------------------------------------------------------

// Every moment is a count of minutes since 1970: of Greenwich, or of a wall
// clock somewhere.
constexpr int32_t kDay = 1440;

// "The second Sunday of March at 2:00."
struct Change {
  int8_t month = 0;  // 0 for none
  int8_t week = 0;   // -1 is the last
  int8_t weekday = 0;
  int16_t minute = 0;
  int32_t in(const int year) const {
    int32_t day;
    if (week < 0) {
      day = days(year, month, monthDays(year, month));
      day -= (cal::weekday(day) - weekday + 7) % 7;
    } else {
      day = days(year, month, 1);
      day += (weekday - cal::weekday(day) + 7) % 7 + (week - 1) * 7;
    }
    return day * kDay + minute;
  }
};
struct Zone {
  char name[48] = {};
  int16_t standard = 0;  // minutes ahead of Greenwich
  int16_t summer = 0;
  Change toSummer;
  Change toStandard;
  bool changes() const { return toSummer.month != 0 && toStandard.month != 0; }

  int32_t toUtc(const int32_t wall) const {
    if (!changes()) return wall - standard;
    const int year = date(floorDiv(wall, kDay)).y;
    const int32_t a = toSummer.in(year);
    const int32_t b = toStandard.in(year);
    const bool is = a < b ? wall >= a && wall < b : !(wall >= b && wall < a);
    return wall - (is ? summer : standard);
  }
  int32_t toWall(const int32_t utc) const {
    if (!changes()) return utc + standard;
    const int year = date(floorDiv(utc + standard, kDay)).y;
    const int32_t a = toSummer.in(year) - standard;
    const int32_t b = toStandard.in(year) - summer;
    const bool is = a < b ? utc >= a && utc < b : !(utc >= b && utc < a);
    return utc + (is ? summer : standard);
  }
};

struct Known {
  const char* name;
  const char* title;
  int16_t offset;
  uint8_t rule;  // 1 North America, 2 Europe, 3 Australia, 4 New Zealand
};
// Places to choose from, and for files that name a zone without describing it.
constexpr Known kKnown[] = {
    {"America/New_York", "New York", -300, 1},
    {"America/Chicago", "Chicago", -360, 1},
    {"America/Denver", "Denver", -420, 1},
    {"America/Los_Angeles", "Los Angeles", -480, 1},
    {"Europe/London", "London", 0, 2},
    {"Europe/Berlin", "Berlin", 60, 2},
    {"Europe/Paris", "Paris", 60, 2},
    {"Europe/Madrid", "Madrid", 60, 2},
    {"Europe/Rome", "Rome", 60, 2},
    {"Europe/Amsterdam", "Amsterdam", 60, 2},
    {"Europe/Brussels", "Brussels", 60, 2},
    {"Europe/Zurich", "Zurich", 60, 2},
    {"Europe/Vienna", "Vienna", 60, 2},
    {"Europe/Stockholm", "Stockholm", 60, 2},
    {"Europe/Oslo", "Oslo", 60, 2},
    {"Europe/Copenhagen", "Copenhagen", 60, 2},
    {"Europe/Prague", "Prague", 60, 2},
    {"Europe/Warsaw", "Warsaw", 60, 2},
    {"Europe/Budapest", "Budapest", 60, 2},
    {"Europe/Dublin", "Dublin", 0, 2},
    {"Europe/Lisbon", "Lisbon", 0, 2},
    {"Europe/Athens", "Athens", 120, 2},
    {"Europe/Helsinki", "Helsinki", 120, 2},
    {"Europe/Bucharest", "Bucharest", 120, 2},
    {"Europe/Kyiv", "Kyiv", 120, 2},
    {"America/Anchorage", "Anchorage", -540, 1},
    {"Pacific/Honolulu", "Honolulu", -600, 0},
    {"America/Phoenix", "Phoenix", -420, 0},
    {"America/Toronto", "Toronto", -300, 1},
    {"America/Vancouver", "Vancouver", -480, 1},
    {"America/Halifax", "Halifax", -240, 1},
    {"America/St_Johns", "St. John's", -210, 1},
    {"America/Mexico_City", "Mexico City", -360, 0},
    {"America/Bogota", "Bogota", -300, 0},
    {"America/Sao_Paulo", "Sao Paulo", -180, 0},
    {"America/Argentina/Buenos_Aires", "Buenos Aires", -180, 0},
    {"UTC", "Greenwich (UTC)", 0, 0},
    {"Africa/Lagos", "Lagos", 60, 0},
    {"Africa/Johannesburg", "Johannesburg", 120, 0},
    {"Europe/Istanbul", "Istanbul", 180, 0},
    {"Europe/Moscow", "Moscow", 180, 0},
    {"Africa/Nairobi", "Nairobi", 180, 0},
    {"Asia/Riyadh", "Riyadh", 180, 0},
    {"Asia/Dubai", "Dubai", 240, 0},
    {"Asia/Karachi", "Karachi", 300, 0},
    {"Asia/Kolkata", "India", 330, 0},
    {"Asia/Calcutta", "India (Calcutta)", 330, 0},
    {"Asia/Dhaka", "Dhaka", 360, 0},
    {"Asia/Bangkok", "Bangkok", 420, 0},
    {"Asia/Jakarta", "Jakarta", 420, 0},
    {"Asia/Shanghai", "Shanghai", 480, 0},
    {"Asia/Hong_Kong", "Hong Kong", 480, 0},
    {"Asia/Singapore", "Singapore", 480, 0},
    {"Asia/Manila", "Manila", 480, 0},
    {"Australia/Perth", "Perth", 480, 0},
    {"Asia/Tokyo", "Tokyo", 540, 0},
    {"Asia/Seoul", "Seoul", 540, 0},
    {"Australia/Adelaide", "Adelaide", 570, 3},
    {"Australia/Brisbane", "Brisbane", 600, 0},
    {"Australia/Sydney", "Sydney", 600, 3},
    {"Australia/Melbourne", "Melbourne", 600, 3},
    {"Pacific/Auckland", "Auckland", 720, 4},
};
constexpr int kKnownCount = static_cast<int>(sizeof kKnown / sizeof kKnown[0]);

inline Zone known(const int i) {
  const Known& k = kKnown[i];
  Zone z;
  copy(z.name, sizeof z.name, k.name);
  z.standard = k.offset;
  z.summer = static_cast<int16_t>(k.offset + 60);
  switch (k.rule) {
    case 1:
      z.toSummer = Change{3, 2, 0, 120};
      z.toStandard = Change{11, 1, 0, 120};
      break;
    case 2:  // all of Europe at one moment
      z.toSummer = Change{3, -1, 0, static_cast<int16_t>(60 + k.offset)};
      z.toStandard = Change{10, -1, 0, static_cast<int16_t>(120 + k.offset)};
      break;
    case 3:
      z.toSummer = Change{10, 1, 0, 120};
      z.toStandard = Change{4, 1, 0, 180};
      break;
    case 4:
      z.toSummer = Change{9, -1, 0, 120};
      z.toStandard = Change{4, 1, 0, 180};
      break;
    default:
      z.summer = z.standard;
      break;
  }
  return z;
}
// The place a zone's name is, also at the end of a longer one; -1 for none.
inline int find(const char* name) {
  const int n = length(name);
  for (int i = 0; i < kKnownCount; ++i) {
    const int k = length(kKnown[i].name);
    if (k <= n && same(name + n - k, kKnown[i].name) && (k == n || name[n - k - 1] == '/')) return i;
  }
  return -1;
}
// The place where clocks are `offset` ahead of Greenwich at a moment, `hint`
// first; -1 for none.
inline int placeOf(const int offset, const int32_t utc, const char* hint) {
  const auto fits = [&](const int i) { return known(i).toWall(utc) - utc == offset; };
  const int h = find(hint);
  if (h >= 0 && fits(h)) return h;
  for (int i = 0; i < kKnownCount; ++i) {
    if (fits(i)) return i;
  }
  return -1;
}

// ---- Values ------------------------------------------------------------------------------------

inline int number(const char*& p, const int most) {
  int v = 0;
  for (int i = 0; i < most && isDigit(*p); ++i) v = v * 10 + (*p++ - '0');
  return v;
}

enum : int8_t { kFloating = -2, kUtc = -1 };
struct When {
  int32_t wall = 0;  // minutes, on the zone's own clock
  int8_t zone = kFloating;
  bool allDay = false;
  bool set = false;
};
// "20261223", "20261223T090000" or "20261223T080000Z".
inline When when(const char*& p, const int8_t zone) {
  When w;
  for (int i = 0; i < 8; ++i) {
    if (!isDigit(p[i])) return w;
  }
  const int y = number(p, 4);
  const int m = number(p, 2);
  const int d = number(p, 2);
  if (y < 1900 || y > 2200 || m < 1 || m > 12 || d < 1 || d > 31) return w;
  w.wall = days(y, m, d) * kDay;
  w.set = true;
  w.zone = zone;
  if (*p != 'T') {
    w.allDay = true;
    w.zone = kFloating;
    return w;
  }
  ++p;
  w.wall += number(p, 2) * 60;
  w.wall += number(p, 2);
  number(p, 2);
  if (*p == 'Z') {
    w.zone = kUtc;
    ++p;
  }
  return w;
}
// "P1DT2H30M" in minutes.
inline int32_t duration(const char* p) {
  int32_t v = 0;
  const bool minus = *p == '-';
  if (*p == '-' || *p == '+') ++p;
  if (*p == 'P') ++p;
  while (*p != '\0') {
    if (*p == 'T') {
      ++p;
      continue;
    }
    if (!isDigit(*p)) break;
    const int32_t n = number(p, 6);
    const char unit = *p;
    if (unit == '\0') break;
    ++p;
    if (unit == 'W') v += n * 7 * kDay;
    if (unit == 'D') v += n * kDay;
    if (unit == 'H') v += n * 60;
    if (unit == 'M') v += n;
  }
  return minus ? 0 : v;
}

// ---- Repeats ---------------------------------------------------------------------------------------

struct Rule {
  enum : uint8_t { None, Daily, Weekly, Monthly, Yearly } every = None;
  int interval = 1;
  int count = 0;  // 0 for no end by count
  When until;
  struct Day {
    int8_t weekday;
    int8_t nth;  // 0 for every one
  };
  Day byDay[14];
  int dayCount = 0;
  int8_t byMonthDay[31];
  int monthDayCount = 0;
  uint16_t byMonth = 0;  // a bit for each month, from bit 1
  int8_t bySetPos[8];
  int setPosCount = 0;
  int weekStart = 1;
  bool strange = false;  // it asks for something not known here
};
inline int weekdayOf(const char* p) {
  static const char kDays[] = "SUMOTUWETHFRSA";
  for (int i = 0; i < 7; ++i) {
    if (p[0] == kDays[i * 2] && p[1] == kDays[i * 2 + 1]) return i;
  }
  return -1;
}
inline Rule rule(const char* p) {
  Rule r;
  const auto sign = [&p]() {
    const bool minus = *p == '-';
    if (*p == '-' || *p == '+') ++p;
    return minus ? -1 : 1;
  };
  while (*p != '\0') {
    const char* name = p;
    while (*p != '\0' && *p != '=' && *p != ';') ++p;
    if (*p != '=') {
      if (*p == ';') ++p;
      continue;
    }
    ++p;
    if (starts(name, "FREQ=")) {
      r.every = starts(p, "DAILY") ? Rule::Daily : starts(p, "WEEKLY") ? Rule::Weekly : starts(p, "MONTHLY") ? Rule::Monthly
                : starts(p, "YEARLY") ? Rule::Yearly : Rule::None;
    } else if (starts(name, "INTERVAL=")) {
      r.interval = number(p, 5);
      if (r.interval < 1) r.interval = 1;
    } else if (starts(name, "COUNT=")) {
      r.count = number(p, 6);
    } else if (starts(name, "UNTIL=")) {
      r.until = when(p, kFloating);
    } else if (starts(name, "WKST=")) {
      const int d = weekdayOf(p);
      if (d >= 0) r.weekStart = d;
    } else if (starts(name, "BYDAY=")) {
      while (*p != '\0' && *p != ';') {
        const int s = sign();
        const int nth = number(p, 2) * s;
        const int d = weekdayOf(p);
        if (d < 0) break;
        p += 2;
        if (r.dayCount < 14) r.byDay[r.dayCount++] = Rule::Day{static_cast<int8_t>(d), static_cast<int8_t>(nth)};
        if (*p == ',') ++p;
      }
    } else if (starts(name, "BYMONTHDAY=") || starts(name, "BYSETPOS=")) {
      const bool pos = name[2] == 'S';
      while (isDigit(*p) || *p == '-' || *p == '+') {
        const int s = sign();
        const int8_t v = static_cast<int8_t>(number(p, 2) * s);
        if (pos ? r.setPosCount < 8 : r.monthDayCount < 31) (pos ? r.bySetPos[r.setPosCount++] : r.byMonthDay[r.monthDayCount++]) = v;
        if (*p == ',') ++p;
      }
    } else if (starts(name, "BYMONTH=")) {
      while (isDigit(*p)) {
        const int m = number(p, 2);
        if (m >= 1 && m <= 12) r.byMonth = static_cast<uint16_t>(r.byMonth | 1 << m);
        if (*p == ',') ++p;
      }
    } else if (starts(name, "BYWEEKNO=") || starts(name, "BYYEARDAY=")) {
      r.strange = true;
    }
    while (*p != '\0' && *p != ';') ++p;
    if (*p == ';') ++p;
  }
  return r;
}

// Calls each(day) for the days a rule gives from `first` on, in order, until
// it answers false. Days before `from` may be passed over.
template <class Each>
void repeat(const Rule& r, const int32_t first, const int32_t from, Each each) {
  static int16_t found[372];
  const Date start = date(first);
  const auto monthFits = [&r](const int m) { return r.byMonth == 0 || (r.byMonth >> m & 1) != 0; };
  const auto monthDayFits = [&r](const Date& d) {
    if (r.monthDayCount == 0) return true;
    const int all = monthDays(d.y, d.m);
    for (int i = 0; i < r.monthDayCount; ++i) {
      if (r.byMonthDay[i] == d.d || r.byMonthDay[i] == d.d - all - 1) return true;
    }
    return false;
  };
  int32_t step = 0;
  // Without a count there is no need to go through what is long past.
  if (r.count == 0 && from > first) {
    switch (r.every) {
      case Rule::Daily: step = (from - first) / r.interval - 1; break;
      case Rule::Weekly: step = (from - first) / 7 / r.interval - 2; break;
      case Rule::Monthly: step = (date(from).y * 12 + date(from).m - start.y * 12 - start.m) / r.interval - 1; break;
      default: step = (date(from).y - start.y) / r.interval - 1; break;
    }
    if (step < 0) step = 0;
  }
  int given = 0;
  int empty = 0;
  for (; empty < 1500; ++step) {
    int n = 0;
    int32_t base = 0;
    if (r.every == Rule::Daily) {
      base = first + step * r.interval;
      const Date d = date(base);
      bool fits = monthFits(d.m) && monthDayFits(d);
      if (fits && r.dayCount > 0) {
        fits = false;
        for (int i = 0; i < r.dayCount; ++i) fits = fits || r.byDay[i].weekday == weekday(base);
      }
      if (fits) found[n++] = 0;
    } else if (r.every == Rule::Weekly) {
      base = first - (weekday(first) - r.weekStart + 7) % 7 + step * r.interval * 7;
      for (int i = 0; i < 7; ++i) {
        bool fits = r.dayCount == 0 && weekday(base + i) == weekday(first);
        for (int k = 0; k < r.dayCount; ++k) fits = fits || r.byDay[k].weekday == weekday(base + i);
        if (fits && monthFits(date(base + i).m)) found[n++] = static_cast<int16_t>(i);
      }
    } else {
      const bool yearly = r.every == Rule::Yearly;
      const int month0 = yearly ? 0 : start.y * 12 + start.m - 1 + step * r.interval;
      const int y = yearly ? start.y + step * r.interval : month0 / 12;
      if (y > 2200) return;
      base = yearly ? days(y, 1, 1) : days(y, month0 % 12 + 1, 1);
      // Days counted from the year's start or end, not a month's.
      const bool ofYear = yearly && r.byMonth == 0 && r.dayCount > 0 && r.monthDayCount == 0;
      const int32_t yearEnd = days(y, 12, 31);
      for (int m = yearly ? 1 : month0 % 12 + 1; m <= (yearly ? 12 : month0 % 12 + 1); ++m) {
        if (!monthFits(m)) continue;
        if (yearly && r.byMonth == 0 && r.dayCount == 0 && r.monthDayCount == 0 && m != start.m) continue;
        const int all = monthDays(y, m);
        const int32_t one = days(y, m, 1);
        for (int d = 1; d <= all; ++d) {
          if (r.dayCount == 0 && r.monthDayCount == 0) {
            if (d == start.d) found[n++] = static_cast<int16_t>(one + d - 1 - base);
            continue;
          }
          if (!monthDayFits(Date{y, m, d})) continue;
          bool fits = r.dayCount == 0;
          const int32_t day = one + d - 1;
          for (int k = 0; k < r.dayCount && !fits; ++k) {
            if (r.byDay[k].weekday != weekday(day)) continue;
            const int nth = r.byDay[k].nth;
            const int before = ofYear ? static_cast<int>(day - base) : d - 1;
            const int after = ofYear ? static_cast<int>(yearEnd - day) : all - d;
            fits = nth == 0 || (nth > 0 ? before / 7 + 1 == nth : after / 7 + 1 == -nth);
          }
          if (fits) found[n++] = static_cast<int16_t>(day - base);
        }
      }
    }
    empty = n == 0 ? empty + 1 : 0;
    for (int i = 0; i < n; ++i) {
      if (r.setPosCount > 0) {
        bool fits = false;
        for (int k = 0; k < r.setPosCount; ++k) fits = fits || r.bySetPos[k] == i + 1 || r.bySetPos[k] == i - n;
        if (!fits) continue;
      }
      const int32_t day = base + found[i];
      if (day < first) continue;
      if (!each(day)) return;
      if (r.count > 0 && ++given >= r.count) return;
    }
  }
}

// ---- Events --------------------------------------------------------------------------------------------

constexpr int kTitle = 60;

struct Event {
  int32_t start;  // on the owner's clock
  int32_t end;    // the first minute after it; the first day after it for whole days
  uint32_t uid;
  int32_t was;    // the start a repeat has by its rule, in Greenwich's minutes
  uint32_t at;    // where in its file it begins
  uint8_t calendar;
  bool allDay;
  uint16_t title;  // which of the titles kept, or kNoTitle
};
constexpr uint16_t kNoTitle = 0xFFFF;

// Earlier events first, and on one day the whole-day ones.
inline bool before(const Event& a, const Event& b) {
  if (a.start != b.start) return a.start < b.start;
  if (a.allDay != b.allDay) return a.allDay;
  return a.end > b.end;
}

struct Store {
  Event* events;
  int cap;
  // Titles go elsewhere, one after the other, each kTitle bytes long.
  void (*keep)(uint16_t number, const char* title);
  uint16_t titles = 0;
  int count = 0;
  bool full = false;  // some were left out
  Store(Event* to, const int size, void (*const keeper)(uint16_t, const char*)) : events(to), cap(size), keep(keeper) {}
  void add(const Event& e) {
    if (count == cap) {
      full = true;
      if (!before(e, events[count - 1])) return;
      --count;
    }
    int lo = 0;
    int hi = count;
    while (lo < hi) {
      const int mid = (lo + hi) / 2;
      if (before(e, events[mid])) {
        hi = mid;
      } else {
        lo = mid + 1;
      }
    }
    // By words: a reader has to do this for hundreds of events.
    static_assert(sizeof(Event) % 4 == 0, "an event is whole words");
    using Word __attribute__((may_alias)) = uint32_t;
    const Word* const first = reinterpret_cast<const Word*>(events + lo);
    Word* p = reinterpret_cast<Word*>(events + count);
    for (constexpr int kWords = static_cast<int>(sizeof(Event) / 4); p > first; --p) p[kWords - 1] = p[-1];
    events[lo] = e;
    ++count;
  }
  // Takes away what a changed repeat replaces.
  void drop(const uint32_t uid, const int32_t was, const uint8_t calendar) {
    int n = 0;
    for (int i = 0; i < count; ++i) {
      const Event& e = events[i];
      if (e.uid == uid && e.was == was && e.calendar == calendar) continue;
      if (n != i) events[n] = e;
      ++n;
    }
    count = n;
  }
};

constexpr int kLine = 1400;
constexpr int kZones = 12;
constexpr int kChanges = 160;
constexpr int kSkips = 80;
constexpr int32_t kNever = -2000000000;

// Reads one calendar, given in pieces, and adds what falls in a stretch of
// days to a store.
struct Reader {
  Store* store;
  const Zone* home;
  int32_t from;  // days on the owner's clock: the first, and the one after the last
  int32_t to;
  uint8_t calendar;

  bool isCalendar;
  char name[60];
  char zoneName[48];
  int events;

  void open(Store* out, const Zone* owner, const int32_t first, const int32_t last, const uint8_t which) {
    store = out;
    home = owner;
    from = first;
    to = last;
    calendar = which;
    isCalendar = false;
    name[0] = zoneName[0] = '\0';
    events = zones = changes = depth = n = 0;
    at = lineAt = 0;
    held = ended = false;
    part = None;
  }

  void feed(const char* s, const int size) {
    const uint32_t base = at;
    at += static_cast<uint32_t>(size);
    const char* const end = s + size;
    const char* p = s;
    while (p < end) {
      if (ended) {
        // A line that starts with a space goes on from the one before.
        ended = false;
        if (*p == ' ' || *p == '\t') {
          ++p;
          continue;
        }
        line();
      }
      if (!held) {
        if (*p == '\n' || *p == '\r') {
          ++p;
          continue;
        }
        held = true;
        lineAt = base + static_cast<uint32_t>(p - s);
        n = 0;
      }
      // Most of a file is notes and guests, which are only passed over.
      const bool useless = n >= 4 && ((text[0] == 'D' && text[1] == 'E') || (text[0] == 'A' && text[1] == 'T') || (text[0] == 'X' && text[2] == 'A'));
      const char* stop = p;
      if (n < 4) {
        while (stop < end && *stop != '\n' && n + (stop - p) < 4) ++stop;
      } else {
        while (stop < end && *stop != '\n') ++stop;
      }
      if (!useless) {
        int room = kLine - 1 - n;
        for (const char* q = p; q < stop && room > 0; ++q) {
          if (*q == '\r') continue;
          text[n++] = *q;
          --room;
        }
      }
      p = stop;
      if (p < end && *p == '\n') {
        ended = true;
        ++p;
      }
    }
  }
  void close() {
    line();
    for (int i = 0; i < changes; ++i) store->drop(change[i].uid, change[i].was, calendar);
  }

 private:
  struct Moved {
    uint32_t uid;
    int32_t was;
  };
  Zone zone[kZones];
  int zones;
  Moved change[kChanges];
  int changes;
  char text[kLine];
  int n;
  bool held;
  bool ended;
  uint32_t at;
  uint32_t lineAt;
  enum : uint8_t { None, InEvent, InZone, InShift } part;
  int depth;  // of parts inside an event that are not read

  // The event being read.
  When start;
  When end;
  int32_t lasts;
  When replaces;
  Rule repeats;
  When skip[kSkips];
  int skips;
  When extra[16];
  int extras;
  bool cancelled;
  Event now;
  char title[kTitle];

  // The half of a time zone being read.
  bool summerHalf;
  int32_t shiftStart;
  int32_t latest[2];
  int shiftTo;
  Rule shiftRule;
  bool shiftRepeats;
  int shiftMinute;

  int8_t zoneOf(const char* s, const int size) {
    char id[48];
    int k = 0;
    for (int i = 0; i < size && k + 1 < static_cast<int>(sizeof id); ++i) {
      if (s[i] != '"') id[k++] = s[i];
    }
    id[k] = '\0';
    for (int i = 0; i < zones; ++i) {
      if (same(zone[i].name, id)) return static_cast<int8_t>(i);
    }
    const int i = find(id);
    if (i < 0 || zones >= kZones) return kFloating;
    zone[zones] = known(i);
    copy(zone[zones].name, sizeof zone[zones].name, id);
    return static_cast<int8_t>(zones++);
  }
  int32_t utc(const When& w) const {
    return w.zone == kUtc ? w.wall : w.zone == kFloating ? home->toUtc(w.wall) : zone[w.zone].toUtc(w.wall);
  }
  // A repeat's mark: whole days have no zone.
  int32_t mark(const When& w) const { return w.allDay ? w.wall : utc(w); }

  void line() {
    if (!held) return;
    held = false;
    text[n] = '\0';
    // NAME;PARAMETER=...:value, where a parameter may be in quotes.
    char* value = nullptr;
    char* parameters = nullptr;
    bool quoted = false;
    for (char* p = text; *p != '\0'; ++p) {
      if (*p == '"') quoted = !quoted;
      if (quoted) continue;
      if (*p == ';' && parameters == nullptr) {
        *p = '\0';
        parameters = p + 1;
      }
      if (*p == ':') {
        *p = '\0';
        value = p + 1;
        break;
      }
    }
    if (value == nullptr) return;
    for (char* p = text; *p != '\0'; ++p) {
      if (*p >= 'a' && *p <= 'z') *p = static_cast<char>(*p - 32);
    }
    if (parameters == nullptr) parameters = value - 1;  // ""
    if (same(text, "BEGIN")) {
      begin(value);
    } else if (same(text, "END")) {
      finish(value);
    } else if (part == None) {
      if (same(text, "X-WR-CALNAME")) plain(name, sizeof name, value, false);
      if (same(text, "X-WR-TIMEZONE")) copy(zoneName, sizeof zoneName, value);
    } else if (part == InEvent && depth == 0) {
      property(parameters, value);
    } else if (part == InZone && same(text, "TZID")) {
      copy(zone[zones].name, sizeof zone[zones].name, value);
    } else if (part == InShift) {
      shift(value);
    }
  }

  void begin(const char* what) {
    if (part == InEvent) {
      ++depth;
      return;
    }
    if (same(what, "VCALENDAR")) isCalendar = true;
    if (same(what, "VEVENT")) {
      part = InEvent;
      depth = 0;
      start = end = replaces = When{};
      repeats = Rule{};
      lasts = -1;
      skips = extras = 0;
      cancelled = false;
      now = Event{};
      now.title = kNoTitle;
      title[0] = '\0';
      now.at = lineAt;
      now.calendar = calendar;
    } else if (same(what, "VTIMEZONE") && zones < kZones) {
      part = InZone;
      zone[zones] = Zone{};
      latest[0] = latest[1] = kNever;
    } else if (part == InZone && (same(what, "STANDARD") || same(what, "DAYLIGHT"))) {
      part = InShift;
      summerHalf = what[0] == 'D';
      shiftStart = 0;
      shiftTo = shiftMinute = 0;
      shiftRepeats = false;
      shiftRule = Rule{};
    }
  }

  void finish(const char* what) {
    if (part == InEvent) {
      if (depth > 0) {
        --depth;
      } else if (same(what, "VEVENT")) {
        part = None;
        event();
      }
    } else if (part == InShift && (same(what, "STANDARD") || same(what, "DAYLIGHT"))) {
      part = InZone;
      endShift();
    } else if (part == InZone && same(what, "VTIMEZONE")) {
      part = None;
      if (zone[zones].name[0] != '\0') ++zones;
    }
  }

  // ---- Zones: of all the rules a place has had, the newest.

  void shift(const char* value) {
    if (same(text, "DTSTART")) {
      const char* p = value;
      const When w = when(p, kFloating);
      shiftStart = w.wall;
      shiftMinute = static_cast<int>(w.wall % kDay);
    } else if (same(text, "TZOFFSETTO")) {
      const char* p = value;
      const bool minus = *p == '-';
      if (*p == '-' || *p == '+') ++p;
      const int hours = number(p, 2);
      const int v = hours * 60 + number(p, 2);
      shiftTo = minus ? -v : v;
    } else if (same(text, "RRULE")) {
      shiftRule = rule(value);
      shiftRepeats = shiftRule.every == Rule::Yearly;
      if (shiftRule.until.set && shiftRule.until.wall < from * kDay) shiftRepeats = false;
    }
  }
  void endShift() {
    if (shiftStart < latest[summerHalf ? 1 : 0] || shiftStart >= to * kDay) return;
    latest[summerHalf ? 1 : 0] = shiftStart;
    Zone& z = zone[zones];
    (summerHalf ? z.summer : z.standard) = static_cast<int16_t>(shiftTo);
    Change c;
    if (shiftRepeats) {
      const Date d = date(shiftStart / kDay);
      c.month = static_cast<int8_t>(d.m);
      for (int m = 1; m <= 12; ++m) {
        if (shiftRule.byMonth == 1 << m) c.month = static_cast<int8_t>(m);
      }
      c.weekday = static_cast<int8_t>(weekday(shiftStart / kDay));
      c.week = static_cast<int8_t>((d.d - 1) / 7 + 1);
      if (shiftRule.dayCount > 0) {
        c.weekday = shiftRule.byDay[0].weekday;
        if (shiftRule.byDay[0].nth != 0) c.week = shiftRule.byDay[0].nth;
        // "The Sunday from the 8th to the 14th."
        if (shiftRule.monthDayCount > 0 && shiftRule.byMonthDay[0] > 0) c.week = static_cast<int8_t>((shiftRule.byMonthDay[0] - 1) / 7 + 1);
      }
      if (c.week > 4) c.week = -1;
      c.minute = static_cast<int16_t>(shiftMinute);
    }
    (summerHalf ? z.toSummer : z.toStandard) = c;
  }

  // ---- Events

  void property(const char* parameters, const char* value) {
    if (same(text, "SUMMARY")) {
      plain(title, kTitle, value, false);
      return;
    }
    if (same(text, "UID")) {
      now.uid = hash(value);
      return;
    }
    if (same(text, "STATUS")) {
      cancelled = same(value, "CANCELLED");
      return;
    }
    if (same(text, "RRULE")) {
      repeats = rule(value);
      return;
    }
    if (same(text, "DURATION")) {
      lasts = duration(value);
      return;
    }
    const bool isStart = same(text, "DTSTART");
    const bool isEnd = same(text, "DTEND");
    const bool isSkip = same(text, "EXDATE");
    const bool isExtra = same(text, "RDATE");
    if (!isStart && !isEnd && !isSkip && !isExtra && !same(text, "RECURRENCE-ID")) return;
    int8_t z = kFloating;
    for (const char* p = parameters; *p != '\0';) {
      const char* stop = p;
      while (*stop != '\0' && *stop != ';') ++stop;
      if (starts(p, "TZID=")) z = zoneOf(p + 5, static_cast<int>(stop - p) - 5);
      p = *stop != '\0' ? stop + 1 : stop;
    }
    const char* p = value;
    if (isStart) {
      start = when(p, z);
    } else if (isEnd) {
      end = when(p, z);
    } else if (isSkip || isExtra) {
      while (*p != '\0') {
        const When w = when(p, z);
        if (w.set && isSkip && skips < kSkips && (w.wall >= (from - 2) * kDay)) skip[skips++] = w;
        if (w.set && isExtra && extras < 16) extra[extras++] = w;
        while (*p != '\0' && *p != ',') ++p;
        if (*p == ',') ++p;
      }
    } else {
      replaces = when(p, z);
    }
  }

  void put(const When& w) {
    now.was = mark(w);
    if (w.allDay) {
      now.allDay = true;
      now.start = w.wall;
      now.end = w.wall + (lasts > 0 ? lasts : kDay);
    } else {
      now.allDay = false;
      const int32_t u = utc(w);
      now.start = home->toWall(u);
      now.end = home->toWall(u + (lasts > 0 ? lasts : 0));
    }
    if (now.start >= to * kDay) return;
    // Over before the first day? One that ends at midnight is.
    if (now.end <= from * kDay && now.start < from * kDay) return;
    if (now.title == kNoTitle && store->titles < kNoTitle) {
      now.title = store->titles++;
      store->keep(now.title, title);
    }
    store->add(now);
  }
  bool skipped(const When& w) const {
    for (int i = 0; i < skips; ++i) {
      // Some programs skip a whole day of a repeat that has a time.
      if (skip[i].allDay && !w.allDay ? skip[i].wall / kDay == w.wall / kDay : mark(skip[i]) == mark(w)) return true;
    }
    return false;
  }

  void event() {
    ++events;
    if (!start.set) return;
    if (replaces.set) {
      const int32_t m = mark(replaces);
      if (m >= (from - 400) * kDay && m < (to + 2) * kDay && changes < kChanges) change[changes++] = Moved{now.uid, m};
    }
    if (cancelled) return;
    if (title[0] == '\0') copy(title, kTitle, "(no title)");
    if (end.set) lasts = start.allDay ? end.wall - start.wall : utc(end) - utc(start);
    if (lasts < 0) lasts = 0;
    if (replaces.set) {
      put(start);
      // It stays when what it replaces goes.
      if (store->count > 0) {
        for (int i = 0; i < store->count; ++i) {
          Event& e = store->events[i];
          if (e.at == now.at && e.calendar == calendar) e.was = kNever;
        }
      }
      return;
    }
    if (repeats.every == Rule::None) {
      put(start);
    } else {
      const int32_t first = floorDiv(start.wall, kDay);
      const int32_t time = start.wall - first * kDay;
      const int32_t untilUtc = !repeats.until.set ? 0 : repeats.until.allDay ? repeats.until.wall + kDay - 1 : utc(repeats.until);
      repeat(repeats, first, from - lasts / kDay - 2, [&](const int32_t day) {
        if (day > to + 1) return false;
        When w = start;
        w.wall = day * kDay + time;
        if (repeats.until.set) {
          // An end without a time counts by the event's own days.
          const int32_t m = repeats.until.allDay || start.allDay ? w.wall : utc(w);
          if (m > untilUtc) return false;
        }
        if (!skipped(w)) put(w);
        return true;
      });
    }
    for (int i = 0; i < extras; ++i) {
      if (!skipped(extra[i])) put(extra[i]);
    }
  }
};

// Reads the words of one event for its own screen.
struct Words {
  char* out;
  int cap;
  int size;
  char place[160];
  int n;
  bool held;
  bool ended;
  bool done;
  int depth;
  char line[4000];
  void open(char* to, const int room) {
    out = to;
    cap = room;
    size = n = depth = 0;
    out[0] = place[0] = '\0';
    held = ended = done = false;
  }
  void feed(const char* s, const int count) {
    for (int i = 0; i < count && !done; ++i) {
      const char c = s[i];
      if (ended) {
        ended = false;
        if (c == ' ' || c == '\t') continue;
        take();
      }
      if (c == '\n') {
        ended = true;
        continue;
      }
      if (c == '\r') continue;
      if (!held) {
        held = true;
        n = 0;
      }
      if (n + 1 < static_cast<int>(sizeof line)) line[n++] = c;
    }
  }
  void take() {
    held = false;
    line[n] = '\0';
    if (starts(line, "BEGIN:")) ++depth;
    if (starts(line, "END:") && --depth <= 0) done = true;
    if (depth != 1) return;
    const bool isPlace = starts(line, "LOCATION");
    if (!isPlace && !starts(line, "DESCRIPTION")) return;
    const char* p = line + (isPlace ? 8 : 11);
    if (*p != ':' && *p != ';') return;
    bool quoted = false;
    for (; *p != '\0' && (*p != ':' || quoted); ++p) {
      if (*p == '"') quoted = !quoted;
    }
    if (*p == '\0') return;
    if (isPlace) {
      plain(place, sizeof place, p + 1, false);
    } else {
      size = plain(out, cap, p + 1, true);
    }
  }
};

// ---- Addresses ---------------------------------------------------------------------------------------------

constexpr int kUrl = 600;

// "webcal://x" or "x" as an address the reader can fetch. False for what
// cannot be one.
inline bool address(const char* typed, char* out) {
  while (*typed == ' ') ++typed;
  const char* s = typed;
  int n = 0;
  if (starts(s, "webcal://")) {
    s += 9;
    n = copy(out, kUrl, "https://");
  } else if (starts(s, "webcals://")) {
    s += 10;
    n = copy(out, kUrl, "https://");
  } else if (!starts(s, "http://") && !starts(s, "https://")) {
    n = copy(out, kUrl, "https://");
  }
  bool dot = false;
  for (; *s != '\0' && *s != ' '; ++s) {
    if (n + 1 >= kUrl) return false;
    if (static_cast<uint8_t>(*s) < 33 || static_cast<uint8_t>(*s) > 126) return false;
    dot = dot || *s == '.';
    out[n++] = *s;
  }
  out[n] = '\0';
  while (*s == ' ') ++s;
  return dot && *s == '\0';
}

}  // namespace cal
