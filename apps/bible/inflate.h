// Inflates a zlib stream (RFC 1950 and 1951) a piece at a time, in 32 KB of
// window and 3 KB of tables, and stops as soon as it has given enough.
// GPL-3.0-or-later.
#pragma once

#include <stdint.h>

namespace bible {

struct Inflate {
  static constexpr unsigned kWindow = 32768;
  static constexpr unsigned kPiece = 1024;  // what the sink is handed at once
  static constexpr int kFast = 9;           // codes up to this long are looked up

  struct Codes {
    uint16_t fast[1 << kFast];  // symbol << 4 | length, or 0
    uint16_t count[16];
    uint16_t symbol[288];
  };

  uint8_t window[kWindow];
  Codes letters;
  Codes distances;
  uint32_t hold;
  int bits;
  int missing;  // bits asked for past the end of the input
  uint32_t at;

  // False when the lengths do not make a code.
  static bool build(Codes& c, const uint8_t* lengths, const int n) {
    for (uint16_t& k : c.count) k = 0;
    for (uint16_t& f : c.fast) f = 0;
    for (int i = 0; i < n; ++i) ++c.count[lengths[i]];
    c.count[0] = 0;
    int left = 1;
    for (int len = 1; len < 16; ++len) {
      left = left * 2 - c.count[len];
      if (left < 0) return false;
    }
    uint16_t offset[16];
    uint16_t code[16];
    offset[1] = code[1] = 0;
    for (int len = 1; len < 15; ++len) {
      offset[len + 1] = static_cast<uint16_t>(offset[len] + c.count[len]);
      code[len + 1] = static_cast<uint16_t>((code[len] + c.count[len]) << 1);
    }
    for (int i = 0; i < n; ++i) {
      const int len = lengths[i];
      if (len == 0) continue;
      c.symbol[offset[len]++] = static_cast<uint16_t>(i);
      unsigned v = code[len]++;
      if (len > kFast) continue;
      unsigned turned = 0;
      for (int k = 0; k < len; ++k) {
        turned = turned << 1 | (v & 1);
        v >>= 1;
      }
      for (unsigned f = turned; f < 1u << kFast; f += 1u << len) c.fast[f] = static_cast<uint16_t>(i << 4 | len);
    }
    return true;
  }

  // `next` answers the input's next byte, or -1 at its end.
  template <class Next>
  void need(Next& next, const int n) {
    while (bits < n) {
      const int b = next();
      if (b < 0) {
        missing += 8;
      } else {
        hold |= static_cast<uint32_t>(b) << bits;
      }
      bits += 8;
    }
  }
  template <class Next>
  unsigned take(Next& next, const int n) {
    need(next, n);
    const unsigned v = hold & ((1u << n) - 1);
    hold >>= n;
    bits -= n;
    return v;
  }
  template <class Next>
  int decode(Next& next, const Codes& c) {
    need(next, 15);
    const unsigned e = c.fast[hold & ((1u << kFast) - 1)];
    if (e != 0) {
      hold >>= e & 15;
      bits -= static_cast<int>(e & 15);
      return static_cast<int>(e >> 4);
    }
    int code = 0;
    int first = 0;
    int index = 0;
    for (int len = 1; len < 16; ++len) {
      code |= static_cast<int>(hold >> (len - 1) & 1);
      const int count = c.count[len];
      if (code - count < first) {
        hold >>= len;
        bits -= len;
        return c.symbol[index + (code - first)];
      }
      index += count;
      first = (first + count) << 1;
      code <<= 1;
    }
    return -1;
  }

  template <class Next>
  bool readCodes(Next& next) {
    static const uint8_t kOrder[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
    const int nLetters = static_cast<int>(take(next, 5)) + 257;
    const int nDistances = static_cast<int>(take(next, 5)) + 1;
    const int nLengths = static_cast<int>(take(next, 4)) + 4;
    if (nLetters > 286 || nDistances > 30) return false;
    uint8_t lengths[320];
    for (uint8_t& l : lengths) l = 0;
    for (int i = 0; i < nLengths; ++i) lengths[kOrder[i]] = static_cast<uint8_t>(take(next, 3));
    if (!build(letters, lengths, 19)) return false;
    for (int i = 0; i < nLetters + nDistances;) {
      const int s = decode(next, letters);
      if (s < 0 || missing > bits) return false;
      if (s < 16) {
        lengths[i++] = static_cast<uint8_t>(s);
        continue;
      }
      uint8_t v = 0;
      if (s == 16) {
        if (i == 0) return false;
        v = lengths[i - 1];
      }
      int times = s == 16 ? 3 + static_cast<int>(take(next, 2))
                          : s == 17 ? 3 + static_cast<int>(take(next, 3)) : 11 + static_cast<int>(take(next, 7));
      if (i + times > nLetters + nDistances) return false;
      while (times-- > 0) lengths[i++] = v;
    }
    if (lengths[256] == 0) return false;
    return build(letters, lengths, nLetters) && build(distances, lengths + nLetters, nDistances);
  }

  // `sink(bytes, n)` takes the output and answers false when it wants no more.
  // False when the stream is damaged.
  template <class Next, class Sink>
  bool run(Next next, Sink sink) {
    static const uint16_t kLength[29] = {3,  4,  5,  6,  7,  8,  9,  10, 11,  13,  15,  17,  19,  23, 27,
                                         31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
    static const uint8_t kLengthBits[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
    static const uint16_t kDistance[30] = {1,   2,   3,   4,   5,   7,    9,    13,   17,   25,   33,   49,   65,    97,    129,
                                           193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
    hold = 0;
    bits = missing = 0;
    at = 0;
    bool wanted = true;
    const auto put = [&](const uint8_t c) {
      window[at++ & (kWindow - 1)] = c;
      if (at % kPiece == 0) wanted = sink(window + ((at - kPiece) & (kWindow - 1)), static_cast<int>(kPiece));
    };
    const unsigned method = take(next, 8);
    const unsigned flags = take(next, 8);
    if ((method & 15) != 8 || (method << 8 | flags) % 31 != 0 || (flags & 32) != 0) return false;
    for (bool last = false; !last && wanted;) {
      last = take(next, 1) != 0;
      const unsigned kind = take(next, 2);
      if (missing > bits) return false;
      if (kind == 0) {
        take(next, bits & 7);
        unsigned n = take(next, 16);
        if ((n ^ take(next, 16)) != 0xFFFF) return false;
        for (; n > 0 && wanted; --n) {
          put(static_cast<uint8_t>(take(next, 8)));
          if (missing > bits) return false;
        }
        continue;
      }
      if (kind == 3) return false;
      if (kind == 1) {
        uint8_t lengths[288];
        for (int i = 0; i < 288; ++i) lengths[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
        build(letters, lengths, 288);
        for (int i = 0; i < 30; ++i) lengths[i] = 5;
        build(distances, lengths, 30);
      } else if (!readCodes(next)) {
        return false;
      }
      while (wanted) {
        const int s = decode(next, letters);
        if (s < 0 || missing > bits) return false;
        if (s < 256) {
          put(static_cast<uint8_t>(s));
          continue;
        }
        if (s == 256) break;
        if (s > 285) return false;
        unsigned n = kLength[s - 257] + take(next, kLengthBits[s - 257]);
        const int d = decode(next, distances);
        if (d < 0 || d > 29) return false;
        const int extra = d < 4 ? 0 : (d >> 1) - 1;
        const unsigned back = kDistance[d] + take(next, extra);
        if (back > at || missing > bits) return false;
        // In runs that end where a piece does or the window wraps: most of the
        // time goes here.
        while (n > 0 && wanted) {
          const unsigned to = at & (kWindow - 1);
          const unsigned from = (at - back) & (kWindow - 1);
          unsigned run = kPiece - (at & (kPiece - 1));
          if (run > n) run = n;
          if (run > kWindow - from) run = kWindow - from;
          uint8_t* out = window + to;
          const uint8_t* in = window + from;
          for (const uint8_t* end = in + run; in < end;) *out++ = *in++;
          n -= run;
          at += run;
          if ((at & (kPiece - 1)) == 0) wanted = sink(window + ((at - kPiece) & (kWindow - 1)), static_cast<int>(kPiece));
        }
      }
    }
    if (wanted && at % kPiece != 0) sink(window + (at / kPiece * kPiece & (kWindow - 1)), static_cast<int>(at % kPiece));
    return true;
  }

  // SWORD's older LZSS: a ring of 4,096 bytes, started with spaces, and a flag
  // byte for every eight items, each a letter or a match of 3 to 18.
  template <class Next, class Sink>
  bool runLzss(Next next, Sink sink) {
    constexpr unsigned kRing = 4096;
    uint8_t* ring = window + kPiece;
    for (unsigned i = 0; i < kRing; ++i) ring[i] = i < kRing - 18 ? ' ' : 0;
    unsigned r = kRing - 18;
    int n = 0;
    bool wanted = true;
    const auto put = [&](const uint8_t c) {
      ring[r] = c;
      r = (r + 1) & (kRing - 1);
      window[n++] = c;
      if (n == static_cast<int>(kPiece)) {
        wanted = sink(window, n);
        n = 0;
      }
    };
    while (wanted) {
      int flags = next();
      if (flags < 0) break;
      for (int item = 0; item < 8 && wanted; ++item, flags >>= 1) {
        const int a = next();
        if (a < 0) break;
        if ((flags & 1) != 0) {
          put(static_cast<uint8_t>(a));
          continue;
        }
        const int b = next();
        if (b < 0) break;
        const unsigned from = static_cast<unsigned>(a | (b & 0xF0) << 4);
        for (int k = 0; k < (b & 15) + 3 && wanted; ++k) put(ring[(from + static_cast<unsigned>(k)) & (kRing - 1)]);
      }
    }
    if (wanted && n > 0) sink(window, n);
    return true;
  }
};

}  // namespace bible
