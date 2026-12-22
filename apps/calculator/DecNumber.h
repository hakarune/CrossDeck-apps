// Exact decimal arithmetic for the calculator: the few operations its engine
// uses, under the names of the library CrossRetro links (decNumber), with no
// library. A number is a sign, up to 32 decimal digits and a power of ten.
// GPL-3.0-or-later.
#pragma once

#include <stdint.h>

namespace calc {

constexpr int DECNUMDIGITS = 32;

enum : uint32_t {
  DEC_Conversion_syntax = 1,
  DEC_Division_by_zero = 2,
  DEC_Division_undefined = 8,
  DEC_Invalid_operation = 0x80,
  DEC_Overflow = 0x200,
  DEC_Underflow = 0x2000,
};
enum : int { DEC_INIT_BASE = 0, DEC_ROUND_HALF_UP = 2 };

struct decContext {
  int digits = 12;
  int emax = 99;
  int emin = -99;
  int round = DEC_ROUND_HALF_UP;
  uint32_t traps = 0;
  uint32_t status = 0;
};
inline void decContextDefault(decContext* c, int) { *c = decContext{}; }

struct decNumber {
  enum Kind : uint8_t { Finite, Infinite, NotANumber };
  int digits = 1;  // how many of `d`, the most significant first
  int exponent = 0;
  bool negative = false;
  Kind kind = Finite;
  uint8_t d[DECNUMDIGITS] = {};
};

inline bool decNumberIsNaN(const decNumber* n) { return n->kind == decNumber::NotANumber; }
inline bool decNumberIsInfinite(const decNumber* n) { return n->kind == decNumber::Infinite; }
inline bool decNumberIsNegative(const decNumber* n) { return n->negative; }
inline bool decNumberIsZero(const decNumber* n) { return n->kind == decNumber::Finite && n->digits == 1 && n->d[0] == 0; }
inline void decNumberZero(decNumber* n) { *n = decNumber{}; }
inline void decNumberCopy(decNumber* out, const decNumber* n) { *out = *n; }
inline void decNumberCopyNegate(decNumber* out, const decNumber* n) {
  *out = *n;
  out->negative = !out->negative;
}
inline void decNumberGetBCD(const decNumber* n, uint8_t* out) {
  for (int i = 0; i < n->digits; ++i) out[i] = n->d[i];
}

namespace decimal {

// Takes `count` digits (with `more` when nonzero digits were already dropped
// after them), rounds them half up to the context and checks the range.
inline void finish(decNumber* out, const uint8_t* digits, int count, int exponent, const bool negative,
                   decContext* ctx) {
  int from = 0;
  while (from < count - 1 && digits[from] == 0) ++from;
  int n = count - from;
  *out = decNumber{};
  out->negative = negative;
  if (digits[from] == 0) {
    out->exponent = exponent < -ctx->emax ? -ctx->emax : exponent > 0 ? 0 : exponent;
    out->negative = false;
    return;
  }
  const int keep = n < ctx->digits ? n : ctx->digits;
  for (int i = 0; i < keep; ++i) out->d[i] = digits[from + i];
  exponent += n - keep;
  if (n > keep && digits[from + keep] >= 5) {
    int i = keep - 1;
    while (i >= 0 && out->d[i] == 9) out->d[i--] = 0;
    if (i >= 0) {
      ++out->d[i];
    } else {
      out->d[0] = 1;
      ++exponent;
    }
  }
  n = keep;
  out->digits = n;
  out->exponent = exponent;
  const int top = exponent + n - 1;
  if (top > ctx->emax) {
    ctx->status |= DEC_Overflow;
    out->kind = decNumber::Infinite;
  } else if (top < ctx->emin) {
    ctx->status |= DEC_Underflow;
  }
}

inline bool special(decNumber* out, const decNumber* a, const decNumber* b) {
  if (a->kind == decNumber::Finite && b->kind == decNumber::Finite) return false;
  *out = decNumber{};
  out->kind = decNumber::NotANumber;
  return true;
}

}  // namespace decimal

inline void decNumberPlus(decNumber* out, const decNumber* n, decContext* ctx) {
  if (n->kind != decNumber::Finite) {
    *out = *n;
    return;
  }
  decimal::finish(out, n->d, n->digits, n->exponent, n->negative, ctx);
}

inline void decNumberMultiply(decNumber* out, const decNumber* a, const decNumber* b, decContext* ctx) {
  if (decimal::special(out, a, b)) return;
  uint32_t sum[2 * DECNUMDIGITS] = {};
  const int n = a->digits + b->digits;
  for (int i = 0; i < a->digits; ++i) {
    for (int j = 0; j < b->digits; ++j) sum[i + j + 1] += static_cast<uint32_t>(a->d[i]) * b->d[j];
  }
  uint8_t digits[2 * DECNUMDIGITS];
  uint32_t carry = 0;
  for (int i = n - 1; i >= 0; --i) {
    carry += sum[i];
    digits[i] = static_cast<uint8_t>(carry % 10);
    carry /= 10;
  }
  decimal::finish(out, digits, n, a->exponent + b->exponent, a->negative != b->negative, ctx);
}

inline void decNumberDivide(decNumber* out, const decNumber* a, const decNumber* b, decContext* ctx) {
  if (decimal::special(out, a, b)) return;
  if (decNumberIsZero(b)) {
    ctx->status |= decNumberIsZero(a) ? DEC_Division_undefined : DEC_Division_by_zero;
    *out = decNumber{};
    out->kind = decNumberIsZero(a) ? decNumber::NotANumber : decNumber::Infinite;
    return;
  }
  // Long division, a digit at a time, until it comes out even or there are
  // enough digits to round.
  uint8_t digits[3 * DECNUMDIGITS] = {};
  uint8_t rest[DECNUMDIGITS + 1] = {};  // one digit longer than b
  const int m = b->digits + 1;
  int n = 0;
  int exponent = a->exponent - b->exponent;
  for (int i = 0;; ++i) {
    for (int k = 0; k + 1 < m; ++k) rest[k] = rest[k + 1];
    rest[m - 1] = i < a->digits ? a->d[i] : 0;
    if (i >= a->digits) --exponent;
    uint8_t q = 0;
    for (;;) {
      bool less = false;
      if (rest[0] == 0) {
        for (int k = 1; k < m; ++k) {
          if (rest[k] == b->d[k - 1]) continue;
          less = rest[k] < b->d[k - 1];
          break;
        }
      }
      if (less) break;
      int borrow = 0;
      for (int k = m - 1; k >= 0; --k) {
        int v = rest[k] - (k > 0 ? b->d[k - 1] : 0) - borrow;
        borrow = v < 0;
        rest[k] = static_cast<uint8_t>(v < 0 ? v + 10 : v);
      }
      ++q;
    }
    digits[n++] = q;
    bool zero = true;
    for (int k = 0; k < m; ++k) zero = zero && rest[k] == 0;
    if (i + 1 >= a->digits && zero) break;
    int first = 0;
    while (first < n && digits[first] == 0) ++first;
    if (i + 1 >= a->digits && n - first > ctx->digits + 1) break;
  }
  decimal::finish(out, digits, n, exponent, a->negative != b->negative, ctx);
}

inline void decNumberAdd(decNumber* out, const decNumber* a, const decNumber* b, decContext* ctx) {
  if (decimal::special(out, a, b)) return;
  if (decNumberIsZero(a) || decNumberIsZero(b)) {
    const decNumber copy = decNumberIsZero(a) ? *b : *a;
    decNumberPlus(out, &copy, ctx);
    return;
  }
  // A number too small to reach the last digit kept changes nothing.
  const int topA = a->exponent + a->digits;
  const int topB = b->exponent + b->digits;
  const int far = 2 * ctx->digits + 4;
  if (topA > topB + far || topB > topA + far) {
    const decNumber copy = topA > topB ? *a : *b;
    decNumberPlus(out, &copy, ctx);
    return;
  }
  constexpr int kWide = 5 * DECNUMDIGITS;
  uint8_t x[kWide] = {};
  uint8_t y[kWide] = {};
  const int low = a->exponent < b->exponent ? a->exponent : b->exponent;
  const int n = (topA > topB ? topA : topB) - low + 1;
  for (int i = 0; i < a->digits; ++i) x[n - (topA - low) + i] = a->d[i];
  for (int i = 0; i < b->digits; ++i) y[n - (topB - low) + i] = b->d[i];
  bool negative = a->negative;
  uint8_t* big = x;
  uint8_t* small = y;
  if (a->negative != b->negative) {
    for (int i = 0; i < n; ++i) {
      if (x[i] == y[i]) continue;
      if (x[i] < y[i]) {
        big = y;
        small = x;
        negative = b->negative;
      }
      break;
    }
  }
  int carry = 0;
  for (int i = n - 1; i >= 0; --i) {
    int v = a->negative == b->negative ? big[i] + small[i] + carry : big[i] - small[i] - carry;
    carry = 0;
    if (v > 9) v -= 10, carry = 1;
    if (v < 0) v += 10, carry = 1;
    big[i] = static_cast<uint8_t>(v);
  }
  decimal::finish(out, big, n, low, negative, ctx);
}

inline void decNumberSubtract(decNumber* out, const decNumber* a, const decNumber* b, decContext* ctx) {
  decNumber minus = *b;
  minus.negative = !minus.negative;
  decNumberAdd(out, a, &minus, ctx);
}

// Digits with an optional minus and point, as the keys give them.
inline void decNumberFromString(decNumber* out, const char* s, decContext* ctx) {
  uint8_t digits[DECNUMDIGITS] = {};
  int n = 0;
  int exponent = 0;
  const bool negative = *s == '-';
  if (negative) ++s;
  bool point = false;
  for (; *s != '\0'; ++s) {
    if (*s == '.') {
      point = true;
    } else if (*s >= '0' && *s <= '9' && n < DECNUMDIGITS) {
      digits[n++] = static_cast<uint8_t>(*s - '0');
      if (point) --exponent;
    } else {
      ctx->status |= DEC_Conversion_syntax;
    }
  }
  if (n == 0) digits[n++] = 0;
  decimal::finish(out, digits, n, exponent, negative, ctx);
}

}  // namespace calc
