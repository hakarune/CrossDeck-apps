/* Host test for common/arith.c: against the computer's own floating point. GPL-3.0-or-later. */
#include <stdio.h>

#define ARITH_TEST
#include "../common/arith.c"

static uint32_t state = 12345;

static uint32_t roll(void) {
  state ^= state << 13;
  state ^= state >> 17;
  state ^= state << 5;
  return state;
}

static const uint32_t kOdd[] = {0,          0x80000000, 1,          0x80000001, 0x007FFFFF, 0x00800000, 0x00800001,
                                0x3F800000, 0xBF800000, 0x3F7FFFFF, 0x7F7FFFFF, 0xFF7FFFFF, 0x7F800000, 0xFF800000,
                                0x7FC00000, 0x4B000000, 0x4B7FFFFF, 0x33800000, 0x34000000};
#define ODD (sizeof kOdd / sizeof kOdd[0])

static int same(Single got, Single want) {
  const int nan = (want.bits << 1) > 0xFF000000u;
  return nan ? (got.bits << 1) > 0xFF000000u : got.bits == want.bits;
}

static long check(uint32_t a, uint32_t b) {
  Single x, y, got, want;
  long wrong = 0;
  x.bits = a;
  y.bits = b;
  volatile float p = x.value, q = y.value;
  got.value = test__mulsf3(p, q); want.value = p * q; wrong += !same(got, want);
  got.value = test__addsf3(p, q); want.value = p + q; wrong += !same(got, want);
  got.value = test__subsf3(p, q); want.value = p - q; wrong += !same(got, want);
  if (wrong) printf("FAIL %08x %08x\n", (unsigned)a, (unsigned)b);
  return wrong;
}

int main(void) {
  long wrong = 0, n = 0;
  for (unsigned i = 0; i < ODD; ++i) {
    for (unsigned j = 0; j < ODD; ++j, ++n) wrong += check(kOdd[i], kOdd[j]);
  }
  for (long i = 0; i < 4000000 && wrong < 20; ++i, n += 4) {
    const uint32_t a = roll(), b = roll();
    wrong += check(a, b);
    wrong += check(a, kOdd[i % ODD]);
    wrong += check(a, a ^ (b & 0x80FFFFFF));                                 /* near in size */
    wrong += check((a & 0x80FFFFFF) | 0x1F000000, (b & 0x80FFFFFF) | 0x1F000000); /* products too small */
  }
  printf("arith: %ld pairs, %ld failed\n", n, wrong);
  return wrong != 0;
}
