// The map file (docs/maps/pack.js writes it and says what is where), and what
// the app works out from it. GPL-3.0-or-later.
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace maps {

constexpr int kTile = 256;
constexpr int kTileBytes = 8192;
constexpr int kRowBytes = 32;
constexpr int kHeaderBytes = 168;
constexpr int kLevelBytes = 24;
constexpr int kMaxLevels = 10;
constexpr int kKinds = 15;
constexpr int kPins = 14;  // from .kmz and .kml files
constexpr int kNameBytes = 90;

inline const char* const kKindNames[kKinds] = {
    "Towns and areas", "Streets", "Food and drink", "Shops", "Stations and stops", "Hospitals and pharmacies", "Banks and cash",
    "Hotels", "Sights and culture", "Toilets", "Fuel, charging and parking", "Parks and nature", "Books and libraries",
    "Schools and offices", "Pins from your files"};

inline uint32_t u32(const uint8_t* p) {
  return p[0] | static_cast<uint32_t>(p[1]) << 8 | static_cast<uint32_t>(p[2]) << 16 | static_cast<uint32_t>(p[3]) << 24;
}
inline int32_t i32(const uint8_t* p) { return static_cast<int32_t>(u32(p)); }
inline int u16(const uint8_t* p) { return p[0] | p[1] << 8; }

struct Level {
  int zoom = 0;
  int32_t x = 0, y = 0;  // the first tile
  int cols = 0, rows = 0;
  uint32_t index = 0;
};

struct Header {
  int levels = 0;
  bool miles = false;
  uint32_t micrometres = 0;  // a pixel of the last level
  int32_t x = 0, y = 0;      // where it opens, in the last level's pixels
  uint32_t places = 0, placesSize = 0;
  uint32_t ends[16] = {};
  char title[64] = {};
  Level level[kMaxLevels];

  const Level& last() const { return level[levels - 1]; }
  int shift(const int l) const { return last().zoom - level[l].zoom; }
};

// `data` holds the header and the levels: kHeaderBytes + kMaxLevels * kLevelBytes at most.
inline bool parse(const uint8_t* data, const int size, Header& out) {
  constexpr char kMagic[] = "CDMAP1";
  out = Header();
  if (size < kHeaderBytes) return false;
  for (int i = 0; i < 8; ++i) {
    if (data[i] != (i < 6 ? static_cast<uint8_t>(kMagic[i]) : 0)) return false;
  }
  out.levels = data[8];
  if (out.levels < 1 || out.levels > kMaxLevels || size < kHeaderBytes + out.levels * kLevelBytes) return false;
  out.miles = data[9] == 1;
  out.micrometres = u32(data + 12);
  out.x = i32(data + 16);
  out.y = i32(data + 20);
  out.places = u32(data + 24);
  out.placesSize = u32(data + 28);
  for (int i = 0; i < 63; ++i) out.title[i] = static_cast<char>(data[40 + i]);
  for (int i = 0; i < 16; ++i) out.ends[i] = u32(data + 104 + 4 * i);
  for (int i = 0; i < out.levels; ++i) {
    const uint8_t* p = data + kHeaderBytes + i * kLevelBytes;
    Level& l = out.level[i];
    l.zoom = p[0];
    l.x = i32(p + 4);
    l.y = i32(p + 8);
    l.cols = u16(p + 12);
    l.rows = u16(p + 14);
    l.index = u32(p + 16);
    if (l.cols == 0 || l.rows == 0 || l.x < 0 || l.y < 0 || l.zoom > 20) return false;
    if (i > 0 && l.zoom != out.level[i - 1].zoom + 1) return false;
  }
  return out.micrometres > 0;
}

// A tile's bits from its `size` bytes. False when they do not make one.
inline bool expand(const uint8_t* in, const int size, uint8_t* out) {
  if (size == kTileBytes) {
    for (int i = 0; i < kTileBytes; ++i) out[i] = in[i];
    return true;
  }
  int n = 0;
  for (int i = 0; i < size;) {
    const int c = in[i++];
    if (c < 128) {
      if (i + c >= size || n + c >= kTileBytes) return false;
      for (int k = 0; k <= c; ++k) out[n++] = in[i++];
    } else {
      const int count = 257 - c;
      if (i >= size || n + count > kTileBytes) return false;
      const uint8_t v = in[i++];
      for (int k = 0; k < count; ++k) out[n++] = v;
    }
  }
  if (n != kTileBytes) return false;
  // Four at a time: both are whole words.
  uint32_t* const words = reinterpret_cast<uint32_t*>(out);
  for (int i = kRowBytes; i < kTileBytes / 4; ++i) words[i] ^= words[i - kRowBytes];
  return true;
}

// ---- Searching ----

// Small letters without the accents the keyboard can type: what the page does
// to the names, for Latin letters.
inline int fold(const char* s, char* out, const int cap) {
  // U+00C0 to U+00FF; '*' stays as it is
  static const char kPlain[] = "aaaaaa*ceeeeiiiidnooooo*ouuuuy**aaaaaa*ceeeeiiiidnooooo*ouuuuy*y";
  int n = 0;
  for (; *s != '\0' && n + 2 < cap; ++s) {
    const uint8_t c = static_cast<uint8_t>(*s);
    const uint8_t d = static_cast<uint8_t>(s[1]);
    if (c == 0xC3 && d >= 0x80 && d <= 0xBF) {
      if (d == 0x9F) {
        out[n++] = 's';
        out[n++] = 's';
      } else if (d == 0x86 || d == 0xA6) {
        out[n++] = 'a';
        out[n++] = 'e';
      } else if (d == 0x9E || d == 0xBE) {
        out[n++] = 't';
        out[n++] = 'h';
      } else if (kPlain[d - 0x80] != '*') {
        out[n++] = kPlain[d - 0x80];
      }
      ++s;
    } else {
      out[n++] = c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : static_cast<char>(c);
    }
  }
  while (n > 0 && out[n - 1] == ' ') --n;
  out[n] = '\0';
  return n;
}

// 0 the name begins with it, 1 a later word does, 2 it is inside a word, -1 no.
inline int match(const char* name, const int size, const char* want, const int length) {
  int best = -1;
  const auto lower = [](const char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; };
  const char first = want[0];
  for (int i = 0; i + length <= size; ++i) {
    if (lower(name[i]) != first) continue;
    int k = 1;
    while (k < length && lower(name[i + k]) == want[k]) ++k;
    if (k < length) continue;
    if (i == 0) return 0;
    const char before = name[i - 1];
    if (before == ' ' || before == '-' || before == '(' || before == '\'' || before == '/') return 1;
    best = 2;
  }
  return best;
}

inline uint32_t distance(const int32_t dx, const int32_t dy) {
  const uint64_t n = static_cast<uint64_t>(static_cast<int64_t>(dx) * dx) + static_cast<uint64_t>(static_cast<int64_t>(dy) * dy);
  uint64_t root = 0, bit = 1ULL << 62, rest = n;
  while (bit > rest) bit >>= 2;
  while (bit != 0) {
    if (rest >= root + bit) {
      rest -= root + bit;
      root = (root >> 1) + bit;
    } else {
      root >>= 1;
    }
    bit >>= 2;
  }
  return static_cast<uint32_t>(root);
}

// Quick, and at most a sixteenth too much: for leaving out what is far away.
inline uint32_t roughly(int32_t dx, int32_t dy) {
  const uint32_t a = static_cast<uint32_t>(dx < 0 ? -dx : dx), b = static_cast<uint32_t>(dy < 0 ? -dy : dy);
  return a > b ? a + b * 3 / 8 : b + a * 3 / 8;
}

struct Place {
  uint32_t score = 0;
  int32_t x = 0, y = 0;
  uint8_t kind = 0;
  char name[kNameBytes + 1] = {};
};

// The best places, the lowest score first.
template <int N>
struct Best {
  Place place[N];
  int count = 0;

  void clear() { count = 0; }
  bool wants(const uint32_t score) const { return count < N || score < place[count - 1].score; }
  void add(const uint32_t score, const int kind, const int32_t x, const int32_t y, const char* name, const int size) {
    if (!wants(score)) return;
    int i = count < N ? count++ : N - 1;
    for (; i > 0 && place[i - 1].score > score; --i) place[i] = place[i - 1];
    Place& p = place[i];
    p.score = score;
    p.kind = static_cast<uint8_t>(kind);
    p.x = x;
    p.y = y;
    int n = 0;
    for (; n < size && n < kNameBytes; ++n) p.name[n] = name[n];
    p.name[n] = '\0';
  }
};

// One place of the file: bytes used, or 0 when it is not all in `size`.
struct Record {
  int kind = 0;
  int32_t x = 0, y = 0;
  const char* name = nullptr;
  int nameSize = 0;
  const char* search = nullptr;  // what to look in
  int searchSize = 0;
};
inline int record(const uint8_t* p, const int size, Record& out) {
  if (size < 11) return 0;
  const int total = 11 + p[1] + p[2];
  if (size < total) return 0;
  out.kind = p[0];
  out.x = i32(p + 3);
  out.y = i32(p + 7);
  out.name = reinterpret_cast<const char*>(p + 11);
  out.nameSize = p[1];
  out.search = p[2] != 0 ? out.name + p[1] : out.name;
  out.searchSize = p[2] != 0 ? p[2] : p[1];
  return total;
}

// ---- Distances ----

inline uint32_t metres(const uint32_t pixels, const uint32_t micrometres) {
  return static_cast<uint32_t>(static_cast<uint64_t>(pixels) * micrometres / 1000000U);
}

inline int number(char* out, int n, const int cap, uint32_t v) {
  char digits[10];
  int k = 0;
  do {
    digits[k++] = static_cast<char>('0' + v % 10);
    v /= 10;
  } while (v != 0);
  while (k > 0 && n + 1 < cap) out[n++] = digits[--k];
  return n;
}

// "350 m", "1.2 km", "17 km", or "400 ft", "0.3 mi", "12 mi".
inline void say(const uint32_t m, const bool miles, char* out, const int cap) {
  int n = 0;
  const char* unit;
  const uint32_t tenths = miles ? static_cast<uint32_t>((static_cast<uint64_t>(m) * 10000 + 804672) / 1609344) : (m + 50) / 100;
  if (miles ? m < 161 : m < 950) {
    const uint32_t small = miles ? (m * 3281 / 1000 + 5) / 10 * 10 : (m + 5) / 10 * 10;
    n = number(out, n, cap, small);
    unit = miles ? " ft" : " m";
  } else if (tenths < 100) {
    n = number(out, n, cap, tenths / 10);
    if (tenths % 10 != 0) {
      if (n + 1 < cap) out[n++] = '.';
      n = number(out, n, cap, tenths % 10);
    }
    unit = miles ? " mi" : " km";
  } else {
    n = number(out, n, cap, (tenths + 5) / 10);
    unit = miles ? " mi" : " km";
  }
  while (*unit != '\0' && n + 1 < cap) out[n++] = *unit++;
  out[n] = '\0';
}

// The way from here to there: 0 north, then round by the east, in eighths.
inline int towards(const int32_t dx, const int32_t dy) {
  const int32_t ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy;
  if (ax > ay * 2) return dx > 0 ? 2 : 6;
  if (ay > ax * 2) return dy < 0 ? 0 : 4;
  return dy < 0 ? (dx > 0 ? 1 : 7) : (dx > 0 ? 3 : 5);
}

// A round length for the scale, in metres (times ten, for feet), that is at most `most` pixels.
struct Scale {
  int pixels = 0;
  char label[16] = {};
};
inline Scale scaleBar(const uint32_t micrometresPerPixel, const bool miles, const int most) {
  struct Step {
    uint32_t decimetres;
    const char* label;
  };
  static const Step kMetric[] = {{200, "20 m"}, {500, "50 m"}, {1000, "100 m"}, {2000, "200 m"}, {5000, "500 m"}, {10000, "1 km"},
                                 {20000, "2 km"}, {50000, "5 km"}, {100000, "10 km"}, {200000, "20 km"}, {500000, "50 km"}};
  static const Step kMiles[] = {{152, "50 ft"}, {305, "100 ft"}, {610, "200 ft"}, {1524, "500 ft"}, {4023, "1/4 mi"}, {8047, "1/2 mi"},
                                {16093, "1 mi"}, {32187, "2 mi"}, {80467, "5 mi"}, {160934, "10 mi"}, {321869, "20 mi"}};
  const Step* const steps = miles ? kMiles : kMetric;
  Scale out;
  for (int i = 0; i < 11; ++i) {
    const int pixels = static_cast<int>(static_cast<uint64_t>(steps[i].decimetres) * 100000U / micrometresPerPixel);
    if (pixels > most && i > 0) break;
    out.pixels = pixels;
    int n = 0;
    for (; steps[i].label[n] != '\0'; ++n) out.label[n] = steps[i].label[n];
    out.label[n] = '\0';
  }
  return out;
}

inline int compare(const char* a, const char* b) {
  while (*a != '\0' && *a == *b) {
    ++a;
    ++b;
  }
  return static_cast<uint8_t>(*a) - static_cast<uint8_t>(*b);
}

inline uint32_t hash(const char* s) {
  uint32_t h = 2166136261U;
  for (; *s != '\0'; ++s) h = (h ^ static_cast<uint8_t>(*s)) * 16777619U;
  return h;
}

inline bool isMap(const char* name, const int n) {
  constexpr char kEnd[] = ".cdmap";
  if (n <= 6 || name[0] == '.') return false;
  for (int i = 0; i < 6; ++i) {
    const char c = name[n - 6 + i];
    if ((c >= 'A' && c <= 'Z' ? c + 32 : c) != kEnd[i]) return false;
  }
  return true;
}

}  // namespace maps
