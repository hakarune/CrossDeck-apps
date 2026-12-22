#pragma once

// Players are named only when two readers play each other.
#include <cstddef>
#include <cstdio>

namespace player {
constexpr size_t kMaxNameLength = 20;
constexpr size_t kMaxShortNameLength = 6;
inline const char* name() { return "YOU"; }
inline void shortName(const char* full, char* out, const size_t cap) { std::snprintf(out, cap, "%s", full); }
}  // namespace player
