// The pieces of the C library that CrossRetro's Hex rules call into, for the
// freestanding device build only. Hosted builds use the platform library.
// GPL-3.0-or-later.
#if defined(__STDC_HOSTED__) && __STDC_HOSTED__ == 0

#include <stdarg.h>
#include <stddef.h>

namespace {

void putChar(char* out, const size_t cap, size_t& pos, const char c) {
  if (pos + 1 < cap) out[pos] = static_cast<char>(c);
  ++pos;
}

void putUnsigned(char* out, const size_t cap, size_t& pos, unsigned long value) {
  char tmp[24];
  int n = 0;
  do {
    tmp[n++] = static_cast<char>('0' + static_cast<int>(value % 10ul));
    value /= 10ul;
  } while (value != 0ul && n < 24);
  while (n > 0) putChar(out, cap, pos, tmp[--n]);
}

void putSigned(char* out, const size_t cap, size_t& pos, const long value) {
  if (value < 0) {
    putChar(out, cap, pos, '-');
    const unsigned long mag = static_cast<unsigned long>(-(value + 1)) + 1ul;
    putUnsigned(out, cap, pos, mag);
    return;
  }
  putUnsigned(out, cap, pos, static_cast<unsigned long>(value));
}

float logApprox(float x) {
  int k = 0;
  while (x >= 2.0f) {
    x *= 0.5f;
    ++k;
  }
  while (x < 1.0f) {
    x *= 2.0f;
    --k;
  }
  const float t = (x - 1.0f) / (x + 1.0f);
  const float t2 = t * t;
  const float poly =
      1.0f + t2 * (1.0f / 3.0f + t2 * (1.0f / 5.0f + t2 * (1.0f / 7.0f + t2 * (1.0f / 9.0f))));
  return 2.0f * t * poly + static_cast<float>(k) * 0.6931471805599453f;
}

float expApprox(float x) {
  if (x > 80.0f) x = 80.0f;
  if (x < -80.0f) x = -80.0f;
  int k = 0;
  const float ln2 = 0.6931471805599453f;
  while (x > ln2) {
    x -= ln2;
    ++k;
  }
  while (x < -ln2) {
    x += ln2;
    --k;
  }
  float term = 1.0f;
  float sum = 1.0f;
  for (int i = 1; i <= 8; ++i) {
    term *= x / static_cast<float>(i);
    sum += term;
  }
  while (k > 0) {
    sum *= 2.0f;
    --k;
  }
  while (k < 0) {
    sum *= 0.5f;
    ++k;
  }
  return sum;
}

}  // namespace

extern "C" {

int snprintf(char* out, const size_t cap, const char* fmt, ...) {
  size_t pos = 0;
  va_list ap;
  va_start(ap, fmt);
  for (const char* p = fmt; p != nullptr && *p != '\0'; ++p) {
    if (*p != '%') {
      putChar(out, cap, pos, *p);
      continue;
    }
    ++p;
    if (*p == '\0') break;
    if (*p == '%') {
      putChar(out, cap, pos, '%');
      continue;
    }
    bool isLong = false;
    if (*p == 'l') {
      isLong = true;
      ++p;
    }
    if (*p == 'd' || *p == 'i') {
      const long value = isLong ? va_arg(ap, long) : static_cast<long>(va_arg(ap, int));
      putSigned(out, cap, pos, value);
    } else if (*p == 'u') {
      const unsigned long value =
          isLong ? va_arg(ap, unsigned long) : static_cast<unsigned long>(va_arg(ap, unsigned));
      putUnsigned(out, cap, pos, value);
    } else if (*p == 's') {
      const char* s = va_arg(ap, const char*);
      if (s == nullptr) s = "";
      while (*s != '\0') putChar(out, cap, pos, *s++);
    } else if (*p == 'c') {
      putChar(out, cap, pos, static_cast<char>(va_arg(ap, int)));
    } else {
      putChar(out, cap, pos, '%');
      putChar(out, cap, pos, *p);
    }
  }
  va_end(ap);
  if (cap > 0) out[pos < cap ? pos : cap - 1] = '\0';
  return static_cast<int>(pos);
}

long strtol(const char* text, char** end, const int base) {
  const char* s = text;
  while (*s == ' ' || *s == '\t' || *s == '\n' || *s == '\r' || *s == '\f' || *s == '\v') ++s;
  bool negative = false;
  if (*s == '+' || *s == '-') {
    negative = *s == '-';
    ++s;
  }
  int radix = base;
  if (radix == 0) {
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {
      radix = 16;
      s += 2;
    } else if (s[0] == '0') {
      radix = 8;
    } else {
      radix = 10;
    }
  } else if (radix == 16 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {
    s += 2;
  }
  if (radix < 2 || radix > 36) {
    if (end != nullptr) *end = const_cast<char*>(text);
    return 0;
  }
  unsigned long value = 0;
  int digits = 0;
  for (;; ++s) {
    const char c = *s;
    int d = -1;
    if (c >= '0' && c <= '9') {
      d = c - '0';
    } else if (c >= 'a' && c <= 'z') {
      d = c - 'a' + 10;
    } else if (c >= 'A' && c <= 'Z') {
      d = c - 'A' + 10;
    }
    if (d < 0 || d >= radix) break;
    value = value * static_cast<unsigned long>(radix) + static_cast<unsigned long>(d);
    ++digits;
  }
  if (end != nullptr) *end = const_cast<char*>(digits > 0 ? s : text);
  const long signedValue = static_cast<long>(value);
  return negative ? -signedValue : signedValue;
}

float powf(float x, const float y) {
  if (y == 0.0f) return 1.0f;
  if (x == 0.0f) return y > 0.0f ? 0.0f : 0.0f;
  if (y == 1.0f) return x;
  const int yi = static_cast<int>(y);
  if (static_cast<float>(yi) == y && yi >= -64 && yi <= 64) {
    float result = 1.0f;
    float base = x;
    int e = yi < 0 ? -yi : yi;
    while (e > 0) {
      if ((e & 1) != 0) result *= base;
      base *= base;
      e >>= 1;
    }
    return yi < 0 ? 1.0f / result : result;
  }
  if (x < 0.0f) return 0.0f;
  return expApprox(y * logApprox(x));
}

}  // extern "C"

#endif
