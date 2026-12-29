// Tasks' rules: a todo.txt file (one task to a line, todotxt.org), its days
// and repeats. GPL-3.0-or-later.
//
//   (A) 2026-12-28 Call the dentist +Health due:2026-12-30 t:14:00 rec:1w
//   x 2026-12-29 Buy milk +Shopping
//
// A task's list is its last +word, t: is the time and rec: how it repeats. Any
// other word stays in the task's text. rec:own is a repeat only a server knows,
// and sync: is the name of the task's twin there (see sync.h).
#pragma once

#include <stdint.h>

namespace tasks {

constexpr int kTextMax = 1024;
constexpr int kListMax = 48;
constexpr int kRepeatMax = 8;
constexpr int kLinkMax = 11;  // ten letters or digits
constexpr int kLineMax = kTextMax + 256;
constexpr int kItems = 400;
constexpr int kLists = 80;
constexpr int32_t kNoDay = -2147483647 - 1;

// ---- Text --------------------------------------------------------------------

inline int length(const char* s) {
  int n = 0;
  while (s[n] != '\0') ++n;
  return n;
}
inline bool same(const char* a, const char* b) {
  while (*a != '\0' && *a == *b) ++a, ++b;
  return *a == *b;
}
inline char lower(const char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; }
inline bool isDigit(const char c) { return c >= '0' && c <= '9'; }
inline void copyBytes(char* out, const char* s, const int n) {
  if (out < s) {
    for (int i = 0; i < n; ++i) out[i] = s[i];
  } else {
    for (int i = n; i-- > 0;) out[i] = s[i];
  }
}
// n bytes of s, cut at a whole character when they do not fit.
inline int copy(char* out, const int cap, const char* s, int n) {
  if (n > cap - 1) {
    n = cap - 1;
    while (n > 0 && (s[n] & 0xC0) == 0x80) --n;
  }
  copyBytes(out, s, n);
  out[n] = '\0';
  return n;
}
inline int copy(char* out, const int cap, const char* s) { return copy(out, cap, s, length(s)); }

struct Out {
  char* s;
  int cap;
  int n = 0;
  Out(char* to, const int size) : s(to), cap(size) { s[0] = '\0'; }
  Out& add(const char c) {
    if (n + 1 < cap) s[n++] = c;
    s[n] = '\0';
    return *this;
  }
  Out& add(const char* t) {
    while (*t != '\0') add(*t++);
    return *this;
  }
  Out& number(const int v, const int places = 1) {
    char d[12];
    int k = 0;
    for (unsigned u = static_cast<unsigned>(v < 0 ? -v : v); u > 0 || k < places; u /= 10) d[k++] = static_cast<char>('0' + u % 10);
    if (v < 0) add('-');
    while (k > 0) add(d[--k]);
    return *this;
  }
};

// ---- Days --------------------------------------------------------------------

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

inline int digits(const char* s, const int n) {
  int v = 0;
  for (int i = 0; i < n; ++i) {
    if (!isDigit(s[i])) return -1;
    v = v * 10 + (s[i] - '0');
  }
  return v;
}
// "2026-12-30", or kNoDay.
inline int32_t readDay(const char* s, const int n) {
  if (n < 10) return kNoDay;
  const int y = digits(s, 4);
  if (y < 1970 || s[4] != '-') return kNoDay;
  const int m = digits(s + 5, 2);
  if (m < 1 || m > 12 || s[7] != '-') return kNoDay;
  const int d = digits(s + 8, 2);
  if (d < 1 || d > monthDays(y, m)) return kNoDay;
  return days(y, m, d);
}
// "14:05" in minutes, or -1.
inline int readTime(const char* s, const int n) {
  if (n < 5 || s[2] != ':') return -1;
  const int h = digits(s, 2);
  const int m = digits(s + 3, 2);
  return h >= 0 && h < 24 && m >= 0 && m < 60 ? h * 60 + m : -1;
}
inline void writeDay(Out& o, const int32_t day) {
  const Date d = date(day);
  o.number(d.y, 4).add('-').number(d.m, 2).add('-').number(d.d, 2);
}
inline void writeTime(Out& o, const int minute) { o.number(minute / 60, 2).add(':').number(minute % 60, 2); }

// ---- Repeats -------------------------------------------------------------------
// "1d", "2w", "1m", "1y" and "1b" (a working day).

struct Step {
  int count = 0;  // 0: not one of these
  char unit = 0;
};
inline Step step(const char* r) {
  if (*r == '+') ++r;
  Step s;
  int n = 0;
  while (isDigit(*r) && n < 1000) n = n * 10 + (*r++ - '0');
  if (n < 1 || n > 999 || r[0] == '\0' || r[1] != '\0') return s;
  if (*r != 'd' && *r != 'w' && *r != 'm' && *r != 'y' && *r != 'b') return s;
  s.count = n;
  s.unit = *r;
  return s;
}

// The day it is next due after both its own day and today.
inline int32_t nextDay(const char* repeat, const int32_t due, const int32_t today) {
  const Step s = step(repeat);
  if (s.count == 0 || due == kNoDay) return kNoDay;
  const int32_t past = today != kNoDay && today > due ? today : due;
  if (s.unit == 'b') {
    int32_t d = due;
    int left = s.count;
    while (left > 0 || d <= past) {
      ++d;
      const int w = weekday(d);
      if (w != 0 && w != 6) --left;
    }
    while (weekday(d) == 0 || weekday(d) == 6) ++d;
    return d;
  }
  if (s.unit == 'd' || s.unit == 'w') {
    const int32_t by = s.count * (s.unit == 'w' ? 7 : 1);
    return due + ((past - due) / by + 1) * by;
  }
  const Date from = date(due);
  const int by = s.count * (s.unit == 'y' ? 12 : 1);
  for (int k = by;; k += by) {
    const int months = from.m - 1 + k;
    const int y = from.y + months / 12;
    const int m = months % 12 + 1;
    const int last = monthDays(y, m);
    const int32_t d = days(y, m, from.d < last ? from.d : last);
    if (d > past) return d;
  }
}

// "every 2 weeks"
inline void repeatWords(const char* r, char* out, const int cap) {
  Out o(out, cap);
  const Step s = step(r);
  if (same(r, "own")) o.add("in its own way");
  if (s.count == 0) return;
  const char* unit = s.unit == 'd' ? "day" : s.unit == 'w' ? "week" : s.unit == 'm' ? "month" : s.unit == 'y' ? "year" : "weekday";
  o.add("every ");
  if (s.count > 1) o.number(s.count).add(' ');
  o.add(unit);
  if (s.count > 1) o.add('s');
}

// ---- One task ---------------------------------------------------------------------

struct Task {
  bool done = false;
  char priority = 0;  // 'A' to 'Z', or 0
  int32_t doneDay = kNoDay;
  int32_t made = kNoDay;
  int32_t due = kNoDay;
  int minute = -1;
  char list[kListMax] = {};  // as in the file, with _ for spaces; "" is the inbox
  char repeat[kRepeatMax] = {};
  char link[kLinkMax] = {};
  char text[kTextMax] = {};
  void clear() {
    done = false;
    priority = 0;
    doneDay = made = due = kNoDay;
    minute = -1;
    list[0] = repeat[0] = link[0] = text[0] = '\0';
  }
};

enum Key : int { kWord, kListWord, kDue, kTime, kRepeat, kLink, kPriority };

inline bool keyed(const char* s, const int n, const char* key) {
  int i = 0;
  while (key[i] != '\0') {
    if (i >= n || s[i] != key[i]) return false;
    ++i;
  }
  return i < n;
}
inline bool isNone(const char* s, const int n) { return n == 4 && s[0] == 'n' && s[1] == 'o' && s[2] == 'n' && s[3] == 'e'; }

inline bool isLink(const char* s, const int n) {
  for (int i = 0; i < n; ++i) {
    if (!((s[i] >= 'a' && s[i] <= 'z') || (s[i] >= '2' && s[i] <= '7'))) return false;
  }
  return n == kLinkMax - 1;
}

// What a word of the line is.
inline Key kindOf(const char* s, const int n) {
  if (n > 1 && s[0] == '+' && !isDigit(s[1])) return kListWord;
  if (keyed(s, n, "due:") && (isNone(s + 4, n - 4) || (n == 14 && readDay(s + 4, 10) != kNoDay))) return kDue;
  if (keyed(s, n, "t:") && (isNone(s + 2, n - 2) || (n == 7 && readTime(s + 2, 5) >= 0))) return kTime;
  if (keyed(s, n, "rec:")) {
    char r[kRepeatMax];
    if (n - 4 < kRepeatMax) copy(r, kRepeatMax, s + 4, n - 4);
    if (isNone(s + 4, n - 4) || (n - 4 < kRepeatMax && (step(r).count > 0 || same(r, "own")))) return kRepeat;
  }
  if (keyed(s, n, "sync:") && (isNone(s + 5, n - 5) || isLink(s + 5, n - 5))) return kLink;
  if (keyed(s, n, "pri:") && (isNone(s + 4, n - 4) || (n == 5 && s[4] >= 'A' && s[4] <= 'Z'))) return kPriority;
  return kWord;
}

struct Word {
  int at;
  int n;
};
inline bool nextWord(const char* s, const int size, int& at, Word& w) {
  while (at < size && (s[at] == ' ' || s[at] == '\t')) ++at;
  if (at >= size) return false;
  w.at = at;
  while (at < size && s[at] != ' ' && s[at] != '\t') ++at;
  w.n = at - w.at;
  return true;
}

inline bool leadingDay(const char* s, const int size, int& at, int32_t& day) {
  if (size - at < 11 || s[at + 10] != ' ') return false;
  const int32_t d = readDay(s + at, 10);
  if (d == kNoDay) return false;
  day = d;
  at += 11;
  return true;
}

inline void parse(const char* s, const int size, Task& t) {
  t.clear();
  int at = 0;
  if (size > 1 && s[0] == 'x' && s[1] == ' ') {
    t.done = true;
    at = 2;
    if (leadingDay(s, size, at, t.doneDay)) leadingDay(s, size, at, t.made);
  } else {
    if (size > 3 && s[0] == '(' && s[1] >= 'A' && s[1] <= 'Z' && s[2] == ')' && s[3] == ' ') {
      t.priority = s[1];
      at = 4;
    }
    leadingDay(s, size, at, t.made);
  }
  // The last word of each kind counts; the ones before it are the task's own.
  int last[kPriority + 1];
  for (int& l : last) l = -1;
  const int start = at;
  Word w{};
  while (nextWord(s, size, at, w)) last[kindOf(s + w.at, w.n)] = w.at;
  Out o(t.text, kTextMax);
  at = start;
  while (nextWord(s, size, at, w)) {
    const Key k = kindOf(s + w.at, w.n);
    if (k == kWord || w.at != last[k] || (k == kPriority && !t.done)) {
      if (o.n > 0) o.add(' ');
      if (o.n + w.n < kTextMax) {
        for (int i = 0; i < w.n; ++i) o.add(s[w.at + i]);
      }
      continue;
    }
    const char* v = s + w.at;
    if (k == kListWord) {
      copy(t.list, kListMax, v + 1, w.n - 1);
      if (same(t.list, "Inbox")) t.list[0] = '\0';
    } else if (k == kDue) {
      t.due = readDay(v + 4, w.n - 4);
    } else if (k == kTime) {
      t.minute = readTime(v + 2, w.n - 2);
    } else if (k == kRepeat) {
      if (!isNone(v + 4, w.n - 4)) copy(t.repeat, kRepeatMax, v + 4, w.n - 4);
    } else if (k == kLink) {
      if (!isNone(v + 5, w.n - 5)) copy(t.link, kLinkMax, v + 5, w.n - 5);
    } else if (w.n == 5) {
      t.priority = v[4];
    }
  }
  if (t.due == kNoDay) t.minute = -1;
}

// The task as a line, without the newline. What its text says that could be
// taken for something else is answered by a word after it.
inline int write(const Task& t, char* out, const int cap) {
  bool has[kPriority + 1] = {};
  int at = 0;
  Word w{};
  const int size = length(t.text);
  while (nextWord(t.text, size, at, w)) has[kindOf(t.text + w.at, w.n)] = true;
  int32_t none = kNoDay;
  at = 0;
  const bool ownDay = leadingDay(t.text, size, at, none);
  const bool ownMark = (size > 1 && t.text[0] == 'x' && t.text[1] == ' ') ||
                       (size > 3 && t.text[0] == '(' && t.text[2] == ')' && t.text[3] == ' ');
  const int32_t made = t.made == kNoDay && (ownDay || (ownMark && !t.done)) ? 0 : t.made;
  Out o(out, cap);
  if (t.done) {
    o.add("x ");
    if (t.doneDay != kNoDay || made != kNoDay) {
      writeDay(o, t.doneDay != kNoDay ? t.doneDay : 0);
      o.add(' ');
    }
  } else if (t.priority != 0) {
    o.add('(').add(t.priority).add(") ");
  }
  if (made != kNoDay) {
    writeDay(o, made);
    o.add(' ');
  }
  o.add(t.text);
  if (t.list[0] != '\0') {
    o.add(" +").add(t.list);
  } else if (has[kListWord]) {
    o.add(" +Inbox");
  }
  if (t.due != kNoDay) {
    o.add(" due:");
    writeDay(o, t.due);
  } else if (has[kDue]) {
    o.add(" due:none");
  }
  if (t.due != kNoDay && t.minute >= 0) {
    o.add(" t:");
    writeTime(o, t.minute);
  } else if (has[kTime]) {
    o.add(" t:none");
  }
  if (t.repeat[0] != '\0') {
    o.add(" rec:").add(t.repeat);
  } else if (has[kRepeat]) {
    o.add(" rec:none");
  }
  if (t.link[0] != '\0') {
    o.add(" sync:").add(t.link);
  } else if (has[kLink]) {
    o.add(" sync:none");
  }
  if (t.done && t.priority != 0) {
    o.add(" pri:").add(t.priority);
  } else if (t.done && has[kPriority]) {
    o.add(" pri:none");
  }
  return o.n;
}

// A list's name as one word: "Home & Garden" is Home_&_Garden.
inline bool listWord(const char* name, char* out) {
  while (*name == ' ' || *name == '+') ++name;
  Out o(out, kListMax);
  for (; *name != '\0'; ++name) {
    if ((*name & 0xC0) != 0x80 && o.n > kListMax - 5) break;
    o.add(static_cast<uint8_t>(*name) <= ' ' ? '_' : *name);
  }
  while (o.n > 0 && out[o.n - 1] == '_') out[--o.n] = '\0';
  if (o.n > 0 && isDigit(out[0])) {  // "+1" is not a list
    copyBytes(out + 1, out, o.n + 1);
    out[0] = '_';
  }
  return o.n > 0;
}
inline void listName(const char* word, char* out, const int cap) {
  if (word[0] == '_' && isDigit(word[1])) ++word;
  Out o(out, cap);
  for (; *word != '\0'; ++word) o.add(*word == '_' ? ' ' : *word);
}
// Text from a keyboard as one line of words.
inline int oneLine(const char* s, char* out, const int cap) {
  Out o(out, cap);
  bool gap = false;
  for (; *s != '\0'; ++s) {
    if (static_cast<uint8_t>(*s) <= ' ') {
      gap = o.n > 0;
      continue;
    }
    if (gap) o.add(' ');
    gap = false;
    o.add(*s);
  }
  // A character cut in half at the end goes.
  int k = o.n;
  if (*s == '\0' && o.n == cap - 1) {
    while (k > 0 && (out[k - 1] & 0xC0) == 0x80) --k;
    if (k > 0 && static_cast<uint8_t>(out[k - 1]) >= 0xC0) out[k - 1] = '\0', o.n = k - 1;
  }
  return o.n;
}

// ---- The file -----------------------------------------------------------------------

struct Item {
  int32_t at;
  int32_t due;
  int16_t size;
  int16_t minute;
  uint8_t list;  // of File::lists; 0 is the inbox
  char priority;
  bool done;
};

// The whole file in memory, and where each task is in it. Changing a task
// moves the text behind it and never the order of the others.
struct File {
  char* s = nullptr;
  int cap = 0;
  int size = 0;
  int count = 0;
  int listCount = 0;
  bool more = false;  // the file has more tasks or lists than fit
  char line[kLineMax + 64];
  Item items[kItems];
  char lists[kLists][kListMax];

  int listAt(const char* word, const bool add) {
    for (int i = 0; i < listCount; ++i) {
      if (same(lists[i], word)) return i;
    }
    if (!add || listCount >= kLists) return -1;
    copy(lists[listCount], kListMax, word);
    return listCount++;
  }

  void describe(Item& it, const Task& t) {
    it.due = t.due;
    it.minute = static_cast<int16_t>(t.minute);
    int l = listAt(t.list, true);
    if (l < 0) {
      more = true;
      l = 0;
    }
    it.list = static_cast<uint8_t>(l);
    it.priority = t.priority;
    it.done = t.done;
  }

  void index(Task& work) {
    count = 0;
    listCount = 0;
    more = false;
    listAt("", true);
    for (int at = 0; at < size;) {
      int end = at;
      while (end < size && s[end] != '\n') ++end;
      int stop = end;
      while (stop > at && (s[stop - 1] == '\r' || s[stop - 1] == ' ')) --stop;
      if (stop > at) {
        if (count >= kItems || stop - at >= kLineMax) {
          more = true;
        } else {
          Item& it = items[count++];
          it.at = at;
          it.size = static_cast<int16_t>(stop - at);
          parse(s + at, stop - at, work);
          describe(it, work);
        }
      }
      at = end + 1;
    }
  }

  void read(const int i, Task& t) const { parse(s + items[i].at, items[i].size, t); }

  // Puts n bytes where `was` bytes are.
  bool splice(const int at, const int was, const char* with, const int n) {
    if (size - was + n > cap) return false;
    copyBytes(s + at + n, s + at + was, size - at - was);
    copyBytes(s + at, with, n);
    size += n - was;
    for (int i = 0; i < count; ++i) {
      if (items[i].at > at) items[i].at += n - was;
    }
    return true;
  }

  bool put(const int i, const Task& t) {
    const int n = write(t, line, sizeof line);
    if (n >= kLineMax || !splice(items[i].at, items[i].size, line, n)) return false;
    items[i].size = static_cast<int16_t>(n);
    describe(items[i], t);
    return true;
  }

  // At the end. Answers its place, or -1 when there is no room.
  int append(const Task& t) {
    const int n = write(t, line, sizeof line);
    const bool newline = size > 0 && s[size - 1] != '\n';
    if (count >= kItems || n >= kLineMax || size + n + 2 > cap) return -1;
    if (newline) s[size++] = '\n';
    Item& it = items[count];
    it.at = size;
    it.size = static_cast<int16_t>(n);
    copyBytes(s + size, line, n);
    size += n;
    s[size++] = '\n';
    describe(it, t);
    return count++;
  }

  void remove(const int i) {
    int end = items[i].at + items[i].size;
    while (end < size && s[end] != '\n') ++end;
    if (end < size) ++end;
    const int at = items[i].at;
    splice(at, end - at, "", 0);
    for (int k = i; k + 1 < count; ++k) items[k] = items[k + 1];
    --count;
  }
};

// Whether a goes before b: by day and time, then by priority, then as written.
inline bool before(const File& f, const int a, const int b) {
  const Item& x = f.items[a];
  const Item& y = f.items[b];
  if ((x.due == kNoDay) != (y.due == kNoDay)) return y.due == kNoDay;
  if (x.due != y.due) return x.due < y.due;
  if (x.minute != y.minute) return x.minute >= 0 && (y.minute < 0 || x.minute < y.minute);
  const int p = x.priority != 0 ? x.priority : 127;
  const int q = y.priority != 0 ? y.priority : 127;
  return p != q ? p < q : a < b;
}

// Ticks or unticks task i. A repeating one leaves its next time
// behind it; answers that one's place, or -1.
inline int toggle(File& f, const int i, const int32_t today, Task& t) {
  f.read(i, t);
  t.done = !t.done;
  t.doneDay = t.done ? today : kNoDay;
  if (!f.put(i, t)) return -1;
  if (!t.done || t.repeat[0] == '\0') return -1;
  const int32_t next = nextDay(t.repeat, t.due, today);
  if (next == kNoDay) return -1;
  t.done = false;
  t.doneDay = kNoDay;
  t.due = next;
  const int to = f.append(t);
  if (to >= 0) {
    // The ticked one is history: it does not repeat again when unticked, and
    // the next one is what the server has.
    f.read(i, t);
    t.repeat[0] = t.link[0] = '\0';
    f.put(i, t);
  }
  return to;
}

inline void dayWords(const int32_t day, const int32_t today, char* out, const int cap) {
  static constexpr const char* kDays[] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
  static constexpr const char* kMonths[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
  Out o(out, cap);
  if (day == kNoDay) return;
  if (today != kNoDay && day >= today - 1 && day <= today + 6) {
    o.add(day == today ? "Today" : day == today + 1 ? "Tomorrow" : day == today - 1 ? "Yesterday" : kDays[weekday(day)]);
    return;
  }
  const Date d = date(day);
  o.number(d.d).add(' ').add(kMonths[d.m - 1]);
  if (today == kNoDay || date(today).y != d.y) o.add(' ').number(d.y);
}

}  // namespace tasks
