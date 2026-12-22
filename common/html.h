// HTML and entities to plain text, a letter at a time: what RSS and Flashcards
// read. GPL-3.0-or-later.
#pragma once

#include <stdint.h>

namespace html {

inline char lower(const char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; }
inline int length(const char* s) {
  int n = 0;
  while (s[n] != '\0') ++n;
  return n;
}
inline bool same(const char* a, const char* b) {
  while (*a != '\0' && *a == *b) ++a, ++b;
  return *a == *b;
}
inline bool starts(const char* s, const char* with) {
  while (*with != '\0') {
    if (lower(*s++) != *with++) return false;
  }
  return true;
}
inline bool has(const char* s, const char* part) {
  for (; *s != '\0'; ++s) {
    if (starts(s, part)) return true;
  }
  return false;
}
inline bool isSpace(const char c) { return c == ' ' || c == '\n' || c == '\r' || c == '\t'; }

// ---- Entities ----------------------------------------------------------------

struct Entity {
  const char* name;
  uint32_t code;
};
constexpr Entity kEntities[] = {
    {"amp", '&'},      {"lt", '<'},       {"gt", '>'},       {"quot", '"'},     {"apos", '\''},    {"nbsp", ' '},
    {"mdash", 0x2014}, {"ndash", 0x2013}, {"hellip", 0x2026}, {"lsquo", 0x2018}, {"rsquo", 0x2019}, {"ldquo", 0x201C},
    {"rdquo", 0x201D}, {"laquo", 0xAB},   {"raquo", 0xBB},   {"bull", 0x2022},  {"middot", 0xB7},  {"copy", 0xA9},
    {"reg", 0xAE},     {"trade", 0x2122}, {"deg", 0xB0},     {"pound", 0xA3},   {"euro", 0x20AC},  {"times", 0xD7},
    {"frac12", 0xBD},  {"sect", 0xA7},    {"agrave", 0xE0},  {"aacute", 0xE1},  {"acirc", 0xE2},   {"auml", 0xE4},
    {"aring", 0xE5},   {"aelig", 0xE6},   {"ccedil", 0xE7},  {"egrave", 0xE8},  {"eacute", 0xE9},  {"ecirc", 0xEA},
    {"euml", 0xEB},    {"iacute", 0xED},  {"icirc", 0xEE},   {"iuml", 0xEF},    {"ntilde", 0xF1},  {"oacute", 0xF3},
    {"ocirc", 0xF4},   {"ouml", 0xF6},    {"oslash", 0xF8},  {"uacute", 0xFA},  {"ucirc", 0xFB},   {"uuml", 0xFC},
    {"szlig", 0xDF},   {"Eacute", 0xC9},  {"Auml", 0xC4},    {"Ouml", 0xD6},    {"Uuml", 0xDC},
};
// The letter an entity's name, without & and ;, stands for; 0 for none.
inline uint32_t entity(const char* s) {
  if (s[0] == '#') {
    const bool hex = s[1] == 'x' || s[1] == 'X';
    uint32_t v = 0;
    for (const char* p = s + (hex ? 2 : 1); *p != '\0'; ++p) {
      const char c = lower(*p);
      const int d = c >= '0' && c <= '9' ? c - '0' : hex && c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
      if (d < 0) return 0;
      v = v * (hex ? 16 : 10) + static_cast<uint32_t>(d);
      if (v > 0x10FFFF) return 0;
    }
    if (v == 0xA0) return ' ';
    // Numbers some writers borrow from an old Windows alphabet.
    static const uint16_t kOld[] = {0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014};
    if (v >= 0x91 && v <= 0x97) return kOld[v - 0x91];
    if (v == 0x85) return 0x2026;
    return v < 32 ? (v == 9 || v == 10 || v == 13 ? ' ' : 0) : v >= 0xD800 && v < 0xE000 ? 0 : v;
  }
  for (const Entity& e : kEntities) {
    if (same(e.name, s)) return e.code;
  }
  return 0;
}
inline int utf8(uint32_t c, char* out) {
  if (c < 0x80) {
    out[0] = static_cast<char>(c);
    return 1;
  }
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

// Entities to letters over a stream: letters go in, `next(c)` gets them out.
struct Unescape {
  char name[12];
  int n = -1;  // -1 outside an entity
  template <class Next>
  void put(const char c, Next next) {
    if (n < 0) {
      if (c == '&') {
        n = 0;
      } else {
        next(c);
      }
      return;
    }
    if (c == ';') {
      name[n] = '\0';
      const uint32_t v = entity(name);
      if (v != 0) {
        n = -1;
        char out[4];
        const int k = utf8(v, out);
        for (int i = 0; i < k; ++i) next(out[i]);
        return;
      }
    }
    const bool part = (c >= '0' && c <= '9') || (lower(c) >= 'a' && lower(c) <= 'z') || c == '#';
    if (part && n + 1 < static_cast<int>(sizeof name)) {
      name[n++] = c;
      return;
    }
    end(next);
    put(c, next);
  }
  // What was not an entity after all goes out as it came.
  template <class Next>
  void end(Next next) {
    if (n < 0) return;
    const int k = n;
    n = -1;
    next('&');
    for (int i = 0; i < k; ++i) next(name[i]);
  }
};

// ---- Pages to words -----------------------------------------------------------

inline bool oneOf(const char* s, const char* const* list) {
  for (; *list != nullptr; ++list) {
    if (same(s, *list)) return true;
  }
  return false;
}

// A value inside a tag: attribute(tag, "href", ...) answers where it starts
// and how long it is.
inline bool attribute(const char* tag, const char* name, int& at, int& size) {
  const int k = length(name);
  for (int i = 0; tag[i] != '\0'; ++i) {
    if (!isSpace(tag[i])) {
      if (tag[i] == '"' || tag[i] == '\'') {
        const char q = tag[i++];
        while (tag[i] != '\0' && tag[i] != q) ++i;
        if (tag[i] == '\0') return false;
      }
      continue;
    }
    while (isSpace(tag[i + 1])) ++i;
    if (!starts(tag + i + 1, name)) continue;
    int j = i + 1 + k;
    while (isSpace(tag[j])) ++j;
    if (tag[j] != '=') continue;
    ++j;
    while (isSpace(tag[j])) ++j;
    const char q = tag[j] == '"' || tag[j] == '\'' ? tag[j++] : '\0';
    at = j;
    while (tag[j] != '\0' && (q != '\0' ? tag[j] != q : !isSpace(tag[j]) && tag[j] != '>')) ++j;
    size = j - at;
    return true;
  }
  return false;
}

// HTML to plain text, a letter at a time. `root`, when set, keeps only what is
// inside that element.
struct Words {
  char* out;
  int cap;
  int n;
  const char* root;
  int inside;      // how deep in root
  char skip[12];   // the element being left out, and how deep
  int skipDepth;
  enum : uint8_t { Text, Tag, Comment } state;
  char tag[16];    // the name, "/" first when it closes
  int tagN;
  bool named;
  char last;       // the letter before, in a tag or a comment
  char last2;
  char quote;
  bool space;
  int breaks;      // new lines waiting
  bool bullet;
  bool full;
  char more[500];  // an img's attributes, for the caption in its title
  int moreN;
  Unescape letters;

  void open(char* to, const int size, const char* only) {
    out = to;
    cap = size;
    n = 0;
    root = only;
    inside = skipDepth = tagN = breaks = moreN = 0;
    skip[0] = '\0';
    state = Text;
    named = space = bullet = full = false;
    last = last2 = quote = '\0';
    letters.n = -1;
  }

  void letter(const char c) {
    if (skipDepth > 0 || (root != nullptr && inside == 0)) return;
    if (isSpace(c)) {
      space = true;
      return;
    }
    if (n + 6 >= cap) {
      full = true;
      return;
    }
    if (n > 0 && breaks > 0) {
      out[n++] = '\n';
      if (breaks > 1) out[n++] = '\n';
    } else if (space && n > 0) {
      out[n++] = ' ';
    }
    if (bullet) {
      out[n++] = '-';
      out[n++] = ' ';
    }
    breaks = 0;
    bullet = space = false;
    out[n++] = c;
  }

  void caption() {
    more[moreN] = '\0';
    int at = 0;
    int size = 0;
    if (!attribute(more, "title", at, size) || size == 0) return;
    breaks = 2;
    Unescape once;
    const auto say = [this](const char l) { letter(l); };
    say('[');
    for (int i = 0; i < size; ++i) once.put(more[at + i], say);
    once.end(say);
    say(']');
    breaks = 2;
  }

  void closeTag(const bool empty) {
    tag[tagN] = '\0';
    const bool closes = tag[0] == '/';
    const char* name = closes ? tag + 1 : tag;
    static const char* const kSkip[] = {"script", "style",  "nav",    "header",   "footer", "form",  "aside",
                                        "noscript", "svg",  "button", "template", "iframe", "select", "head", nullptr};
    static const char* const kBlock[] = {"p",  "div", "h1", "h2", "h3", "h4", "h5", "h6", "ul", "ol", "blockquote",
                                         "pre", "table", "section", "article", "figure", "figcaption", "hr", "dl", nullptr};
    static const char* const kLine[] = {"br", "li", "tr", "dt", "dd", nullptr};
    if (skipDepth > 0) {
      if (same(name, skip) && !empty) skipDepth += closes ? -1 : 1;
      return;
    }
    if (root != nullptr && same(name, root)) {
      inside += closes ? (inside > 0 ? -1 : 0) : 1;
    }
    // The head and the header of an article itself hold its title: only
    // whole-page ones are left out.
    if (!closes && !empty && oneOf(name, kSkip) && !(root != nullptr && inside > 0 && same(name, "header"))) {
      int i = 0;
      for (; name[i] != '\0' && i < 11; ++i) skip[i] = name[i];
      skip[i] = '\0';
      skipDepth = 1;
      return;
    }
    if (same(name, "img")) caption();
    if (oneOf(name, kBlock)) breaks = 2;
    if (oneOf(name, kLine) && breaks == 0) breaks = 1;
    if (!closes && same(name, "li")) bullet = true;
  }

  void put(const char c) {
    if (state == Text) {
      if (c == '<') {
        letters.end([this](const char l) { letter(l); });
        state = Tag;
        tagN = 0;
        named = false;
        last = last2 = quote = '\0';
        return;
      }
      if (skipDepth > 0) return;
      letters.put(c, [this](const char l) { letter(l); });
      return;
    }
    if (state == Comment) {
      if (c == '>' && last == '-' && last2 == '-') state = Text;
      last2 = last;
      last = c;
      return;
    }
    if (!named) {
      // A '<' that starts no tag is only a letter.
      if (tagN == 0 && c != '/' && c != '!' && c != '?' && !(lower(c) >= 'a' && lower(c) <= 'z')) {
        state = Text;
        letter('<');
        put(c);
        return;
      }
      if (!isSpace(c) && c != '>' && !(c == '/' && tagN > 0) && tagN + 1 < static_cast<int>(sizeof tag)) {
        tag[tagN++] = lower(c);
        if (tagN == 3 && tag[0] == '!' && tag[1] == '-' && tag[2] == '-') {
          state = Comment;
          last = last2 = '\0';
        }
        return;
      }
      named = true;
      moreN = 0;
    }
    if (tagN == 3 && tag[0] == 'i' && tag[1] == 'm' && tag[2] == 'g' && moreN + 1 < static_cast<int>(sizeof more)) {
      more[moreN++] = c;
    }
    if (quote != '\0') {
      if (c == quote) quote = '\0';
      return;
    }
    if (c == '>') {
      state = Text;
      closeTag(last == '/');
      return;
    }
    // In a script's text a quote means nothing.
    if ((c == '"' || c == '\'') && last == '=') quote = c;
    if (!isSpace(c)) last = c;
  }

  int finish() {
    if (state == Text) letters.end([this](const char l) { letter(l); });
    // Not half a letter at the end.
    if (full) {
      while (n > 0 && (out[n - 1] & 0xC0) == 0x80) --n;
      if (n > 0 && (out[n - 1] & 0xC0) == 0xC0) --n;
    }
    out[n] = '\0';
    return n;
  }
};

}  // namespace html
