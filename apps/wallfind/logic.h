// Wallpaper Finder's rules: finding picture links in what four sites send,
// read a piece at a time. The sites and what is taken from each are
// CrossRetro's. GPL-3.0-or-later.
#pragma once

#include <stdint.h>

#include <initializer_list>

namespace wallfind {

enum class Site : uint8_t { EinkWall, EinkDeck, EinkDashboard, ReaderBackdrops };
constexpr int kSites = 4;
constexpr int kPicks = 6;  // links kept from one reading of a site's list
constexpr int kMaxUrl = 320;

struct SiteInfo {
  const char* title;
  const char* host;
  const char* key;
  const char* list;
};
constexpr SiteInfo kInfo[kSites] = {
    {"E-InkWall", "einkwall.ink", "einkwall", "https://einkwall.ink/data/wallpapers.json"},
    {"EinkDeck", "einkdeck.com", "einkdeck",
     "https://api.einkdeck.com/services/images?app_id=einkdeck&page_size=10&is_public=true&search_mode=any&random=true"},
    {"EinkDashboard", "einkdashboard.com", "einkdashboard", "https://einkdashboard.com/e-ink-wallpaper"},
    {"ReaderBackdrops", "readerbackdrop.com", "readerbackdrop", "https://www.readerbackdrop.com/"},
};

inline int length(const char* s) {
  int n = 0;
  while (s[n] != '\0') ++n;
  return n;
}
inline bool starts(const char* s, const char* with) {
  while (*with != '\0') {
    if (*s++ != *with++) return false;
  }
  return true;
}
inline char lower(const char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; }
inline bool ends(const char* s, const char* with) {
  const int n = length(s);
  const int m = length(with);
  if (m > n) return false;
  for (int i = 0; i < m; ++i) {
    if (lower(s[n - m + i]) != with[i]) return false;
  }
  return true;
}
inline bool join(char* out, const char* a, const char* b, const char* c = "") {
  int n = 0;
  for (const char* part : {a, b, c}) {
    for (; *part != '\0'; ++part) {
      if (n + 1 >= kMaxUrl) return false;
      out[n++] = *part;
    }
  }
  out[n] = '\0';
  return true;
}

// A few links, each as likely as any other of all that were offered.
struct Picks {
  char url[kPicks][kMaxUrl];
  int count;
  uint32_t seen;
  uint32_t random;

  uint32_t below(const uint32_t n) {
    random ^= random << 13;
    random ^= random >> 17;
    random ^= random << 5;
    return n == 0 ? 0 : random % n;
  }
  void open(const uint32_t seed) {
    count = 0;
    seen = 0;
    random = seed != 0 ? seed : 1;
  }
  void offer(const char* u) {
    for (int i = 0; i < count; ++i) {
      const char* a = url[i];
      const char* b = u;
      while (*a != '\0' && *a == *b) ++a, ++b;
      if (*a == *b) return;
    }
    ++seen;
    const int at = count < kPicks ? count++ : static_cast<int>(below(seen));
    if (at < kPicks) join(url[at], u, "");
  }
  bool take(char* out) {
    if (count == 0) return false;
    const int i = static_cast<int>(below(static_cast<uint32_t>(count)));
    join(out, url[i], "");
    --count;
    if (i != count) join(url[i], url[count], "");
    return true;
  }
};

// Reads a site's list and offers its pictures. Both kinds of list are read the
// same way: every text between double quotes, and for JSON the name before it.
struct Reader {
  Site site;
  Picks* picks;
  bool quoted;
  bool escaped;
  bool tooLong;
  char token[kMaxUrl];
  int n;
  char key[24];
  bool haveText;  // `token` holds a text that may turn out to be a name
  char url[kMaxUrl];
  bool wanted;
  int offered;
  int scan;  // letters of the mark matched, for pages
  bool taking;

  void open(const Site s, Picks& p) {
    site = s;
    picks = &p;
    quoted = escaped = tooLong = haveText = wanted = taking = false;
    n = offered = scan = 0;
    key[0] = url[0] = token[0] = '\0';
  }

  void give(const char* link) {
    ++offered;
    picks->offer(link);
  }

  void text() {
    char link[kMaxUrl];
    if (site == Site::EinkDeck) {
      // Its picture host makes a JPEG of the size asked for.
      if (!starts(key, "image_url") || key[9] != '\0' || !starts(token, "https://images.einkdeck.com/")) return;
      for (const char* p = token; *p != '\0'; ++p) {
        if (*p == '?') return;
      }
      if (join(link, token, "?width=480&height=800&fit=cover&format=jpeg&quality=85")) give(link);
    } else if (starts(key, "url") && key[3] == '\0') {
      join(url, token, "");
    } else if (starts(key, "category") && key[8] == '\0') {
      wanted = starts(token, "black-and-white") && token[15] == '\0';
    }
  }

  void json(const char c) {
    if (quoted) {
      if (!escaped && c == '\\') {
        escaped = true;
        return;
      }
      if (escaped || c != '"') {
        // The only escape in a link is a slash's; others spoil only titles.
        escaped = false;
        if (n + 1 < kMaxUrl) {
          token[n++] = c;
        } else {
          tooLong = true;
        }
        return;
      }
      quoted = false;
      token[n] = '\0';
      haveText = true;
      return;
    }
    if (c == '"') {
      quoted = true;
      tooLong = false;
      n = 0;
      return;
    }
    if (c == ':' && haveText) {
      int i = 0;
      for (; i < 23 && token[i] != '\0'; ++i) key[i] = token[i];
      key[i] = '\0';
      haveText = false;
      return;
    }
    if (c == ',' || c == '}' || c == ']') {
      if (haveText && !tooLong) text();
      haveText = false;
      key[0] = '\0';
    }
    if (c == '}' && site == Site::EinkWall) {
      if (wanted && starts(url, "https://") && (ends(url, ".png") || ends(url, ".jpg") || ends(url, ".jpeg"))) give(url);
      url[0] = '\0';
      wanted = false;
    }
  }

  // A page: what follows "/wallpapers/" or "/backgrounds/".
  void page(const char c) {
    const char* mark = site == Site::EinkDashboard ? "/wallpapers/" : "/backgrounds/";
    if (taking) {
      const bool good = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
                        (site == Site::EinkDashboard && (c == '-' || c == '/' || c == '.' || c == '_'));
      if (good) {
        if (n + 1 < kMaxUrl) token[n++] = c;
        return;
      }
      taking = false;
      token[n] = '\0';
      char link[kMaxUrl];
      if (site == Site::EinkDashboard) {
        // gallery/020-reeds-240.webp is the thumbnail of gallery/020-reeds.jpg
        if ((starts(token, "gallery/") || starts(token, "evergreen/")) && ends(token, "-240.webp")) {
          token[n - 9] = '\0';
          if (join(link, "https://einkdashboard.com/wallpapers/", token, ".jpg")) give(link);
        }
      } else if (n >= 10 && n <= 24) {
        if (join(link, "https://www.readerbackdrop.com/backgrounds/", token)) give(link);
      }
    }
    if (c == mark[scan]) {
      if (mark[++scan] == '\0') {
        taking = true;
        scan = 0;
        n = 0;
      }
    } else {
      scan = c == mark[0] ? 1 : 0;
    }
  }

  void feed(const char* data, const int size) {
    const bool isJson = site == Site::EinkWall || site == Site::EinkDeck;
    for (int i = 0; i < size; ++i) {
      if (isJson) {
        json(data[i]);
      } else {
        page(data[i]);
      }
    }
  }
};

// The full picture a ReaderBackdrops page names, after "contentUrl":".
struct LinkFinder {
  int matched = 0;
  int n = 0;
  bool taking = false;
  bool found = false;
  char url[kMaxUrl] = {};
  void feed(const char* data, const int size) {
    static const char kMark[] = "\"contentUrl\":\"";
    for (int i = 0; i < size && !found; ++i) {
      const char c = data[i];
      if (taking) {
        if (c != '"' && c != '<' && c != '\\' && c > ' ' && n + 1 < kMaxUrl) {
          url[n++] = c;
          continue;
        }
        url[n] = '\0';
        taking = false;
        matched = c == '"' ? 1 : 0;
        found = c == '"' && starts(url, "https://");
        continue;
      }
      if (c == kMark[matched]) {
        if (kMark[++matched] == '\0') {
          taking = true;
          matched = 0;
          n = 0;
        }
      } else {
        matched = c == '"' ? 1 : 0;
      }
    }
  }
};

// "/sleep/einkwall-rb-hf40kk27e0c3gpf.bmp": the site and the link's last part.
inline bool saveName(const Site site, const char* url, char* out, const int cap) {
  int end = 0;
  while (url[end] != '\0' && url[end] != '?') ++end;
  int start = end;
  while (start > 0 && url[start - 1] != '/') --start;
  int dot = end;
  for (int i = start; i < end; ++i) {
    if (url[i] == '.') dot = i;
  }
  int n = 0;
  const auto add = [&](const char c) {
    if (n + 1 < cap) out[n++] = c;
  };
  for (const char* p = "/sleep/"; *p != '\0'; ++p) add(*p);
  for (const char* p = kInfo[static_cast<int>(site)].key; *p != '\0'; ++p) add(*p);
  add('-');
  const int base = n;
  for (int i = start; i < dot && n < base + 46; ++i) {
    const char c = lower(url[i]);
    if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) {
      add(c);
    } else if (out[n - 1] != '-') {
      add('-');
    }
  }
  while (n > base && out[n - 1] == '-') --n;
  if (n == base) return false;
  for (const char* p = ".bmp"; *p != '\0'; ++p) add(*p);
  out[n] = '\0';
  return n + 1 < cap;
}

// A 1-bit BMP and how to draw it where it lies.
struct Picture {
  int from;    // the first row's place in the file
  int width;
  int height;
  int stride;  // bytes in a row
  bool topDown;
  bool invert;  // a set bit is white
};
inline uint32_t le(const uint8_t* p, const int n) {
  uint32_t v = 0;
  for (int i = n - 1; i >= 0; --i) v = v << 8 | p[i];
  return v;
}
// `file` has the first `have` bytes of a file of `size`.
inline bool readBmp(const uint8_t* file, const int have, const int size, Picture& p) {
  if (have < 62 || file[0] != 'B' || file[1] != 'M' || le(file + 28, 2) != 1 || le(file + 30, 4) != 0) return false;
  const uint32_t from = le(file + 10, 4);
  const int w = static_cast<int>(le(file + 18, 4));
  int h = static_cast<int>(le(file + 22, 4));
  const bool topDown = h < 0;
  if (topDown) h = -h;
  if (w <= 0 || h <= 0 || w > 2048 || h > 2048) return false;
  const int stride = (w + 31) / 32 * 4;
  if (from > static_cast<uint32_t>(size) || stride * h > size - static_cast<int>(from)) return false;
  // The palette says which bit is the lighter one.
  const uint32_t palette = 14 + le(file + 14, 4);
  if (palette + 8 > static_cast<uint32_t>(have)) return false;
  p = Picture{static_cast<int>(from), w, h, stride, topDown, file[palette + 4] >= file[palette]};
  return true;
}

// Turns some of the picture's rows, as the file has them, to run from the top
// with a set bit for black.
inline void turn(uint8_t* rows, const int count, const Picture& p) {
  if (!p.topDown) {
    for (int a = 0, b = count - 1; a < b; ++a, --b) {
      for (int x = 0; x < p.stride; ++x) {
        const uint8_t t = rows[a * p.stride + x];
        rows[a * p.stride + x] = rows[b * p.stride + x];
        rows[b * p.stride + x] = t;
      }
    }
  }
  if (!p.invert) return;
  for (int y = 0; y < count; ++y) {
    // Only the picture's own bits: what pads a row stays clear.
    for (int x = 0; x < p.width; x += 8) {
      const int left = p.width - x;
      rows[y * p.stride + x / 8] ^= static_cast<uint8_t>(left >= 8 ? 0xFF : 0xFF << (8 - left));
    }
  }
}

}  // namespace wallfind
