// From CrossRetro's InterceptCore.cpp. GPL-3.0-or-later.
#include "InterceptCore.h"

#include <cstring>

namespace intercept {

namespace {
uint32_t hash(const uint8_t* bytes, size_t size) {
  uint32_t value = 2166136261u;
  while (size--) value = (value ^ *bytes++) * 16777619u;
  return value;
}
}  // namespace

bool allowed(const State& state, const unsigned choice) {
  if (state.node >= kNodeCount || choice >= kNodes[state.node].count) return false;
  const Choice& c = kNodes[state.node].choices[choice];
  return (state.flags & c.require) == c.require && (state.flags & c.forbid) == 0 && c.next < kNodeCount;
}

int visibleChoices(const State& state, uint8_t out[kMaxChoices]) {
  int count = 0;
  for (unsigned i = 0; i < kMaxChoices; ++i) {
    if (allowed(state, i)) out[count++] = static_cast<uint8_t>(i);
  }
  return count;
}

bool choose(State& state, const unsigned choice) {
  if (!allowed(state, choice)) return false;
  const Choice& c = kNodes[state.node].choices[choice];
  state.flags = static_cast<uint8_t>((state.flags | c.set) & ~c.clear & kAllFlags);
  state.node = c.next;
  if (state.choices < UINT16_MAX) ++state.choices;
  return true;
}

const char* endingLabel(const Ending ending) {
  switch (ending) {
    case Ending::Free:
      return "ENDING: FREE";
    case Ending::Suspicion:
      return "ENDING: UNDER SUSPICION";
    case Ending::Captured:
      return "ENDING: CAPTURED";
    case Ending::Escape:
      return "ENDING: ESCAPE";
    case Ending::Betrayed:
      return "ENDING: BETRAYED";
    case Ending::None:
      break;
  }
  return "";
}

void encode(const State& state, uint8_t* out) {
  std::memset(out, 0, kSaveBytes);
  std::memcpy(out, "ICP1", 4);
  out[4] = state.node;
  out[5] = state.flags;
  out[6] = static_cast<uint8_t>(state.choices);
  out[7] = static_cast<uint8_t>(state.choices >> 8);
  const uint32_t check = hash(out, kSaveBytes - 4);
  for (int n = 0; n < 4; ++n) out[kSaveBytes - 4 + n] = static_cast<uint8_t>(check >> (8 * n));
}

bool decode(const uint8_t* in, State& state) {
  if (std::memcmp(in, "ICP1", 4) != 0) return false;
  uint32_t check = 0;
  for (int n = 0; n < 4; ++n) check |= uint32_t{in[kSaveBytes - 4 + n]} << (8 * n);
  if (check != hash(in, kSaveBytes - 4) || in[4] >= kNodeCount || (in[5] & ~kAllFlags) != 0) return false;
  state.node = in[4];
  state.flags = in[5];
  state.choices = static_cast<uint16_t>(in[6] | in[7] << 8);
  return true;
}

}  // namespace intercept
