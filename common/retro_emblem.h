// emblem.h for the apps that keep CrossRetro's screens: the app's own picture
// on its opening screen, drawn through FreeInkUI.
#pragma once

#include <FreeInkUI.h>

#include "emblem.h"

namespace emblem {

// In the middle of an area, as large as fits.
template <typename Screen>
inline void centred(Screen& screen, const freeink::ui::Rect area) {
  const int size = emblem_size(area.height);
  if (size == 0) return;
  freeink::ui::BitmapRef bits;
  bits.data = emblem_bits(size);
  bits.width = bits.height = static_cast<uint16_t>(size);
  bits.format = freeink::ui::BitmapFormat::BW1;
  screen.target().bitmap(
      freeink::ui::Rect{static_cast<int16_t>(area.x + (area.width - size) / 2),
                        static_cast<int16_t>(area.y + (area.height - size) / 2), static_cast<int16_t>(size),
                        static_cast<int16_t>(size)},
      bits, freeink::ui::BitmapMode::Center);
}

// At the top of what is left of the screen, below a line of the given height,
// when that much room is to spare.
template <typename Screen>
inline void row(Screen& screen, const int spare, const int line = 0) {
  const int size = emblem_size(spare - line);
  if (size == 0) return;
  if (line > 0) screen.takeTop(static_cast<int16_t>(line));
  centred(screen, screen.takeTop(static_cast<int16_t>(size + 2 * EMBLEM_GAP)));
}

}  // namespace emblem
