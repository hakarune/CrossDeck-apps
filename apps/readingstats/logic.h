// Reading Stats rules for CrossDeck: what the reader's session log adds up to.
// The day, streak and finished-book rules are CrossRetro's; the log is
// CrossPoint's own (common/readinglog.h), so there is nothing to record here.
// GPL-3.0-or-later.
#pragma once

#include "readinglog.h"

namespace stats {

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
