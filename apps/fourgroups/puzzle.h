// Builds a playable puzzle from its written lines. GPL-3.0-or-later.
#pragma once

#include "FourGroupsCore.h"
#include "puzzles.h"

namespace fourgroups {

inline bool copyText(char* out, const int cap, const char* s) {
  int n = 0;
  while (s[n] != '\0' && n + 1 < cap) out[n] = s[n], ++n;
  out[n] = '\0';
  return s[n] == '\0';
}

// False when a word or name does not fit.
inline bool load(const int index, Puzzle& out) {
  bool ok = true;
  out.id = static_cast<uint16_t>(index);
  for (int g = 0; g < kGroups; ++g) {
    out.groups[g].level = static_cast<uint8_t>(g);
    ok &= copyText(out.groups[g].name, kMaxGroupLen + 1, kLines[index][g].name);
    for (int m = 0; m < kMembers; ++m) {
      ok &= copyText(out.groups[g].members[m], kMaxWordLen + 1, kLines[index][g].words[m]);
    }
  }
  return ok;
}

}  // namespace fourgroups
