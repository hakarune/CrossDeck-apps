/* Arithmetic the compiler calls by name. The toolchain's own (libgcc for a chip
 * without the M extension, see LIBGCC in the Makefile) multiplies and divides a
 * bit at a time, and its floating point is built on that; the reader runs the
 * real instructions. Linked before libgcc, so these are the ones used.
 * tests/test_arith.c checks them. GPL-3.0-or-later. */
#include <stdint.h>

#ifdef ARITH_TEST /* other names on a computer, which has its own */
#define NAME(name) test##name
#else
#define NAME(name) name

uint32_t __mulsi3(uint32_t a, uint32_t b) { return a * b; }
uint32_t __udivsi3(uint32_t a, uint32_t b) { return a / b; }
uint32_t __umodsi3(uint32_t a, uint32_t b) { return a % b; }
int32_t __divsi3(int32_t a, int32_t b) { return a / b; }
int32_t __modsi3(int32_t a, int32_t b) { return a % b; }
/* libgcc's own pieces know it by this name too. */
uint32_t __hidden___udivsi3(uint32_t a, uint32_t b) { return a / b; }
#endif

typedef union {
  float value;
  uint32_t bits;
} Single;

/* The fraction at the top of the word with its leading 1, and the exponent of a
 * number too small to have one. */
static void normalize(uint32_t* fraction, int32_t* exponent) {
  *exponent = 1;
  while ((*fraction & 0x80000000u) == 0) {
    *fraction <<= 1;
    --*exponent;
  }
}

/* Packs sign, exponent and a fraction whose leading 1 is bit 31, with any bits
 * lost already kept as its lowest: to nearest, ties to even. */
static uint32_t pack(uint32_t sign, int32_t exponent, uint32_t fraction) {
  if (exponent >= 255) return sign | 0x7F800000u;
  if (exponent <= 0) {
    const int32_t shift = 1 - exponent;
    if (shift > 31) return sign;
    fraction = (fraction >> shift) | ((fraction << (32 - shift)) != 0);
    exponent = 0;
  } else {
    --exponent; /* the leading 1 adds it back */
  }
  uint32_t out = ((uint32_t)exponent << 23) + (fraction >> 8);
  const uint32_t rest = fraction & 0xFF;
  if (rest > 0x80 || (rest == 0x80 && (out & 1))) ++out; /* may carry into the exponent, rightly */
  return sign | out;
}

float NAME(__mulsf3)(float a, float b) {
  Single x, y, out;
  x.value = a;
  y.value = b;
  const uint32_t sign = (x.bits ^ y.bits) & 0x80000000u;
  int32_t ex = (x.bits >> 23) & 0xFF;
  int32_t ey = (y.bits >> 23) & 0xFF;
  uint32_t fx = x.bits << 8;
  uint32_t fy = y.bits << 8;
  if (ex == 255 || ey == 255) {
    const uint32_t mx = x.bits << 1;
    const uint32_t my = y.bits << 1;
    if (mx > 0xFF000000u || my > 0xFF000000u || mx == 0 || my == 0) {
      out.bits = 0x7FC00000u;
    } else {
      out.bits = sign | 0x7F800000u;
    }
    return out.value;
  }
  if (ex != 0) {
    fx |= 0x80000000u;
  } else if (fx == 0) {
    out.bits = sign;
    return out.value;
  } else {
    normalize(&fx, &ex);
  }
  if (ey != 0) {
    fy |= 0x80000000u;
  } else if (fy == 0) {
    out.bits = sign;
    return out.value;
  } else {
    normalize(&fy, &ey);
  }
  const uint64_t product = (uint64_t)fx * fy;
  uint32_t top = (uint32_t)(product >> 32) | ((uint32_t)product != 0);
  int32_t exponent = ex + ey - 126;
  if ((top & 0x80000000u) == 0) {
    top = (uint32_t)(product >> 31) | ((uint32_t)(product << 1) != 0);
    --exponent;
  }
  out.bits = pack(sign, exponent, top);
  return out.value;
}

static float add(uint32_t x, uint32_t y) {
  Single out;
  if ((x << 1) < (y << 1)) {
    const uint32_t swap = x;
    x = y;
    y = swap;
  }
  /* x is the larger. */
  const uint32_t sign = x & 0x80000000u;
  int32_t ex = (x >> 23) & 0xFF;
  int32_t ey = (y >> 23) & 0xFF;
  if (ex == 255) {
    const int nan = (x << 9) != 0 || (ey == 255 && ((x ^ y) >> 31));
    out.bits = nan ? 0x7FC00000u : x;
    return out.value;
  }
  if ((y << 1) == 0) {
    out.bits = (x << 1) == 0 ? (x & y) : x;
    return out.value;
  }
  /* Two bits of room above for a carry, six below. */
  uint32_t fx = (x & 0x7FFFFFu) << 6;
  uint32_t fy = (y & 0x7FFFFFu) << 6;
  if (ex != 0) fx |= 0x20000000u; else ex = 1;
  if (ey != 0) fy |= 0x20000000u; else ey = 1;
  const int32_t apart = ex - ey;
  if (apart > 0) fy = apart > 30 ? 1 : (fy >> apart) | ((fy << (32 - apart)) != 0);
  uint32_t sum = ((x ^ y) >> 31) ? fx - fy : fx + fy;
  if (sum == 0) {
    out.bits = 0;
    return out.value;
  }
  /* The leading 1 to bit 31: it starts at bit 29 when nothing moved. */
  ex += 2;
  while ((sum & 0xFF800000u) == 0) {
    sum <<= 8;
    ex -= 8;
  }
  while ((sum & 0x80000000u) == 0) {
    sum <<= 1;
    --ex;
  }
  out.bits = pack(sign, ex, sum);
  return out.value;
}

float NAME(__addsf3)(float a, float b) {
  Single x, y;
  x.value = a;
  y.value = b;
  return add(x.bits, y.bits);
}

float NAME(__subsf3)(float a, float b) {
  Single x, y;
  x.value = a;
  y.value = b;
  return add(x.bits, y.bits ^ 0x80000000u);
}
