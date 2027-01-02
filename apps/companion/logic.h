// What Companion makes of the reading log: minutes a day, the streak and the
// mood. The mood's steps follow CrossPoint Reader Companion (MIT, see
// THIRD-PARTY-NOTICES.md). GPL-3.0-or-later.
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "readinglog.h"

namespace companion {

enum Mood { Thriving = 0, Content, Peckish, Neglected, Milestone };

constexpr uint32_t kReadSeconds = 120;  // a day with this much reading counts
constexpr int kNeglectedDays = 3;       // without a day that counts
constexpr int kGoals[] = {10, 15, 25, 45, 60, 90};  // minutes a day
constexpr int kGoalCount = static_cast<int>(sizeof kGoals / sizeof kGoals[0]);
constexpr int kDefaultGoal = 2;

// The seconds read on each of the last days, whatever order the log has them in.
class Days {
 public:
  static constexpr int kDays = 3660;

  void start(const int32_t today) {
    today_ = today;
    for (uint16_t& s : seconds_) s = 0;
  }

  void add(const int32_t day, const uint32_t seconds) {
    const int32_t back = today_ - day;
    if (back < 0 || back >= kDays) return;
    const uint32_t sum = seconds_[back] + (seconds < 0xFFFF ? seconds : 0xFFFF);
    seconds_[back] = static_cast<uint16_t>(sum < 0xFFFF ? sum : 0xFFFF);
  }

  int minutes(const int back = 0) const { return seconds_[back] / 60; }
  bool counts(const int back) const { return back < kDays && seconds_[back] >= kReadSeconds; }

  // Days in a row up to today, or to yesterday while today has not counted yet.
  int streak() const {
    int n = 0;
    for (int i = counts(0) ? 0 : 1; counts(i); ++i) ++n;
    return n;
  }

  int best() const {
    int most = 0, n = 0;
    for (int i = 0; i < kDays; ++i) {
      n = counts(i) ? n + 1 : 0;
      if (n > most) most = n;
    }
    return most;
  }

  // Days since the last one that counted, or -1 when there has been none.
  int since() const {
    for (int i = 0; i < kDays; ++i) {
      if (counts(i)) return i;
    }
    return -1;
  }

 private:
  int32_t today_ = 0;
  uint16_t seconds_[kDays] = {};
};

// Without a clock the days cannot be told apart, and a new companion has
// nothing to be sad about: both are content.
inline Mood moodOf(const Days& days, const bool clock, const int goalMinutes) {
  if (!clock) return Content;
  if (days.minutes() >= goalMinutes) return Thriving;
  const int since = days.since();
  if (since <= 1) return Content;
  return since < kNeglectedDays ? Peckish : Neglected;
}

// A streak longer than any before it, and not the first day ever.
inline bool isMilestone(const Days& days, const int bestSeen) {
  const int best = days.best();
  return bestSeen > 1 && best > bestSeen && days.streak() == best && days.counts(0);
}

// A picture `scale` times as large in `out`, one bit a dot, its greys as dots
// at the screen's own size. Returns the bytes in a row.
inline int enlarge(const uint8_t* cells, const int w, const int h, const int scale, uint8_t* out) {
  const int from = (w * 2 + 7) / 8;
  const int to = (w * scale + 7) / 8;
  for (int i = 0; i < to * h * scale; ++i) out[i] = 0;
  for (int y = 0; y < h * scale; ++y) {
    const uint8_t* row = cells + y / scale * from;
    for (int x = 0; x < w * scale; ++x) {
      const int cx = x / scale;
      const int cell = row[cx / 4] >> (6 - cx % 4 * 2) & 3;
      const bool ink = cell == 1 || (cell == 2 && ((x + y) & 1) == 0) || (cell == 3 && (x & 1) == 0 && (y & 1) == 0);
      if (ink) out[y * to + x / 8] = static_cast<uint8_t>(out[y * to + x / 8] | 0x80 >> (x & 7));
    }
  }
  return to;
}

}  // namespace companion
