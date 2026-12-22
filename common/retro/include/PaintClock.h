#pragma once

// CrossRetro counts repaints to refuse a tap on a screen not yet shown. Here a
// tap is only read after the screen is on the panel, so nothing is counted.
// GPL-3.0-or-later.
#include <stdint.h>

namespace paintclock {
inline uint32_t painted() { return 0; }
inline void notePainted() {}
}  // namespace paintclock
