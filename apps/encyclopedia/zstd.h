// Unpacks one Zstandard frame (RFC 8878) made with a dictionary, in little
// memory: the frame, the dictionary and what is already unpacked all stay on
// the card and are read through one small cache of pages. Literals are
// decoded as they are used, so there is no buffer for them either.
// GPL-3.0-or-later.
#pragma once

#include <stdint.h>

namespace zstd {

// Pages of files, the least used given up first. Source answers
// read(file, page, to) with the number of bytes it put there.
constexpr int kPage = 1024;
constexpr int kWays = 4;

template <class Source, int kSets>
struct Pool {
  uint8_t data[kSets * kWays][kPage];
  uint32_t key[kSets * kWays];  // file << 24 | page, plus one; 0 is empty
  uint32_t used[kSets * kWays];
  uint16_t size[kSets * kWays];
  uint32_t clock;
  uint32_t misses;
  Source* source;
  bool failed;

  void open(Source& s) {
    source = &s;
    clock = misses = 0;
    failed = false;
    for (int i = 0; i < kSets * kWays; ++i) key[i] = 0;
  }
  void forget(const uint32_t file) {
    for (int i = 0; i < kSets * kWays; ++i) {
      if (key[i] != 0 && (key[i] - 1) >> 24 == file) key[i] = 0;
    }
  }
  // The page that holds a byte, and how much of it there is.
  const uint8_t* page(const uint32_t file, const uint32_t at, int& have) {
    const uint32_t number = at / kPage;
    const uint32_t k = (file << 24 | number) + 1;
    const int set = static_cast<int>((number + file * 5) % kSets) * kWays;
    int oldest = set;
    for (int i = set; i < set + kWays; ++i) {
      if (key[i] == k) {
        used[i] = ++clock;
        have = size[i];
        return data[i];
      }
      if (key[i] == 0) {
        if (key[oldest] != 0) oldest = i;
      } else if (key[oldest] != 0 && used[i] < used[oldest]) {
        oldest = i;
      }
    }
    ++misses;
    key[oldest] = 0;
    int got = source->read(file, number, data[oldest]);
    if (got < 0) {
      failed = true;
      got = 0;
    }
    for (int i = got; i < kPage; ++i) data[oldest][i] = 0;
    size[oldest] = static_cast<uint16_t>(got);
    used[oldest] = ++clock;
    key[oldest] = k;
    have = got;
    return data[oldest];
  }
  // False when the file ends first.
  bool copy(const uint32_t file, uint32_t at, uint8_t* to, int n) {
    while (n > 0) {
      int have = 0;
      const uint8_t* p = page(file, at, have);
      const int in = static_cast<int>(at % kPage);
      int k = have - in;
      if (k <= 0) return false;
      if (k > n) k = n;
      for (int i = 0; i < k; ++i) to[i] = p[in + i];
      to += k;
      at += static_cast<uint32_t>(k);
      n -= k;
    }
    return true;
  }
  int byte(const uint32_t file, const uint32_t at) {
    int have = 0;
    const uint8_t* p = page(file, at, have);
    const int in = static_cast<int>(at % kPage);
    return in < have ? p[in] : -1;
  }
};

struct Fse {
  uint16_t base;
  uint8_t symbol;
  uint8_t bits;
};

inline int highBit(uint32_t v) {
  int n = -1;
  while (v != 0) {
    v >>= 1;
    ++n;
  }
  return n;
}

// Builds the decoding table of `log` bits from the symbols' shares.
inline bool buildFse(Fse* table, const int16_t* share, const int symbols, const int log) {
  const int size = 1 << log;
  int high = size - 1;
  uint16_t next[53];
  for (int s = 0; s < symbols; ++s) {
    if (share[s] == -1) {
      if (high < 0) return false;
      table[high--].symbol = static_cast<uint8_t>(s);
      next[s] = 1;
    } else {
      next[s] = static_cast<uint16_t>(share[s]);
    }
  }
  const int step = (size >> 1) + (size >> 3) + 3;
  int at = 0;
  for (int s = 0; s < symbols; ++s) {
    for (int i = 0; i < share[s]; ++i) {
      table[at].symbol = static_cast<uint8_t>(s);
      do {
        at = (at + step) & (size - 1);
      } while (at > high);
    }
  }
  if (at != 0) return false;
  for (int i = 0; i < size; ++i) {
    const uint32_t n = next[table[i].symbol]++;
    const int bits = log - highBit(n);
    if (bits < 0 || n == 0) return false;
    table[i].bits = static_cast<uint8_t>(bits);
    table[i].base = static_cast<uint16_t>((n << bits) - static_cast<uint32_t>(size));
  }
  return true;
}

struct Extra {
  uint32_t base;
  uint8_t bits;
};
inline constexpr Extra kLiteralLength[36] = {
    {0, 0},   {1, 0},   {2, 0},   {3, 0},   {4, 0},    {5, 0},    {6, 0},    {7, 0},     {8, 0},     {9, 0},    {10, 0},    {11, 0},
    {12, 0},  {13, 0},  {14, 0},  {15, 0},  {16, 1},   {18, 1},   {20, 1},   {22, 1},    {24, 2},    {28, 2},   {32, 3},    {40, 3},
    {48, 4},  {64, 6},  {128, 7}, {256, 8}, {512, 9},  {1024, 10}, {2048, 11}, {4096, 12}, {8192, 13}, {16384, 14}, {32768, 15}, {65536, 16}};
inline Extra matchLength(const int code) {
  static constexpr Extra kLong[21] = {{35, 1},   {37, 1},   {39, 1},   {41, 1},   {43, 2},    {47, 2},    {51, 3},
                                      {59, 3},   {67, 4},   {83, 4},   {99, 5},   {131, 7},   {259, 8},   {515, 9},
                                      {1027, 10}, {2051, 11}, {4099, 12}, {8195, 13}, {16387, 14}, {32771, 15}, {65539, 16}};
  return code < 32 ? Extra{static_cast<uint32_t>(code + 3), 0} : kLong[code - 32];
}
inline constexpr int16_t kLiteralShare[36] = {4, 3, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 1, 1, 1, 2,  2,
                                              2, 2, 2, 2, 2, 2, 2, 3, 2, 1, 1, 1, 1, 1, -1, -1, -1, -1};
inline constexpr int16_t kMatchShare[53] = {1, 4, 3, 2, 2, 2, 2, 2, 2, 1, 1, 1, 1, 1, 1, 1,  1,  1,
                                            1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,  1,  1,  1,
                                            1, 1, 1, 1, 1, 1, 1, 1, 1, 1, -1, -1, -1, -1, -1, -1, -1};
inline constexpr int16_t kOffsetShare[29] = {1, 1, 1, 1, 1, 1, 2, 2, 2, 1,  1,  1,  1,  1, 1,
                                             1, 1, 1, 1, 1, 1, 1, 1, 1, -1, -1, -1, -1, -1};

// XXH64, whose low half ends every frame.
struct Hash {
  static constexpr uint64_t kA = 0x9E3779B185EBCA87u, kB = 0xC2B2AE3D27D4EB4Fu, kC = 0x165667B19E3779F9u,
                            kD = 0x85EBCA77C2B2AE63u, kE = 0x27D4EB2F165667C5u;
  uint64_t v[4];
  uint32_t total;
  static uint64_t turn(const uint64_t x, const int n) { return x << n | x >> (64 - n); }
  static uint64_t read(const uint8_t* p, const int n) {
    uint64_t x = 0;
    for (int i = n; i-- > 0;) x = x << 8 | p[i];
    return x;
  }
  static uint64_t round(const uint64_t a, const uint64_t in) { return turn(a + in * kB, 31) * kA; }
  void open() {
    v[0] = kA + kB;
    v[1] = kB;
    v[2] = 0;
    v[3] = 0 - kA;
    total = 0;
  }
  // Whole stripes of 32 bytes only; the rest goes to close().
  void put(const uint8_t* p, const int n) {
    for (int i = 0; i + 32 <= n; i += 32) {
      for (int k = 0; k < 4; ++k) v[k] = round(v[k], read(p + i + k * 8, 8));
    }
    total += static_cast<uint32_t>(n);
  }
  uint32_t close(const uint8_t* p, int n) {
    put(p, n & ~31);
    p += n & ~31;
    n &= 31;
    uint64_t h = kE;
    if (total >= 32) {
      h = turn(v[0], 1) + turn(v[1], 7) + turn(v[2], 12) + turn(v[3], 18);
      for (int k = 0; k < 4; ++k) h = (h ^ round(0, v[k])) * kA + kD;
    }
    h += total + static_cast<uint32_t>(n);
    for (; n >= 8; n -= 8, p += 8) h = turn(h ^ round(0, read(p, 8)), 27) * kA + kD;
    if (n >= 4) {
      h = turn(h ^ read(p, 4) * kA, 23) * kB + kC;
      p += 4;
      n -= 4;
    }
    for (; n > 0; --n) h = turn(h ^ *p++ * kE, 11) * kA;
    h = (h ^ h >> 33) * kB;
    h = (h ^ h >> 29) * kC;
    return static_cast<uint32_t>(h ^ h >> 32);
  }
};

enum : uint32_t { kFrame = 0, kDictionary = 1, kOutput = 2 };

// The frame is file 0 of the pool from byte `from`, the dictionary file 1, and
// what has been unpacked file 2. Sink answers write(chunk, data, size) for
// each kChunk bytes and for the last, shorter piece.
template <class Pages, class Sink>
struct Decoder {
  static constexpr int kChunk = 8 * 1024;

  uint8_t out[kChunk];
  uint32_t chunkStart;  // where out begins in the output
  int filled;
  Pages* pages;
  Sink* sink;
  uint32_t in;  // the next byte of the frame
  uint32_t end;
  uint32_t dictFrom, dictSize;
  uint32_t repeat[3];
  Hash hash;
  Fse literalTable[512], matchTable[512], offsetTable[256];
  int literalLog, matchLog, offsetLog;  // -1: none yet
  uint16_t huffman[2048];               // symbol << 8 | bits
  int huffmanLog;                       // 0: none yet
  uint8_t weights[256];

  // ---- Bits, read backwards from the end of a stream -------------------------

  struct Bits {
    Pages* pages;
    uint32_t file;
    uint32_t start, at;  // bytes [start, at) are still to come
    uint32_t held;       // the next bits, at the top
    int count;
    int past;  // bits asked for before the start
    uint8_t near[64];
    uint32_t nearFrom;

    bool open(Pages& p, const uint32_t f, const uint32_t from, const uint32_t size) {
      pages = &p;
      file = f;
      start = from;
      at = from + size;
      held = 0;
      count = past = 0;
      nearFrom = 0xFFFFFFFFu;
      if (size == 0) return false;
      const int last = p.byte(f, at - 1);
      if (last <= 0) return false;
      fill();
      skip(8 - highBit(static_cast<uint32_t>(last)));
      return true;
    }
    int next() {
      --at;
      const uint32_t from = at & ~63u;
      if (from != nearFrom) {
        int have = 0;
        const uint8_t* page = pages->page(file, from, have);
        const int in = static_cast<int>(from % kPage);
        for (int i = 0; i < 64; ++i) near[i] = page[in + i];
        nearFrom = from;
      }
      return near[at & 63];
    }
    void fill() {
      while (count <= 24) {
        if (at > start) {
          held |= static_cast<uint32_t>(next()) << (24 - count);
        } else {
          past += 8;
        }
        count += 8;
      }
    }
    uint32_t peek(const int n) const { return n == 0 ? 0 : held >> (32 - n); }
    void skip(const int n) {
      held = n >= 32 ? 0 : held << n;
      count -= n;
      if (count <= 16) fill();
    }
    // Up to 16 bits at once.
    uint32_t few(const int n) {
      const uint32_t v = peek(n);
      skip(n);
      return v;
    }
    uint32_t take(const int n) {
      if (n <= 16) return few(n);
      const uint32_t high = few(n - 16);
      return high << 16 | few(16);
    }
    bool over() const { return past > count; }   // read too far
    bool done() const { return past == count; }  // read exactly to the start
  };

  // ---- Reading the frame forwards ----------------------------------------------

  // Little-endian, up to 4 bytes.
  uint32_t number(const uint32_t file, const uint32_t at, const int n) {
    uint32_t v = 0;
    for (int i = n; i-- > 0;) {
      const int b = pages->byte(file, at + static_cast<uint32_t>(i));
      v = v << 8 | static_cast<uint32_t>(b < 0 ? 0 : b);
    }
    return v;
  }

  // The shares of an FSE table; answers the bytes it took, or 0.
  uint32_t readShares(const uint32_t file, const uint32_t from, const uint32_t limit, int16_t* share, int& symbols,
                      int& log, const int maxLog, const int maxSymbols) {
    uint32_t bit = 0;
    auto peek = [&](const int n) {
      return number(file, from + bit / 8, 4) >> (bit % 8) & ((1u << n) - 1);
    };
    log = static_cast<int>(peek(4)) + 5;
    bit = 4;
    if (log > maxLog) return 0;
    int left = (1 << log) + 1;
    int threshold = 1 << log;
    int bits = log + 1;
    symbols = 0;
    while (left > 1) {
      if (symbols >= maxSymbols || bit / 8 >= limit) return 0;
      const int most = 2 * threshold - 1 - left;
      int v = static_cast<int>(peek(bits - 1));
      if (v < most) {
        bit += static_cast<uint32_t>(bits - 1);
      } else {
        v = static_cast<int>(peek(bits));
        if (v >= threshold) v -= most;
        bit += static_cast<uint32_t>(bits);
      }
      --v;
      share[symbols++] = static_cast<int16_t>(v);
      left -= v < 0 ? -v : v;
      if (left < 1) return 0;
      while (left < threshold) {
        --bits;
        threshold >>= 1;
      }
      if (v == 0) {
        for (;;) {
          const int more = static_cast<int>(peek(2));
          bit += 2;
          for (int i = 0; i < more; ++i) {
            if (symbols >= maxSymbols) return 0;
            share[symbols++] = 0;
          }
          if (more < 3) break;
        }
      }
    }
    const uint32_t bytes = (bit + 7) / 8;
    return left == 1 && bytes <= limit ? bytes : 0;
  }

  // A Huffman table; answers the bytes it took, or 0.
  uint32_t readHuffman(const uint32_t file, const uint32_t from, const uint32_t limit) {
    const uint32_t head = number(file, from, 1);
    int count = 0;
    uint32_t took;
    if (head >= 128) {
      count = static_cast<int>(head) - 127;
      took = 1 + static_cast<uint32_t>(count + 1) / 2;
      if (took > limit) return 0;
      for (int i = 0; i < count; ++i) {
        const uint32_t b = number(file, from + 1 + static_cast<uint32_t>(i / 2), 1);
        weights[i] = static_cast<uint8_t>((i & 1) == 0 ? b >> 4 : b & 15);
      }
    } else {
      took = 1 + head;
      if (took > limit || head < 2) return 0;
      int16_t share[16];
      int symbols = 0;
      int log = 0;
      const uint32_t used = readShares(file, from + 1, head, share, symbols, log, 6, 13);
      Fse table[64];
      if (used == 0 || used >= head || !buildFse(table, share, symbols, log)) return 0;
      Bits bits;
      if (!bits.open(*pages, file, from + 1 + used, head - used)) return 0;
      uint32_t state[2];
      state[0] = bits.few(log);
      state[1] = bits.few(log);
      if (bits.over()) return 0;
      // Two states take turns until the stream has no bits for the next step.
      for (int turn = 0;; turn ^= 1) {
        if (count >= 254) return 0;
        const Fse& now = table[state[turn]];
        weights[count++] = now.symbol;
        state[turn] = now.base + bits.few(now.bits);
        if (bits.over()) {
          weights[count++] = table[state[turn ^ 1]].symbol;
          break;
        }
      }
    }
    uint32_t total = 0;
    for (int i = 0; i < count; ++i) {
      if (weights[i] > 12) return 0;
      if (weights[i] > 0) total += 1u << (weights[i] - 1);
    }
    if (total == 0) return 0;
    const int log = highBit(total) + 1;
    const uint32_t rest = (1u << log) - total;
    if (log > 11 || (rest & (rest - 1)) != 0) return 0;
    weights[count++] = static_cast<uint8_t>(highBit(rest) + 1);
    uint32_t at = 0;
    for (int w = 1; w <= log; ++w) {
      for (int s = 0; s < count; ++s) {
        if (weights[s] != w) continue;
        const uint16_t entry = static_cast<uint16_t>(s << 8 | (log + 1 - w));
        for (uint32_t i = 0; i < 1u << (w - 1); ++i) huffman[at++] = entry;
      }
    }
    if (at != 1u << log) return 0;
    huffmanLog = log;
    return took;
  }

  // ---- Writing -------------------------------------------------------------------

  bool flush() {
    if (!sink->write(static_cast<int>(chunkStart / kChunk), out, filled)) return false;
    hash.put(out, filled);
    chunkStart += static_cast<uint32_t>(filled);
    filled = 0;
    return true;
  }

  bool copyMatch(uint32_t distance, int n) {
    while (n > 0) {
      if (filled == kChunk && !flush()) return false;
      int k = kChunk - filled;
      if (k > n) k = n;
      uint8_t* to = out + filled;
      if (distance <= static_cast<uint32_t>(filled)) {
        const uint8_t* from = to - distance;
        for (int i = 0; i < k; ++i) to[i] = from[i];
      } else {
        const uint32_t here = chunkStart + static_cast<uint32_t>(filled);
        if (distance <= here) {
          const uint32_t from = here - distance;
          if (k > static_cast<int>(chunkStart - from)) k = static_cast<int>(chunkStart - from);
          if (!pages->copy(kOutput, from, to, k)) return false;
        } else {
          const uint32_t back = distance - here;
          if (back > dictSize) return false;
          if (k > static_cast<int>(back)) k = static_cast<int>(back);
          if (!pages->copy(kDictionary, dictFrom + dictSize - back, to, k)) return false;
        }
      }
      filled += k;
      n -= k;
    }
    return true;
  }

  // ---- Literals ------------------------------------------------------------------

  int literalKind;  // 0 raw, 1 one byte repeated, 2 Huffman
  uint32_t literalAt;
  int literalsLeft;
  int streams, streamLeft, streamSize;
  uint32_t streamBytes[4];
  Bits literalBits;

  bool copyLiterals(int n) {
    if (n > literalsLeft) return false;
    literalsLeft -= n;
    while (n > 0) {
      if (filled == kChunk && !flush()) return false;
      int k = kChunk - filled;
      if (k > n) k = n;
      uint8_t* to = out + filled;
      if (literalKind == 0) {
        if (!pages->copy(kFrame, literalAt, to, k)) return false;
        literalAt += static_cast<uint32_t>(k);
      } else if (literalKind == 1) {
        const uint8_t b = static_cast<uint8_t>(number(kFrame, literalAt, 1));
        for (int i = 0; i < k; ++i) to[i] = b;
      } else {
        if (streamLeft == 0) {
          if (streams > 0 && !literalBits.done()) return false;
          if (streams == 4) return false;
          if (streams > 0) literalAt += streamBytes[streams - 1];
          streamLeft = streams < 3 ? streamSize : literalsLeft + n;
          if (!literalBits.open(*pages, kFrame, literalAt, streamBytes[streams])) return false;
          ++streams;
        }
        if (k > streamLeft) k = streamLeft;
        const int shift = 32 - huffmanLog;
        for (int i = 0; i < k; ++i) {
          const uint32_t e = huffman[literalBits.held >> shift];
          to[i] = static_cast<uint8_t>(e >> 8);
          literalBits.skip(static_cast<int>(e & 0xFF));
        }
        streamLeft -= k;
        if (literalBits.over()) return false;
      }
      filled += k;
      n -= k;
    }
    return true;
  }

  // Reads the head of the literals; answers where they end, or 0.
  uint32_t openLiterals(const uint32_t from, const uint32_t limit) {
    const uint32_t head = number(kFrame, from, 4);
    const int kind = static_cast<int>(head & 3);
    const int form = static_cast<int>(head >> 2 & 3);
    if (kind < 2) {
      uint32_t bytes = 1;
      if ((form & 1) == 0) {
        literalsLeft = static_cast<int>(head >> 3 & 31);
      } else if (form == 1) {
        literalsLeft = static_cast<int>(head >> 4 & 0xFFF);
        bytes = 2;
      } else {
        literalsLeft = static_cast<int>(head >> 4 & 0xFFFFF);
        bytes = 3;
      }
      literalKind = kind;
      literalAt = from + bytes;
      const uint32_t to = literalAt + (kind == 0 ? static_cast<uint32_t>(literalsLeft) : 1);
      return to <= limit ? to : 0;
    }
    uint32_t size;
    uint32_t bytes = 3;
    if (form < 2) {
      literalsLeft = static_cast<int>(head >> 4 & 0x3FF);
      size = head >> 14 & 0x3FF;
    } else if (form == 2) {
      literalsLeft = static_cast<int>(head >> 4 & 0x3FFF);
      size = head >> 18;
      bytes = 4;
    } else {
      literalsLeft = static_cast<int>(head >> 4 & 0x3FFFF);
      size = head >> 22 | number(kFrame, from + 4, 1) << 10;
      bytes = 5;
    }
    literalKind = 2;
    literalAt = from + bytes;
    const uint32_t to = literalAt + size;
    if (to > limit || literalsLeft > 128 * 1024) return 0;
    if (kind == 2) {
      const uint32_t took = readHuffman(kFrame, literalAt, size);
      if (took == 0) return 0;
      literalAt += took;
      size -= took;
    } else if (huffmanLog == 0) {
      return 0;
    }
    streamLeft = 0;
    if (form == 0) {
      // One stream: act as if the first three were over.
      streams = 0;
      streamBytes[0] = size;
      streamSize = literalsLeft;
      return to;
    }
    if (size < 10) return 0;
    streamBytes[0] = number(kFrame, literalAt, 2);
    streamBytes[1] = number(kFrame, literalAt + 2, 2);
    streamBytes[2] = number(kFrame, literalAt + 4, 2);
    const uint32_t three = 6 + streamBytes[0] + streamBytes[1] + streamBytes[2];
    if (three >= size) return 0;
    streamBytes[3] = size - three;
    literalAt += 6;
    streamSize = (literalsLeft + 3) / 4;
    streams = 0;
    return to;
  }

  // ---- Sequences -----------------------------------------------------------------

  bool openTable(const int mode, uint32_t& at, const uint32_t limit, Fse* table, int& log, const int maxLog,
                 const int maxSymbols, const int16_t* usual, const int usualCount, const int usualLog) {
    if (mode == 0) {
      log = usualLog;
      return buildFse(table, usual, usualCount, usualLog);
    }
    if (mode == 1) {
      const uint32_t s = number(kFrame, at++, 1);
      if (at > limit || static_cast<int>(s) >= maxSymbols) return false;
      table[0] = Fse{0, static_cast<uint8_t>(s), 0};
      log = 0;
      return true;
    }
    if (mode == 2) {
      int16_t share[53];
      int symbols = 0;
      const uint32_t took = readShares(kFrame, at, limit - at, share, symbols, log, maxLog, maxSymbols);
      at += took;
      return took != 0 && buildFse(table, share, symbols, log);
    }
    return log >= 0;
  }

  bool block(const uint32_t from, const uint32_t limit) {
    uint32_t at = openLiterals(from, limit);
    if (at == 0 || at >= limit) return false;
    uint32_t count = number(kFrame, at++, 1);
    if (count >= 128) {
      if (count < 255) {
        count = (count - 128) << 8 | number(kFrame, at++, 1);
      } else {
        count = number(kFrame, at, 2) + 0x7F00;
        at += 2;
      }
    }
    if (count > 0) {
      const uint32_t modes = number(kFrame, at++, 1);
      if (!openTable(static_cast<int>(modes >> 6), at, limit, literalTable, literalLog, 9, 36, kLiteralShare, 36, 6) ||
          !openTable(static_cast<int>(modes >> 4 & 3), at, limit, offsetTable, offsetLog, 8, 32, kOffsetShare, 29, 5) ||
          !openTable(static_cast<int>(modes >> 2 & 3), at, limit, matchTable, matchLog, 9, 53, kMatchShare, 53, 6) ||
          at >= limit) {
        return false;
      }
      Bits bits;
      if (!bits.open(*pages, kFrame, at, limit - at)) return false;
      uint32_t ls = bits.few(literalLog);
      uint32_t os = bits.few(offsetLog);
      uint32_t ms = bits.few(matchLog);
      for (uint32_t i = 0; i < count; ++i) {
        const Fse l = literalTable[ls];
        const Fse m = matchTable[ms];
        const Fse o = offsetTable[os];
        if (o.symbol > 27) return false;
        uint32_t offset = (1u << o.symbol) + bits.take(o.symbol);
        const Extra me = matchLength(m.symbol);
        const uint32_t matched = me.base + bits.few(me.bits);
        const Extra le = kLiteralLength[l.symbol];
        const uint32_t literals = le.base + bits.few(le.bits);
        if (offset > 3) {
          offset -= 3;
          repeat[2] = repeat[1];
          repeat[1] = repeat[0];
          repeat[0] = offset;
        } else {
          const uint32_t which = offset - 1 + (literals == 0 ? 1 : 0);
          if (which > 0) {
            offset = which == 3 ? repeat[0] - 1 : repeat[which];
            if (which > 1) repeat[2] = repeat[1];
            repeat[1] = repeat[0];
            repeat[0] = offset;
          } else {
            offset = repeat[0];
          }
        }
        if (offset == 0 || bits.over()) return false;
        if (i + 1 < count) {
          ls = l.base + bits.few(l.bits);
          ms = m.base + bits.few(m.bits);
          os = o.base + bits.few(o.bits);
        }
        if (!copyLiterals(static_cast<int>(literals)) || !copyMatch(offset, static_cast<int>(matched))) return false;
      }
      if (!bits.done()) return false;
    } else if (at != limit) {
      return false;
    }
    if (!copyLiterals(literalsLeft)) return false;
    return literalKind != 2 || streams == 0 || literalBits.done();
  }

  // The dictionary: tables to start with, three offsets, then its text.
  bool openDictionary(const uint32_t size) {
    literalLog = matchLog = offsetLog = -1;
    huffmanLog = 0;
    repeat[0] = 1;
    repeat[1] = 4;
    repeat[2] = 8;
    dictFrom = 0;
    dictSize = size;
    if (size < 8 || number(kDictionary, 0, 4) != 0xEC30A437u) return true;  // text and nothing else
    uint32_t at = 8;
    uint32_t took = readHuffman(kDictionary, at, size - at);
    if (took == 0) return false;
    at += took;
    int16_t share[53];
    int symbols = 0;
    took = readShares(kDictionary, at, size - at, share, symbols, offsetLog, 8, 32);
    if (took == 0 || !buildFse(offsetTable, share, symbols, offsetLog)) return false;
    at += took;
    took = readShares(kDictionary, at, size - at, share, symbols, matchLog, 9, 53);
    if (took == 0 || !buildFse(matchTable, share, symbols, matchLog)) return false;
    at += took;
    took = readShares(kDictionary, at, size - at, share, symbols, literalLog, 9, 36);
    if (took == 0 || !buildFse(literalTable, share, symbols, literalLog)) return false;
    at += took;
    if (at + 12 > size) return false;
    for (int i = 0; i < 3; ++i) repeat[i] = number(kDictionary, at + static_cast<uint32_t>(i) * 4, 4);
    dictFrom = at + 12;
    dictSize = size - dictFrom;
    return true;
  }

  // Unpacks the frame of `size` bytes at `from`. Answers how many bytes came
  // out, or -1 for a damaged frame or a card that failed.
  int run(Pages& p, Sink& s, const uint32_t from, const uint32_t size, const uint32_t dictionary) {
    pages = &p;
    sink = &s;
    chunkStart = 0;
    filled = 0;
    hash.open();
    in = from;
    end = from + size;
    if (size < 9 || number(kFrame, in, 4) != 0xFD2FB528u || !openDictionary(dictionary)) return -1;
    const uint32_t d = number(kFrame, in + 4, 1);
    in += 5;
    const bool single = (d & 0x20) != 0;
    if ((d & 8) != 0) return -1;
    if (!single) ++in;
    static constexpr uint8_t kIdBytes[4] = {0, 1, 2, 4};
    in += kIdBytes[d & 3];
    in += (d >> 6) == 0 ? (single ? 1u : 0u) : 1u << (d >> 6);
    for (bool last = false; !last;) {
      if (in + 3 > end) return -1;
      const uint32_t head = number(kFrame, in, 3);
      in += 3;
      last = (head & 1) != 0;
      const int kind = static_cast<int>(head >> 1 & 3);
      const uint32_t n = head >> 3;
      if (n > 128 * 1024 || kind == 3 || in + (kind == 1 ? 1 : n) > end) return -1;
      if (kind == 2) {
        if (!block(in, in + n)) return -1;
        in += n;
      } else {
        literalKind = kind;
        literalAt = in;
        literalsLeft = static_cast<int>(n);
        if (!copyLiterals(static_cast<int>(n))) return -1;
        in += kind == 0 ? n : 1;
      }
    }
    const int whole = static_cast<int>(chunkStart) + filled;
    const uint32_t sum = hash.close(out, filled);
    if (filled > 0 && !sink->write(static_cast<int>(chunkStart / kChunk), out, filled)) return -1;
    if ((d & 4) != 0 && (in + 4 > end || number(kFrame, in, 4) != sum)) return -1;
    return p.failed ? -1 : whole;
  }
};

}  // namespace zstd
