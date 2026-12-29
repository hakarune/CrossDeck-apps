// Read Later's rules: what the servers send (JSON, read as a stream), and an
// article's HTML made into a small EPUB. GPL-3.0-or-later.
#pragma once

#include <stdint.h>

#include "html.h"

namespace later {

using html::length;
using html::lower;
using html::same;

struct Out {
  char* s;
  int cap;
  int n = 0;
  Out(char* to, const int size) : s(to), cap(size) { s[0] = '\0'; }
  Out& add(const char c) {
    if (n + 1 < cap) s[n++] = c;
    s[n] = '\0';
    return *this;
  }
  Out& add(const char* t) {
    while (*t != '\0') add(*t++);
    return *this;
  }
  Out& number(const int v) {
    if (v >= 10) number(v / 10);
    return add(static_cast<char>('0' + v % 10));
  }
};

// n bytes of s, cut at a whole character when they do not fit.
inline int copy(char* out, const int cap, const char* s, int n) {
  if (n > cap - 1) {
    n = cap - 1;
    while (n > 0 && (s[n] & 0xC0) == 0x80) --n;
  }
  for (int i = 0; i < n; ++i) out[i] = s[i];
  out[n] = '\0';
  return n;
}

inline uint64_t hash(const char* s) {
  uint64_t h = 14695981039346656037ull;
  for (; *s != '\0'; ++s) h = (h ^ static_cast<uint8_t>(*s)) * 1099511628211ull;
  return h;
}

// ---- JSON ------------------------------------------------------------------------
// Reads from In, which gives a byte at a time with get(), or -1 at the end.

enum Token : int { kBad, kObject, kEndObject, kArray, kEndArray, kKey, kString, kOther };

template <class In>
struct Json {
  In& in;
  int depth = 0;
  char text[220];  // a key, a string's start, a number or a word
  int size = 0;
  int ahead = -2;  // a byte read too far
  bool key = false;  // the next string is one
  uint32_t objects = 0;  // by depth: whether it is an object

  explicit Json(In& from) : in(from) {}

  int get() {
    if (ahead != -2) {
      const int c = ahead;
      ahead = -2;
      return c;
    }
    return in.get();
  }
  static bool space(const int c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }

  // The string whose quote was just read, decoded, to next(c). False when it
  // does not end.
  template <class Next>
  bool string(Next next) {
    uint32_t high = 0;
    for (;;) {
      int c = get();
      if (c < 0) return false;
      if (c == '"') return true;
      if (c != '\\') {
        next(static_cast<char>(c));
        continue;
      }
      c = get();
      if (c < 0) return false;
      if (c != 'u') {
        next(c == 'n' ? '\n' : c == 't' ? '\t' : c == 'r' ? '\r' : c == 'b' || c == 'f' ? ' ' : static_cast<char>(c));
        continue;
      }
      uint32_t v = 0;
      for (int i = 0; i < 4; ++i) {
        c = get();
        const int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
        if (d < 0) return false;
        v = v << 4 | static_cast<uint32_t>(d);
      }
      if (v >= 0xD800 && v < 0xDC00) {
        high = v;
        continue;
      }
      if (v >= 0xDC00 && v < 0xE000) {
        if (high == 0) continue;
        v = 0x10000 + ((high - 0xD800) << 10) + (v - 0xDC00);
      }
      high = 0;
      char u[4];
      const int k = html::utf8(v, u);
      for (int i = 0; i < k; ++i) next(u[i]);
    }
  }

  // The next piece. A value that is a string is given by its start only: with
  // `leave` it is not read yet, for string() to take.
  Token next(const bool leave = false) {
    for (;;) {
      const int c = get();
      if (c < 0) return kBad;
      if (space(c) || c == ':') continue;
      if (c == ',') {
        key = depth > 0 && depth < 32 && (objects >> depth & 1) != 0;
        continue;
      }
      if (c == '{' || c == '[') {
        if (++depth >= 32) return kBad;
        objects = c == '{' ? objects | 1u << depth : objects & ~(1u << depth);
        key = c == '{';
        return c == '{' ? kObject : kArray;
      }
      if (c == '}' || c == ']') {
        if (depth-- <= 0) return kBad;
        key = false;
        return c == '}' ? kEndObject : kEndArray;
      }
      size = 0;
      if (c == '"') {
        const bool k = key;
        key = false;
        if (!k && leave) return kString;
        if (!string([this](const char l) { if (size < static_cast<int>(sizeof text) - 1) text[size++] = l; })) return kBad;
        end();
        return k ? kKey : kString;
      }
      int d = c;
      while (d >= 0 && !space(d) && d != ',' && d != '}' && d != ']') {
        if (size < static_cast<int>(sizeof text) - 1) text[size++] = static_cast<char>(d);
        d = get();
      }
      ahead = d;
      text[size] = '\0';
      return kOther;
    }
  }
  // A long string is cut at a whole character.
  void end() {
    if (size == static_cast<int>(sizeof text) - 1) {
      while (size > 0 && (text[size - 1] & 0xC0) == 0x80) --size;
      if (size > 0 && static_cast<uint8_t>(text[size - 1]) >= 0xC0) --size;
    }
    text[size] = '\0';
  }
  int number() const {
    int v = 0;
    for (int i = 0; i < size && text[i] >= '0' && text[i] <= '9' && v < 100000000; ++i) v = v * 10 + text[i] - '0';
    return v;
  }
};

// ---- The servers' lists --------------------------------------------------------------

enum Service : int { kWallabag, kReadeck, kReadwise, kServices };

inline int32_t days(int y, const int m, const int d) {
  y -= m <= 2;
  const int era = y / 400;
  const int yoe = y - era * 400;
  const int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  return era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
}
// "2026-12-29T08:30:12+0100" in seconds, or 0. Servers write one zone all
// along, or UTC; the zone matters little for what came first.
inline uint32_t seconds(const char* s) {
  int v[6] = {};
  int k = 0;
  for (; *s != '\0' && k < 6; ++k) {
    if (*s < '0' || *s > '9') return 0;
    while (*s >= '0' && *s <= '9') v[k] = v[k] * 10 + (*s++ - '0');
    if (*s == '\0' || (k == 5 || (k > 1 && *s != 'T' && *s != ' ' && *s != ':'))) {
      ++k;
      break;
    }
    ++s;
  }
  if (k < 3 || v[0] < 1970 || v[0] > 2100 || v[1] < 1 || v[1] > 12 || v[2] < 1 || v[2] > 31) return 0;
  return static_cast<uint32_t>(days(v[0], v[1], v[2])) * 86400u + static_cast<uint32_t>(v[3] * 3600 + v[4] * 60 + v[5]);
}

struct Article {
  char id[40];
  char title[140];
  char site[44];
  uint32_t created;
  uint16_t minutes;
  bool usable;  // there is something to read
};

// Collapses spaces and new lines; html in titles is already text.
inline void tidy(const char* s, char* out, const int cap) {
  Out o(out, cap);
  bool gap = false;
  for (; *s != '\0'; ++s) {
    if (static_cast<uint8_t>(*s) <= ' ') {
      gap = o.n > 0;
      continue;
    }
    if (gap) o.add(' ');
    gap = false;
    o.add(*s);
  }
  if (o.n == cap - 1) {
    while (o.n > 0 && (out[o.n - 1] & 0xC0) == 0x80) --o.n;
    if (o.n > 0 && static_cast<uint8_t>(out[o.n - 1]) >= 0xC0) --o.n;
    out[o.n] = '\0';
  }
}

// Goes through an answer's articles. next() fills `a` with one; at the end
// `whole` tells whether the answer was all there.
template <class In>
struct Lister {
  Json<In> json;
  Service service;
  Article a;
  int items = 0;  // the depth of the array with the articles
  bool whole = false;
  int pages = 0;       // wallabag
  char cursor[120];    // Readwise: where the next page starts, or ""
  Lister(In& in, const Service s) : json(in), service(s) { cursor[0] = '\0'; }

  bool next() {
    char key[24] = {};
    bool in = false;
    for (;;) {
      const Token t = json.next();
      if (t == kBad) return false;
      if (t == kArray && items == 0 && (json.depth == 1 || same(key, "items") || same(key, "results"))) {
        items = json.depth;
      } else if (t == kEndArray && json.depth == items - 1) {
        items = -1;
        whole = json.depth == 0;
      } else if (t == kObject && items > 0 && json.depth == items + 1) {
        in = true;
        a = Article{};
        a.usable = true;
        key[0] = '\0';
      } else if (t == kEndObject) {
        if (in && json.depth == items) {
          if (a.id[0] == '\0') a.usable = false;
          if (a.title[0] == '\0') copy(a.title, sizeof a.title, a.site[0] != '\0' ? a.site : "No title", 60);
          return true;
        }
        if (json.depth == 0) whole = true;
      } else if (t == kKey) {
        if (json.depth <= 2 || (in && json.depth == items + 1)) copy(key, sizeof key, json.text, json.size);
      } else if (t == kString || t == kOther) {
        if (in && json.depth == items + 1) {
          field(key, t == kString);
        } else if (json.depth == 1 && same(key, "pages")) {
          pages = json.number();
        } else if (json.depth == 1 && same(key, "nextPageCursor") && t == kString) {
          copy(cursor, sizeof cursor, json.text, json.size);
        }
        key[0] = '\0';
      }
      if ((t == kArray || t == kObject) && in && json.depth > items + 1) key[0] = '\0';
    }
  }

  void field(const char* key, const bool words) {
    const char* v = json.text;
    if (same(key, "id")) {
      if (json.size < static_cast<int>(sizeof a.id)) copy(a.id, sizeof a.id, v, json.size);
    } else if (same(key, "title") && words) {
      tidy(v, a.title, sizeof a.title);
    } else if (words && (same(key, "domain_name") || same(key, "site_name"))) {
      tidy(v, a.site, sizeof a.site);
    } else if (same(key, "reading_time")) {  // a number, or "11 mins"
      const int m = json.number();
      a.minutes = static_cast<uint16_t>(m > 9999 ? 9999 : m);
    } else if (words && (same(key, "created_at") || same(key, "created") || (same(key, "saved_at") && service == kReadwise))) {
      const uint32_t s = seconds(v);
      if (s > a.created) a.created = s;
    } else if (same(key, "has_article") && v[0] == 'f') {
      a.usable = false;
    } else if (service == kReadwise && same(key, "parent_id") && words) {
      a.usable = false;  // a highlight or a note in another one
    } else if (service == kReadwise && same(key, "category")) {
      if (!same(v, "article") && !same(v, "email") && !same(v, "rss")) a.usable = false;
    }
  }
};

// A file's name from a title, without what a card or the runtime refuses.
inline void fileName(const char* title, char* out, const int cap) {
  Out o(out, cap);
  for (const char* s = title; *s != '\0'; ++s) {
    const char c = *s;
    const bool bad = c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|' ||
                     static_cast<uint8_t>(c) < ' ' || c == 127;
    if ((c & 0xC0) != 0x80 && o.n > cap - 6) break;
    const char put = bad ? ' ' : c;
    if (put == ' ' && (o.n == 0 || out[o.n - 1] == ' ')) continue;
    if (put == '.' && (o.n == 0 || out[o.n - 1] == '.')) continue;
    o.add(put);
  }
  while (o.n > 0 && (out[o.n - 1] == ' ' || out[o.n - 1] == '.')) out[--o.n] = '\0';
  if (o.n == 0) o.add("Article");
}

// ---- HTML to the XHTML of a book ----------------------------------------------------------

// Letters go in with put(), clean XHTML comes out of next(c): only elements a
// book needs, each closed in its place. Pictures are left out.
struct Clean {
  static constexpr int kDeep = 24;
  uint8_t open[kDeep];  // of kNames
  int deep = 0;
  char skip[12];
  int skipping = 0;
  enum : uint8_t { Text, Tag, Comment } state = Text;
  char tag[16];
  int n = 0;
  bool named = false;
  char last = 0;
  char last2 = 0;
  char quote = 0;
  bool some = false;   // letters in the paragraph
  html::Unescape letters;

  static const char* name(const int i) {
    static constexpr const char* kNames[] = {"p",  "h1", "h2", "h3", "h4", "h5", "h6", "blockquote", "ul",   "ol",  "li",
                                             "pre", "em", "strong", "code", "sup", "sub", "u", "s", nullptr};
    return i < static_cast<int>(sizeof kNames / sizeof kNames[0]) ? kNames[i] : nullptr;
  }
  static constexpr int kInline = 12;
  static int find(const char* t) {
    if (same(t, "i") || same(t, "cite") || same(t, "dfn")) t = "em";
    if (same(t, "b")) t = "strong";
    if (same(t, "del") || same(t, "strike")) t = "s";
    if (same(t, "div") || same(t, "section") || same(t, "article") || same(t, "figure") || same(t, "figcaption") || same(t, "main") ||
        same(t, "tr") || same(t, "dt") || same(t, "dd") || same(t, "address") || same(t, "summary")) {
      t = "p";
    }
    for (int i = 0; name(i) != nullptr; ++i) {
      if (same(name(i), t)) return i;
    }
    return -1;
  }
  template <class Next>
  static void say(const char* s, Next next) {
    while (*s != '\0') next(*s++);
  }

  bool has(const int from, const int to) const {
    for (int i = 0; i < deep; ++i) {
      if (open[i] >= from && open[i] <= to) return true;
    }
    return false;
  }
  template <class Next>
  void begin(const int what, Next next) {
    if (deep >= kDeep) return;
    open[deep++] = static_cast<uint8_t>(what);
    next('<');
    say(name(what), next);
    next('>');
  }
  template <class Next>
  void close(Next next) {
    say("</", next);
    say(name(open[--deep]), next);
    next('>');
  }
  // Closes down to and with the innermost `what`, if there is one.
  template <class Next>
  void end(const int what, Next next) {
    int at = deep;
    while (at > 0 && open[at - 1] != what) --at;
    if (at == 0) return;
    while (deep >= at) close(next);
  }
  // What a paragraph cannot hold ends it.
  template <class Next>
  void endParagraph(Next next) {
    int at = 0;
    while (at < deep && !(open[at] <= 6 || open[at] == 11 || open[at] >= kInline)) ++at;
    while (deep > at) close(next);
    some = false;
  }

  template <class Next>
  void letter(const char c, Next next) {
    if (skipping > 0) return;
    const uint8_t u = static_cast<uint8_t>(c);
    if (u < ' ' && c != '\n' && c != '\t') return;
    if (!has(0, 6) && !has(10, 11)) {  // words in no paragraph get one
      if (html::isSpace(c)) return;
      begin(0, next);
    }
    if (!html::isSpace(c)) some = true;
    if (c == '<') {
      say("&lt;", next);
    } else if (c == '>') {
      say("&gt;", next);
    } else if (c == '&') {
      say("&amp;", next);
    } else {
      next(c);
    }
  }

  template <class Next>
  void element(const bool empty, Next next) {
    tag[n] = '\0';
    const bool closes = tag[0] == '/';
    const char* t = closes ? tag + 1 : tag;
    static const char* const kSkip[] = {"script", "style", "noscript", "svg", "button", "template", "iframe", "select",
                                        "head", "form", "video", "audio", "object", "canvas", nullptr};
    if (skipping > 0) {
      if (same(t, skip) && !empty) skipping += closes ? -1 : 1;
      return;
    }
    if (!closes && !empty && html::oneOf(t, kSkip)) {
      copy(skip, sizeof skip, t, length(t));
      skipping = 1;
      return;
    }
    if (same(t, "br")) {
      if (deep > 0) say("<br/>", next);
      return;
    }
    if (same(t, "hr")) {
      endParagraph(next);
      if (!has(8, 10)) say("<hr/>", next);
      return;
    }
    if (same(t, "td") || same(t, "th")) {
      if (!closes && some) letter(' ', next);
      return;
    }
    const int what = find(t);
    if (what < 0) return;
    if (what >= kInline) {
      if (closes) {
        // The ones inside it stay open.
        int at = deep;
        while (at > 0 && open[at - 1] != what) --at;
        if (at == 0) return;
        uint8_t again[kDeep];
        int k = 0;
        while (deep > at) {
          again[k++] = open[deep - 1];
          close(next);
        }
        close(next);
        while (k > 0) begin(again[--k], next);
      } else if (!empty && !has(what, what)) {
        if (!has(0, 6) && !has(10, 11)) begin(0, next);
        begin(what, next);
      }
      return;
    }
    // In a list's item, paragraphs are lines.
    if (what == 0 && has(10, 10)) {
      if (some) say("<br/>", next);
      some = false;
      return;
    }
    endParagraph(next);
    if (closes) {
      if (what >= 7 && what <= 10) end(what, next);
      return;
    }
    if (empty) return;
    if (what == 10) {
      // An item ends the one before, but not that of the list it is in.
      int at = deep;
      while (at > 0 && open[at - 1] != 8 && open[at - 1] != 9) --at;
      if (at == 0) {
        begin(8, next);
      } else {
        while (deep > at) close(next);
      }
    } else if (deep > 0 && (open[deep - 1] == 8 || open[deep - 1] == 9)) {
      begin(10, next);
    }
    // A paragraph starts with its first letter.
    if (what == 0 || (what <= 6 && has(10, 10))) return;
    begin(what, next);
  }

  template <class Next>
  void put(const char c, Next next) {
    const auto say1 = [this, &next](const char l) { letter(l, next); };
    if (state == Text) {
      if (c == '<') {
        letters.end(say1);
        state = Tag;
        n = 0;
        named = false;
        last = last2 = quote = 0;
      } else {
        letters.put(c, say1);
      }
      return;
    }
    if (state == Comment) {
      if (c == '>' && last == '-' && last2 == '-') state = Text;
      last2 = last;
      last = c;
      return;
    }
    if (!named) {
      if (n == 0 && c != '/' && skipping > 0 && (same(skip, "script") || same(skip, "style"))) {
        state = Text;  // a program's less than
        return;
      }
      if (n == 0 && c != '/' && c != '!' && c != '?' && !(lower(c) >= 'a' && lower(c) <= 'z')) {
        state = Text;
        letter('<', next);
        put(c, next);
        return;
      }
      if (!html::isSpace(c) && c != '>' && !(c == '/' && n > 0)) {
        if (static_cast<unsigned>(n) + 1 < sizeof tag) tag[n++] = lower(c);
        if (n == 3 && tag[0] == '!' && tag[1] == '-' && tag[2] == '-') {
          state = Comment;
          last = last2 = 0;
        }
        return;
      }
      named = true;
    }
    if (quote != 0) {
      if (c == quote) quote = 0;
      return;
    }
    if (c == '>') {
      state = Text;
      element(last == '/', next);
      return;
    }
    if ((c == '"' || c == '\'') && last == '=') quote = c;
    if (!html::isSpace(c)) last = c;
  }
  template <class Next>
  void finish(Next next) {
    letters.end([this, &next](const char l) { letter(l, next); });
    while (deep > 0) close(next);
  }
};

// ---- A small EPUB ---------------------------------------------------------------------------
// A zip whose files are stored as they are. Card has
//   bool write(int at, const uint8_t* data, int size)   at the end, or over what is there

template <class Card>
struct Book {
  struct File {
    uint32_t crc;
    uint32_t size;
    uint32_t at;
  };
  static constexpr int kFiles = 5;
  static const char* path(const int i) {
    static constexpr const char* kPaths[kFiles] = {"mimetype", "META-INF/container.xml", "content.opf", "toc.ncx", "text.xhtml"};
    return kPaths[i];
  }

  Card& card;
  File files[kFiles] = {};
  int file = -1;
  uint8_t out[512] = {};
  int have = 0;
  int at = 0;  // of the start of out
  bool good = true;
  explicit constexpr Book(Card& c) : card(c) {}

  void flush() {
    if (have > 0 && good) good = card.write(at, out, have);
    at += have;
    have = 0;
  }
  void raw(const uint8_t b) {
    if (have == static_cast<int>(sizeof out)) flush();
    out[have++] = b;
  }
  void word(const uint32_t v, const int bytes) {
    for (int i = 0; i < bytes; ++i) raw(static_cast<uint8_t>(v >> (8 * i)));
  }
  static uint32_t crc(uint32_t c, const uint8_t b) {
    static constexpr uint32_t kTable[16] = {0x00000000, 0x1DB71064, 0x3B6E20C8, 0x26D930AC, 0x76DC4190, 0x6B6B51F4, 0x4DB26158, 0x5005713C,
                                            0xEDB88320, 0xF00F9344, 0xD6D6A3E8, 0xCB61B38C, 0x9B64C2B0, 0x86D3D2D4, 0xA00AE278, 0xBDBDF21C};
    c ^= b;
    c = c >> 4 ^ kTable[c & 15];
    return c >> 4 ^ kTable[c & 15];
  }
  void put(const char c) {
    raw(static_cast<uint8_t>(c));
    files[file].crc = crc(files[file].crc, static_cast<uint8_t>(c));
    ++files[file].size;
  }
  void say(const char* s) {
    while (*s != '\0') put(*s++);
  }
  void escaped(const char* s) {
    for (; *s != '\0'; ++s) {
      if (*s == '&') {
        say("&amp;");
      } else if (*s == '<') {
        say("&lt;");
      } else if (*s == '>') {
        say("&gt;");
      } else if (*s == '"') {
        say("&quot;");
      } else {
        put(*s);
      }
    }
  }

  void head(const int i, const bool central) {
    const File& f = files[i];
    word(central ? 0x02014B50u : 0x04034B50u, 4);
    if (central) word(20, 2);
    word(20, 2);
    word(0, 2);  // no flags
    word(0, 2);  // stored
    word(0, 2);
    word(0x5C21, 2);  // 1 January 2026
    word(f.crc ^ 0xFFFFFFFFu, 4);
    word(f.size, 4);
    word(f.size, 4);
    word(static_cast<uint32_t>(length(path(i))), 2);
    word(0, 2);
    if (central) {
      word(0, 2);
      word(0, 2);
      word(0, 2);
      word(0, 4);
      word(f.at, 4);
    }
    for (const char* p = path(i); *p != '\0'; ++p) raw(static_cast<uint8_t>(*p));
  }
  void begin() {
    ++file;
    files[file] = File{0xFFFFFFFFu, 0, static_cast<uint32_t>(at + have)};
    head(file, false);
  }
  // The size and sum of a file are known only after it: they go in its head now.
  void end() {
    flush();
    const File& f = files[file];
    const uint32_t v[3] = {f.crc ^ 0xFFFFFFFFu, f.size, f.size};
    uint8_t b[12];
    for (int i = 0; i < 12; ++i) b[i] = static_cast<uint8_t>(v[i / 4] >> (8 * (i % 4)));
    if (good) good = card.write(static_cast<int>(f.at) + 14, b, 12);
  }

  // All before the article's own words.
  void open(const char* title, const char* site, const char* id) {
    begin();
    say("application/epub+zip");
    end();
    begin();
    say("<?xml version=\"1.0\"?><container version=\"1.0\" xmlns=\"urn:oasis:names:tc:opendocument:xmlns:container\"><rootfiles>"
        "<rootfile full-path=\"content.opf\" media-type=\"application/oebps-package+xml\"/></rootfiles></container>");
    end();
    begin();
    say("<?xml version=\"1.0\" encoding=\"utf-8\"?><package xmlns=\"http://www.idpf.org/2007/opf\" version=\"2.0\" unique-identifier=\"id\">"
        "<metadata xmlns:dc=\"http://purl.org/dc/elements/1.1/\"><dc:title>");
    escaped(title);
    say("</dc:title><dc:creator>");
    escaped(site);
    say("</dc:creator><dc:language>en</dc:language><dc:identifier id=\"id\">read-later-");
    escaped(id);
    say("</dc:identifier></metadata><manifest><item id=\"ncx\" href=\"toc.ncx\" media-type=\"application/x-dtbncx+xml\"/>"
        "<item id=\"text\" href=\"text.xhtml\" media-type=\"application/xhtml+xml\"/></manifest><spine toc=\"ncx\"><itemref idref=\"text\"/></spine></package>");
    end();
    begin();
    say("<?xml version=\"1.0\" encoding=\"utf-8\"?><ncx xmlns=\"http://www.daisy.org/z3986/2005/ncx/\" version=\"2005-1\"><head/><docTitle><text>");
    escaped(title);
    say("</text></docTitle><navMap><navPoint id=\"a\" playOrder=\"1\"><navLabel><text>");
    escaped(title);
    say("</text></navLabel><content src=\"text.xhtml\"/></navPoint></navMap></ncx>");
    end();
    begin();
    say("<?xml version=\"1.0\" encoding=\"utf-8\"?><html xmlns=\"http://www.w3.org/1999/xhtml\"><head><title>");
    escaped(title);
    say("</title></head><body><h1>");
    escaped(title);
    say("</h1>");
    if (site[0] != '\0') {
      say("<p><em>");
      escaped(site);
      say("</em></p>");
    }
  }
  bool close() {
    say("</body></html>");
    end();
    const uint32_t start = static_cast<uint32_t>(at + have);
    for (int i = 0; i < kFiles; ++i) head(i, true);
    const uint32_t size = static_cast<uint32_t>(at + have) - start;
    word(0x06054B50u, 4);
    word(0, 4);
    word(kFiles, 2);
    word(kFiles, 2);
    word(size, 4);
    word(start, 4);
    word(0, 2);
    flush();
    return good;
  }
};

}  // namespace later
