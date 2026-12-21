// The firmware's icon record, so CardSuits.h compiles in an app unchanged.
// Rows top to bottom, (w + 7) / 8 bytes each, most significant bit first;
// a set bit is transparent and a clear bit is ink (dsn_bitmap format 0).
#pragma once

#include <stdint.h>

namespace freeink {

struct Icon {
  uint16_t w;
  uint16_t h;
  int16_t opticalCenterY;
  const uint8_t* bits;
};

}  // namespace freeink
