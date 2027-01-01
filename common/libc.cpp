// The few C library functions the compiler may call on its own (struct copies,
// zeroing), for C++ apps built from more than one source file. The SDK's
// deck_util.h gives each file that includes it private copies; this gives the
// files that do not include it, such as a game's rules, the shared ones.
// GPL-3.0-or-later.
#include <stddef.h>
#include <stdint.h>

typedef uint32_t __attribute__((may_alias)) Word;

extern "C" {

void* memcpy(void* dst, const void* src, size_t count) {
  uint8_t* out = static_cast<uint8_t*>(dst);
  const uint8_t* in = static_cast<const uint8_t*>(src);
  size_t i = 0;
  // Words at a time: every byte is some ten instructions of the reader's own.
  if (((reinterpret_cast<uintptr_t>(out) | reinterpret_cast<uintptr_t>(in)) & 3) == 0) {
    for (; i + 4 <= count; i += 4) *reinterpret_cast<Word*>(out + i) = *reinterpret_cast<const Word*>(in + i);
  }
  for (; i < count; ++i) out[i] = in[i];
  return dst;
}

void* memset(void* dst, int value, size_t count) {
  uint8_t* out = static_cast<uint8_t*>(dst);
  size_t i = 0;
  for (; i < count && (reinterpret_cast<uintptr_t>(out + i) & 3) != 0; ++i) out[i] = static_cast<uint8_t>(value);
  const uint32_t word = static_cast<uint8_t>(value) * 0x01010101u;
  for (; i + 4 <= count; i += 4) *reinterpret_cast<Word*>(out + i) = word;
  for (; i < count; ++i) out[i] = static_cast<uint8_t>(value);
  return dst;
}

void* memmove(void* dst, const void* src, size_t count) {
  uint8_t* out = static_cast<uint8_t*>(dst);
  const uint8_t* in = static_cast<const uint8_t*>(src);
  if (out <= in) {
    for (size_t i = 0; i < count; ++i) out[i] = in[i];
  } else {
    for (size_t i = count; i > 0; --i) out[i - 1] = in[i - 1];
  }
  return dst;
}

int memcmp(const void* a, const void* b, size_t count) {
  const uint8_t* x = static_cast<const uint8_t*>(a);
  const uint8_t* y = static_cast<const uint8_t*>(b);
  for (size_t i = 0; i < count; ++i) {
    if (x[i] != y[i]) return x[i] < y[i] ? -1 : 1;
  }
  return 0;
}

}  // extern "C"
