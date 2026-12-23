// Letters from cards.dat, for the picture the reader shows while it sleeps
// and for card numbers larger than the reader's own fonts go. The file is made
// by tools/cards/make_data.py from Noto Sans. GPL-3.0-or-later.
#pragma once

#include <stdint.h>

namespace letters {

enum Face : uint8_t { Small, Body, Title, Big, kFaces };

constexpr int kPatternsAt = 4;
constexpr int kPatternBytes = 2787 * 2;
constexpr int kIndexAt = kPatternsAt + kPatternBytes;
constexpr int kTall[] = {30, 39, 55, 91};
constexpr int kMany[] = {191, 191, 191, 95};
constexpr int kIndexBytes = (191 * 3 + 95) * 8;

// The next character of s as a place in a face's index; what a face lacks
// becomes a question mark. Steps s along.
inline int next(const char*& s, const Face face) {
  const auto b = [&s](const int i) { return static_cast<uint8_t>(s[i]); };
  uint32_t c = b(0);
  int size = 1;
  if (c >= 0xC0) {
    size = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : 2;
    c &= 0xFFu >> (size + 1);
    for (int i = 1; i < size; ++i) {
      if ((b(i) & 0xC0) != 0x80) {
        size = i;
        c = '?';
        break;
      }
      c = c << 6 | (b(i) & 0x3F);
    }
  }
  s += size;
  // The dashes and quotes a phone or a spreadsheet puts in by itself.
  if (c == 0x2018 || c == 0x2019) c = '\'';
  if (c == 0x201C || c == 0x201D) c = '"';
  if (c == 0x2010 || c == 0x2011 || c == 0x2013 || c == 0x2014) c = '-';
  if (c == '\n' || c == '\r' || c == '\t') c = ' ';
  if (c >= 32 && c < 127) return static_cast<int>(c) - 32;
  if (c >= 160 && c < 256 && face != Big) return static_cast<int>(c) - 160 + 95;
  return '?' - 32;
}

struct Glyph {
  uint32_t at;
  uint8_t width;
  uint8_t advance;
  uint8_t top;
  uint8_t rows;
};
static_assert(sizeof(Glyph) == 8, "as it lies in the file");

// The index of all faces, as read from the file.
struct Index {
  const Glyph* all;
  const Glyph& of(const Face face, const int place) const { return all[face * 191 + place]; }
  // How wide the text from s to end is.
  int width(const char* s, const char* end, const Face face) const {
    int w = 0;
    while (s < end) w += of(face, next(s, face)).advance;
    return w;
  }
  // Where the line that starts at s has to end to be at most w wide: behind a
  // space or a dash if there is one.
  const char* line(const char* s, const int w, const Face face) const {
    const char* p = s;
    const char* fit = nullptr;
    int x = 0;
    while (*p != '\0') {
      const char* q = p;
      const int place = next(q, face);
      const bool space = place == 0;
      const int wide = of(face, place).advance;
      if (!space && x + wide > w) return fit != nullptr ? fit : p > s ? p : q;
      x += wide;
      p = q;
      if (space || place == '-' - 32) fit = p;
    }
    return p;
  }
  int lines(const char* s, const int w, const Face face) const {
    int n = 0;
    while (*s != '\0') s = line(s, w, face), ++n;
    return n;
  }
};

// The largest face, from `face` down, in which s fits a w x h box.
inline Face fitting(const Index& index, const char* s, const int w, const int h, Face face) {
  while (face > Small && index.lines(s, w, face) * kTall[face] > h) face = static_cast<Face>(face - 1);
  return face;
}

// ---- A band of the picture ----------------------------------------------------------

// Rows `from` to `from + rows` of a picture `w` wide; a set bit for black.
struct Band {
  uint8_t* bits;
  int w;
  int stride;
  int from;
  int rows;
  void clear() {
    for (int i = 0; i < stride * rows; ++i) bits[i] = 0;
  }
  bool meets(const int y, const int h) const { return y < from + rows && y + h > from; }
  void fill(int x, int y, int fw, int fh, const bool black = true) {
    if (x < 0) fw += x, x = 0;
    if (x + fw > w) fw = w - x;
    if (y < from) fh -= from - y, y = from;
    if (y + fh > from + rows) fh = from + rows - y;
    for (int r = 0; r < fh; ++r) {
      uint8_t* row = bits + (y + r - from) * stride;
      for (int c = x; c < x + fw;) {
        if (c % 8 == 0 && x + fw - c >= 8) {
          row[c / 8] = black ? 0xFF : 0;
          c += 8;
          continue;
        }
        const uint8_t m = static_cast<uint8_t>(0x80 >> c % 8);
        row[c / 8] = static_cast<uint8_t>(black ? row[c / 8] | m : row[c / 8] & ~m);
        ++c;
      }
    }
  }
  // Bits of rows padded to `wide` bytes, each drawn as a pw x ph block; turned
  // a quarter to the right when asked.
  void picture(const int x, const int y, const uint8_t* s, const int wide, const int sw, const int sh, const int pw, const int ph,
               const bool turned = false) {
    for (int r = 0; r < sh; ++r) {
      if (!turned && !meets(y + r * ph, ph)) continue;
      const uint8_t* row = s + r * wide;
      for (int c = 0; c < sw; ++c) {
        if (row[c / 8] == 0) {
          c |= 7;
          continue;
        }
        if ((row[c / 8] >> (7 - c % 8) & 1) == 0) continue;
        if (turned) {
          fill(x + (sh - 1 - r) * ph, y + c * pw, ph, pw);
        } else {
          fill(x + c * pw, y + r * ph, pw, ph);
        }
      }
    }
  }
};

}  // namespace letters
