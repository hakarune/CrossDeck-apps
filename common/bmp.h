// The 1-bit BMP the reader's picture maker writes (dsn_image_convert), made
// ready to draw: rows from the top, a set bit for black. GPL-3.0-or-later.
#pragma once

#include <stdint.h>

namespace bmp {

struct Picture {
  int from = 0;  // where the rows start in the file
  int width = 0;
  int height = 0;
  int stride = 0;  // bytes in a row
};

inline uint32_t le(const uint8_t* p, const int bytes) {
  uint32_t v = 0;
  for (int i = bytes - 1; i >= 0; --i) v = v << 8 | p[i];
  return v;
}

struct Head {
  Picture p;
  bool topDown = false;
  bool flip = false;  // a clear bit is the darker one
};

// Reads a file's first bytes. False for anything but a 1-bit picture.
inline bool head(const uint8_t* file, const int size, Head& h) {
  if (size < 62 || file[0] != 'B' || file[1] != 'M' || le(file + 28, 2) != 1 || le(file + 30, 4) != 0) return false;
  const int w = static_cast<int>(le(file + 18, 4));
  int tall = static_cast<int>(le(file + 22, 4));
  h.topDown = tall < 0;
  if (h.topDown) tall = -tall;
  if (w <= 0 || tall <= 0 || w > 2048 || tall > 2048) return false;
  const uint32_t palette = 14 + le(file + 14, 4);
  if (palette > static_cast<uint32_t>(size) - 8) return false;
  h.p = Picture{static_cast<int>(le(file + 10, 4)), w, tall, (w + 31) / 32 * 4};
  // The palette says which bit is the lighter one.
  h.flip = file[palette + 4] >= file[palette];
  return true;
}

// Turns `count` rows, as they lie in the file, into rows from the top with a
// set bit for black.
inline void turn(uint8_t* rows, const int count, const Head& h) {
  const int stride = h.p.stride;
  for (int a = 0, b = count - 1; !h.topDown && a < b; ++a, --b) {
    for (int x = 0; x < stride; ++x) {
      const uint8_t t = rows[a * stride + x];
      rows[a * stride + x] = rows[b * stride + x];
      rows[b * stride + x] = t;
    }
  }
  const uint8_t flip = h.flip ? 0xFF : 0;
  for (int y = 0; y < count; ++y) {
    for (int x = 0; x < stride; ++x) {
      const int left = h.p.width - x * 8;  // what pads a row stays clear
      const uint8_t own = left >= 8 ? 0xFF : left <= 0 ? 0 : static_cast<uint8_t>(0xFF << (8 - left));
      uint8_t& b = rows[y * stride + x];
      b = static_cast<uint8_t>((b ^ flip) & own);
    }
  }
}

// Reads the whole picture in `file` and turns its rows where they lie.
inline bool open(uint8_t* file, const int size, Picture& p) {
  Head h;
  if (!head(file, size, h)) return false;
  if (h.p.from < 0 || h.p.from > size || h.p.stride * h.p.height > size - h.p.from) return false;
  turn(file + h.p.from, h.p.height, h);
  p = h.p;
  return true;
}

}  // namespace bmp
