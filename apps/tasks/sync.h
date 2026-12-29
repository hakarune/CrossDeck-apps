// Tasks' sync with a CalDAV server: its XML and iCalendar, and a merge that
// takes each change from the side that made it. GPL-3.0-or-later.
//
// A task here and its twin there share a link, made from the twin's UID. What
// both sides last agreed on is kept in a state file; a field that differs from
// that was changed. When both sides changed one field, this one wins. Nothing
// is taken off the server unless it was deleted here by hand.
#pragma once

#include "logic.h"

namespace caldav {

using tasks::kNoDay;
using tasks::Out;
using tasks::Task;

constexpr int kHrefMax = 236;
constexpr int kUrlMax = 320;
constexpr int kLists = 20;
constexpr int kTwins = 520;
constexpr int kGone = 150;
constexpr int kBodyMax = 7 * 1024;
constexpr int kDay = 24 * 60;

// The files it works with. Answers from the server are kAnswer and after.
enum : int { kTodo, kPart, kStateA, kStateB, kGoneFile, kScratch, kAnswer };

// ---- Small things ---------------------------------------------------------------

using Id = uint64_t;  // 50 bits: the ten letters of a link

inline Id foldId(const uint64_t h) {
  const Id id = (h ^ h >> 50) & ((Id{1} << 50) - 1);
  return id != 0 ? id : 1;
}
constexpr uint64_t kSeed = 14695981039346656037ull;
inline uint64_t mix(uint64_t h, const char* s, const int n) {
  for (int i = 0; i < n; ++i) h = (h ^ static_cast<uint8_t>(s[i])) * 1099511628211ull;
  return h;
}
inline uint32_t hash(const char* s) {
  const uint64_t h = mix(kSeed, s, tasks::length(s));
  return static_cast<uint32_t>(h ^ h >> 32);
}
inline void writeId(const Id id, char* out) {
  for (int i = 0; i < 10; ++i) out[i] = "abcdefghijklmnopqrstuvwxyz234567"[id >> (45 - 5 * i) & 31];
  out[10] = '\0';
}
inline Id readId(const char* s) {
  Id id = 0;
  for (int i = 0; i < 10; ++i) id = id << 5 | static_cast<Id>(s[i] >= 'a' ? s[i] - 'a' : s[i] - '2' + 26);
  return id;
}
constexpr char kOwn[] = "crossdeck-";
inline Id idOf(const char* uid) {
  const int n = tasks::length(uid);
  if (n == 20 && tasks::keyed(uid, n, kOwn) && tasks::isLink(uid + 10, 10)) return readId(uid + 10);
  return foldId(mix(kSeed, uid, n));
}

inline bool starts(const char* s, const char* with) {
  while (*with != '\0') {
    if (tasks::lower(*s++) != *with++) return false;
  }
  return true;
}
inline bool contains(const char* s, const char* what) {
  for (; *s != '\0'; ++s) {
    int i = 0;
    while (what[i] != '\0' && s[i] == what[i]) ++i;
    if (what[i] == '\0') return true;
  }
  return false;
}
// Where the path starts in "https://host/path".
inline int hostEnd(const char* url) {
  int at = starts(url, "https://") ? 8 : starts(url, "http://") ? 7 : 0;
  if (at == 0) return 0;
  while (url[at] != '\0' && url[at] != '/') ++at;
  return at;
}
inline void base64(const char* s, const int n, Out& o) {
  static const char k[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  for (int i = 0; i < n; i += 3) {
    uint32_t v = static_cast<uint32_t>(static_cast<uint8_t>(s[i])) << 16;
    if (i + 1 < n) v |= static_cast<uint32_t>(static_cast<uint8_t>(s[i + 1])) << 8;
    if (i + 2 < n) v |= static_cast<uint8_t>(s[i + 2]);
    o.add(k[v >> 18]).add(k[v >> 12 & 63]).add(i + 1 < n ? k[v >> 6 & 63] : '=').add(i + 2 < n ? k[v & 63] : '=');
  }
}

// ---- XML ---------------------------------------------------------------------------
// Reads one file from the card. Names come without their prefix.

template <class Io>
struct Bytes {
  Io* io = nullptr;
  int file = 0;
  int next = 0;  // the file's place after buf
  int have = 0;
  int pos = 0;
  bool bad = false;
  char buf[512];
  void open(Io& from, const int which, const int at) {
    io = &from;
    file = which;
    next = at;
    have = pos = 0;
    bad = false;
  }
  int get() {
    if (pos >= have) {
      have = io->read(file, next, buf, sizeof buf);
      if (have < 0) bad = true;
      pos = 0;
      if (have <= 0) return have = 0, -1;
      next += have;
    }
    return static_cast<uint8_t>(buf[pos++]);
  }
  void unget() { --pos; }  // only what get() just gave
  int place() const { return next - have + pos; }
};

enum Event : int { kEnd, kOpen, kClose, kText };

template <class Io>
struct Xml {
  Bytes<Io> in;
  char name[40];
  char attribute[24];  // the value of the attribute called name
  char text[68];
  int size = 0;
  int tagAt = 0;
  bool empty = false;  // <a/>: its end is still to be told
  bool raw = false;    // in CDATA
  int owed = 0;        // ] to give yet

  void open(Io& io, const int file, const int at) {
    in.open(io, file, at);
    empty = raw = false;
    owed = 0;
  }

  static bool space(const int c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }

  void skipTo(const char* end) {
    const int n = tasks::length(end);
    int k = 0;
    for (int c; k < n && (c = in.get()) >= 0;) {
      if (c == end[k]) {
        ++k;
      } else if (!(k == 2 && c == '-' && end[0] == '-')) {
        k = c == end[0] ? 1 : 0;
      }
    }
  }

  void put(const uint32_t c) {
    if (c < 0x80) {
      text[size++] = static_cast<char>(c);
    } else if (c < 0x800) {
      text[size++] = static_cast<char>(0xC0 | c >> 6);
      text[size++] = static_cast<char>(0x80 | (c & 63));
    } else if (c < 0x10000) {
      text[size++] = static_cast<char>(0xE0 | c >> 12);
      text[size++] = static_cast<char>(0x80 | (c >> 6 & 63));
      text[size++] = static_cast<char>(0x80 | (c & 63));
    } else {
      text[size++] = static_cast<char>(0xF0 | (c >> 18 & 7));
      text[size++] = static_cast<char>(0x80 | (c >> 12 & 63));
      text[size++] = static_cast<char>(0x80 | (c >> 6 & 63));
      text[size++] = static_cast<char>(0x80 | (c & 63));
    }
  }

  void entity() {
    char e[12];
    int n = 0;
    int c = 0;
    while (n < 11 && (c = in.get()) >= 0 && c != ';' && c != '<') e[n++] = static_cast<char>(c);
    if (c == '<') in.unget();
    e[n] = '\0';
    if (e[0] == '#') {
      const bool hex = e[1] == 'x' || e[1] == 'X';
      uint32_t v = 0;
      for (int i = hex ? 2 : 1; e[i] != '\0'; ++i) {
        const char d = tasks::lower(e[i]);
        v = v * (hex ? 16 : 10) + static_cast<uint32_t>(d >= 'a' ? d - 'a' + 10 : d - '0');
      }
      if (v > 0 && v < 0x110000) put(v);
      return;
    }
    using tasks::same;
    put(same(e, "lt") ? '<' : same(e, "gt") ? '>' : same(e, "quot") ? '"' : same(e, "apos") ? '\'' : '&');
  }

  Event tag(int c) {
    size = 0;
    attribute[0] = '\0';
    const bool closes = c == '/';
    if (closes) c = in.get();
    int n = 0;
    for (; c >= 0 && c != '>' && c != '/' && !space(c); c = in.get()) {
      if (c == ':') {
        n = 0;
      } else if (n < static_cast<int>(sizeof name) - 1) {
        name[n++] = static_cast<char>(c);
      }
    }
    name[n] = '\0';
    empty = false;
    while (c >= 0 && c != '>') {
      if (c == '/') {
        empty = true;
        c = in.get();
        continue;
      }
      if (space(c)) {
        c = in.get();
        continue;
      }
      empty = false;
      char key[6];
      int k = 0;
      for (; c >= 0 && c != '=' && c != '>' && !space(c); c = in.get()) {
        if (k < 5) key[k++] = static_cast<char>(c);
      }
      key[k] = '\0';
      while (space(c)) c = in.get();
      if (c != '=') continue;
      do c = in.get();
      while (space(c));
      if (c != '"' && c != '\'') continue;
      const int quote = c;
      const bool wanted = tasks::same(key, "name");
      int v = 0;
      while ((c = in.get()) >= 0 && c != quote) {
        if (wanted && v < static_cast<int>(sizeof attribute) - 1) attribute[v++] = static_cast<char>(c);
      }
      if (wanted) attribute[v] = '\0';
      if (c >= 0) c = in.get();
    }
    return c < 0 ? kEnd : closes ? kClose : kOpen;
  }

  Event next() {
    if (empty) {
      empty = false;
      return kClose;
    }
    size = 0;
    for (;;) {
      while (owed > 0 && size < 60) text[size++] = ']', --owed;
      if (size >= 60) return kText;
      const int c = in.get();
      if (c < 0) return size > 0 ? kText : kEnd;
      if (raw) {
        if (c != ']') {
          text[size++] = static_cast<char>(c);
          continue;
        }
        int n = 1;
        int d;
        while ((d = in.get()) == ']') ++n;
        if (d == '>' && n >= 2) {
          raw = false;
          owed = n - 2;
        } else {
          if (d >= 0) in.unget();
          owed = n;
        }
        continue;
      }
      if (c == '&') {
        entity();
        continue;
      }
      if (c != '<') {
        text[size++] = static_cast<char>(c);
        continue;
      }
      if (size > 0) {
        in.unget();
        return kText;
      }
      tagAt = in.place() - 1;
      const int d = in.get();
      if (d == '?') {
        skipTo(">");
      } else if (d == '!') {
        const int e = in.get();
        if (e == '[') {
          skipTo("[");
          raw = true;
        } else if (e == '-') {
          in.get();
          skipTo("-->");
        } else {
          skipTo(">");
        }
      } else {
        return tag(d);
      }
    }
  }

  bool is(const char* n) const { return tasks::same(name, n); }
};

// ---- iCalendar -----------------------------------------------------------------------

struct Zone {
  int offset = 0;        // minutes that the clock here is ahead of UTC
  bool vikunja = false;  // it has times only: a day is its midnight
};

// "20261230T140000": as day and minute, -1 for no time. False when it is not one.
inline bool readStamp(const char* v, int32_t& day, int& minute, const int offset) {
  char d[11] = {v[0], v[1], v[2], v[3], '-', '\0', '\0', '-', '\0', '\0', '\0'};
  for (int i = 0; i < 8; ++i) {
    if (!tasks::isDigit(v[i])) return false;
  }
  d[5] = v[4], d[6] = v[5], d[8] = v[6], d[9] = v[7];
  day = tasks::readDay(d, 10);
  minute = -1;
  if (day == kNoDay) return false;
  if (v[8] != 'T') return true;
  const int h = tasks::digits(v + 9, 2);
  const int m = h < 0 ? -1 : tasks::digits(v + 11, 2);
  if (h < 0 || h > 23 || m < 0 || m > 59) return true;
  minute = h * 60 + m;
  if (tasks::digits(v + 13, 2) >= 0 && v[15] == 'Z') {
    minute += offset;
    if (minute < 0) minute += kDay, --day;
    if (minute >= kDay) minute -= kDay, ++day;
  }
  return true;
}
inline void writeStamp(Out& o, int32_t day, int minute, const bool utc, const int offset) {
  if (utc) {
    minute -= offset;
    if (minute < 0) minute += kDay, --day;
    if (minute >= kDay) minute -= kDay, ++day;
  }
  const tasks::Date d = tasks::date(day);
  o.number(d.y, 4).number(d.m, 2).number(d.d, 2);
  if (minute >= 0) o.add('T').number(minute / 60, 2).number(minute % 60, 2).add("00");
  if (utc) o.add('Z');
}

struct Todo {
  Id id = 0;
  int which = -1;  // its place among the VTODOs, or -1 for none
  bool done = false;
  char priority = 0;
  int32_t due = kNoDay;
  int minute = -1;
  bool utc = false;
  int32_t doneDay = kNoDay;
  char zone[48] = {};  // DUE's TZID
  char repeat[tasks::kRepeatMax] = {};
  char text[tasks::kTextMax] = {};
};

// One line taken apart: NAME;PARAMETERS:VALUE.
struct Line {
  char* value = nullptr;
  char* parameters = nullptr;  // from the ; or ""
  bool split(char* s) {
    char* p = s;
    for (; *p != '\0' && *p != ';' && *p != ':'; ++p) {
      if (*p >= 'a' && *p <= 'z') *p = static_cast<char>(*p - 32);
    }
    parameters = p;
    bool quoted = false;
    for (; *p != '\0' && (quoted || *p != ':'); ++p) quoted ^= *p == '"';
    if (*p == '\0') return false;
    *p = '\0';
    value = p + 1;
    if (*parameters == ';') {
      *parameters++ = '\0';
    }
    return true;
  }
};

struct Rule {
  char unit = 0;
  int every = 1;
  int days = 0;      // BYDAY, by bits from Sunday
  int monthDay = 0;
  int month = 0;
  bool other = false;

  void read(const char* v) {
    static constexpr const char* kDays[] = {"SU", "MO", "TU", "WE", "TH", "FR", "SA"};
    *this = Rule{};
    while (*v != '\0') {
      const char* key = v;
      while (*v != '\0' && *v != '=') ++v;
      if (*v == '\0') break;
      const int k = static_cast<int>(v++ - key);
      const char* w = v;
      while (*v != '\0' && *v != ';') ++v;
      const int n = static_cast<int>(v - w);
      if (*v == ';') ++v;
      const auto is = [key, k](const char* name) { return tasks::keyed(key, k + 1, name) && tasks::length(name) == k; };
      int number = 0;
      for (int i = 0; i < n && number >= 0; ++i) number = tasks::isDigit(w[i]) && number < 1000 ? number * 10 + w[i] - '0' : -1;
      if (is("FREQ")) {
        unit = w[0] == 'D' ? 'd' : w[0] == 'W' ? 'w' : w[0] == 'M' && w[1] == 'O' ? 'm' : w[0] == 'Y' ? 'y' : '\0';
      } else if (is("INTERVAL")) {
        every = number;
      } else if (is("BYDAY")) {
        for (int i = 0; i < n; i += 3) {
          int d = 0;
          while (d < 7 && !(i + 1 < n && w[i] == kDays[d][0] && w[i + 1] == kDays[d][1])) ++d;
          if (d == 7 || (i + 2 < n && w[i + 2] != ',')) other = true;
          days |= 1 << d;
        }
      } else if (is("BYMONTHDAY")) {
        monthDay = number;
        if (number < 1) other = true;
      } else if (is("BYMONTH")) {
        month = number;
        if (number < 1) other = true;
      } else if (!is("WKST")) {
        other = true;  // an end, or something finer
      }
    }
  }

  void write(const int32_t due, char* out) const {
    Out o(out, tasks::kRepeatMax);
    constexpr int kWeekdays = 0x3E;
    bool plain = !other && unit != 0 && every > 0 && every < 1000 && due != kNoDay;
    if (plain && days == kWeekdays && every == 1 && (unit == 'd' || unit == 'w')) {
      o.add("1b");
      return;
    }
    if (plain) {
      const tasks::Date d = tasks::date(due);
      if (days != 0 && (unit != 'w' || days != 1 << tasks::weekday(due))) plain = false;
      if (monthDay != 0 && (monthDay != d.d || (unit != 'm' && unit != 'y'))) plain = false;
      if (month != 0 && (month != d.m || unit != 'y')) plain = false;
    }
    if (plain) {
      o.number(every).add(unit);
    } else {
      o.add("own");
    }
  }
};

// Reads a calendar object, a character at a time, and keeps its task.
struct Ical {
  Todo* t = nullptr;
  Zone zone;
  char line[1400];
  int n = 0;
  bool waiting = false;  // a line has ended, unless the next one goes on with it
  int seen = 0;          // VTODOs begun
  bool in = false;
  int depth = 0;  // alarms and such in it
  bool part = false;  // one changed time of a repeating task
  bool repeats = false;
  Rule rule;

  void open(Todo& to, const Zone& z) {
    t = &to;
    to = Todo{};
    zone = z;
    n = seen = depth = 0;
    waiting = in = part = repeats = false;
  }
  void push(const char c) {
    if (c == '\r') return;
    if (waiting) {
      waiting = false;
      if (c == ' ' || c == '\t') return;
      end();
    }
    if (c == '\n') {
      waiting = true;
    } else if (n < static_cast<int>(sizeof line) - 1) {
      line[n++] = c;
    }
  }
  void finish() {
    if (n > 0) end();
  }

  void end() {
    line[n] = '\0';
    n = 0;
    using tasks::same;
    Line l;
    if (!l.split(line)) return;
    const char* v = l.value;
    if (same(line, "BEGIN")) {
      if (in) {
        ++depth;
      } else if (starts(v, "vtodo") && t->which < 0) {
        *t = Todo{};
        in = true;
        part = repeats = false;
        depth = 0;
      }
      seen += starts(v, "vtodo");
      return;
    }
    if (!in) return;
    if (same(line, "END")) {
      if (depth > 0) {
        --depth;
        return;
      }
      in = false;
      if (part || t->id == 0) return;
      t->which = seen - 1;
      if (repeats) rule.write(t->due, t->repeat);
      if (t->text[0] == '\0') tasks::copy(t->text, sizeof t->text, "(no words)");
      return;
    }
    if (depth > 0) return;
    if (same(line, "UID")) {
      t->id = idOf(v);
    } else if (same(line, "SUMMARY")) {
      char* w = l.value;
      for (const char* r = v; *r != '\0'; ++r) {
        if (*r == '\\' && r[1] != '\0') {
          ++r;
          *w++ = *r == 'n' || *r == 'N' ? ' ' : *r;
        } else {
          *w++ = *r;
        }
      }
      *w = '\0';
      tasks::oneLine(l.value, t->text, sizeof t->text);
    } else if (same(line, "STATUS")) {
      if (starts(v, "completed") || starts(v, "cancelled")) t->done = true;
    } else if (same(line, "COMPLETED")) {
      int minute = 0;
      t->done = true;
      readStamp(v, t->doneDay, minute, zone.offset);
    } else if (same(line, "PRIORITY")) {
      const char p = v[0];
      t->priority = p >= '1' && p <= '4' ? 'A' : p == '5' ? 'B' : p >= '6' && p <= '9' ? 'C' : '\0';
    } else if (same(line, "DUE")) {
      int32_t day = kNoDay;
      if (!readStamp(v, day, t->minute, zone.offset)) return;
      t->due = day;
      const int size = tasks::length(v);
      t->utc = size > 0 && v[size - 1] == 'Z';
      if (zone.vikunja && t->minute == 0) t->minute = -1;
      for (const char* p = l.parameters; *p != '\0'; ++p) {
        if ((p == l.parameters || p[-1] == ';') && starts(p, "tzid=")) {
          int k = 0;
          while (p[5 + k] != '\0' && p[5 + k] != ';') ++k;
          if (k < static_cast<int>(sizeof t->zone)) tasks::copy(t->zone, sizeof t->zone, p + 5, k);
          break;
        }
      }
    } else if (same(line, "RRULE")) {
      repeats = true;
      rule.read(v);
    } else if (same(line, "RECURRENCE-ID")) {
      part = true;
    }
  }
};

enum Field : int { kTextField = 1, kDoneField = 2, kPriorityField = 4, kDueField = 8, kRepeatField = 16 };

// Whether a server can be told of this repeat.
inline bool tellable(const char* repeat, const int32_t due) {
  if (repeat[0] == '\0') return true;
  const tasks::Step s = tasks::step(repeat);
  return s.count > 0 && due != kNoDay && !(s.unit == 'b' && s.count > 1);
}

struct Writer {
  Out o;
  Zone zone;
  int32_t today = kNoDay;  // now, in UTC when utcDay is
  int minute = 0;
  bool over = false;
  Writer(char* to, const int cap, const Zone& z) : o(to, cap), zone(z) {}

  void newline() { o.add("\r\n"); }
  void line(const char* s) {
    o.add(s);
    newline();
  }
  void now(const char* name) {
    o.add(name).add(':');
    if (today == kNoDay) {
      o.add("19700101T000000Z");
    } else {
      writeStamp(o, today, minute, true, zone.offset);
    }
    newline();
  }
  void when(const char* name, const int32_t day, const int at, const Todo* was) {
    o.add(name);
    if (zone.vikunja) {
      o.add(':');
      writeStamp(o, day, at < 0 ? 0 : at, true, zone.offset);
    } else if (at < 0) {
      o.add(";VALUE=DATE:");
      writeStamp(o, day, -1, false, 0);
    } else {
      const bool utc = was != nullptr && was->utc;
      if (was != nullptr && was->zone[0] != '\0') o.add(";TZID=").add(was->zone);
      o.add(':');
      writeStamp(o, day, at, utc, zone.offset);
    }
    newline();
  }
  void summary(const char* s) {
    o.add("SUMMARY:");
    int across = 8;
    while (*s != '\0') {
      if (across > 68) {
        o.add("\r\n ");
        across = 1;
      }
      if (*s == ',' || *s == ';' || *s == '\\') o.add('\\'), ++across;
      do o.add(*s++), ++across;
      while ((*s & 0xC0) == 0x80);
    }
    newline();
  }
  void rule(const char* repeat) {
    const tasks::Step s = tasks::step(repeat);
    if (s.unit == 'b') {
      line("RRULE:FREQ=WEEKLY;BYDAY=MO,TU,WE,TH,FR");
      return;
    }
    o.add("RRULE:FREQ=").add(s.unit == 'd' ? "DAILY" : s.unit == 'w' ? "WEEKLY" : s.unit == 'm' ? "MONTHLY" : "YEARLY");
    if (s.count > 1) o.add(";INTERVAL=").number(s.count);
    newline();
  }
  // The changed fields of t, for the end of its VTODO.
  void fields(const Task& t, const int changed, const Todo* was) {
    if (changed & kTextField) summary(t.text);
    if (changed & kDueField && t.due != kNoDay) when("DUE", t.due, t.minute, was);
    if (changed & kPriorityField && t.priority != 0) line(t.priority == 'A' ? "PRIORITY:1" : t.priority == 'B' ? "PRIORITY:5" : "PRIORITY:9");
    if (changed & kRepeatField && t.repeat[0] != '\0') rule(t.repeat);
    if (changed & kDoneField) {
      if (t.done) {
        line("STATUS:COMPLETED");
        now("COMPLETED");
        line("PERCENT-COMPLETE:100");
      } else {
        line("STATUS:NEEDS-ACTION");
      }
    }
  }
  bool good() const { return o.n + 1 < o.cap; }

  // A whole new object.
  bool make(const Task& t, const char* link) {
    line("BEGIN:VCALENDAR");
    line("VERSION:2.0");
    line("PRODID:-//CrossDeck//Tasks//EN");
    line("BEGIN:VTODO");
    o.add("UID:").add(kOwn).add(link);
    newline();
    now("DTSTAMP");
    now("CREATED");
    const bool repeats = t.repeat[0] != '\0' && tellable(t.repeat, t.due);
    if (repeats) when("DTSTART", t.due, t.minute, nullptr);
    fields(t, kTextField | kPriorityField | kDueField | (t.done ? kDoneField : 0) | (repeats ? kRepeatField : 0), nullptr);
    line("END:VTODO");
    line("END:VCALENDAR");
    return good();
  }
};

// Copies a calendar object and changes some fields of its task on the way. All
// else in it stays as the server has it.
struct Patch : Writer {
  const Task* t = nullptr;
  const Todo* was = nullptr;
  int changed = 0;
  int start = 0;
  bool waiting = false;
  int seen = 0;
  bool in = false;
  bool repeats = false;  // it had an RRULE, or gets one
  int depth = 0;

  Patch(char* to, const int cap, const Zone& z, const Task& task, const Todo& old, const int fieldsChanged)
      : Writer(to, cap, z), t(&task), was(&old), changed(fieldsChanged) {
    repeats = task.repeat[0] != '\0';
  }
  void push(const char c) {
    if (c == '\r') return;
    if (waiting) {
      waiting = false;
      if (c == ' ' || c == '\t') {
        o.add("\r\n").add(c);
        return;
      }
      end();
    }
    if (c == '\n') {
      waiting = true;
    } else {
      o.add(c);
    }
  }
  bool finish() {
    if (o.n > start) end();
    return good();
  }

  void end() {
    // The line without its folds, as far as it matters here.
    char s[200];
    int k = 0;
    for (int i = start; i < o.n && k < 199; ++i) {
      if (o.s[i] == '\r') {
        i += 2;
        continue;
      }
      s[k++] = o.s[i];
    }
    s[k] = '\0';
    Line l;
    const bool whole = l.split(s);
    using tasks::same;
    bool drop = false;
    if (!whole) {
    } else if (same(s, "BEGIN")) {
      if (in) {
        ++depth;
      } else if (starts(l.value, "vtodo")) {
        in = seen == was->which;
        ++seen;
      }
    } else if (in && same(s, "END")) {
      if (depth > 0) {
        --depth;
      } else {
        in = false;
        o.n = start;
        now("LAST-MODIFIED");
        now("DTSTAMP");
        fields(*t, changed, was);
        line("END:VTODO");
        start = o.n;
        return;
      }
    } else if (in && depth == 0) {
      drop = same(s, "DTSTAMP") || same(s, "LAST-MODIFIED") || (changed & kTextField && same(s, "SUMMARY")) ||
             (changed & kPriorityField && same(s, "PRIORITY")) || (changed & kRepeatField && same(s, "RRULE")) ||
             (changed & kDueField && (same(s, "DUE") || (same(s, "DURATION") && t->due != kNoDay))) ||
             (changed & kDoneField && (same(s, "STATUS") || same(s, "COMPLETED") || same(s, "PERCENT-COMPLETE")));
      if (changed & kDueField && t->due != kNoDay && same(s, "DTSTART")) {
        drop = true;
        begins(l);
      }
    }
    if (drop) {
      o.n = start;
      o.s[start] = '\0';
    } else {
      newline();
    }
    if (kept) {
      kept = false;
      when("DTSTART", from, fromMinute, was);
    }
    start = o.n;
  }

  // The day it can be started moves along with the day it is due.
  bool kept = false;
  int32_t from = kNoDay;
  int fromMinute = -1;
  void begins(const Line& l) {
    int32_t day = kNoDay;
    int at = -1;
    if (!readStamp(l.value, day, at, zone.offset)) return;
    if (zone.vikunja && at == 0) at = -1;
    if (was->due != kNoDay) day += t->due - was->due;
    kept = (at < 0) == (t->minute < 0) && (day < t->due || (day == t->due && at <= t->minute));
    if (!kept && repeats) {
      kept = true;
      day = t->due;
      at = t->minute;
    }
    from = day;
    fromMinute = at;
  }
};

// ---- What both sides last agreed on ------------------------------------------------------

struct Head {
  uint32_t magic;
  uint32_t account;
  uint32_t turn;  // the newer of the two files counts
  uint32_t count;
};
constexpr uint32_t kMagic = 0x31595354u;

struct Agreed {
  Id id;
  uint32_t text;
  int32_t due;
  int16_t minute;
  char priority;
  uint8_t done;
  char repeat[tasks::kRepeatMax];
  uint32_t list;  // of its address
  uint32_t word;  // of the list's name here
  char href[kHrefMax];
};
static_assert(sizeof(Agreed) == 272, "as it is on the card");

inline char level(const char p) { return p > 'C' ? 'C' : p; }

struct Account {
  char address[200];
  char user[80];
  char password[120];
  char home[kHrefMax];
  char inbox[kHrefMax];  // the list for tasks without one
};

enum Trouble : int { kFine, kNoAnswer, kDenied, kNotCalDav, kNoLists, kCard };

template <class Io>
struct Sync {
  struct List {
    char href[160];
    char word[tasks::kListMax];
  };
  struct Twin {
    Id id;
    int at;  // of its response in the list's answer
    uint8_t list;
    bool seen;
  };
  struct Tomb {
    Id id;
    char kind;  // d: deleted, c: ticked and cleared
  };

  Io* io;
  Account* account;
  Task& task;
  Task& spare;
  Zone zone;
  int32_t today;
  int nowMinute;

  List lists[kLists];
  int listCount;
  int inbox;
  Twin twins[kTwins];
  int twinCount;
  Id known[kTwins];  // in the order of the state file
  int knownCount;
  int stateFile;  // the one to read
  Head head;
  Tomb tombs[kGone];
  int tombCount;

  Xml<Io> xml;
  Bytes<Io> local;
  Ical ical;
  Todo twin;  // as the server has it
  char href[kHrefMax];
  char etag[96];
  Agreed agreed;
  char body[kBodyMax];
  char request[1024];
  char url[kUrlMax];
  char line[tasks::kLineMax + 64];
  char was[tasks::kLineMax + 2];  // the line being merged

  // The two files being written.
  char out[512];
  int outSize;
  int outAt;
  int lines;
  int agreedCount;

  // What it did.
  int sent, got, removed, linked, failed, unlisted, unmoved, left, made;
  bool crowded;  // the server has more open tasks than fit
  bool broken;   // the connection was lost on the way
  bool badCard;
  bool cannotMake;

  Sync(Task& one, Task& other) : task(one), spare(other) {}

  void open(Io& with, Account& a, const int offset, const int32_t day, const int minute) {
    io = &with;
    account = &a;
    zone = Zone{};
    zone.offset = offset;
    today = day;
    nowMinute = minute;
    listCount = twinCount = knownCount = tombCount = 0;
    inbox = -1;
    sent = got = removed = linked = failed = unlisted = unmoved = left = made = 0;
    crowded = broken = badCard = cannotMake = false;
  }

  // ---- Requests ------------------------------------------------------------------

  // An address as the server writes it, made whole. False when it does not fit.
  bool whole(const char* h) {
    Out o(url, sizeof url);
    if (hostEnd(h) == 0) {
      const int n = hostEnd(account->address);
      for (int i = 0; i < n; ++i) o.add(account->address[i]);
      if (h[0] != '/') o.add('/');
    }
    o.add(h);
    for (int i = 0; i < o.n; ++i) {
      if (static_cast<uint8_t>(url[i]) <= ' ') return false;
    }
    return o.n + 1 < static_cast<int>(sizeof url);
  }

  // Sends a request; its answer is in file `to`. Answers the status, or less than 0.
  int send(const char* method, const char* address, const char* more, const int size, const int to = kAnswer) {
    if (!whole(address)) return 0;
    char both[204];
    Out b(both, sizeof both);
    b.add(account->user).add(':').add(account->password);
    Out o(request, sizeof request);
    o.add(method).add(' ').add(url).add("\nAuthorization: Basic ");
    base64(both, b.n, o);
    o.add('\n').add(more);
    if (o.n + 1 >= o.cap) return 0;
    return io->request(request, o.n, body, size, to);
  }
  static bool good(const int status) { return status >= 200 && status < 300; }

  int find(const char* address, const char* depth, const char* what) {
    Out o(body, sizeof body);
    o.add("<?xml version=\"1.0\" encoding=\"utf-8\"?><d:propfind xmlns:d=\"DAV:\" xmlns:c=\"urn:ietf:params:xml:ns:caldav\"><d:prop>");
    o.add(what).add("</d:prop></d:propfind>");
    char more[80];
    Out m(more, sizeof more);
    m.add("Depth: ").add(depth).add("\nContent-Type: application/xml; charset=utf-8\n");
    return send("PROPFIND", address, more, o.n);
  }

  // ---- Finding the lists ------------------------------------------------------------

  // The address in <inside><href>, or false.
  bool address(const char* inside, char* to, const int cap) {
    xml.open(*io, kAnswer, 0);
    bool in = false;
    bool here = false;
    Out o(to, cap);
    for (Event e; (e = xml.next()) != kEnd;) {
      if (e == kOpen && xml.is(inside)) in = true;
      if (e == kOpen && in && xml.is("href")) here = true;
      if (e == kText && here) {
        for (int i = 0; i < xml.size; ++i) {
          if (static_cast<uint8_t>(xml.text[i]) > ' ') o.add(xml.text[i]);
        }
      }
      if (e == kClose && here) return o.n > 0 && o.n + 1 < cap;
      if (e == kClose && xml.is(inside)) in = false;
    }
    return false;
  }

  // Whether the answer is one of a server that knows WebDAV.
  bool multistatus() {
    xml.open(*io, kAnswer, 0);
    for (Event e; (e = xml.next()) != kEnd;) {
      if (e == kOpen) return xml.is("multistatus");
    }
    return false;
  }

  Trouble findHome() {
    constexpr const char* kWays[] = {"", "/.well-known/caldav", "/remote.php/dav/", "/dav/"};
    constexpr const char* kAsk = "<d:current-user-principal/><c:calendar-home-set/>";
    const char* path = account->address + hostEnd(account->address);
    Trouble t = kNoAnswer;
    for (const char* way : kWays) {
      if (way[0] != '\0' && tasks::same(way, path)) continue;
      const int s = find(way[0] != '\0' ? way : account->address, "0", kAsk);
      if (s < 0) {
        if (t == kNoAnswer) return t;
        continue;
      }
      if (s == 401 || s == 403) return kDenied;
      if (t == kNoAnswer) t = kNotCalDav;
      if (s != 207 || !multistatus()) continue;
      if (address("calendar-home-set", account->home, sizeof account->home)) return kFine;
      char who[kHrefMax];
      if (address("current-user-principal", who, sizeof who)) {
        if (find(who, "0", "<c:calendar-home-set/>") == 207 && address("calendar-home-set", account->home, sizeof account->home)) return kFine;
        tasks::copy(account->home, sizeof account->home, who);
        return kFine;
      }
      // An address that leads right to the lists.
      if (way[0] == '\0' && path[0] != '\0' && path[1] != '\0') {
        tasks::copy(account->home, sizeof account->home, path);
        if (readLists() == kFine) return kFine;
      }
    }
    return t;
  }

  Trouble readLists() {
    listCount = 0;
    const int s = find(account->home, "1", "<d:displayname/><d:resourcetype/><c:supported-calendar-component-set/>");
    if (s < 0) return kNoAnswer;
    if (s == 401 || s == 403) return kDenied;
    if (s != 207) return kNotCalDav;
    xml.open(*io, kAnswer, 0);
    char name[100];
    Out h(href, sizeof href);
    Out n(name, sizeof name);
    char* into = nullptr;
    bool calendar = false;
    bool told = false;
    bool todos = false;
    int prop = 0;
    for (Event e; (e = xml.next()) != kEnd;) {
      if (e == kOpen) {
        into = nullptr;
        if (xml.is("response")) {
          h = Out(href, sizeof href);
          n = Out(name, sizeof name);
          calendar = told = todos = false;
          prop = 0;
        } else if (xml.is("prop")) {
          ++prop;
        } else if (prop == 0 && xml.is("href")) {
          into = href;
        } else if (xml.is("displayname")) {
          into = name;
        } else if (xml.is("calendar")) {
          calendar = true;
        } else if (xml.is("comp")) {
          told = true;
          if (starts(xml.attribute, "vtodo")) todos = true;
        }
      } else if (e == kText && into != nullptr) {
        for (int i = 0; i < xml.size; ++i) {
          if (into == name) {
            n.add(xml.text[i]);
          } else if (static_cast<uint8_t>(xml.text[i]) > ' ') {
            h.add(xml.text[i]);
          }
        }
      } else if (e == kClose) {
        into = nullptr;
        if (!xml.is("response") || !calendar || (told && !todos)) continue;
        const char* p = href + hostEnd(href);
        if (listCount >= kLists || p[0] != '/' || tasks::length(p) + 2 > static_cast<int>(sizeof lists[0].href)) continue;
        List& l = lists[listCount];
        Out to(l.href, sizeof l.href);
        to.add(p);
        if (l.href[to.n - 1] != '/') to.add('/');
        if (!tasks::listWord(name, l.word)) {  // it has no name but in its address
          int a = to.n - 1;
          while (a > 0 && l.href[a - 1] != '/') --a;
          tasks::copy(name, sizeof name, l.href + a, to.n - 1 - a);
          if (!tasks::listWord(name, l.word)) continue;
        }
        ++listCount;
      }
    }
    return listCount > 0 ? kFine : kNoLists;
  }

  // Which list has the tasks without one. With several to choose from and none
  // chosen it is left at -1.
  Trouble connect() {
    Trouble t = kNotCalDav;
    if (account->home[0] != '\0') t = readLists();
    if (t == kNoAnswer || t == kDenied) return t;
    if (t != kFine) {
      listCount = 0;
      t = findHome();
      if (t == kFine) t = readLists();
    }
    if (t != kFine) return t;
    inbox = listCount == 1 ? 0 : -1;
    for (int i = 0; i < listCount; ++i) {
      if (tasks::same(lists[i].href, account->inbox)) inbox = i;
    }
    for (int i = 0; i < listCount; ++i) {  // here this name means no list
      if (tasks::same(lists[i].word, "Inbox")) inbox = i;
    }
    zone.vikunja = contains(account->home, "/dav/projects") || contains(lists[0].href, "/dav/projects/");
    return kFine;
  }

  const char* wordOf(const int l) const { return l == inbox ? "" : lists[l].word; }
  int listFor(const char* word) const {
    if (word[0] == '\0') return inbox;
    for (int i = 0; i < listCount; ++i) {
      if (tasks::same(lists[i].word, word)) return i;
    }
    return -1;
  }

  // A list that is only here gets made there, where the server lets one be.
  int listMade(const char* word) {
    const int l = listFor(word);
    if (l >= 0 || cannotMake || broken || listCount >= kLists) return l;
    char id[tasks::kLinkMax];
    writeId(foldId(mix(mix(kSeed, "list", 4), word, tasks::length(word))), id);
    List& n = lists[listCount];
    Out to(n.href, sizeof n.href);
    to.add(account->home + hostEnd(account->home));
    if (to.n == 0 || n.href[to.n - 1] != '/') to.add('/');
    to.add(kOwn).add(id).add('/');
    if (to.n + 1 >= to.cap) return -1;
    char name[tasks::kListMax];
    tasks::listName(word, name, sizeof name);
    Out o(body, sizeof body);
    o.add("<?xml version=\"1.0\" encoding=\"utf-8\"?><c:mkcalendar xmlns:d=\"DAV:\" xmlns:c=\"urn:ietf:params:xml:ns:caldav\"><d:set><d:prop><d:displayname>");
    for (const char* p = name; *p != '\0'; ++p) {
      if (*p == '&') {
        o.add("&amp;");
      } else if (*p == '<') {
        o.add("&lt;");
      } else {
        o.add(*p);
      }
    }
    o.add("</d:displayname><c:supported-calendar-component-set><c:comp name=\"VTODO\"/></c:supported-calendar-component-set></d:prop></d:set></c:mkcalendar>");
    const int s = send("MKCALENDAR", n.href, "Content-Type: application/xml; charset=utf-8\n", o.n, kScratch);
    if (s < 0) broken = true;
    if (!good(s)) {
      cannotMake = true;
      return -1;
    }
    tasks::copy(n.word, sizeof n.word, word);
    ++made;
    return listCount++;
  }

  // ---- What the server has ------------------------------------------------------------

  // Reads one response from the server's answer: href, etag, and the calendar
  // object into `sink`. Starts at xml's next tag.
  template <class Sink>
  bool response(Sink& sink) {
    Out h(href, sizeof href);
    Out g(etag, sizeof etag);
    int into = 0;
    int prop = 0;
    bool some = false;
    for (Event e; (e = xml.next()) != kEnd;) {
      if (e == kOpen) {
        into = xml.is("href") && prop == 0 ? 1 : xml.is("getetag") ? 2 : xml.is("calendar-data") ? 3 : 0;
        if (xml.is("prop")) ++prop;
        if (into == 3) some = true;
      } else if (e == kText) {
        for (int i = 0; i < xml.size; ++i) {
          if (into == 3) {
            sink.push(xml.text[i]);
          } else if (into != 0 && static_cast<uint8_t>(xml.text[i]) > ' ') {
            (into == 1 ? h : g).add(xml.text[i]);
          }
        }
      } else {
        into = 0;
        if (xml.is("response")) break;
      }
    }
    return some && h.n > 0 && h.n + 1 < h.cap;
  }

  Trouble readTwins() {
    for (int l = 0; l < listCount; ++l) {
      io->progress(l, listCount);
      int s = 0;
      for (int all = 0; all < 2; ++all) {
        Out o(body, sizeof body);
        o.add("<?xml version=\"1.0\" encoding=\"utf-8\"?><c:calendar-query xmlns:d=\"DAV:\" xmlns:c=\"urn:ietf:params:xml:ns:caldav\"><d:prop><d:getetag/><c:calendar-data/></d:prop><c:filter><c:comp-filter name=\"VCALENDAR\">");
        o.add(all ? "<c:comp-filter name=\"VTODO\"/>" : "<c:comp-filter name=\"VTODO\"><c:prop-filter name=\"COMPLETED\"><c:is-not-defined/></c:prop-filter></c:comp-filter>");
        o.add("</c:comp-filter></c:filter></c:calendar-query>");
        s = send("REPORT", lists[l].href, "Depth: 1\nContent-Type: application/xml; charset=utf-8\n", o.n, kAnswer + 1 + l);
        if (s < 0) return kNoAnswer;
        if (s == 401 || s == 207) break;
      }
      if (s != 207) return s == 401 || s == 403 ? kDenied : kNotCalDav;
      xml.open(*io, kAnswer + 1 + l, 0);
      bool top = false;
      bool ended = false;
      for (Event e; (e = xml.next()) != kEnd;) {
        if (e == kOpen && xml.is("multistatus")) top = true;
        if (e == kClose && xml.is("multistatus")) ended = true;
        if (e != kOpen || !xml.is("response")) continue;
        const int at = xml.tagAt;
        ical.open(twin, zone);
        const bool some = response(ical);
        ical.finish();
        if (!some || twin.which < 0 || twinAt(twin.id) >= 0) continue;
        if (twin.done && knownAt(twin.id) < 0) continue;
        if (twinCount >= kTwins) {
          crowded = true;
          continue;
        }
        twins[twinCount++] = Twin{twin.id, at, static_cast<uint8_t>(l), false};
      }
      if (xml.in.bad) return kCard;
      if (!top || !ended) return kNoAnswer;  // half an answer would look like tasks deleted
    }
    return kFine;
  }

  int twinAt(const Id id) const {
    for (int i = 0; i < twinCount; ++i) {
      if (twins[i].id == id) return i;
    }
    return -1;
  }
  int knownAt(const Id id) const {
    for (int i = 0; i < knownCount; ++i) {
      if (known[i] == id) return i;
    }
    return -1;
  }

  // ---- The files here --------------------------------------------------------------------

  uint32_t who() const {
    uint64_t h = mix(kSeed, account->address, tasks::length(account->address));
    h = mix(h * 31, account->user, tasks::length(account->user));
    return static_cast<uint32_t>(h ^ h >> 32);
  }

  void readState() {
    Head h[2];
    int best = -1;
    for (int i = 0; i < 2; ++i) {
      if (io->read(kStateA + i, 0, reinterpret_cast<char*>(&h[i]), sizeof h[i]) != static_cast<int>(sizeof h[i]) || h[i].magic != kMagic) continue;
      if (best < 0 || h[i].turn > h[best].turn) best = i;
    }
    head = best >= 0 ? h[best] : Head{kMagic, who(), 0, 0};
    stateFile = best >= 0 ? kStateA + best : kStateB;
    knownCount = 0;
    if (head.account != who()) return;
    for (int i = 0; i < static_cast<int>(head.count) && i < kTwins; ++i) {
      if (!readAgreed(i)) break;
      known[knownCount++] = agreed.id;
    }
  }
  bool readAgreed(const int i) {
    return io->read(stateFile, static_cast<int>(sizeof(Head) + sizeof(Agreed) * static_cast<unsigned>(i)), reinterpret_cast<char*>(&agreed),
                    sizeof agreed) == static_cast<int>(sizeof agreed);
  }
  int newState() const { return stateFile == kStateA ? kStateB : kStateA; }
  void keepAgreed() {
    if (agreedCount >= kTwins) return;
    const int at = static_cast<int>(sizeof(Head) + sizeof(Agreed) * static_cast<unsigned>(agreedCount++));
    if (!io->write(newState(), at, reinterpret_cast<const char*>(&agreed), sizeof agreed)) badCard = true;
  }
  void agree(const Task& t, const Id id, const int list, const char* address) {
    agreed = Agreed{};
    agreed.id = id;
    agreed.text = hash(t.text);
    agreed.due = t.due;
    agreed.minute = static_cast<int16_t>(t.minute);
    agreed.priority = t.priority;
    agreed.done = t.done;
    tasks::copy(agreed.repeat, sizeof agreed.repeat, t.repeat);
    agreed.list = hash(lists[list].href);
    agreed.word = hash(t.list);
    if (address != agreed.href) tasks::copy(agreed.href, sizeof agreed.href, address);
    keepAgreed();
  }

  void flush() {
    if (outSize > 0 && !io->write(kPart, outAt, out, outSize)) badCard = true;
    outAt += outSize;
    outSize = 0;
  }
  void write(const char* s, const int n) {
    for (int i = 0; i < n; ++i) {
      if (outSize == static_cast<int>(sizeof out)) flush();
      out[outSize++] = s[i];
    }
  }
  void writeTask(const Task& t) {
    const int n = tasks::write(t, line, sizeof line);
    write(line, n);
    write("\n", 1);
    ++lines;
  }

  void readTombs() {
    local.open(*io, kGoneFile, 0);
    char s[16];
    int n = 0;
    for (int c; (c = local.get()) >= 0;) {
      if (c != '\n') {
        if (n < 15) s[n++] = static_cast<char>(c);
        continue;
      }
      if (n == 12 && tasks::isLink(s + 2, 10) && tombCount < kGone) tombs[tombCount++] = Tomb{readId(s + 2), s[0]};
      n = 0;
    }
  }

  // ---- Changing the server ------------------------------------------------------------------

  // The twin at `t` in `twins`, or the one just asked for by itself.
  template <class Sink>
  void replay(const int t, Sink& sink) {
    if (t >= 0) {
      xml.open(*io, kAnswer + 1 + twins[t].list, twins[t].at);
      xml.next();
      response(sink);
      return;
    }
    xml.in.open(*io, kAnswer, 0);
    for (int c; (c = xml.in.get()) >= 0;) sink.push(static_cast<char>(c));
  }
  bool readTwin(const int t) {
    ical.open(twin, zone);
    replay(t, ical);
    ical.finish();
    return twin.which >= 0;
  }

  void stamp(Writer& w) const {
    w.today = today;
    w.minute = nowMinute;
  }

  // Sends the changed fields of `t`. True when the server took them.
  bool push(const Task& t, const int at, const int changed) {
    Patch p(body, sizeof body, zone, t, twin, changed);
    stamp(p);
    replay(at, p);
    if (!p.finish()) return false;
    char more[180];
    Out m(more, sizeof more);
    m.add("Content-Type: text/calendar; charset=utf-8\n");
    if (etag[0] == '"') m.add("If-Match: ").add(etag).add('\n');
    const int s = send("PUT", href, more, p.o.n, kScratch);
    if (s < 0) broken = true;
    if (good(s)) ++sent;
    return good(s);
  }

  void bury() {
    int kept = 0;
    for (int i = 0; i < tombCount; ++i) {
      const int at = twinAt(tombs[i].id);
      const int k = knownAt(tombs[i].id);
      if (at < 0) {
        // A task the server no longer shows open needs nothing more.
        if (k >= 0 || !crowded) continue;
      } else {
        if (twins[at].seen) continue;
        twins[at].seen = true;
        if (!broken && readTwin(at)) {
          if (tombs[i].kind == 'c') {
            spare.clear();
            spare.done = true;
            if (push(spare, at, kDoneField)) continue;
          } else {
            char more[120];
            Out m(more, sizeof more);
            if (etag[0] == '"') m.add("If-Match: ").add(etag).add('\n');
            const int s = send("DELETE", href, more, 0);
            if (s < 0) broken = true;
            if (good(s) || s == 404 || s == 410) {
              ++sent;
              continue;
            }
          }
        }
        ++failed;
      }
      tombs[kept++] = tombs[i];
    }
    tombCount = kept;
  }

  // ---- The merge ------------------------------------------------------------------------------


  // The task goes on the server for the first time. False leaves it as it is.
  bool upload(const char* s, const int n) {
    const int l = listMade(task.list);
    if (l < 0) {
      if (!broken) ++unlisted;
      return false;
    }
    uint64_t h = mix(kSeed, s, n);
    for (int turn = 0; turn < 5 && !broken; ++turn, h = mix(h, "again", 5)) {
      const Id id = foldId(h);
      if (knownAt(id) >= 0) continue;
      const int at = twinAt(id);
      if (at >= 0 && twins[at].seen) continue;
      writeId(id, task.link);
      if (at >= 0) {  // it got there before, but the power went
        merge(id, at, false);
        return true;
      }
      Writer w(body, sizeof body, zone);
      stamp(w);
      if (!w.make(task, task.link)) break;
      Out o(href, sizeof href);
      o.add(lists[l].href).add(kOwn).add(task.link).add(".ics");
      const int status = send("PUT", href, "Content-Type: text/calendar; charset=utf-8\nIf-None-Match: *\n", w.o.n);
      if (status < 0) broken = true;
      if (status == 412) continue;
      if (!good(status)) break;
      ++sent;
      ++linked;
      if (knownCount < kTwins) known[knownCount++] = id;  // no other task may take it
      writeTask(task);
      agree(task, id, l, href);
      return true;
    }
    task.link[0] = '\0';
    if (!broken) ++failed;
    return false;
  }

  // Merges `task` with its twin, which is `twins[at]` or, at -1, the one just
  // fetched and already in `twin`. `agreed` counts when `before` is set.
  void merge(const Id id, const int at, const bool before) {
    if (at >= 0) {
      twins[at].seen = true;
      if (!readTwin(at)) {
        writeTask(task);
        return;
      }
    }
    int there = at >= 0 ? twins[at].list : -1;
    for (int l = 0; there < 0 && l < listCount; ++l) {
      if (hash(lists[l].href) == agreed.list) there = l;
    }
    if (there < 0) there = inbox;
    Todo& r = twin;
    const Agreed& b = agreed;
    // What a server cannot be told is not missing there.
    if (r.repeat[0] == '\0' && (zone.vikunja || !tellable(task.repeat, task.due))) tasks::copy(r.repeat, sizeof r.repeat, task.repeat);

    const uint32_t mine = hash(task.text);
    int changed = 0;
    bool news = false;
    const uint32_t theirs = hash(r.text);
    if (mine != theirs) {
      if (!before || mine != b.text) {
        changed |= kTextField;
      } else {
        tasks::copy(task.text, sizeof task.text, r.text);
        news = true;
      }
    }
    if (task.done != r.done) {
      if (!before || task.done != (b.done != 0)) {
        changed |= kDoneField;
      } else {
        task.done = r.done;
        task.doneDay = r.done ? (r.doneDay != kNoDay ? r.doneDay : today) : kNoDay;
        news = true;
      }
    }
    if (level(task.priority) != r.priority) {
      if (!before || task.priority != b.priority) {
        changed |= kPriorityField;
      } else {
        task.priority = r.priority;
        news = true;
      }
    }
    if (task.due != r.due || task.minute != r.minute) {
      if (!before || task.due != b.due || task.minute != b.minute) {
        changed |= kDueField;
      } else {
        task.due = r.due;
        task.minute = r.minute;
        news = true;
      }
    }
    if (!tasks::same(task.repeat, r.repeat)) {
      if (!before || !tasks::same(task.repeat, b.repeat)) {
        if (tellable(task.repeat, task.due)) changed |= kRepeatField;
      } else {
        tasks::copy(task.repeat, sizeof task.repeat, r.repeat);
        news = true;
      }
    }
    // What lost its day on one side has nothing to repeat from.
    if ((changed != 0 || news) && task.due == kNoDay && tasks::step(task.repeat).count > 0) {
      task.repeat[0] = '\0';
      news = true;
      if (r.repeat[0] != '\0') changed |= kRepeatField;
    }
    // Its list. One that got another name there is still the same.
    int want = there;
    const bool moved = before ? hash(task.list) != b.word : !tasks::same(task.list, wordOf(there));
    if (moved && !tasks::same(task.list, wordOf(there)) && !tasks::same(task.list, lists[there].word)) {
      want = listMade(task.list);
      if (want < 0) {
        ++unmoved;
        want = there;
      }
    }
    char now[kHrefMax];
    tasks::copy(now, sizeof now, href);
    bool taken = !broken;
    if (changed != 0 && taken) taken = push(task, at, changed);
    if (taken && want != there) {
      Out o(body, sizeof body);  // the new address, for the Destination
      const char* file = now;
      for (const char* p = now; *p != '\0'; ++p) {
        if (*p == '/' && p[1] != '\0') file = p + 1;
      }
      char to[kHrefMax];
      Out d(to, sizeof to);
      d.add(lists[want].href).add(file);
      o.add("Overwrite: F\nDestination: ");
      const int s = d.n + 1 < d.cap && whole(to) ? (o.add(url).add('\n'), moveTo(now)) : 0;
      if (good(s)) {
        tasks::copy(now, sizeof now, to);
        ++sent;
      } else {
        want = there;
        ++unmoved;
      }
    }
    ++linked;
    if (!taken) {  // it is tried again next time
      if (!broken) ++failed;
      writeTask(task);
      if (before) keepAgreed();
      return;
    }
    if (want == there && !tasks::same(task.list, lists[there].word) && !tasks::same(task.list, wordOf(there))) {
      tasks::copy(task.list, sizeof task.list, wordOf(there));
      news = true;
    }
    got += news;
    writeTask(task);
    agree(task, id, want, now);
  }
  int moveTo(const char* from) {
    char more[kUrlMax + 40];
    tasks::copy(more, sizeof more, body);
    const int s = send("MOVE", from, more, 0);
    if (s < 0) broken = true;
    return s;
  }

  bool changedHere() const {
    return hash(task.text) != agreed.text || task.due != agreed.due || task.minute != agreed.minute || task.priority != agreed.priority ||
           !tasks::same(task.repeat, agreed.repeat) || task.done != (agreed.done != 0);
  }

  // One line of the file. False when it goes into the new file as it is.
  bool mergeLine(const char* s, const int n) {
    tasks::parse(s, n, task);
    if (task.link[0] == '\0') return !task.done && !broken && upload(s, n);
    const Id id = readId(task.link);
    const int at = twinAt(id);
    const int k = knownAt(id);
    if (k >= 0 && !readAgreed(k)) return badCard = true, false;
    if (broken) {
      if (at >= 0) twins[at].seen = true;
      if (k >= 0) keepAgreed();
      return false;
    }
    if (at >= 0 && !twins[at].seen) {
      merge(id, at, k >= 0);
      return true;
    }
    if (k >= 0 && at < 0) {
      if (task.done && agreed.done != 0) {
        keepAgreed();
        return false;
      }
      // Ticked or deleted there, or out of sight: ask for it by itself.
      const int status = send("GET", agreed.href, "Accept: text/calendar\n", 0);
      if (status < 0) {
        broken = true;
        keepAgreed();
        return false;
      }
      if (good(status)) {
        tasks::copy(href, sizeof href, agreed.href);
        etag[0] = '\0';
        if (readTwin(-1) && twin.id == id) {
          merge(id, -1, true);
          return true;
        }
      }
      if (status != 404 && status != 410) {
        ++failed;
        ++linked;
        keepAgreed();
        return false;
      }
      if (!task.done && !changedHere()) {
        ++removed;
        return true;
      }
    }
    // Its twin is no more, or another line has it.
    task.link[0] = '\0';
    if (!task.done && upload(s, n)) return true;
    writeTask(task);
    return true;
  }

  // Reads the server and makes the new files. Nothing here has changed yet.
  // `size` is how long the file here is: reading less of it is a bad card.
  Trouble work(const int size, const int mostLines, const int mostBytes) {
    readState();
    const Trouble t = readTwins();
    if (t != kFine) return t;
    io->progress(-1, 0);
    outSize = outAt = lines = agreedCount = 0;
    const Head blank{0, 0, 0, 0};
    if (!io->write(newState(), 0, reinterpret_cast<const char*>(&blank), sizeof blank)) return kCard;
    if (!io->write(kPart, 0, "", 0)) return kCard;
    readTombs();
    bury();
    local.open(*io, kTodo, 0);
    int n = 0;
    bool more = true;
    bool longer = false;
    while (more) {
      const int c = local.get();
      more = c >= 0;
      if (more && c != '\n') {
        if (n == tasks::kLineMax) {  // longer than a task here can be
          write(was, n);
          longer = true;
          n = 0;
        }
        was[n++] = static_cast<char>(c);
        continue;
      }
      if (!more && n == 0) break;
      int k = n;
      while (k > 0 && (was[k - 1] == '\r' || was[k - 1] == ' ')) --k;
      if (longer || k == 0 || !mergeLine(was, k)) {
        write(was, n);
        write("\n", 1);
        lines += k > 0;
      }
      n = 0;
      longer = false;
    }
    if (local.bad || local.place() != size) return kCard;
    for (int i = 0; i < twinCount && !broken; ++i) {
      if (twins[i].seen || !readTwin(i) || twin.done) continue;
      task.clear();
      writeId(twin.id, task.link);
      tasks::copy(task.text, sizeof task.text, twin.text);
      task.priority = twin.priority;
      task.due = twin.due;
      task.minute = twin.minute;
      tasks::copy(task.repeat, sizeof task.repeat, twin.repeat);
      tasks::copy(task.list, sizeof task.list, wordOf(twins[i].list));
      const int k = tasks::write(task, line, sizeof line);
      if (lines >= mostLines || outAt + outSize + k + 2 > mostBytes || k >= tasks::kLineMax) {
        ++left;
        continue;
      }
      writeTask(task);
      agree(task, twin.id, twins[i].list, href);
      ++got;
      ++linked;
    }
    return badCard ? kCard : kFine;
  }

  // The new files take the place of the old: the tasks first, so that a power
  // cut never makes an old line look like a change.
  bool finish(const char* seal) {
    write(seal, tasks::length(seal));
    flush();
    if (badCard) return false;
    const Head h{kMagic, who(), head.turn + 1, static_cast<uint32_t>(agreedCount)};
    if (!io->write(newState(), 0, reinterpret_cast<const char*>(&h), sizeof h)) return false;
    Out o(body, sizeof body);
    for (int i = 0; i < tombCount; ++i) {
      char id[tasks::kLinkMax];
      writeId(tombs[i].id, id);
      o.add(tombs[i].kind).add(' ').add(id).add('\n');
    }
    return io->write(kGoneFile, 0, body, o.n);
  }
};

}  // namespace caldav
