// Pomodoro rules for CrossDeck: CrossRetro's PomodoroCore, and a session that
// is still there after the reader has slept. GPL-3.0-or-later.
#pragma once

#include "PomodoroCore.h"

namespace pomodoro {

// What the app keeps on the card. A session is stored by the time of day it
// ends, so the clock runs on while the reader sleeps.
struct Saved {
  uint32_t magic = 0;
  uint32_t selected = DEFAULT_SECONDS;
  uint32_t total = 0;  // the session's length in seconds, 0 for no session
  uint32_t left = 0;   // seconds left when it was saved
  uint32_t endsAt = 0; // Unix time it ends, 0 while paused or with no clock
};

constexpr uint32_t SAVED_MAGIC = 0x314D4F50U;  // "POM1"

enum class Resume : uint8_t { None, Paused, Running, Over };

inline bool plausible(const Saved& s) {
  return s.magic == SAVED_MAGIC && s.selected >= 1U && s.selected <= MAX_SECONDS && s.total <= MAX_SECONDS &&
         s.left <= s.total;
}

// What a saved session has become at `now` (Unix time, 0 when the reader has
// no clock). `left` is what remains of it.
inline Resume resumeSession(const Saved& s, const uint32_t now, uint32_t& left) {
  left = 0;
  if (!plausible(s) || s.total == 0U) return Resume::None;
  left = s.left;
  if (s.endsAt == 0U || now == 0U) return s.left == 0U ? Resume::None : Resume::Paused;
  if (now >= s.endsAt) {
    left = 0;
    return Resume::Over;
  }
  // A clock set back while the reader slept never makes a session longer.
  left = s.endsAt - now;
  if (left > s.left) left = s.left;
  return Resume::Running;
}

}  // namespace pomodoro
