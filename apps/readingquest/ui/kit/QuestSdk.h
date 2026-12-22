#pragma once

// Interaction helpers of the FreeInk SDK the Quest was written with, over the
// apps' own button frame (common/retro).
#include <FreeInkUI.h>

namespace questsdk {
namespace fui = freeink::ui;

// The font slot the Quest keeps clear of its own slots.
inline constexpr fui::FontId HEADER_CLOCK_FONT = 5;

// The frame round the place the buttons are on shows it, so only what the
// screen itself calls selected is drawn selected.
template <typename Frame>
bool buttonSelected(const Frame&, fui::ActionId, int16_t, bool selected = false) {
  return selected;
}
}  // namespace questsdk
