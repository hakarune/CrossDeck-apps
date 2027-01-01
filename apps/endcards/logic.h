// End Cards rules for CrossDeck: which book was finished, what the reader's log
// knows about it, and its highlights. GPL-3.0-or-later.
#pragma once

#include "readinglog.h"

namespace cards {

inline bool starts(const char* s, const char* with) {
  while (*with != '\0') {
    if (*s++ != *with++) return false;
  }
  return true;
}

inline size_t length(const char* s) {
  size_t n = 0;
  while (s[n] != '\0') ++n;
  return n;
}

// The string member `key` of a line of JSON, as it is written there (escapes
// left in). Keys are looked for with their quotes and colon, so a title that
// only mentions one is no match.
inline bool member(const char* line, const size_t n, const char* key, stats::detail::Text& out) {
  const size_t k = length(key);
  for (size_t i = 0; i + k + 4 < n; ++i) {
    if (line[i] == '\\') {
      ++i;
      continue;
    }
    if (line[i] != '"' || line[i + k + 1] != '"') continue;
    bool same = true;
    for (size_t j = 0; j < k && same; ++j) same = line[i + 1 + j] == key[j];
    size_t at = i + k + 2;
    while (at < n && line[at] == ' ') ++at;
    if (!same || at >= n || line[at] != ':') continue;
    ++at;
    while (at < n && line[at] == ' ') ++at;
    const char* p = line + at;
    return stats::detail::string(p, line + n, out);
  }
  return false;
}

inline uint32_t number(const char* line, const size_t n, const char* key) {
  const size_t k = length(key);
  for (size_t i = 0; i + k + 3 < n; ++i) {
    if (line[i] != '"' || line[i + k + 1] != '"' || line[i + k + 2] != ':') continue;
    bool same = true;
    for (size_t j = 0; j < k && same; ++j) same = line[i + 1 + j] == key[j];
    if (!same) continue;
    uint32_t v = 0;
    for (i += k + 3; i < n && line[i] >= '0' && line[i] <= '9'; ++i) v = v * 10U + static_cast<uint32_t>(line[i] - '0');
    return v;
  }
  return 0;
}

// Cuts a file into lines as it is read in pieces. A line longer than there is
// room for is given cut short, marked as such.
template <size_t N>
struct Lines {
  char line[N + 1] = {};
  size_t n = 0;
  bool cut = false;

  template <typename Each>
  void add(const char* data, const size_t size, Each&& each) {
    for (size_t i = 0; i < size; ++i) {
      if (data[i] != '\n') {
        if (n < N) {
          line[n++] = data[i];
        } else {
          cut = true;
        }
        continue;
      }
      if (n > 0 && line[n - 1] == '\r') --n;
      line[n] = '\0';
      each(line, n, cut);
      n = 0;
      cut = false;
    }
  }
};

// --- What the log knows ------------------------------------------------------------

constexpr int kRows = 12;    // the library card's most
constexpr int kBooks = 200;  // finished in a year and told apart
constexpr uint32_t kFromStartBp = 500;  // opened within the first 5%: read from its beginning

struct Row {
  int32_t day = 0;
  uint32_t book = 0;
  char title[stats::kTitleCapacity + 1] = {};
};

struct Record {
  uint32_t book = 0;  // the book it is about
  int32_t today = 0;

  char title[stats::kTitleCapacity + 1] = {};
  uint32_t seconds = 0;
  int32_t firstDay = 0;
  int32_t lastDay = 0;
  bool seen = false;
  bool fromStart = false;

  uint32_t done[kBooks] = {};
  int count = 0;   // finished this year
  int number = 0;  // which of them this book is, from 1; 0 when it is not
  Row rows[kRows];  // the last of them, oldest first
  int rowCount = 0;

  void add(const char* line, const size_t n) {
    stats::Session s;
    if (!stats::parseLine(line, n, s)) return;
    if (s.book == book) {
      if (!seen) {
        seen = true;
        firstDay = s.day;
        fromStart = number_(line, n) <= kFromStartBp;
      }
      lastDay = s.day;
      seconds += s.seconds;
      for (size_t i = 0; i < sizeof title; ++i) title[i] = s.title[i];
    }
    if (s.finished && stats::yearOf(s.day) == stats::yearOf(today) && s.day <= today) finish(s.day, s.book, s.title);
  }

  // The book itself, when the log has not counted its end: one with no clock at
  // the time, or one a page short.
  void finishNow(const char* name) {
    if (today > 0) finish(today, book, name);
  }

  int days() const { return static_cast<int>(lastDay - firstDay) + 1; }

 private:
  static uint32_t number_(const char* line, const size_t n) { return cards::number(line, n, "from"); }

  void finish(const int32_t day, const uint32_t id, const char* name) {
    for (int i = 0; i < count && i < kBooks; ++i) {
      if (done[i] == id) return;
    }
    if (count < kBooks) done[count] = id;
    ++count;
    if (id == book) number = count;
    if (rowCount == kRows) {
      for (int i = 1; i < kRows; ++i) rows[i - 1] = rows[i];
      --rowCount;
    }
    Row& row = rows[rowCount++];
    row.day = day;
    row.book = id;
    size_t i = 0;
    for (; i < sizeof row.title - 1 && name[i] != '\0'; ++i) row.title[i] = name[i];
    row.title[i] = '\0';
  }
};

// --- Highlights --------------------------------------------------------------------
// "/My Clippings.txt", as a Kindle writes it: "Title (Author)", "- Your Highlight
// on Page 12 | ...", the text, and a line of equals signs.

constexpr size_t kQuote = 420;  // longer ones do not fit a card
constexpr size_t kShortest = 12;
constexpr size_t kTitleCompared = 60;

struct Quotes {
  const char* title = "";
  int want = -1;  // which to keep, from 0; -1 counts only
  int count = 0;
  char text[kQuote + 1] = {};
  char author[96] = {};

  void add(const char* line, const size_t n, const bool cut) {
    if (starts(line, "==========")) {
      if (ours && highlight && !tooLong && n_ >= kShortest) {
        if (count == want) {
          for (size_t i = 0; i < n_; ++i) text[i] = entry[i];
          text[n_] = '\0';
        }
        ++count;
      }
      at = 0;
      return;
    }
    if (at == 0) {
      if (n == 0) return;  // between two
      ours = header(line, n);
      highlight = false;
      tooLong = false;
      n_ = 0;
    } else if (at == 1) {
      highlight = starts(line, "- Your Highlight");
    } else if (n > 0) {
      if (cut || n_ + n + 1 > kQuote) {
        tooLong = true;
      } else {
        if (n_ > 0) entry[n_++] = ' ';
        for (size_t i = 0; i < n; ++i) entry[n_++] = line[i];
      }
    }
    ++at;
  }

 private:
  bool header(const char* line, const size_t n) {
    size_t i = 0;
    for (; title[i] != '\0' && i < kTitleCompared; ++i) {
      if (line[i] != title[i]) return false;
    }
    if (i == 0 || (i < kTitleCompared && !starts(line + i, " ("))) return false;
    if (author[0] == '\0' && n > 2 && line[n - 1] == ')') {
      size_t from = n - 1;
      for (int depth = 1; from > i && depth > 0;) {
        --from;
        if (line[from] == ')') ++depth;
        if (line[from] == '(') --depth;
      }
      size_t k = 0;
      for (++from; from < n - 1 && k < sizeof author - 1; ++from) author[k++] = line[from];
      if (k == sizeof author - 1) k = 0;  // no author is that long
      author[k] = '\0';
    }
    return true;
  }

  char entry[kQuote + 1] = {};
  size_t n_ = 0;
  int at = 0;  // the line of the entry
  bool ours = false;
  bool highlight = false;
  bool tooLong = false;
};

// --- Which card --------------------------------------------------------------------

enum Kind { Certificate, Highlight, Library, Newspaper, Kinds, Surprise = Kinds };

// A card for a random number; a highlight only for a book that has one.
inline int surprise(const uint32_t random, const bool quotes) {
  const int k = static_cast<int>(random % (quotes ? Kinds : Kinds - 1));
  return !quotes && k >= Highlight ? k + 1 : k;
}

}  // namespace cards
