// C++ helpers shared by the CrossDeck apps: text, layout, a small string
// builder and the app's own save folder. GPL-3.0-or-later.
//
// Apps have no C library and their start-up code runs no global
// constructors: give globals only constant initial values.
#pragma once

#include "deck.h"

namespace ui {

struct Rect {
  int x = 0;
  int y = 0;
  int w = 0;
  int h = 0;
  bool contains(const int px, const int py) const { return px >= x && py >= y && px < x + w && py < y + h; }
};

inline int width() { return dsn_screen_width(); }
inline int height() { return dsn_screen_height(); }
inline int lineHeight(const uint8_t font) { return dsn_line_height(font); }

inline uint32_t len(const char* s) { return static_cast<uint32_t>(deck_strlen(s)); }

inline int textWidth(const char* s, const unsigned n, const uint8_t font, const uint8_t flags) {
  return static_cast<int>(dsn_measure_text(s, n, font, flags) >> 16);
}

// Whether s fits a box w wide in at most `lines` lines, broken at spaces as
// the reader breaks them.
inline bool textFits(const char* s, const int w, const int lines, const uint8_t font, const uint8_t flags) {
  if (lines == 1) return textWidth(s, len(s), font, flags) <= w;
  const int space = textWidth("n n", 3, font, flags) - 2 * textWidth("n", 1, font, flags);
  int used = 1;
  int x = 0;
  while (*s != '\0') {
    if (*s == '\n') {
      ++used;
      x = 0;
      ++s;
      continue;
    }
    if (*s == ' ') {
      ++s;
      continue;
    }
    unsigned n = 0;
    while (s[n] != '\0' && s[n] != ' ' && s[n] != '\n') ++n;
    const int word = textWidth(s, n, font, flags);
    if (word > w) return false;
    if (x > 0 && x + space + word > w) {
      ++used;
      x = 0;
    }
    x += (x > 0 ? space : 0) + word;
    s += n;
  }
  return used <= lines;
}

// Text in a box. The reader draws nothing at all in a box shorter than one
// line and cuts what does not fit, so the font steps down until the text
// fits, and a box a little short of a line grows to it around its middle.
inline void text(Rect r, const char* s, uint8_t font = DSN_FONT_BODY, const uint8_t align = DSN_ALIGN_CENTER,
                 const uint8_t lines = 1, const uint8_t flags = 0) {
  if ((flags & (DSN_TEXT_ROTATE_CW | DSN_TEXT_ROTATE_CCW)) == 0) {
    for (; font > DSN_FONT_SMALL; --font) {
      const int line = lineHeight(font);
      if (line > r.h + r.h / 4) continue;
      const int room = r.h / line;
      if (textFits(s, r.w, room < 1 ? 1 : room < lines ? room : lines, font, flags)) break;
    }
    const int line = lineHeight(font);
    if (r.h < line) {
      r.y -= (line - r.h) / 2;
      r.h = line;
    }
  }
  dsn_text_box(static_cast<int16_t>(r.x), static_cast<int16_t>(r.y), static_cast<int16_t>(r.w),
               static_cast<int16_t>(r.h), s, len(s), font, align, lines, flags);
}

inline void fill(const Rect& r, const uint8_t color) {
  dsn_fill(static_cast<int16_t>(r.x), static_cast<int16_t>(r.y), static_cast<int16_t>(r.w),
           static_cast<int16_t>(r.h), color);
}

inline void frame(const Rect& r, const uint8_t color, const uint8_t lineWidth = 1, const uint8_t radius = 0) {
  dsn_stroke(static_cast<int16_t>(r.x), static_cast<int16_t>(r.y), static_cast<int16_t>(r.w),
             static_cast<int16_t>(r.h), color, lineWidth, radius, radius ? 15 : 0);
}

// A 1-bit picture whose set bits are ink, centred in r at its own size.
inline void picture(const Rect& r, const uint8_t* bits, const int bw, const int bh, const bool stretch = false) {
  dsn_bitmap(static_cast<int16_t>(r.x), static_cast<int16_t>(r.y), static_cast<int16_t>(r.w),
             static_cast<int16_t>(r.h), bits, static_cast<uint32_t>((bw + 7) / 8 * bh), static_cast<uint16_t>(bw),
             static_cast<uint16_t>(bh), 1, stretch ? 1 : 0, DSN_COLOR_BLACK, 0);
}

inline void hints(const char* labels) { dsn_button_hints(labels, len(labels)); }

// The band at the bottom where the firmware draws its button hints.
inline int hintBand() {
  DsnDevice dev;
  if (dsn_device(&dev, static_cast<uint32_t>(sizeof dev)) > 0) return dev.hint_height;
  return 0;
}

inline bool hasTouch() {
  DsnDevice dev;
  if (dsn_device(&dev, static_cast<uint32_t>(sizeof dev)) > 0) return dev.has_touch != 0;
  return false;
}

// What to do, said the way this reader is used.
inline const char* say(const char* touch, const char* buttons) { return hasTouch() ? touch : buttons; }

// Fixed-size text builder: everything past the capacity is dropped.
template <unsigned N>
struct Str {
  char buf[N] = {};
  int n = 0;
  Str& add(const char* s) {
    n = deck_append(buf, n, N, s);
    return *this;
  }
  Str& add(const int value) {
    char tmp[12];
    deck_itoa(value, tmp, sizeof tmp);
    return add(tmp);
  }
  Str& clear() {
    n = 0;
    buf[0] = '\0';
    return *this;
  }
  const char* c_str() const { return buf; }
};

}  // namespace ui

namespace store {

// Path of a file in the app's own folder; false if it does not fit.
inline bool path(char* out, const unsigned cap, const char* name) {
  const int n = dsn_fs_app_dir(out, cap);
  if (n <= 0 || static_cast<unsigned>(n) >= cap) return false;
  int k = n;
  if (out[k - 1] != '/') k = deck_append(out, k, cap, "/");
  k = deck_append(out, k, cap, name);
  return static_cast<unsigned>(k) + 1 < cap;
}

// Reads up to size bytes; returns the count read, or a negative error.
inline int load(const char* name, void* data, const unsigned size) {
  char p[160];
  if (!path(p, sizeof p, name)) return -1;
  return dsn_fs_read(p, ui::len(p), data, size);
}

inline bool save(const char* name, const void* data, const unsigned size) {
  char p[160];
  if (!path(p, sizeof p, name)) return false;
  return dsn_fs_write(p, ui::len(p), data, size) == static_cast<int>(size);
}

inline bool remove(const char* name) {
  char p[160];
  if (!path(p, sizeof p, name)) return false;
  return dsn_fs_delete(p, ui::len(p)) == 0;
}

}  // namespace store
