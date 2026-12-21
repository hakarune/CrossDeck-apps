// Freestanding C library shims used by CrossRetro's Hex rules (GPL-3.0-or-later).
#pragma once

#include <stddef.h>

extern "C" {
long strtol(const char* text, char** end, int base);
int snprintf(char* out, size_t cap, const char* fmt, ...);
float powf(float x, float y);
}

namespace std {
using ::snprintf;
using ::strtol;
inline float pow(const float x, const float y) { return ::powf(x, y); }
}  // namespace std
