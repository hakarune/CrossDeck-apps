// Trivia's data: a batch of questions as Open Trivia DB sends it, read in
// place. GPL-3.0-or-later.
#pragma once

#include <stdint.h>

#include "json.h"

namespace trivia {

constexpr int kBatch = 50;     // questions in one download
constexpr int kBatches = 40;   // the most kept: 2,000 questions
constexpr int kTextMax = 420;  // the longest question kept, in bytes
constexpr int kAnswerMax = 120;

enum class Level : uint8_t { Any, Easy, Medium, Hard };

struct Question {
  char text[kTextMax];
  char answer[4][kAnswerMax];
  int right;  // which of the four
  Level level;
  char category[64];
};

inline int hexDigit(const char c) {
  return c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'F' ? c - 'A' + 10 : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
}

// %20 and the like back to text, in place.
inline void unescape(char* s) {
  char* out = s;
  while (*s != '\0') {
    if (*s == '%' && hexDigit(s[1]) >= 0 && hexDigit(s[2]) >= 0) {
      *out++ = static_cast<char>(hexDigit(s[1]) * 16 + hexDigit(s[2]));
      s += 3;
    } else {
      *out++ = *s++;
    }
  }
  *out = '\0';
}

// The escaped text at p, decoded into out. False when it is missing or longer
// than out: a question that would be cut is not asked.
inline bool field(const char* p, char* out, const int cap) {
  if (p == nullptr || *json::space(p) != '"') return false;
  p = json::space(p) + 1;
  int n = 0;
  while (*p != '"' && *p != '\0') {
    if (n + 1 >= cap) return false;
    if (*p == '%' && hexDigit(p[1]) >= 0 && hexDigit(p[2]) >= 0) {
      out[n++] = static_cast<char>(hexDigit(p[1]) * 16 + hexDigit(p[2]));
      p += 3;
    } else {
      out[n++] = *p++;
    }
  }
  out[n] = '\0';
  return n > 0;
}

// Finds where each question of a batch starts, in the file as it came: the
// texts in it are escaped, so a brace is always one of the file's own.
struct Finder {
  uint32_t start[kBatch + 1];  // and where the last one ends
  int count = 0;
  int depth = 0;
  uint32_t at = 0;
  void feed(const char* s, const int n) {
    for (int i = 0; i < n; ++i, ++at) {
      if (s[i] == '{' && ++depth == 2 && count < kBatch) start[count++] = at;
      if (s[i] == '}' && depth-- == 2 && count > 0) start[count] = at + 1;
    }
  }
};

inline int count(const char* batch) {
  int n = 0;
  for (const char* q = json::first(json::get(batch, "results")); q != nullptr; q = json::next(q)) ++n;
  return n < kBatch ? n : kBatch;
}

inline Level levelOf(const char* q) {
  char s[8];
  json::text(json::get(q, "difficulty"), s, sizeof s);
  return s[0] == 'e' ? Level::Easy : s[0] == 'h' ? Level::Hard : Level::Medium;
}

// Question i of a batch, its four answers in an order set by `seed`.
inline bool read(const char* batch, const int i, uint32_t seed, Question& out) {
  const char* q = json::at(json::get(batch, "results"), i);
  if (q == nullptr) return false;
  out.level = levelOf(q);
  if (!field(json::get(q, "question"), out.text, kTextMax)) return false;
  if (!field(json::get(q, "category"), out.category, sizeof out.category)) out.category[0] = '\0';
  int slot[4] = {0, 1, 2, 3};
  for (int k = 3; k > 0; --k) {
    seed = seed * 1664525u + 1013904223u;
    const int j = static_cast<int>((seed >> 16) % static_cast<uint32_t>(k + 1));
    const int t = slot[k];
    slot[k] = slot[j];
    slot[j] = t;
  }
  out.right = slot[0];
  if (!field(json::get(q, "correct_answer"), out.answer[slot[0]], kAnswerMax)) return false;
  const char* wrong = json::first(json::get(q, "incorrect_answers"));
  for (int k = 1; k < 4; ++k, wrong = json::next(wrong)) {
    if (!field(wrong, out.answer[slot[k]], kAnswerMax)) return false;
  }
  return true;
}

// What is known of every question: asked, or hidden for good.
struct State {
  uint32_t magic;
  uint8_t batches;
  uint8_t level;
  uint8_t pad[2];
  uint32_t asked;
  uint32_t right;
  uint8_t size[kBatches];
  uint8_t seen[kBatches][7];
  uint8_t hidden[kBatches][7];
};
inline bool bit(const uint8_t* set, const int i) { return (set[i / 8] >> (i % 8) & 1) != 0; }
inline void mark(uint8_t* set, const int i) { set[i / 8] = static_cast<uint8_t>(set[i / 8] | 1 << (i % 8)); }

inline int unseen(const State& s, const int batch) {
  int n = 0;
  for (int i = 0; i < s.size[batch]; ++i) n += !bit(s.seen[batch], i) && !bit(s.hidden[batch], i);
  return n;
}
inline int total(const State& s) {
  int n = 0;
  for (int b = 0; b < s.batches; ++b) n += s.size[b];
  return n;
}
inline int unseen(const State& s) {
  int n = 0;
  for (int b = 0; b < s.batches; ++b) n += unseen(s, b);
  return n;
}

}  // namespace trivia
