// Reads a JSON text in place, with no memory of its own. A value is a pointer
// to its first character; a missing one is null, and every call takes null.
// GPL-3.0-or-later.
#pragma once

#include <stdint.h>

namespace json {

inline const char* space(const char* p) {
  while (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t') ++p;
  return p;
}

// Just past the value at p, or null when the text ends inside it.
inline const char* skip(const char* p) {
  p = space(p);
  int depth = 0;
  for (;;) {
    const char c = *p;
    if (c == '\0') return nullptr;
    if (c == '"') {
      ++p;
      while (*p != '"') {
        if (*p == '\\') ++p;
        if (*p == '\0') return nullptr;
        ++p;
      }
      ++p;
    } else if (c == '{' || c == '[') {
      ++depth;
      ++p;
      continue;
    } else if (c == '}' || c == ']') {
      --depth;
      ++p;
    } else if (c == ',' || c == ':' || c == ' ' || c == '\n' || c == '\r' || c == '\t') {
      ++p;
      continue;
    } else {
      while (*p != '\0' && *p != ',' && *p != '}' && *p != ']' && *p != ' ' && *p != '\n' && *p != '\r' && *p != '\t')
        ++p;
    }
    if (depth <= 0) return p;
  }
}

// The first item of an array, and the one after; null at the end.
inline const char* first(const char* p) {
  if (p == nullptr) return nullptr;
  p = space(p);
  if (*p != '[') return nullptr;
  p = space(p + 1);
  return *p == ']' || *p == '\0' ? nullptr : p;
}
inline const char* next(const char* p) {
  if (p == nullptr) return nullptr;
  p = skip(p);
  if (p == nullptr) return nullptr;
  p = space(p);
  return *p == ',' ? space(p + 1) : nullptr;
}
inline const char* at(const char* p, int i) {
  p = first(p);
  while (p != nullptr && i-- > 0) p = next(p);
  return p;
}

// The value of a member of the object at p.
inline const char* get(const char* p, const char* key) {
  if (p == nullptr) return nullptr;
  p = space(p);
  if (*p != '{') return nullptr;
  p = space(p + 1);
  while (*p == '"') {
    const char* k = key;
    const char* q = p + 1;
    while (*k != '\0' && *q == *k) ++q, ++k;
    const bool same = *k == '\0' && *q == '"';
    p = skip(p);
    if (p == nullptr) return nullptr;
    p = space(p);
    if (*p != ':') return nullptr;
    p = space(p + 1);
    if (same) return p;
    p = next(p);
    if (p == nullptr) return nullptr;
  }
  return nullptr;
}

inline bool isNull(const char* p) { return p == nullptr || *space(p) == 'n'; }

inline int hex4(const char* p) {
  int v = 0;
  for (int i = 0; i < 4; ++i) {
    const char c = p[i];
    const int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
    if (d < 0) return -1;
    v = v * 16 + d;
  }
  return v;
}

inline int utf8(const uint32_t c, char* out) {
  if (c < 0x80) return out[0] = static_cast<char>(c), 1;
  if (c < 0x800) {
    out[0] = static_cast<char>(0xC0 | c >> 6);
    out[1] = static_cast<char>(0x80 | (c & 63));
    return 2;
  }
  if (c < 0x10000) {
    out[0] = static_cast<char>(0xE0 | c >> 12);
    out[1] = static_cast<char>(0x80 | (c >> 6 & 63));
    out[2] = static_cast<char>(0x80 | (c & 63));
    return 3;
  }
  out[0] = static_cast<char>(0xF0 | c >> 18);
  out[1] = static_cast<char>(0x80 | (c >> 12 & 63));
  out[2] = static_cast<char>(0x80 | (c >> 6 & 63));
  out[3] = static_cast<char>(0x80 | (c & 63));
  return 4;
}

// The string at p, decoded and ended with a NUL; what does not fit is dropped
// at a whole character. Answers its length.
inline int text(const char* p, char* out, const int cap) {
  int n = 0;
  if (cap <= 0) return 0;
  out[0] = '\0';
  if (p == nullptr) return 0;
  p = space(p);
  if (*p != '"') return 0;
  ++p;
  while (*p != '\0' && *p != '"') {
    char tmp[4];
    int len = 0;
    if (*p == '\\') {
      ++p;
      if (*p == 'u') {
        int c = hex4(p + 1);
        if (c < 0) break;
        p += 5;
        if (c >= 0xD800 && c < 0xDC00 && p[0] == '\\' && p[1] == 'u') {
          const int low = hex4(p + 2);
          if (low >= 0xDC00 && low < 0xE000) {
            c = 0x10000 + ((c - 0xD800) << 10) + (low - 0xDC00);
            p += 6;
          }
        }
        len = utf8(static_cast<uint32_t>(c), tmp);
      } else {
        tmp[0] = *p == 'n' ? '\n' : *p == 't' ? ' ' : *p == 'r' || *p == 'b' || *p == 'f' ? ' ' : *p;
        len = 1;
        if (*p != '\0') ++p;
      }
    } else {
      const uint8_t c = static_cast<uint8_t>(*p);
      len = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 1;
      for (int i = 0; i < len; ++i) {
        if (*p == '\0') return out[n] = '\0', n;
        tmp[i] = *p++;
      }
    }
    if (n + len >= cap) break;
    for (int i = 0; i < len; ++i) out[n++] = tmp[i];
  }
  out[n] = '\0';
  return n;
}

// The number at p times ten to the power `places`, rounded.
inline int32_t number(const char* p, const int places = 0, const int32_t missing = 0) {
  if (isNull(p)) return missing;
  p = space(p);
  if (*p == '"') ++p;
  const bool minus = *p == '-';
  if (minus) ++p;
  if (*p < '0' || *p > '9') return missing;
  int64_t v = 0;
  while (*p >= '0' && *p <= '9' && v < 100000000000LL) v = v * 10 + (*p++ - '0');
  int left = places;
  bool up = false;
  if (*p == '.') {
    ++p;
    while (*p >= '0' && *p <= '9') {
      if (left > 0) {
        v = v * 10 + (*p - '0');
        --left;
      } else {
        up = *p >= '5';
        break;
      }
      ++p;
    }
  }
  while (left-- > 0) v *= 10;
  if (up) ++v;
  return static_cast<int32_t>(minus ? -v : v);
}

}  // namespace json
