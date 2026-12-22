#pragma once

// Buffer sizes for formatted text. From CrossRetro. GPL-3.0-or-later.

#include <limits>

namespace toybox {

constexpr int kIntChars = 11;
static_assert(kIntChars >= std::numeric_limits<int>::digits10 + 2, "an int must fit kIntChars with its sign");

constexpr int literalChars(const char* text) {
  int n = 0;
  while (text[n] != '\0') ++n;
  return n;
}

constexpr int kOfCounterChars = 2 * kIntChars + literalChars(" OF ") + 1;
constexpr int kSlashCounterChars = 2 * kIntChars + literalChars("/") + 1;
constexpr int kIntTextChars = kIntChars + 1;

constexpr int kUIntChars = std::numeric_limits<unsigned>::digits10 + 1;
constexpr int kULongChars = std::numeric_limits<unsigned long>::digits10 + 1;

}  // namespace toybox
