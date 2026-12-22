// Flashcards' rules: rows of a CSV or tab file, and FSRS-5, the schedule Anki
// uses, with Anki's learning steps. The schedule is CrossRetro's
// (src/apps_local/study). GPL-3.0-or-later.
#pragma once

#include <stdint.h>

#include "html.h"

namespace flash {

// ---- Numbers -------------------------------------------------------------------
// The runtime has no mathematics library, and this is all that is needed.

inline double exponential(const double x) {
  const double ln2 = 0.693147180559945309;
  if (x < -700) return 0;
  const int k = static_cast<int>(x / ln2 + (x < 0 ? -0.5 : 0.5));
  const double r = x - k * ln2;
  double term = 1;
  double sum = 1;
  for (int i = 1; i < 14; ++i) {
    term *= r / i;
    sum += term;
  }
  double two = k < 0 ? 0.5 : 2;
  for (int n = k < 0 ? -k : k; n > 0; n >>= 1) {
    if ((n & 1) != 0) sum *= two;
    two *= two;
  }
  return sum;
}
// For x above 0.
inline double logarithm(double x) {
  const double ln2 = 0.693147180559945309;
  int k = 0;
  while (x > 1.5) {
    x /= 2;
    ++k;
  }
  while (x < 0.75) {
    x *= 2;
    --k;
  }
  const double z = (x - 1) / (x + 1);
  double term = z;
  double sum = 0;
  for (int i = 1; i < 26; i += 2) {
    sum += term / i;
    term *= z * z;
  }
  return 2 * sum + k * ln2;
}
inline double power(const double x, const double y) { return exponential(y * logarithm(x)); }

// ---- FSRS-5 ----------------------------------------------------------------------

enum Rating : int { Again = 1, Hard, Good, Easy };

struct Memory {
  float stability;   // days until recall falls to nine in ten
  float difficulty;  // 1 to 10; 0 before the first answer
};

// Anki's published weights.
constexpr float kW[19] = {0.40255f, 1.18385f, 3.173f, 15.69105f, 7.1949f, 0.5345f, 1.4604f, 0.0046f, 1.54575f, 0.1192f,
                          1.01925f, 1.9395f,  0.11f,  0.29605f,  2.2698f, 0.2315f, 2.9898f, 0.51655f, 0.6621f};
constexpr double kFactor = 19.0 / 81.0;

inline double clamp(const double v, const double lo, const double hi) { return v < lo ? lo : v > hi ? hi : v; }

inline double startDifficulty(const int rating) {
  return clamp(kW[4] - exponential(kW[5] * (rating - 1)) + 1, 1, 10);
}

inline Memory answered(const Memory& m, const int rating, const int elapsedDays) {
  Memory out;
  if (m.difficulty <= 0) {
    out.stability = static_cast<float>(clamp(kW[rating - 1], 0.01, 36500));
    out.difficulty = static_cast<float>(startDifficulty(rating));
    return out;
  }
  const double s = m.stability;
  const double d = m.difficulty;
  double next;
  if (elapsedDays <= 0) {
    double grow = exponential(kW[17] * (rating - 3 + kW[18]));
    if (rating >= 3 ? grow < 1 : grow > 1) grow = 1;
    next = s * grow;
  } else {
    const double recall = power(1 + kFactor * elapsedDays / s, -0.5);
    if (rating == Again) {
      next = kW[11] * power(d, -kW[12]) * (power(s + 1, kW[13]) - 1) * exponential((1 - recall) * kW[14]);
      if (next > s) next = s;  // forgetting is never worth more than knowing
    } else {
      next = s * (1 + exponential(kW[8]) * (11 - d) * power(s, -kW[9]) * (exponential((1 - recall) * kW[10]) - 1) *
                          (rating == Hard ? kW[15] : 1) * (rating == Easy ? kW[16] : 1));
    }
  }
  out.stability = static_cast<float>(clamp(next, 0.01, 36500));
  const double damped = d - kW[6] * (rating - 3) * ((10 - d) / 9);
  out.difficulty = static_cast<float>(clamp(kW[7] * startDifficulty(Easy) + (1 - kW[7]) * damped, 1, 10));
  return out;
}

// At nine in ten the wait is the stability itself.
inline int interval(const Memory& m) {
  const int days = static_cast<int>(m.stability + 0.5f);
  return days < 1 ? 1 : days > 36500 ? 36500 : days;
}

// ---- Cards -----------------------------------------------------------------------

enum State : uint8_t { New, Learning, Review, Relearning };

struct Card {
  uint32_t id;      // its question, hashed
  Memory memory;
  int32_t dueDay;
  int32_t lastDay;  // of the last answer
  uint16_t dueMinute;
  uint8_t state;
  uint8_t step;
};

struct Outcome {
  Card card;
  int minutes;  // until it comes back today, or
  int days;     // until it comes back
};

// New cards wait 1 minute and 10, forgotten ones 10: Anki's defaults.
inline Outcome answer(const Card& card, const int rating, const int today, const int minute) {
  Outcome out{card, 0, 0};
  Card& c = out.card;
  c.memory = answered(card.memory, rating, card.memory.difficulty > 0 ? today - card.lastDay : 0);
  c.lastDay = today;
  const bool wasReview = card.state == Review;
  const bool again = wasReview || card.state == Relearning;  // the one-step list
  int step = -1;
  if (wasReview) {
    if (rating == Again) step = 0;
  } else if (rating == Again || (rating == Hard && card.state == New)) {
    step = 0;
  } else if (rating == Hard) {
    step = card.step;
  } else if (rating == Good && !again && (card.state == New || card.step == 0)) {
    step = 1;
  }
  if (step < 0) {
    c.state = Review;
    c.step = 0;
    out.days = interval(c.memory);
    c.dueDay = today + out.days;
    c.dueMinute = 0;
    return out;
  }
  c.state = again ? Relearning : Learning;
  c.step = static_cast<uint8_t>(step);
  // Hard waits halfway to the next step, or half as long again at the last.
  if (again) {
    out.minutes = rating == Hard ? 15 : 10;
  } else if (rating == Hard) {
    out.minutes = step == 0 ? 6 : 15;
  } else {
    out.minutes = step == 0 ? 1 : 10;
  }
  const int at = minute + out.minutes;
  c.dueDay = today + at / 1440;
  c.dueMinute = static_cast<uint16_t>(at % 1440);
  return out;
}

struct Day {
  int32_t day;
  int32_t fresh;    // new cards shown today
  int32_t reviews;  // and reviews done
};
constexpr int kReviewsADay = 200;

struct Counts {
  int due;
  int fresh;
  int learning;
};
inline bool learning(const Card& c) { return c.state == Learning || c.state == Relearning; }

inline Counts counts(const Card* cards, const int n, const Day& day, const int newADay) {
  Counts k{0, 0, 0};
  for (int i = 0; i < n; ++i) {
    if (learning(cards[i])) {
      ++k.learning;
    } else if (cards[i].state == New) {
      ++k.fresh;
    } else if (cards[i].dueDay <= day.day) {
      ++k.due;
    }
  }
  const int newLeft = newADay > day.fresh ? newADay - day.fresh : 0;
  const int reviewsLeft = kReviewsADay > day.reviews ? kReviewsADay - day.reviews : 0;
  if (k.fresh > newLeft) k.fresh = newLeft;
  if (k.due > reviewsLeft) k.due = reviewsLeft;
  return k;
}

// The card to show now: one whose step has run out, a review, a new one, and
// when nothing else is left a step that has not run out yet. -1 when done.
// `last` is not shown twice running if there is another.
inline int choose(const Card* cards, const int n, const Day& day, const int minute, const int newADay, const int last) {
  const Counts k = counts(cards, n, day, newADay);
  int step = -1;
  int review = -1;
  int fresh = -1;
  const auto when = [&](const Card& c) { return (c.dueDay - day.day) * 1440 + c.dueMinute; };
  for (int i = 0; i < n; ++i) {
    const Card& c = cards[i];
    if (learning(c)) {
      if (step < 0 || step == last || (i != last && when(c) < when(cards[step]))) step = i;
    } else if (c.state == New) {
      if (fresh < 0) fresh = i;
    } else if (c.dueDay <= day.day && (review < 0 || c.dueDay < cards[review].dueDay)) {
      review = i;
    }
  }
  const bool others = (k.due > 0 && review >= 0) || (k.fresh > 0 && fresh >= 0);
  if (step >= 0 && when(cards[step]) <= minute && !(step == last && others)) return step;
  if (k.due > 0 && review >= 0) return review;
  if (k.fresh > 0 && fresh >= 0) return fresh;
  return step;
}

// ---- Files -----------------------------------------------------------------------

constexpr int kFace = 1200;  // the longest side of a card, in bytes

// Rows of a CSV, tab or semicolon file, a letter at a time.
struct Rows {
  char face[2][kFace];
  int n[2];
  int field;
  char separator;
  bool quoted;
  bool quoteEnd;
  bool any;
  bool cut;

  void open() {
    separator = '\0';
    clear();
  }
  void clear() {
    n[0] = n[1] = field = 0;
    quoted = quoteEnd = any = cut = false;
  }
  void add(const char c) {
    if (field > 1) return;
    if (n[field] + 1 < kFace) {
      face[field][n[field]++] = c;
    } else {
      cut = true;
    }
  }
  // True when c ended a row, which is then in `face`; call clear() before the
  // next letter.
  bool put(const char c) {
    if (quoted) {
      if (c != '"') {
        any = true;
        add(c);
        return false;
      }
      quoted = false;
      quoteEnd = true;
      return false;
    }
    if (quoteEnd) {
      quoteEnd = false;
      if (c == '"') {
        add('"');
        quoted = true;
        return false;
      }
    } else if (c == '"' && (field > 1 || n[field] == 0)) {
      quoted = true;
      return false;
    }
    if (c == '\n') return end();
    if (c == '\r') return false;
    any = true;
    const bool comment = field == 0 && n[0] > 0 && face[0][0] == '#';
    if (separator == '\0' && !comment && (c == '\t' || c == ',' || c == ';')) separator = c;
    if (separator != '\0' && c == separator && !comment) {
      ++field;
      return false;
    }
    add(c);
    return false;
  }
  bool end() {
    face[0][n[0]] = '\0';
    face[1][n[1]] = '\0';
    quoted = quoteEnd = false;
    return true;
  }
  // Whether the row that has just ended is a card. Reads Anki's
  // "#separator:" line on the way.
  bool card() {
    const auto same = [](const char* a, const char* b) { return html::starts(a, b) && a[html::length(b)] == '\0'; };
    if (face[0][0] == '#') {
      if (html::starts(face[0], "#separator:")) {
        const char* name = face[0] + 11;
        if (same(name, "tab")) separator = '\t';
        if (same(name, "comma")) separator = ',';
        if (same(name, "semicolon")) separator = ';';
      }
      return false;
    }
    if (field < 1 || n[0] == 0 || n[1] == 0) return false;
    return !(same(face[0], "front") && same(face[1], "back")) && !(same(face[0], "question") && same(face[1], "answer"));
  }
};

inline uint32_t hash(const char* s) {
  uint32_t h = 2166136261u;
  for (; *s != '\0'; ++s) h = (h ^ static_cast<uint8_t>(*s)) * 16777619u;
  return h;
}

// A cell to plain words: its HTML undone, its new lines kept, Anki's sounds
// left out.
inline int words(const char* cell, char* out, const int cap) {
  static html::Words w;
  w.open(out, cap, nullptr);
  for (const char* p = cell; *p != '\0'; ++p) {
    if (html::starts(p, "[sound:")) {
      const char* e = p;
      while (*e != '\0' && *e != ']') ++e;
      if (*e == ']') {
        p = e;
        continue;
      }
    }
    if (*p == '\n') {
      for (const char* b = "<br>"; *b != '\0'; ++b) w.put(*b);
    } else {
      w.put(*p);
    }
  }
  return w.finish();
}

// "10m", "3d", "2.5mo", "1.2y": the time over a button.
inline void delay(const Outcome& o, char* out) {
  int n = 0;
  const auto number = [&](int v) {
    char digits[12];
    int k = 0;
    do digits[k++] = static_cast<char>('0' + v % 10);
    while ((v /= 10) > 0);
    while (k > 0) out[n++] = digits[--k];
  };
  const auto tenths = [&](const int v) {
    number(v / 10);
    if (v < 100) {
      out[n++] = '.';
      number(v % 10);
    }
  };
  if (o.minutes > 0) {
    number(o.minutes);
    out[n++] = 'm';
  } else if (o.days < 31) {
    number(o.days);
    out[n++] = 'd';
  } else if (o.days < 365) {
    tenths((o.days * 100 + 152) / 304);
    out[n++] = 'm';
    out[n++] = 'o';
  } else {
    tenths((o.days * 10 + 182) / 365);
    out[n++] = 'y';
  }
  out[n] = '\0';
}

}  // namespace flash
