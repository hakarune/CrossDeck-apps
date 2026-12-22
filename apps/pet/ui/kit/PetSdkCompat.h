#pragma once

// Interaction helpers of the FreeInk SDK PET was written with, over the
// apps' own button frame (common/retro).
#include <FreeInkUI.h>
#include <Retro.h>

namespace petsdk {
namespace fui = freeink::ui;

// The frame round the place the buttons are on shows it, so only what the
// screen itself calls selected is drawn selected.
template <typename Frame>
inline bool buttonSelected(const Frame&, fui::ActionId, int16_t, bool selected = false) {
  return selected;
}

// A grid drawn as one tap area, so the frame can stop on each of its places.
template <typename Frame>
inline void navigationGrid(Frame&, fui::Rect box, uint8_t columns, uint8_t rows) {
  retro::grid(box, columns, rows);
}

// A one-line box placed so the capitals' ink is centred in `box`, whatever
// the font's leading.
inline fui::Rect inkCentred(const fui::DrawTarget& target, fui::Rect box, fui::TextStyle style) {
  const auto ink = target.inkBounds(style.font, "H", style);
  if (ink.height <= 0) return box;
  box.y = static_cast<int16_t>(box.y + (box.height - ink.height) / 2 - ink.y);
  box.height = target.lineHeight(style.font);
  return box;
}
}  // namespace petsdk
