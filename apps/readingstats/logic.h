// Reading Stats rules for CrossDeck: what the reader's session log adds up to.
// The day, streak and finished-book rules are CrossRetro's; the log is
// CrossPoint's own (/.crosspoint/reading_sessions.jsonl, one JSON object per
// line), so there is nothing to record here. GPL-3.0-or-later.
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace stats {

// --- Days ----------------------------------------------------------------------
// A day is a count of days since 1970-01-01 in local time (Howard Hinnant's
// civil-from-days). 0 = Sunday, so a week runs Sunday to Saturday.

constexpr uint32_t kSecondsPerDay = 86400;

inline int32_t daysFromCivil(int year, const int month, const int day) {
  year -= month <= 2 ? 1 : 0;
  const int era = (year >= 0 ? year : year - 399) / 400;
  const unsigned yoe = static_cast<unsigned>(year - era * 400);
  const unsigned mp = static_cast<unsigned>(month + (month > 2 ? -3 : 9));
  const unsigned doy = (153 * mp + 2) / 5 + static_cast<unsigned>(day) - 1;
  const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + static_cast<int32_t>(doe) - 719468;
}

inline void civilFromDays(int32_t days, int& year, int& month, int& day) {
  days += 719468;
  const int32_t era = (days >= 0 ? days : days - 146096) / 146097;
  const unsigned doe = static_cast<unsigned>(days - era * 146097);
  const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  const unsigned mp = (5 * doy + 2) / 153;
  day = static_cast<int>(doy - (153 * mp + 2) / 5 + 1);
  month = static_cast<int>(mp < 10 ? mp + 3 : mp - 9);
  year = static_cast<int>(yoe) + era * 400 + (month <= 2 ? 1 : 0);
}

inline int weekday(const int32_t days) {
  const int32_t w = (days + 4) % 7;
  return static_cast<int>(w < 0 ? w + 7 : w);
}

inline int yearOf(const int32_t days) {
  int y = 0, m = 0, d = 0;
  civilFromDays(days, y, m, d);
  return y;
}

// --- One line of the log ---------------------------------------------------------

constexpr int kTitleCapacity = 128;
constexpr int kFinishedBp = 9900;  // 99%: the last page of most books, whose end is not always 100%

struct Session {
  int32_t day = 0;       // the local day it started on, in the zone it was read in
  uint32_t seconds = 0;  // reading seconds
  uint32_t book = 0;     // which book: a hash of its path, or of its document id
  bool finished = false; // read to the end, from before it
  char title[kTitleCapacity + 1] = {};
};

namespace detail {

struct Text {
  const char* at = nullptr;
  size_t n = 0;
};

inline bool is(const Text& t, const char* word) {
  size_t i = 0;
  for (; i < t.n; ++i) {
    if (word[i] == '\0' || word[i] != t.at[i]) return false;
  }
  return word[i] == '\0';
}

inline uint32_t hash(const Text& t) {
  uint32_t h = 2166136261U;
  for (size_t i = 0; i < t.n; ++i) h = (h ^ static_cast<uint8_t>(t.at[i])) * 16777619U;
  return h;
}

inline void skipSpace(const char*& p, const char* end) {
  while (p < end && (*p == ' ' || *p == '\t' || *p == '\r')) ++p;
}

// A string's bytes between its quotes, escapes left in. p is on the quote.
inline bool string(const char*& p, const char* end, Text& out) {
  if (p >= end || *p != '"') return false;
  out.at = ++p;
  while (p < end && *p != '"') {
    if (*p == '\\' && ++p >= end) return false;
    ++p;
  }
  if (p >= end) return false;
  out.n = static_cast<size_t>(p - out.at);
  ++p;
  return true;
}

inline int hexDigit(const char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

// The title as it is drawn: escapes undone, control characters and runs of
// space folded to one space, cut between letters when it is too long.
inline void copyTitle(char* out, const Text& t) {
  int n = 0;
  bool space = false;
  for (size_t i = 0; i < t.n;) {
    char bytes[4];
    int count = 0;
    uint8_t c = static_cast<uint8_t>(t.at[i]);
    if (c == '\\' && i + 1 < t.n) {
      const char e = t.at[i + 1];
      i += 2;
      if (e == 'u') {
        uint32_t code = 0;
        for (int k = 0; k < 4; ++k, ++i) {
          const int h = i < t.n ? hexDigit(t.at[i]) : -1;
          if (h < 0) break;
          code = code * 16 + static_cast<uint32_t>(h);
        }
        if (code >= 0xD800 && code < 0xE000) code = '?';  // half of a pair
        if (code < 0x80) {
          bytes[count++] = code < 0x20 ? ' ' : static_cast<char>(code);
        } else if (code < 0x800) {
          bytes[count++] = static_cast<char>(0xC0 | (code >> 6));
          bytes[count++] = static_cast<char>(0x80 | (code & 63));
        } else {
          bytes[count++] = static_cast<char>(0xE0 | (code >> 12));
          bytes[count++] = static_cast<char>(0x80 | ((code >> 6) & 63));
          bytes[count++] = static_cast<char>(0x80 | (code & 63));
        }
      } else {
        bytes[count++] = e == 'n' || e == 't' || e == 'r' || e == 'b' || e == 'f' ? ' ' : e;
      }
    } else {
      const int want = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 0;
      ++i;
      if (want == 0) continue;  // a stray byte
      bytes[count++] = c < 0x20 || c == 0x7F ? ' ' : static_cast<char>(c);
      while (count < want && i < t.n && (static_cast<uint8_t>(t.at[i]) & 0xC0) == 0x80) bytes[count++] = t.at[i++];
      if (count != want) continue;
    }
    if (count == 1 && bytes[0] == ' ') {
      space = n > 0;
      continue;
    }
    if (n + count + (space ? 1 : 0) > kTitleCapacity) break;
    if (space) out[n++] = ' ';
    space = false;
    for (int k = 0; k < count; ++k) out[n++] = bytes[k];
  }
  out[n] = '\0';
}

// The file's name without its folder and extension, for a book with no title.
inline Text fileName(Text path) {
  size_t from = 0;
  size_t dot = path.n;
  for (size_t i = 0; i < path.n; ++i) {
    if (path.at[i] == '/') {
      from = i + 1;
      dot = path.n;
    } else if (path.at[i] == '.' && i > from) {
      dot = i;
    }
  }
  return Text{path.at + from, dot - from};
}

}  // namespace detail

// False for anything that is not a session the reader counted.
inline bool parseLine(const char* p, const size_t length, Session& out) {
  const char* end = p + length;
  out = Session();
  detail::Text doc, path, title;
  uint32_t start = 0, seconds = 0;
  int32_t zone = 0, from = 0, to = 0;
  detail::skipSpace(p, end);
  if (p >= end || *p != '{') return false;
  ++p;
  for (;;) {
    detail::skipSpace(p, end);
    detail::Text key;
    if (!detail::string(p, end, key)) return false;
    detail::skipSpace(p, end);
    if (p >= end || *p != ':') return false;
    ++p;
    detail::skipSpace(p, end);
    if (p < end && *p == '"') {
      detail::Text value;
      if (!detail::string(p, end, value)) return false;
      if (detail::is(key, "doc")) doc = value;
      if (detail::is(key, "path")) path = value;
      if (detail::is(key, "title")) title = value;
    } else {
      const bool negative = p < end && *p == '-';
      if (negative) ++p;
      uint32_t value = 0;
      bool digits = false;
      for (; p < end && *p >= '0' && *p <= '9'; ++p, digits = true) {
        const uint32_t d = static_cast<uint32_t>(*p - '0');
        if (value > (0xFFFFFFFFU - d) / 10U) return false;
        value = value * 10U + d;
      }
      if (!digits) {  // null, true or false: nothing here uses one
        if (p >= end || *p < 'a' || *p > 'z') return false;
        while (p < end && *p >= 'a' && *p <= 'z') ++p;
      }
      const int32_t number = value > 0x7FFFFFFFU ? 0 : negative ? -static_cast<int32_t>(value) : static_cast<int32_t>(value);
      if (detail::is(key, "start") && !negative) start = value;
      if (detail::is(key, "secs") && !negative) seconds = value;
      if (detail::is(key, "tz")) zone = number;
      if (detail::is(key, "from")) from = number;
      if (detail::is(key, "to")) to = number;
    }
    detail::skipSpace(p, end);
    if (p >= end) return false;
    if (*p == '}') break;
    if (*p != ',') return false;
    ++p;
  }
  if (start < kSecondsPerDay || seconds == 0 || zone < -720 || zone > 840) return false;
  out.day = static_cast<int32_t>((start + static_cast<uint32_t>(zone * 60)) / kSecondsPerDay);
  out.seconds = seconds;
  out.book = detail::hash(path.n > 0 ? path : doc);
  out.finished = to >= kFinishedBp && from < to;
  detail::copyTitle(out.title, title);
  if (out.title[0] == '\0') detail::copyTitle(out.title, detail::fileName(path));
  return true;
}

// --- What it adds up to ------------------------------------------------------------

constexpr int kChartDays = 14;
// A day counts toward the streak once it holds a whole minute, the least the
// chart shows.
constexpr uint32_t kCountedSeconds = 60;
constexpr int kStreakWindow = 1000;
constexpr int kMaxBooks = 150;

struct Book {
  int32_t day = 0;
  uint32_t book = 0;
  char title[kTitleCapacity + 1] = {};
};

struct Tally {
  int32_t today = 0;
  uint32_t totalSeconds = 0;
  uint32_t sessions = 0;
  uint32_t seconds[kStreakWindow] = {};  // [0] is today
  Book books[kMaxBooks];                 // this year's, oldest first
  int bookCount = 0;

  // The log is in the order it was read, so the first time a book's end shows
  // up this year is the day it was finished.
  void add(const Session& s) {
    totalSeconds = totalSeconds + s.seconds < totalSeconds ? 0xFFFFFFFFU : totalSeconds + s.seconds;
    ++sessions;
    const int32_t ago = today - s.day;
    if (ago < 0) return;
    if (ago < kStreakWindow) {
      const uint32_t sum = seconds[ago] + (s.seconds < kSecondsPerDay ? s.seconds : kSecondsPerDay);
      seconds[ago] = sum < kSecondsPerDay ? sum : kSecondsPerDay;
    }
    if (!s.finished || yearOf(s.day) != yearOf(today)) return;
    for (int i = 0; i < bookCount; ++i) {
      if (books[i].book == s.book) return;
    }
    if (bookCount == kMaxBooks) {  // keep the newest
      for (int i = 1; i < kMaxBooks; ++i) books[i - 1] = books[i];
      --bookCount;
    }
    // A change of time zone can put a day before the one above it.
    int at = bookCount++;
    for (; at > 0 && books[at - 1].day > s.day; --at) books[at] = books[at - 1];
    books[at].day = s.day;
    books[at].book = s.book;
    for (int i = 0; i <= kTitleCapacity; ++i) books[at].title[i] = s.title[i];
  }

  uint32_t secondsOn(const int32_t day) const {
    const int32_t ago = today - day;
    return ago < 0 || ago >= kStreakWindow ? 0 : seconds[ago];
  }
  // Sunday through today.
  uint32_t weekSeconds() const {
    uint32_t total = 0;
    for (int32_t day = today - weekday(today); day <= today; ++day) total += secondsOn(day);
    return total;
  }
  // Days in a row ending today, or yesterday while today has not been read
  // yet: a streak is not broken until the day is over.
  int streak() const {
    int ago = seconds[0] >= kCountedSeconds ? 0 : 1;
    int run = 0;
    for (; ago < kStreakWindow && seconds[ago] >= kCountedSeconds; ++ago) ++run;
    return run;
  }
  // The i-th book finished this year, newest first.
  const Book& newest(const int i) const { return books[bookCount - 1 - i]; }
};

// Cuts the log into lines as it is read in pieces. A line too long to be one
// of the reader's is skipped, and so is one with no end yet, as the reader
// itself does.
struct Lines {
  char line[640] = {};
  size_t n = 0;
  bool overlong = false;

  void add(const char* data, const size_t length, Tally& tally) {
    for (size_t i = 0; i < length; ++i) {
      if (data[i] != '\n') {
        if (n < sizeof line) {
          line[n++] = data[i];
        } else {
          overlong = true;
        }
        continue;
      }
      Session s;
      if (!overlong && parseLine(line, n, s)) tally.add(s);
      n = 0;
      overlong = false;
    }
  }
};

}  // namespace stats
