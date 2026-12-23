// Draws a card's number as the barcode a shop's scanner reads: ten kinds of
// stripes and the four common squares. Written from the symbols' published
// rules, with no memory of its own beyond the picture. GPL-3.0-or-later.
#pragma once

#include <stdint.h>

#include "pdf417_patterns.h"

namespace codes {

enum Type : uint8_t {
  None, Code128, Code39, Code93, Codabar, Ean13, Ean8, UpcA, UpcE, Itf, Qr, Aztec, DataMatrix, Pdf417, kTypes
};
struct Name {
  const char* id;  // as Catima writes it
  const char* title;
};
constexpr Name kNames[kTypes] = {
    {"", "No barcode"},   {"CODE_128", "Code 128"}, {"CODE_39", "Code 39"}, {"CODE_93", "Code 93"},         {"CODABAR", "Codabar"},
    {"EAN_13", "EAN-13"}, {"EAN_8", "EAN-8"},       {"UPC_A", "UPC-A"},     {"UPC_E", "UPC-E"},             {"ITF", "ITF (2 of 5)"},
    {"QR_CODE", "QR code"}, {"AZTEC", "Aztec"},     {"DATA_MATRIX", "Data Matrix"}, {"PDF_417", "PDF417"},
};

constexpr int kBytes = 4096;

// One picture: rows padded to whole bytes, a set bit for black. A code of
// stripes is one row tall.
struct Picture {
  int w;
  int h;
  int stride;
  uint8_t bits[kBytes];
  bool open(const int width, const int height) {
    w = width;
    h = height;
    stride = (w + 7) / 8;
    if (w <= 0 || h <= 0 || stride * h > kBytes) return false;
    for (int i = 0; i < stride * h; ++i) bits[i] = 0;
    return true;
  }
  bool at(const int x, const int y) const { return (bits[y * stride + x / 8] >> (7 - x % 8) & 1) != 0; }
  void set(const int x, const int y, const bool on = true) {
    const uint8_t m = static_cast<uint8_t>(0x80 >> x % 8);
    uint8_t& b = bits[y * stride + x / 8];
    b = static_cast<uint8_t>(on ? b | m : b & ~m);
  }
};

inline int length(const char* s) {
  int n = 0;
  while (s[n] != '\0') ++n;
  return n;
}
inline bool isDigit(const char c) { return c >= '0' && c <= '9'; }
inline bool allDigits(const char* s) {
  if (*s == '\0') return false;
  for (; *s != '\0'; ++s) {
    if (!isDigit(*s)) return false;
  }
  return true;
}
inline int find(const char* in, const char c) {
  for (int i = 0; in[i] != '\0'; ++i) {
    if (in[i] == c) return i;
  }
  return -1;
}

// ---- Stripes --------------------------------------------------------------------

constexpr int kMaxStripes = 1600;

struct Stripes {
  Picture& p;
  int x = 0;
  bool full = false;
  explicit Stripes(Picture& to) : p(to) { p.open(kMaxStripes, 1); }
  void put(const int width, const bool black) {
    for (int i = 0; i < width; ++i, ++x) {
      if (x >= kMaxStripes) {
        full = true;
        return;
      }
      if (black) p.set(x, 0);
    }
  }
  // The low `n` bits of a pattern, first the highest.
  void bits(const uint32_t pattern, const int n) {
    for (int i = n - 1; i >= 0; --i) put(1, (pattern >> i & 1) != 0);
  }
  bool done() {
    p.w = x;
    p.stride = (x + 7) / 8;
    return x > 0 && !full;
  }
};

// The widths of Code 128's bars and spaces, by value.
constexpr char kCode128[107][8] = {
    "212222", "222122", "222221", "121223", "121322", "131222", "122213", "122312", "132212", "221213", "221312", "231212",
    "112232", "122132", "122231", "113222", "123122", "123221", "223211", "221132", "221231", "213212", "223112", "312131",
    "311222", "321122", "321221", "312212", "322112", "322211", "212123", "212321", "232121", "111323", "131123", "131321",
    "112313", "132113", "132311", "211313", "231113", "231311", "112133", "112331", "132131", "113123", "113321", "133121",
    "313121", "211331", "231131", "213113", "213311", "213131", "311123", "311321", "331121", "312113", "312311", "332111",
    "314111", "221411", "431111", "111224", "111422", "121124", "121421", "141122", "141221", "112214", "112412", "122114",
    "122411", "142112", "142211", "241211", "221114", "413111", "241112", "134111", "111242", "121142", "121241", "114212",
    "124112", "124211", "411212", "421112", "421211", "212141", "214121", "412121", "111143", "111341", "131141", "114113",
    "114311", "411113", "411311", "113141", "114131", "311141", "411131", "211412", "211214", "211232", "2331112"};

inline bool code128(const char* s, Picture& p) {
  Stripes out(p);
  int sum = 0;
  int place = 0;
  const auto value = [&](const int v) {
    sum += v * (place == 0 ? 1 : place);
    ++place;
    bool black = true;
    for (const char* w = kCode128[v]; *w != '\0'; ++w, black = !black) out.put(*w - '0', black);
  };
  const auto digits = [](const char* q) {
    int n = 0;
    while (isDigit(q[n])) ++n;
    return n;
  };
  int set = 0;  // 'A', 'B' or 'C'
  while (*s != '\0') {
    const uint8_t c = static_cast<uint8_t>(*s);
    if (c > 126) return false;
    // Pairs of digits are worth it for four at an end, or six in between.
    const int run = digits(s);
    int want;
    if (set == 'C' && run >= 2) {
      want = 'C';
    } else if (run >= (set == 0 || s[run] == '\0' ? 4 : 6) || (set == 0 && run == 2 && s[2] == '\0')) {
      want = run % 2 == 0 || set == 'C' ? 'C' : set == 0 ? 'B' : set;
    } else {
      want = c < 32 ? 'A' : c >= 96 ? 'B' : set == 'A' ? 'A' : 'B';
    }
    if (want != set) {
      if (set == 0) {
        value(want == 'A' ? 103 : want == 'B' ? 104 : 105);
      } else {
        value(want == 'A' ? 101 : want == 'B' ? 100 : 99);
      }
      set = want;
    }
    if (set == 'C') {
      value((s[0] - '0') * 10 + s[1] - '0');
      s += 2;
    } else {
      value(c < 32 ? c + 64 : c - 32);
      ++s;
    }
  }
  if (place == 0) return false;
  value(sum % 103);
  value(106);
  return out.done();
}

inline bool code39(const char* s, Picture& p) {
  static const char kLetters[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ-. $/+%";
  static const uint16_t kPatterns[] = {0x034, 0x121, 0x061, 0x160, 0x031, 0x130, 0x070, 0x025, 0x124, 0x064, 0x109,
                                       0x049, 0x148, 0x019, 0x118, 0x058, 0x00D, 0x10C, 0x04C, 0x01C, 0x103, 0x043,
                                       0x142, 0x013, 0x112, 0x052, 0x007, 0x106, 0x046, 0x016, 0x181, 0x0C1, 0x1C0,
                                       0x091, 0x190, 0x0D0, 0x085, 0x184, 0x0C4, 0x0A8, 0x0A2, 0x08A, 0x02A};
  Stripes out(p);
  const auto letter = [&](const int pattern) {
    for (int i = 0; i < 9; ++i) out.put((pattern >> (8 - i) & 1) != 0 ? 2 : 1, i % 2 == 0);
  };
  if (*s == '\0') return false;
  letter(0x094);
  for (; *s != '\0'; ++s) {
    const int i = find(kLetters, *s);
    if (i < 0) return false;
    out.put(1, false);
    letter(kPatterns[i]);
  }
  out.put(1, false);
  letter(0x094);
  return out.done();
}

inline bool code93(const char* s, Picture& p) {
  static const char kLetters[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ-. $/+%";
  static const uint16_t kPatterns[] = {0x114, 0x148, 0x144, 0x142, 0x128, 0x124, 0x122, 0x150, 0x112, 0x10A, 0x1A8, 0x1A4,
                                       0x1A2, 0x194, 0x192, 0x18A, 0x168, 0x164, 0x162, 0x134, 0x11A, 0x158, 0x14C, 0x146,
                                       0x12C, 0x116, 0x1B4, 0x1B2, 0x1AC, 0x1A6, 0x196, 0x19A, 0x16C, 0x166, 0x136, 0x13A,
                                       0x12E, 0x1D4, 0x1D2, 0x1CA, 0x16E, 0x176, 0x1AE, 0x126, 0x1DA, 0x1D6, 0x132};
  constexpr int kStar = 0x15E;
  const int n = length(s);
  if (n == 0) return false;
  int c = 0;
  int k = 0;
  for (int i = 0; i < n; ++i) {
    const int v = find(kLetters, s[i]);
    if (v < 0) return false;
    c += v * ((n - 1 - i) % 20 + 1);
    k += v * ((n - i) % 15 + 1);
  }
  c %= 47;
  k = (k + c) % 47;
  Stripes out(p);
  out.bits(kStar, 9);
  for (int i = 0; i < n; ++i) out.bits(kPatterns[find(kLetters, s[i])], 9);
  out.bits(kPatterns[c], 9);
  out.bits(kPatterns[k], 9);
  out.bits(kStar, 9);
  out.put(1, true);
  return out.done();
}

inline bool codabar(const char* s, Picture& p) {
  static const char kLetters[] = "0123456789-$:/.+ABCD";
  static const uint8_t kPatterns[] = {0x03, 0x06, 0x09, 0x60, 0x12, 0x42, 0x21, 0x24, 0x30, 0x48,
                                      0x0C, 0x18, 0x45, 0x51, 0x54, 0x15, 0x1A, 0x29, 0x0B, 0x0E};
  Stripes out(p);
  const auto letter = [&](const int i) {
    for (int k = 0; k < 7; ++k) out.put((kPatterns[i] >> (6 - k) & 1) != 0 ? 2 : 1, k % 2 == 0);
  };
  const auto value = [](char c) {
    if (c >= 'a' && c <= 'd') c = static_cast<char>(c - 32);
    return find(kLetters, c);
  };
  const int n = length(s);
  if (n == 0) return false;
  // Its first and last letters may be written down with it, or not.
  const bool ends = n > 2 && value(s[0]) >= 16 && value(s[n - 1]) >= 16;
  letter(ends ? value(s[0]) : 16);
  for (int i = ends ? 1 : 0; i < (ends ? n - 1 : n); ++i) {
    const int v = value(s[i]);
    if (v < 0 || v >= 16) return false;
    out.put(1, false);
    letter(v);
  }
  out.put(1, false);
  letter(ends ? value(s[n - 1]) : 16);
  return out.done();
}

inline bool itf(const char* s, Picture& p) {
  static const uint8_t kWide[] = {0x06, 0x11, 0x09, 0x18, 0x05, 0x14, 0x0C, 0x03, 0x12, 0x0A};
  if (!allDigits(s)) return false;
  Stripes out(p);
  out.bits(0xA, 4);
  int a = length(s) % 2 != 0 ? 0 : *s++ - '0';  // an odd one gets a nought in front
  for (;;) {
    const int b = *s++ - '0';
    for (int i = 4; i >= 0; --i) {
      out.put((kWide[a] >> i & 1) != 0 ? 3 : 1, true);
      out.put((kWide[b] >> i & 1) != 0 ? 3 : 1, false);
    }
    if (*s == '\0') break;
    a = *s++ - '0';
  }
  out.bits(0x1D, 5);
  return out.done();
}

// The check digit after n digits of an EAN or UPC number.
inline char check(const char* s, const int n) {
  int sum = 0;
  for (int i = 0; i < n; ++i) sum += (s[i] - '0') * ((n - i) % 2 != 0 ? 3 : 1);
  return static_cast<char>('0' + (10 - sum % 10) % 10);
}
constexpr uint8_t kEan[] = {0x0D, 0x19, 0x13, 0x3D, 0x23, 0x31, 0x2F, 0x3B, 0x37, 0x0B};
inline int eanLeft(const char d, const bool even) {
  const int odd = kEan[d - '0'];
  if (!even) return odd;
  // The even patterns are the right-hand ones backwards.
  int r = 0;
  for (int i = 0; i < 7; ++i) r = r << 1 | ((~odd & 0x7F) >> i & 1);
  return r;
}

// Digits of `s` with the check digit at the end, added when it is missing.
inline bool checked(const char* s, const int size, char* out) {
  const int n = length(s);
  if (!allDigits(s) || (n != size && n != size - 1)) return false;
  for (int i = 0; i < size - 1; ++i) out[i] = s[i];
  out[size - 1] = check(s, size - 1);
  out[size] = '\0';
  return n < size || s[size - 1] == out[size - 1];
}

inline bool ean13(const char* s, Picture& p) {
  static const uint8_t kParity[] = {0x00, 0x0B, 0x0D, 0x0E, 0x13, 0x19, 0x1C, 0x15, 0x16, 0x1A};
  char d[14];
  if (!checked(s, 13, d)) return false;
  Stripes out(p);
  out.bits(5, 3);
  for (int i = 1; i <= 6; ++i) out.bits(static_cast<uint32_t>(eanLeft(d[i], (kParity[d[0] - '0'] >> (6 - i) & 1) != 0)), 7);
  out.bits(0xA, 5);
  for (int i = 7; i <= 12; ++i) out.bits(~kEan[d[i] - '0'] & 0x7Fu, 7);
  out.bits(5, 3);
  return out.done();
}
inline bool ean8(const char* s, Picture& p) {
  char d[9];
  if (!checked(s, 8, d)) return false;
  Stripes out(p);
  out.bits(5, 3);
  for (int i = 0; i < 4; ++i) out.bits(kEan[d[i] - '0'], 7);
  out.bits(0xA, 5);
  for (int i = 4; i < 8; ++i) out.bits(~kEan[d[i] - '0'] & 0x7Fu, 7);
  out.bits(5, 3);
  return out.done();
}
inline bool upcA(const char* s, Picture& p) {
  char d[14];
  if (!checked(s, 12, d + 1)) return false;
  d[0] = '0';
  return ean13(d, p);
}
inline bool upcE(const char* s, Picture& p) {
  static const uint8_t kParity[] = {0x38, 0x34, 0x32, 0x31, 0x2C, 0x26, 0x23, 0x2A, 0x29, 0x25};
  // Six digits, or with the number system before them and the check after.
  char d[9];
  const int n = length(s);
  if (!allDigits(s) || n < 6 || n > 8) return false;
  d[0] = n == 6 ? '0' : s[0];
  if (d[0] > '1') return false;
  for (int i = 0; i < 6; ++i) d[1 + i] = s[(n == 6 ? 0 : 1) + i];
  // The check digit is the one of the long number it stands for.
  char a[12];
  const char last = d[6];
  a[0] = d[0];
  a[1] = d[1];
  a[2] = d[2];
  for (int i = 3; i < 11; ++i) a[i] = '0';
  if (last <= '2') {
    a[3] = last;
    a[8] = d[3];
    a[9] = d[4];
    a[10] = d[5];
  } else {
    a[3] = d[3];
    if (last == '3') {
      a[9] = d[4];
      a[10] = d[5];
    } else {
      a[4] = d[4];
      if (last == '4') {
        a[10] = d[5];
      } else {
        a[5] = d[5];
        a[10] = last;
      }
    }
  }
  const char c = check(a, 11);
  if (n == 8 && s[7] != c) return false;
  int parity = kParity[c - '0'];
  if (d[0] == '1') parity ^= 0x3F;
  Stripes out(p);
  out.bits(5, 3);
  for (int i = 0; i < 6; ++i) out.bits(static_cast<uint32_t>(eanLeft(d[1 + i], (parity >> (5 - i) & 1) != 0)), 7);
  out.bits(0x15, 6);
  return out.done();
}

// ---- Reed and Solomon's check words ------------------------------------------------------

// Arithmetic in a field of 2^bits elements.
struct Field {
  int bits;
  int poly;
  int mul(int a, int b) const {
    int r = 0;
    for (; b != 0; b >>= 1) {
      if ((b & 1) != 0) r ^= a;
      a <<= 1;
      if (a >> bits != 0) a ^= poly;
    }
    return r;
  }
};
constexpr int kMaxChecks = 700;

// Makes n check words for the words push() is given, first root 2^first.
struct Checks {
  Field f;
  int n = 0;
  uint16_t gen[kMaxChecks];
  uint16_t rest[kMaxChecks];
  bool open(const Field& field, const int count, const int first) {
    f = field;
    n = count;
    if (n <= 0 || n > kMaxChecks) return false;
    for (int i = 0; i < n; ++i) gen[i] = 0;
    gen[n - 1] = 1;
    int root = 1;
    for (int i = 0; i < first; ++i) root = f.mul(root, 2);
    for (int i = 0; i < n; ++i) {
      for (int k = 0; k < n; ++k) {
        gen[k] = static_cast<uint16_t>(f.mul(gen[k], root));
        if (k + 1 < n) gen[k] ^= gen[k + 1];
      }
      root = f.mul(root, 2);
    }
    clear();
    return true;
  }
  void clear() {
    for (int i = 0; i < n; ++i) rest[i] = 0;
  }
  void push(const int word) {
    const int lead = word ^ rest[0];
    for (int i = 0; i + 1 < n; ++i) rest[i] = rest[i + 1];
    rest[n - 1] = 0;
    for (int i = 0; i < n; ++i) rest[i] ^= static_cast<uint16_t>(f.mul(gen[i], lead));
  }
};
// The app has no memory to spare for work that is soon done, and lends some.
#ifdef CARDS_LEAN
inline uint8_t* lent = nullptr;  // kLent bytes, aligned to 4
constexpr int kLent = sizeof(Checks) + 930 * 2;
inline Checks& checks() { return *reinterpret_cast<Checks*>(lent); }
#else
inline Checks& checks() {
  static Checks all;
  return all;
}
#endif

// A row of bits.
struct Bits {
  uint8_t* to;
  int cap;  // in bits
  int n = 0;
  bool full = false;
  Bits(uint8_t* out, const int bytes) : to(out), cap(bytes * 8) {
    for (int i = 0; i < bytes; ++i) to[i] = 0;
  }
  void put(const int v, const int bits) {
    for (int i = bits - 1; i >= 0; --i, ++n) {
      if (n >= cap) {
        full = true;
        return;
      }
      if ((v >> i & 1) != 0) to[n / 8] = static_cast<uint8_t>(to[n / 8] | 0x80 >> n % 8);
    }
  }
  bool at(const int i) const { return (to[i / 8] >> (7 - i % 8) & 1) != 0; }
  int word(const int from, const int bits) const {
    int v = 0;
    for (int i = 0; i < bits; ++i) v = v << 1 | (at(from + i) ? 1 : 0);
    return v;
  }
};
constexpr int kWork = 1600;
inline uint8_t work[kWork];
inline uint8_t work2[kWork];

// ---- QR ------------------------------------------------------------------------------------

namespace qr {

constexpr int kVersions = 20;
// Check words to a block, and blocks, for levels L and M.
constexpr uint8_t kEcc[2][kVersions] = {{7, 10, 15, 20, 26, 18, 20, 24, 30, 18, 20, 24, 26, 30, 22, 24, 28, 30, 28, 28},
                                        {10, 16, 26, 18, 24, 16, 18, 22, 22, 26, 30, 22, 22, 24, 24, 28, 28, 26, 26, 26}};
constexpr uint8_t kBlocks[2][kVersions] = {{1, 1, 1, 1, 1, 2, 2, 2, 2, 4, 4, 4, 4, 4, 6, 6, 6, 6, 7, 8},
                                           {1, 1, 1, 2, 2, 4, 4, 4, 5, 5, 5, 8, 9, 9, 10, 10, 11, 13, 14, 16}};

inline int words(const int v) {
  int n = (16 * v + 128) * v + 64;
  if (v >= 2) {
    const int a = v / 7 + 2;
    n -= (25 * a - 10) * a - 55;
    if (v >= 7) n -= 36;
  }
  return n / 8;
}
inline int dataWords(const int v, const int level) { return words(v) - kEcc[level][v - 1] * kBlocks[level][v - 1]; }

// The middle of alignment square i of a version, or -1.
inline int square(const int v, const int i) {
  const int a = v / 7 + 2;
  if (v == 1 || i >= a) return -1;
  if (i == 0) return 6;
  const int step = (v * 8 + a * 3 + 5) / (a * 4 - 4) * 2;
  return v * 4 + 17 - 7 - (a - 1 - i) * step;
}
// Whether a place belongs to the code's own marks and not to the data.
inline bool own(const int v, const int x, const int y) {
  const int size = v * 4 + 17;
  if (x == 6 || y == 6) return true;
  if ((x < 9 && y < 9) || (x >= size - 8 && y < 9) || (x < 9 && y >= size - 8)) return true;
  if (v >= 7 && ((x >= size - 11 && y < 6) || (y >= size - 11 && x < 6))) return true;
  for (int i = 0; square(v, i) >= 0; ++i) {
    const int dx = x - square(v, i);
    if (dx < -2 || dx > 2) continue;
    for (int k = 0; square(v, k) >= 0; ++k) {
      const int dy = y - square(v, k);
      if (dy < -2 || dy > 2) continue;
      const int last = v / 7 + 1;
      // None where the three big corners are.
      if (!((i == 0 && k == 0) || (i == 0 && k == last) || (i == last && k == 0))) return true;
    }
  }
  return false;
}
inline bool masked(const int mask, const int x, const int y) {
  switch (mask) {
    case 0: return (x + y) % 2 == 0;
    case 1: return y % 2 == 0;
    case 2: return x % 3 == 0;
    case 3: return (x + y) % 3 == 0;
    case 4: return (x / 3 + y / 2) % 2 == 0;
    case 5: return x * y % 2 + x * y % 3 == 0;
    case 6: return (x * y % 2 + x * y % 3) % 2 == 0;
    default: return ((x + y) % 2 + x * y % 3) % 2 == 0;
  }
}

inline void marks(Picture& p, const int v, const int level, const int mask) {
  const int size = p.w;
  for (int i = 0; i < size; ++i) {
    p.set(6, i, i % 2 == 0);
    p.set(i, 6, i % 2 == 0);
  }
  for (int i = 0; square(v, i) >= 0; ++i) {
    for (int k = 0; square(v, k) >= 0; ++k) {
      const int last = v / 7 + 1;
      if ((i == 0 && k == 0) || (i == 0 && k == last) || (i == last && k == 0)) continue;
      for (int dy = -2; dy <= 2; ++dy) {
        for (int dx = -2; dx <= 2; ++dx) {
          const bool ring = dx == -2 || dx == 2 || dy == -2 || dy == 2;
          p.set(square(v, i) + dx, square(v, k) + dy, ring || (dx == 0 && dy == 0));
        }
      }
    }
  }
  const int corner[3][2] = {{3, 3}, {size - 4, 3}, {3, size - 4}};
  for (const auto& c : corner) {
    for (int dy = -4; dy <= 4; ++dy) {
      for (int dx = -4; dx <= 4; ++dx) {
        const int x = c[0] + dx;
        const int y = c[1] + dy;
        if (x < 0 || y < 0 || x >= size || y >= size) continue;
        const int ax = dx < 0 ? -dx : dx;
        const int ay = dy < 0 ? -dy : dy;
        const int far = ax > ay ? ax : ay;
        p.set(x, y, far != 2 && far != 4);
      }
    }
  }
  const int data = (level == 0 ? 1 : 0) << 3 | mask;
  int rem = data;
  for (int i = 0; i < 10; ++i) rem = rem << 1 ^ (rem >> 9) * 0x537;
  const int bits = (data << 10 | rem) ^ 0x5412;
  const auto bit = [bits](const int i) { return (bits >> i & 1) != 0; };
  for (int i = 0; i <= 5; ++i) p.set(8, i, bit(i));
  p.set(8, 7, bit(6));
  p.set(8, 8, bit(7));
  p.set(7, 8, bit(8));
  for (int i = 9; i < 15; ++i) p.set(14 - i, 8, bit(i));
  for (int i = 0; i < 8; ++i) p.set(size - 1 - i, 8, bit(i));
  for (int i = 8; i < 15; ++i) p.set(8, size - 15 + i, bit(i));
  p.set(8, size - 8);
  if (v >= 7) {
    rem = v;
    for (int i = 0; i < 12; ++i) rem = rem << 1 ^ (rem >> 11) * 0x1F25;
    const long vb = static_cast<long>(v) << 12 | rem;
    for (int i = 0; i < 18; ++i) {
      p.set(size - 11 + i % 3, i / 3, (vb >> i & 1) != 0);
      p.set(i / 3, size - 11 + i % 3, (vb >> i & 1) != 0);
    }
  }
}

// How hard a picture is on a scanner, by the symbol's own rules.
inline int32_t trouble(const Picture& p) {
  int32_t bad = 0;
  int32_t dark = 0;
  const int size = p.w;
  for (int turn = 0; turn < 2; ++turn) {
    for (int a = 0; a < size; ++a) {
      int run = 0;
      bool was = false;
      uint32_t last = 0;
      for (int b = 0; b < size; ++b) {
        const bool on = turn == 0 ? p.at(b, a) : p.at(a, b);
        if (b > 0 && on == was) {
          ++run;
          if (run == 5) bad += 3;
          if (run > 5) ++bad;
        } else {
          run = 1;
        }
        was = on;
        last = (last << 1 | (on ? 1u : 0u)) & 0x7FF;
        if (b >= 10 && (last == 0x5D0 || last == 0x05D)) bad += 40;
        if (turn == 0) {
          dark += on;
          if (a > 0 && b > 0 && p.at(b - 1, a) == on && p.at(b, a - 1) == on && p.at(b - 1, a - 1) == on) bad += 3;
        }
      }
    }
  }
  const int32_t all = size * size;
  int32_t off = dark * 20 - all * 10;
  if (off < 0) off = -off;
  return bad + off / all * 10;
}

inline bool make(const char* s, Picture& p) {
  static const char kLetters[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ $%*+-./:";
  const int n = length(s);
  if (n == 0) return false;
  int mode = allDigits(s) ? 1 : 2;
  for (int i = 0; i < n && mode == 2; ++i) {
    if (find(kLetters, s[i]) < 0) mode = 4;
  }
  const int size = mode == 1 ? n / 3 * 10 + (n % 3 == 0 ? 0 : n % 3 * 3 + 1) : mode == 2 ? n / 2 * 11 + n % 2 * 6 : n * 8;
  int v = 1;
  int count = 0;
  for (;; ++v) {
    if (v > kVersions) return false;
    count = mode == 1 ? (v < 10 ? 10 : 12) : mode == 2 ? (v < 10 ? 9 : 11) : (v < 10 ? 8 : 16);
    if (4 + count + size <= dataWords(v, 0) * 8) break;
  }
  // The stronger check when it costs no size.
  const int level = 4 + count + size <= dataWords(v, 1) * 8 ? 1 : 0;
  Bits b(work, kWork);
  b.put(mode, 4);
  b.put(n, count);
  for (int i = 0; i < n;) {
    if (mode == 1) {
      int value = 0;
      int k = 0;
      for (; k < 3 && i < n; ++k) value = value * 10 + s[i++] - '0';
      b.put(value, k * 3 + 1);
    } else if (mode == 2) {
      int value = find(kLetters, s[i++]);
      if (i < n) {
        value = value * 45 + find(kLetters, s[i++]);
        b.put(value, 11);
      } else {
        b.put(value, 6);
      }
    } else {
      b.put(static_cast<uint8_t>(s[i++]), 8);
    }
  }
  const int data = dataWords(v, level);
  for (int i = 0; i < 4 && b.n < data * 8; ++i) b.put(0, 1);
  while (b.n % 8 != 0) b.put(0, 1);
  for (int pad = 0xEC; b.n < data * 8; pad ^= 0xEC ^ 0x11) b.put(pad, 8);

  // The blocks take turns, first with their data and then with their checks.
  const int all = words(v);
  const int blocks = kBlocks[level][v - 1];
  const int ecc = kEcc[level][v - 1];
  const int shorter = blocks - all % blocks;
  const int least = all / blocks - ecc;  // data in a shorter block
  if (!checks().open(Field{8, 0x11D}, ecc, 0)) return false;
  int from = 0;
  for (int k = 0; k < blocks; ++k) {
    const int own = least + (k >= shorter ? 1 : 0);
    checks().clear();
    for (int i = 0; i < own; ++i) {
      checks().push(work[from + i]);
      work2[i < least ? i * blocks + k : least * blocks + k - shorter] = work[from + i];
    }
    for (int i = 0; i < ecc; ++i) work2[data + i * blocks + k] = static_cast<uint8_t>(checks().rest[i]);
    from += own;
  }

  const int side = v * 4 + 17;
  if (!p.open(side, side)) return false;
  int at = 0;
  for (int right = side - 1; right >= 1; right -= 2) {
    if (right == 6) right = 5;
    for (int k = 0; k < side; ++k) {
      const bool up = ((right + 1) & 2) == 0;
      const int y = up ? side - 1 - k : k;
      for (int j = 0; j < 2; ++j) {
        const int x = right - j;
        if (own(v, x, y)) continue;
        if (at < all * 8 && (work2[at / 8] >> (7 - at % 8) & 1) != 0) p.set(x, y);
        ++at;
      }
    }
  }
  const auto flip = [&](const int mask) {
    for (int y = 0; y < side; ++y) {
      for (int x = 0; x < side; ++x) {
        if (masked(mask, x, y) && !own(v, x, y)) p.set(x, y, !p.at(x, y));
      }
    }
  };
  int best = 0;
  int32_t least2 = 0x7FFFFFFF;
  // Big ones take the first mask that suits: trying all is slow on a reader.
  const int tries = v <= 6 ? 8 : 2;
  for (int m = 0; m < tries; ++m) {
    flip(m);
    marks(p, v, level, m);
    const int32_t t = trouble(p);
    if (t < least2) {
      least2 = t;
      best = m;
    }
    flip(m);
  }
  flip(best);
  marks(p, v, level, best);
  return true;
}

}  // namespace qr

// ---- Data Matrix --------------------------------------------------------------------------------

namespace matrix {

struct Size {
  uint8_t side;
  uint8_t data;
  uint8_t ecc;
  uint8_t regions;  // to a side
};
constexpr Size kSizes[] = {{10, 3, 5, 1},    {12, 5, 7, 1},    {14, 8, 10, 1},   {16, 12, 12, 1},  {18, 18, 14, 1},
                           {20, 22, 18, 1},  {22, 30, 20, 1},  {24, 36, 24, 1},  {26, 44, 28, 1},  {32, 62, 36, 2},
                           {36, 86, 42, 2},  {40, 114, 48, 2}, {44, 144, 56, 2}, {48, 174, 68, 2}};

struct Placer {
  Picture& p;
  int n;        // the side without the finder marks
  int region;   // a region's side without them
  uint8_t* seen;
  int word = 0;
  void bit(int row, int col, const int which) {
    if (row < 0) {
      row += n;
      col += 4 - (n + 4) % 8;
    }
    if (col < 0) {
      col += n;
      row += 4 - (n + 4) % 8;
    }
    mark(row, col, (work[word] >> (8 - which) & 1) != 0);
  }
  void mark(const int row, const int col, const bool on) {
    const int i = row * n + col;
    seen[i / 8] = static_cast<uint8_t>(seen[i / 8] | 1 << i % 8);
    if (on) p.set(col + col / region * 2 + 1, row + row / region * 2 + 1);
  }
  bool taken(const int row, const int col) const { return (seen[(row * n + col) / 8] >> (row * n + col) % 8 & 1) != 0; }
  void shape(const int row, const int col) {
    bit(row - 2, col - 2, 1);
    bit(row - 2, col - 1, 2);
    bit(row - 1, col - 2, 3);
    bit(row - 1, col - 1, 4);
    bit(row - 1, col, 5);
    bit(row, col - 2, 6);
    bit(row, col - 1, 7);
    bit(row, col, 8);
    ++word;
  }
  void corner(const int8_t (&at)[8][2]) {
    for (int i = 0; i < 8; ++i) bit(at[i][0] < 0 ? n + at[i][0] : at[i][0], at[i][1] < 0 ? n + at[i][1] : at[i][1], i + 1);
    ++word;
  }
  void run() {
    static const int8_t k1[8][2] = {{-1, 0}, {-1, 1}, {-1, 2}, {0, -2}, {0, -1}, {1, -1}, {2, -1}, {3, -1}};
    static const int8_t k2[8][2] = {{-3, 0}, {-2, 0}, {-1, 0}, {0, -4}, {0, -3}, {0, -2}, {0, -1}, {1, -1}};
    static const int8_t k3[8][2] = {{-3, 0}, {-2, 0}, {-1, 0}, {0, -2}, {0, -1}, {1, -1}, {2, -1}, {3, -1}};
    static const int8_t k4[8][2] = {{-1, 0}, {-1, -1}, {0, -3}, {0, -2}, {0, -1}, {1, -3}, {1, -2}, {1, -1}};
    int row = 4;
    int col = 0;
    do {
      if (row == n && col == 0) corner(k1);
      if (row == n - 2 && col == 0 && n % 4 != 0) corner(k2);
      if (row == n - 2 && col == 0 && n % 8 == 4) corner(k3);
      if (row == n + 4 && col == 2 && n % 8 == 0) corner(k4);
      do {
        if (row < n && col >= 0 && !taken(row, col)) shape(row, col);
        row -= 2;
        col += 2;
      } while (row >= 0 && col < n);
      row += 1;
      col += 3;
      do {
        if (row >= 0 && col < n && !taken(row, col)) shape(row, col);
        row += 2;
        col -= 2;
      } while (row < n && col >= 0);
      row += 3;
      col += 1;
    } while (row < n || col < n);
    if (!taken(n - 1, n - 1)) {
      mark(n - 1, n - 1, true);
      mark(n - 2, n - 2, true);
    }
  }
};

inline bool make(const char* s, Picture& p) {
  int n = 0;
  if (*s == '\0') return false;
  while (*s != '\0') {
    if (n + 2 > 174) return false;
    const uint8_t c = static_cast<uint8_t>(*s);
    if (isDigit(s[0]) && isDigit(s[1])) {
      work[n++] = static_cast<uint8_t>((s[0] - '0') * 10 + s[1] - '0' + 130);
      s += 2;
      continue;
    }
    if (c >= 128) work[n++] = 235;
    work[n++] = static_cast<uint8_t>((c & 0x7F) + 1);
    ++s;
  }
  const Size* z = kSizes;
  while (z->data < n) ++z;
  for (int i = n; i < z->data; ++i) {
    int pad = 129;
    if (i > n) {
      pad += 149 * (i + 1) % 253 + 1;
      if (pad > 254) pad -= 254;
    }
    work[i] = static_cast<uint8_t>(pad);
  }
  if (!checks().open(Field{8, 0x12D}, z->ecc, 1)) return false;
  for (int i = 0; i < z->data; ++i) checks().push(work[i]);
  for (int i = 0; i < z->ecc; ++i) work[z->data + i] = static_cast<uint8_t>(checks().rest[i]);
  if (!p.open(z->side, z->side)) return false;
  const int region = z->side / z->regions - 2;
  for (int i = 0; i < z->side; ++i) {
    for (int r = 0; r < z->regions; ++r) {
      const int a = r * (region + 2);
      p.set(a, i);                                // the solid left and bottom
      p.set(i, a + region + 1);
      if (i % 2 == 0) p.set(i, a);                // and the dotted top and right
      if (i % 2 == 1) p.set(a + region + 1, i);
    }
  }
  for (int i = 0; i < 300; ++i) work2[i] = 0;
  Placer placer{p, region * z->regions, region, work2};
  placer.run();
  return true;
}

}  // namespace matrix

// ---- Aztec ------------------------------------------------------------------------------------------

namespace aztec {

inline int wordBits(const int layers) { return layers <= 2 ? 6 : layers <= 8 ? 8 : layers <= 22 ? 10 : 12; }
inline Field field(const int bits) {
  return Field{bits, bits == 4 ? 0x13 : bits == 6 ? 0x43 : bits == 8 ? 0x12D : bits == 10 ? 0x409 : 0x1069};
}

// Splits bits into words with no word all noughts or all ones. Answers the
// bits written.
inline int stuff(const Bits& in, const int word, Bits& out) {
  const int mask = (1 << word) - 2;
  for (int i = 0; i < in.n; i += word) {
    int v = 0;
    for (int j = 0; j < word; ++j) {
      if (i + j >= in.n || in.at(i + j)) v |= 1 << (word - 1 - j);
    }
    if ((v & mask) == mask) {
      out.put(v & mask, word);
      --i;
    } else if ((v & mask) == 0) {
      out.put(v | 1, word);
      --i;
    } else {
      out.put(v, word);
    }
  }
  return out.n;
}

inline bool make(const char* s, Picture& p) {
  const int n = length(s);
  if (n == 0 || n > 600) return false;
  Bits in(work, kWork);
  bool upper = true;
  for (int i = 0; i < n; ++i) upper = upper && (s[i] == ' ' || (s[i] >= 'A' && s[i] <= 'Z'));
  if (allDigits(s)) {
    in.put(30, 5);  // to digits
    for (int i = 0; i < n; ++i) in.put(s[i] - '0' + 2, 4);
  } else if (upper) {
    for (int i = 0; i < n; ++i) in.put(s[i] == ' ' ? 1 : s[i] - 'A' + 2, 5);
  } else {
    in.put(31, 5);  // bytes as they are
    if (n < 32) {
      in.put(n, 5);
    } else {
      in.put(0, 5);
      in.put(n - 31, 11);
    }
    for (int i = 0; i < n; ++i) in.put(static_cast<uint8_t>(s[i]), 8);
  }
  const int spare = in.n * 33 / 100 + 11;
  int layers = 0;
  bool compact = false;
  int room = 0;
  int word = 0;
  int filled = 0;
  for (int i = 0;; ++i) {
    if (i > 16) return false;
    compact = i <= 3;
    layers = compact ? i + 1 : i;
    room = ((compact ? 88 : 112) + 16 * layers) * layers;
    if (in.n + spare > room) continue;
    word = wordBits(layers);
    Bits out(work2, kWork);
    filled = stuff(in, word, out);
    if (out.full || (compact && filled > word * 64)) continue;
    if (filled + spare <= room - room % word) break;
  }
  const int data = filled / word;
  const int all = room / word;
  // The message: what does not fill a word first, then data, then checks.
  if (!checks().open(field(word), all - data, 1)) return false;
  {
    Bits stuffed(work2, 0);
    Bits out(work, kWork);
    out.put(0, room % word);
    for (int i = 0; i < data; ++i) {
      const int v = stuffed.word(i * word, word);
      checks().push(v);
      out.put(v, word);
    }
    for (int i = 0; i < all - data; ++i) out.put(checks().rest[i], word);
    if (out.full) return false;
  }
  uint8_t modeBytes[5];
  Bits mode(modeBytes, 5);
  mode.put(layers - 1, compact ? 2 : 5);
  mode.put(data - 1, compact ? 6 : 11);
  const int modeWords = compact ? 2 : 4;
  if (!checks().open(field(4), compact ? 5 : 6, 1)) return false;
  for (int i = 0; i < modeWords; ++i) checks().push(mode.word(i * 4, 4));
  for (int i = 0; i < checks().n; ++i) mode.put(checks().rest[i], 4);

  const int base = (compact ? 11 : 14) + layers * 4;
  const int side = compact ? base : base + 1 + 2 * ((base / 2 - 1) / 15);
  if (!p.open(side, side)) return false;
  const int mid = side / 2;
  // Where a row of the data lies once the grid's own lines are let in.
  const auto map = [&](const int i) {
    if (compact) return i;
    const int half = base / 2;
    if (i < half) {
      const int k = half - 1 - i;
      return mid - (k + k / 15) - 1;
    }
    const int k = i - half;
    return mid + (k + k / 15) + 1;
  };
  const Bits message(work, 0);
  int from = 0;
  for (int i = 0; i < layers; ++i) {
    const int row = (layers - i) * 4 + (compact ? 9 : 12);
    for (int j = 0; j < row; ++j) {
      for (int k = 0; k < 2; ++k) {
        const int b = from + j * 2 + k;
        if (message.at(b)) p.set(map(i * 2 + k), map(i * 2 + j));
        if (message.at(b + row * 2)) p.set(map(i * 2 + j), map(base - 1 - i * 2 - k));
        if (message.at(b + row * 4)) p.set(map(base - 1 - i * 2 - k), map(base - 1 - i * 2 - j));
        if (message.at(b + row * 6)) p.set(map(base - 1 - i * 2 - j), map(i * 2 + k));
      }
    }
    from += row * 8;
  }
  const int arm = compact ? 5 : 7;
  const int run = compact ? 7 : 10;
  for (int i = 0; i < run; ++i) {
    const int at = compact ? mid - 3 + i : mid - 5 + i + i / 5;
    if (mode.at(i)) p.set(at, mid - arm);
    if (mode.at(i + run)) p.set(mid + arm, at);
    if (mode.at(run * 3 - 1 - i)) p.set(at, mid + arm);
    if (mode.at(run * 4 - 1 - i)) p.set(mid - arm, at);
  }
  if (!compact) {
    for (int i = 0, j = 0; i < base / 2 - 1; i += 15, j += 16) {
      for (int k = mid & 1; k < side; k += 2) {
        p.set(mid - j, k);
        p.set(mid + j, k);
        p.set(k, mid - j);
        p.set(k, mid + j);
      }
    }
  }
  for (int i = 0; i < arm; i += 2) {
    for (int j = mid - i; j <= mid + i; ++j) {
      p.set(j, mid - i);
      p.set(j, mid + i);
      p.set(mid - i, j);
      p.set(mid + i, j);
    }
  }
  p.set(mid - arm, mid - arm);
  p.set(mid - arm + 1, mid - arm);
  p.set(mid - arm, mid - arm + 1);
  p.set(mid + arm, mid - arm);
  p.set(mid + arm, mid - arm + 1);
  p.set(mid + arm, mid + arm - 1);
  return true;
}

}  // namespace aztec

// ---- PDF417 -------------------------------------------------------------------------------------------

namespace pdf {

// The app keeps the table on the card and points this at it when it is needed.
#ifdef CARDS_LEAN
inline const uint16_t (*patterns)[929] = nullptr;
#else
constexpr const uint16_t (*patterns)[929] = kPdfPatterns;
#endif

inline uint16_t* words() {
#ifdef CARDS_LEAN
  return reinterpret_cast<uint16_t*>(lent + sizeof(Checks));
#else
  static uint16_t at[930];
  return at;
#endif
}

inline bool make(const char* s, Picture& p) {
  uint16_t* w = words();
  int n = 1;
  const int size = length(s);
  if (size == 0 || size > 700) return false;
  // Bytes: six of them make five words.
  w[n++] = size % 6 == 0 ? 924 : 901;
  int i = 0;
  for (; size - i >= 6; i += 6) {
    // One number of six bytes, taken apart in 900s from its three halves down.
    uint32_t v[3];
    for (int k = 0; k < 3; ++k) v[k] = static_cast<uint32_t>(static_cast<uint8_t>(s[i + k * 2]) << 8 | static_cast<uint8_t>(s[i + k * 2 + 1]));
    for (int k = 4; k >= 0; --k) {
      uint32_t left = 0;
      for (uint32_t& half : v) {
        const uint32_t whole = left << 16 | half;
        half = whole / 900;
        left = whole % 900;
      }
      w[n + k] = static_cast<uint16_t>(left);
    }
    n += 5;
  }
  for (; i < size; ++i) w[n++] = static_cast<uint8_t>(s[i]);
  const int level = n <= 40 ? 2 : n <= 160 ? 3 : n <= 320 ? 4 : 5;
  const int ecc = 2 << level;
  int columns = 1;
  int rows = 0;
  for (;; ++columns) {
    if (columns > 12) return false;
    rows = (n + ecc + columns - 1) / columns;
    if (rows < 3) rows = 3;
    // About three times as wide as it is tall, with rows three high.
    if (rows <= 90 && (17 * (columns + 4) + 1 >= rows * 3 * 2 || columns == 12)) break;
  }
  const int data = rows * columns - ecc;
  if (data + ecc > 928) return false;
  while (n < data) w[n++] = 900;
  w[0] = static_cast<uint16_t>(data);
  // Its check words are counted modulo 929, with the roots 3, 9, 27...
  uint16_t* gen = checks().gen;
  uint16_t* rest = checks().rest;
  for (int k = 0; k < ecc; ++k) gen[k] = rest[k] = 0;
  gen[0] = 1;  // here the lowest power first, without the leading 1
  int root = 1;
  for (int k = 0; k < ecc; ++k) {
    root = root * 3 % 929;
    // (x^k + ...)(x - root)
    for (int j = k; j >= 0; --j) {
      const int low = j > 0 ? gen[j - 1] : 0;
      const int own = j == k ? 1 : gen[j];
      if (j == k && k + 1 < ecc) gen[k + 1] = 0;
      gen[j] = static_cast<uint16_t>(((j == k ? (k > 0 ? low : 0) : low) + (929 - root) * own) % 929);
    }
  }
  for (int k = 0; k < data; ++k) {
    const int lead = (w[k] + rest[ecc - 1]) % 929;
    for (int j = ecc - 1; j >= 0; --j) {
      const int low = j > 0 ? rest[j - 1] : 0;
      rest[j] = static_cast<uint16_t>((low + 929 * 929 - lead * gen[j]) % 929);
    }
  }
  for (int k = 0; k < ecc; ++k) w[data + k] = static_cast<uint16_t>((929 - rest[ecc - 1 - k]) % 929);

  if (!p.open(17 * (columns + 4) + 1, rows)) return false;
  for (int y = 0; y < rows; ++y) {
    int x = 0;
    const auto bits = [&](const uint32_t v, const int count) {
      for (int k = count - 1; k >= 0; --k, ++x) {
        if ((v >> k & 1) != 0) p.set(x, y);
      }
    };
    const int c = y % 3;
    const int a = y / 3 * 30;
    const int of[3] = {(rows - 1) / 3, level * 3 + (rows - 1) % 3, columns - 1};
    bits(0x1FEA8, 17);
    bits(0x10000u | patterns[c][a + of[c]], 17);
    for (int k = 0; k < columns; ++k) bits(0x10000u | patterns[c][w[y * columns + k]], 17);
    bits(0x10000u | patterns[c][a + of[(c + 2) % 3]], 17);
    bits(0x3FA29, 18);
  }
  return true;
}

}  // namespace pdf

// Draws `s` as `type` into p. False when that kind cannot hold it.
inline bool make(const Type type, const char* s, Picture& p) {
  switch (type) {
    case Code128: return code128(s, p);
    case Code39: return code39(s, p);
    case Code93: return code93(s, p);
    case Codabar: return codabar(s, p);
    case Ean13: return ean13(s, p);
    case Ean8: return ean8(s, p);
    case UpcA: return upcA(s, p);
    case UpcE: return upcE(s, p);
    case Itf: return itf(s, p);
    case Qr: return qr::make(s, p);
    case Aztec: return aztec::make(s, p);
    case DataMatrix: return matrix::make(s, p);
    case Pdf417: return pdf::make(s, p);
    default: return false;
  }
}
inline bool isSquare(const Type t) { return t == Qr || t == Aztec || t == DataMatrix; }

// The kind a number typed in by hand most likely is.
inline Type guess(const char* s) {
  const int n = length(s);
  if (allDigits(s)) {
    if (n == 13 && check(s, 12) == s[12]) return Ean13;
    if (n == 12 && check(s, 11) == s[11]) return UpcA;
    if (n == 8 && check(s, 7) == s[7]) return Ean8;
  }
  return n > 24 ? Qr : Code128;
}

}  // namespace codes
