// Book Finder's reading of what the book sites answer, a piece of a file at a
// time, and the names books get on the card. GPL-3.0-or-later.
#pragma once

#include <stdint.h>

#include <initializer_list>

#include "html.h"

namespace books {

using namespace html;

constexpr int kPerPage = 25;
constexpr int kTitle = 160;
constexpr int kAuthor = 72;
constexpr int kUrl = 280;
constexpr int kId = 104;
constexpr int kLastPage = 190;  // the site answers no list much past 5,000 books

enum Site : uint8_t { Gutenberg, Wikisource, Archive, kSites };
// A book is known by a number: Gutenberg's own, or one made from what the
// other sites call it, which is out of its way.
struct Book {
  uint32_t number;
  char id[kId];  // the Archive's name for it
  char title[kTitle];
  char author[kAuthor];
};

// ---- Text ---------------------------------------------------------------------

inline int copy(char* out, const int cap, const char* s) {
  int n = 0;
  while (s[n] != '\0' && n + 1 < cap) {
    out[n] = s[n];
    ++n;
  }
  // Not half a letter at the end.
  if (s[n] != '\0') {
    while (n > 0 && (s[n] & 0xC0) == 0x80) --n;
  }
  out[n] = '\0';
  return n;
}

inline uint32_t number(const char* s) {
  uint32_t v = 0;
  for (; *s >= '0' && *s <= '9' && v < 100000000u; ++s) v = v * 10 + static_cast<uint32_t>(*s - '0');
  return v;
}

// Letters going into a line: spaces of any kind and length become one.
struct Line {
  char* out = nullptr;
  int cap = 0;
  int n = 0;
  bool gap = false;
  bool cut = false;
  Unescape once;
  void open(char* to, const int size) {
    out = to;
    cap = size;
    n = 0;
    gap = cut = false;
    once.n = -1;
  }
  void letter(const char c) {
    if (isSpace(c)) {
      gap = n > 0;
      return;
    }
    if (n + 3 >= cap) cut = true;
    if (cut) return;
    if (gap) out[n++] = ' ';
    gap = false;
    out[n++] = c;
  }
  void put(const char c) {
    once.put(c, [this](const char l) { letter(l); });
  }
  void close() {
    if (out == nullptr) return;
    once.end([this](const char l) { letter(l); });
    if (cut) {
      while (n > 0 && (out[n - 1] & 0xC0) == 0x80) --n;
      if (n > 0 && (out[n - 1] & 0x80) != 0) --n;
    }
    out[n] = '\0';
    out = nullptr;
  }
  bool isOpen() const { return out != nullptr; }
};

// An attribute's value with its entities undone; "" when it is not there.
inline void value(const char* tag, const char* name, char* out, const int cap) {
  int at = 0;
  int size = 0;
  out[0] = '\0';
  if (!attribute(tag, name, at, size)) return;
  Line line;
  line.open(out, cap);
  for (int i = 0; i < size; ++i) line.put(tag[at + i]);
  line.close();
}

// ---- Tags ---------------------------------------------------------------------

// Splits XML into tags and what is between them for To's tag(t) and text(c).
template <class To>
struct Xml {
  char tag[600];  // a tag's start: a picture inside one is not kept whole
  int n = 0;
  bool inTag = false;
  char quote = '\0';
  void feed(const char* s, const int size) {
    To& to = static_cast<To&>(*this);
    for (int i = 0; i < size; ++i) {
      const char c = s[i];
      if (!inTag) {
        if (c == '<') {
          inTag = true;
          n = 0;
          quote = '\0';
        } else {
          to.text(c);
        }
        continue;
      }
      if (quote != '\0') {
        if (c == quote) quote = '\0';
      } else if (c == '>') {
        inTag = false;
        tag[n] = '\0';
        to.element(tag);
        continue;
      } else if (c == '"' || c == '\'') {
        quote = c;
      }
      if (n + 1 < static_cast<int>(sizeof tag)) tag[n++] = c;
    }
  }
  static bool is(const char* t, const char* name) {
    while (*name != '\0') {
      if (lower(*t++) != *name++) return false;
    }
    return *t == '\0' || isSpace(*t) || *t == '/';
  }
};

// ---- A list of books --------------------------------------------------------------

struct ListReader : Xml<ListReader> {
  Book* books;
  int count;
  bool more;   // the site has a next page
  bool isFeed;
  bool inEntry;
  Book now;
  Line line;
  void open(Book* to) {
    books = to;
    count = n = 0;
    more = isFeed = inEntry = inTag = false;
    line.out = nullptr;
  }
  void text(const char c) {
    if (line.isOpen()) line.put(c);
  }
  void element(const char* t) {
    line.close();
    if (is(t, "feed")) isFeed = true;
    if (is(t, "entry")) {
      inEntry = true;
      now.number = 0;
      now.id[0] = '\0';
      now.title[0] = now.author[0] = '\0';
      return;
    }
    if (is(t, "/entry")) {
      // Entries with no book number lead to other lists.
      if (inEntry && now.number != 0 && now.title[0] != '\0' && count < kPerPage) books[count++] = now;
      inEntry = false;
      return;
    }
    if (is(t, "link")) {
      char s[80];
      value(t, "rel", s, sizeof s);
      if (same(s, "next")) more = true;
      value(t, "href", s, sizeof s);
      if (inEntry && starts(s, "/ebooks/")) now.number = number(s + 8);
      return;
    }
    if (!inEntry) return;
    if (is(t, "title")) line.open(now.title, kTitle);
    if (is(t, "content")) line.open(now.author, kAuthor);
  }
};

// ---- One book ------------------------------------------------------------------------

struct Edition {
  char url[kUrl];
  uint32_t size;
};
struct Details {
  char title[kTitle];
  char author[120];  // as the site writes it, with the years
  char summary[1700];
  char subjects[400];
  char language[40];
  char level[100];
  char cover[kUrl];
  char spare[60];  // another server that has the same files
  uint32_t authorNumber;
  Edition pictures;
  Edition words;
};

struct DetailReader : Xml<DetailReader> {
  Details* d;
  int entries;
  Line line;
  char para[1700];
  void open(Details* to) {
    d = to;
    *d = Details{};
    entries = n = 0;
    inTag = false;
    line.out = nullptr;
  }
  void text(const char c) {
    if (line.isOpen()) line.put(c);
  }
  const char* after(const char* name) const {
    if (!starts(para, name)) return nullptr;
    const char* s = para + length(name);
    while (isSpace(*s)) ++s;
    return s;
  }
  void paragraph() {
    line.close();
    if (entries != 1) return;
    if (const char* s = after("summary:")) copy(d->summary, sizeof d->summary, s);
    if (const char* s = after("reading level:")) {
      copy(d->level, sizeof d->level, s);
    }
    if (const char* s = after("language:")) copy(d->language, sizeof d->language, s);
    if (const char* s = after("author:")) {
      if (d->author[0] == '\0') copy(d->author, sizeof d->author, s);
    }
    if (const char* s = after("subject:")) {
      int k = length(d->subjects);
      if (k + length(s) + 3 < static_cast<int>(sizeof d->subjects)) {
        if (k > 0) k += copy(d->subjects + k, 3, "; ");
        copy(d->subjects + k, static_cast<int>(sizeof d->subjects) - k, s);
      }
    }
  }
  void link(const char* t) {
    char type[60];
    char rel[60];
    char href[kUrl];
    value(t, "type", type, sizeof type);
    value(t, "rel", rel, sizeof rel);
    value(t, "href", href, sizeof href);
    if (same(rel, "http://opds-spec.org/image") && d->cover[0] == '\0' && starts(href, "https://")) {
      copy(d->cover, sizeof d->cover, href);
    }
    if (starts(href, "/ebooks/author/") && d->authorNumber == 0) d->authorNumber = number(href + 15);
    if (!same(rel, "http://opds-spec.org/acquisition") || !same(type, "application/epub+zip")) return;
    // Three kinds are offered: without pictures, with them, and with them for
    // older readers.
    const bool plain = has(href, ".noimages");
    Edition& e = plain ? d->words : d->pictures;
    if (e.url[0] != '\0' && !has(href, ".epub3.")) return;
    char size[16];
    value(t, "length", size, sizeof size);
    copy(e.url, sizeof e.url, href);
    e.size = number(size);
  }
  void element(const char* t) {
    if (is(t, "entry")) ++entries;
    if (entries == 0) return;
    if (is(t, "title") && entries == 1) line.open(d->title, kTitle);
    if (is(t, "/title")) line.close();
    if (is(t, "p")) line.open(para, sizeof para);
    if (is(t, "/p") && line.isOpen()) paragraph();
    if (is(t, "link")) link(t);
  }
};

// The site sends the reader on from a book's address to where the file is, and
// readers before CrossDeck 1.2 do not follow. The place is always the same:
// .../ebooks/84.epub3.images is .../cache/epub/84/pg84-images-3.epub.
inline void straight(char* url) {
  struct Kind {
    const char* from;
    const char* to;
  };
  constexpr Kind kKinds[] = {{".epub3.images", "-images-3.epub"}, {".epub.images", "-images.epub"}, {".epub.noimages", ".epub"}};
  constexpr char kPlace[] = "https://www.gutenberg.org/ebooks/";
  if (!starts(url, kPlace)) return;
  char digits[12];
  int n = 0;
  const char* s = url + sizeof kPlace - 1;
  while (*s >= '0' && *s <= '9' && n + 1 < static_cast<int>(sizeof digits)) digits[n++] = *s++;
  digits[n] = '\0';
  if (n == 0) return;
  for (const Kind& k : kKinds) {
    if (!same(s, k.from)) continue;
    int at = 0;
    const char* const number = digits;
    for (const char* part : {"https://www.gutenberg.org/cache/epub/", number, "/pg", number, k.to}) at += copy(url + at, kUrl - at, part);
    return;
  }
}

// ---- JSON -------------------------------------------------------------------------------

// Reads JSON a letter at a time for To: open(depth) and close(depth) for every
// { and }, begin(key, depth) for a value, letter(c) for what is in it, and end().
template <class To>
struct Json {
  char key[24];
  int keySize = 0;
  int depth = 0;
  bool isKey = false;   // the text being read is one
  bool inText = false;
  bool inWord = false;  // a number, true, false or null
  uint32_t objects = 0; // a bit for each depth: an object, not a list
  int escape = 0;       // 1 after a backslash, 2 to 5 in \uXXXX
  uint32_t code = 0;
  bool wantKey = false;
  uint32_t high = 0;    // the first half of a letter that takes two
  void start() {
    key[0] = '\0';
    keySize = depth = escape = 0;
    isKey = inText = inWord = false;
    objects = code = high = 0;
  }
  void out(const uint32_t c) {
    char s[4];
    int n = 0;
    if (c < 0x80) {
      s[n++] = static_cast<char>(c);
    } else if (c < 0x800) {
      s[n++] = static_cast<char>(0xC0 | c >> 6);
    } else if (c < 0x10000) {
      s[n++] = static_cast<char>(0xE0 | c >> 12);
      s[n++] = static_cast<char>(0x80 | (c >> 6 & 63));
    } else {
      s[n++] = static_cast<char>(0xF0 | c >> 18);
      s[n++] = static_cast<char>(0x80 | (c >> 12 & 63));
      s[n++] = static_cast<char>(0x80 | (c >> 6 & 63));
    }
    if (c >= 0x80) s[n++] = static_cast<char>(0x80 | (c & 63));
    for (int i = 0; i < n; ++i) raw(s[i]);
  }
  void raw(const char c) {
    if (!isKey) {
      static_cast<To&>(*this).letter(c);
    } else if (keySize + 1 < static_cast<int>(sizeof key)) {
      key[keySize++] = c;
      key[keySize] = '\0';
    }
  }
  void escaped(const char c) {
    if (escape == 1) {
      if (c == 'u') {
        escape = 2;
        code = 0;
        return;
      }
      escape = 0;
      raw(c == 'n' || c == 't' || c == 'r' || c == 'b' || c == 'f' ? ' ' : c);
      return;
    }
    const char l = lower(c);
    code = code << 4 | static_cast<uint32_t>(l >= 'a' ? l - 'a' + 10 : l - '0');
    if (++escape < 6) return;
    escape = 0;
    if (code >= 0xD800 && code < 0xDC00) {
      high = code;
    } else if (code >= 0xDC00 && code < 0xE000) {
      if (high != 0) out(0x10000 + ((high - 0xD800) << 10) + (code - 0xDC00));
      high = 0;
    } else {
      out(code);
    }
  }
  void feed(const char* s, const int size) {
    To& to = static_cast<To&>(*this);
    for (int i = 0; i < size; ++i) {
      const char c = s[i];
      if (inText) {
        if (escape != 0) {
          escaped(c);
        } else if (c == '\\') {
          escape = 1;
        } else if (c != '"') {
          raw(c);
        } else {
          inText = false;
          if (!isKey) to.end();
          isKey = false;
        }
        continue;
      }
      const bool stops = c == ',' || c == '}' || c == ']' || isSpace(c);
      if (inWord) {
        if (!stops) {
          to.letter(c);
          continue;
        }
        inWord = false;
        to.end();
      }
      if (c == '{' || c == '[') {
        if (depth < 31) ++depth;
        objects = c == '{' ? objects | 1u << depth : objects & ~(1u << depth);
        wantKey = c == '{';
        if (c == '{') to.open(depth);
      } else if (c == '}' || c == ']') {
        if (c == '}') to.close(depth);
        if (depth > 0) --depth;
        wantKey = false;
      } else if (c == ',') {
        wantKey = (objects >> depth & 1) != 0;
      } else if (c == ':') {
        wantKey = false;
      } else if (c == '"') {
        inText = true;
        escape = 0;
        isKey = wantKey;
        if (isKey) {
          keySize = 0;
          key[0] = '\0';
        } else {
          to.begin(key, depth);
        }
      } else if (!isSpace(c)) {
        inWord = true;
        to.begin(key, depth);
        to.letter(c);
      }
    }
  }
};

// "Austen, Jane, 1775-1817" as "Jane Austen", where it lies.
inline void tidyName(char* s) {
  int first = -1;
  int second = -1;
  int n = 0;
  for (; s[n] != '\0'; ++n) {
    if (s[n] != ',') continue;
    if (first < 0) {
      first = n;
    } else if (second < 0) {
      second = n;
    }
  }
  if (first < 0) return;
  int from = first + 1;
  while (s[from] == ' ') ++from;
  int end = second < 0 ? n : second;
  if (s[from] >= '0' && s[from] <= '9') {  // only the years
    s[first] = '\0';
    return;
  }
  char last[kAuthor];
  int k = 0;
  while (k < first && k + 1 < kAuthor) last[k] = s[k], ++k;
  last[k] = '\0';
  int at = 0;
  while (from < end) s[at++] = s[from++];
  // No longer than it was: the comma makes room for the space.
  s[at++] = ' ';
  for (int i = 0; last[i] != '\0'; ++i) s[at++] = last[i];
  s[at] = '\0';
}

// The Archive's list, or Wikisource's: objects with the names below.
struct JsonLister : Json<JsonLister> {
  Book* books;
  int order[kPerPage];  // Wikisource answers in no order, but says it
  int count;
  bool more;
  bool isAnswer;
  bool inAnswer;
  Site site;
  int from;
  int inBook;   // the depth of the one being read; 0 for none
  bool skip;
  int index;
  Book now;
  char word[12];
  char year[8];
  Line line;
  void open(Book* to, const Site which, const int start_) {
    start();
    wantKey = false;
    books = to;
    site = which;
    from = start_;
    count = inBook = 0;
    more = isAnswer = inAnswer = false;
    line.out = nullptr;
  }
  void open(const int at) {
    if (inBook != 0) return;
    if (at == 2 && same(key, site == Archive ? "response" : "query")) inAnswer = isAnswer = true;
    if (!inAnswer || at != 4) return;
    inBook = at;
    skip = false;
    index = 0;
    now.number = 0;
    now.id[0] = now.title[0] = now.author[0] = year[0] = '\0';
  }
  void begin(const char* k, int) {
    if (inBook == 0) {
      if (same(k, "gsroffset")) more = true;
      if (same(k, "batchcomplete")) isAnswer = true;  // also when nothing was found
      if (same(k, "numFound")) line.open(word, sizeof word);
      return;
    }
    if (same(k, "title") && now.title[0] == '\0') line.open(now.title, kTitle);
    if (same(k, "identifier")) line.open(now.id, kId);
    if ((same(k, "creator") || same(k, "description")) && now.author[0] == '\0') line.open(now.author, kAuthor);
    if (same(k, "year") && year[0] == '\0') line.open(year, sizeof year);
    if (same(k, "pageid") || same(k, "index")) line.open(word, sizeof word);
    if (same(k, "disambiguation")) skip = true;
  }
  void letter(const char c) {
    if (line.isOpen()) line.put(c);
  }
  void end() {
    if (!line.isOpen()) return;
    line.close();
    if (same(key, "numFound")) more = static_cast<int>(number(word)) > from + kPerPage - 1;
    if (same(key, "pageid")) now.number = 200000000u + number(word) % 20000000u;
    if (same(key, "index")) index = static_cast<int>(number(word));
  }
  void close(const int at) {
    if (at == 2) inAnswer = false;
    if (at != inBook || inBook == 0) return;
    inBook = 0;
    if (site == Archive) {
      uint32_t h = 2166136261u;
      for (const char* s = now.id; *s != '\0'; ++s) h = (h ^ static_cast<uint8_t>(*s)) * 16777619u;
      now.number = now.id[0] == '\0' ? 0 : 600000000u + h % 300000000u;
      tidyName(now.author);
      if (year[0] != '\0') {
        int n = length(now.author);
        if (n + 8 < kAuthor) {
          if (n > 0) n += copy(now.author + n, kAuthor - n, ", ");
          copy(now.author + n, kAuthor - n, year);
        }
      }
    } else {
      // Pages below another are chapters.
      for (const char* s = now.title; *s != '\0'; ++s) skip = skip || *s == '/';
    }
    if (skip || now.number == 0 || now.title[0] == '\0' || count == kPerPage) return;
    int i = count++;
    for (; i > 0 && order[i - 1] > index; --i) {
      order[i] = order[i - 1];
      books[i] = books[i - 1];
    }
    order[i] = index;
    books[i] = now;
  }
};

// What the Archive knows of one book: where its EPUB lies, and about it.
struct ArchiveReader : Json<ArchiveReader> {
  Details* d;
  char server[60];
  char one[60];  // the two that have it: either may be down
  char two[60];
  char dir[kId + 30];
  char name[140];
  char size[12];
  char file[140];
  bool about;  // in "metadata"
  bool inTag;
  Line line;
  void open(Details* to) {
    start();
    wantKey = false;
    d = to;
    *d = Details{};
    server[0] = one[0] = two[0] = dir[0] = name[0] = size[0] = file[0] = '\0';
    about = inTag = false;
    line.out = nullptr;
  }
  void open(const int at) {
    if (at == 2) about = same(key, "metadata");
    if (at == 3) name[0] = size[0] = '\0';
  }
  void begin(const char* k, const int at) {
    inTag = false;
    if (at == 1) {
      if (same(k, "server")) line.open(server, sizeof server);
      if (same(k, "d1")) line.open(one, sizeof one);
      if (same(k, "d2")) line.open(two, sizeof two);
      if (same(k, "dir")) line.open(dir, sizeof dir);
    } else if (about) {
      if (same(k, "title") && d->title[0] == '\0') line.open(d->title, kTitle);
      if (same(k, "creator") && d->author[0] == '\0') line.open(d->author, sizeof d->author);
      if (same(k, "description") && d->summary[0] == '\0') line.open(d->summary, sizeof d->summary);
      if (same(k, "language") && d->language[0] == '\0') line.open(d->language, sizeof d->language);
      if (same(k, "subject") && d->subjects[0] == '\0') line.open(d->subjects, sizeof d->subjects);
    } else {
      if (same(k, "name")) line.open(name, sizeof name);
      if (same(k, "size")) line.open(size, sizeof size);
    }
  }
  void letter(const char c) {
    if (!line.isOpen()) return;
    // Descriptions may have HTML in them.
    if (c == '<') inTag = true;
    if (!inTag) line.put(c);
    if (c == '>' && inTag) {
      inTag = false;
      line.put(' ');
    }
  }
  void end() { line.close(); }
  static bool isEpub(const char* s) {
    const int n = length(s);
    return n > 5 && same(s + n - 5, ".epub");
  }
  void close(const int at) {
    if (at == 2) about = false;
    if (at != 3 || about || !isEpub(name) || file[0] != '\0') return;
    copy(file, sizeof file, name);
    d->pictures.size = number(size);
  }
  // Puts the addresses together once all is read.
  void done() {
    if (server[0] == '\0' || dir[0] == '\0') return;
    const auto put = [this](char* out, const char* last) {
      int n = 0;
      for (const char* s : {"https://", static_cast<const char*>(server), static_cast<const char*>(dir), "/"}) n += copy(out + n, kUrl - n, s);
      for (; *last != '\0' && n + 4 < kUrl; ++last) {
        const uint8_t c = static_cast<uint8_t>(*last);
        const bool plain = (c >= '0' && c <= '9') || (lower(*last) >= 'a' && lower(*last) <= 'z') || c == '-' || c == '.' || c == '_';
        if (plain) {
          out[n++] = *last;
          continue;
        }
        out[n++] = '%';
        out[n++] = "0123456789ABCDEF"[c >> 4];
        out[n++] = "0123456789ABCDEF"[c & 15];
      }
      out[n] = '\0';
      if (*last != '\0') out[0] = '\0';
    };
    if (file[0] != '\0') put(d->pictures.url, file);
    put(d->cover, "__ia_thumb.jpg");
    copy(d->spare, sizeof d->spare, same(server, one) ? two : one);
  }
};

// Makes `url` point at `server`.
inline void swapServer(char* url, const char* server) {
  constexpr int kFrom = 8;  // after https://
  int end = kFrom;
  while (url[end] != '\0' && url[end] != '/') ++end;
  char rest[kUrl];
  copy(rest, sizeof rest, url + end);
  const int n = kFrom + copy(url + kFrom, kUrl - kFrom, server);
  copy(url + n, kUrl - n, rest);
}
// Turns to the other server; the one in use becomes the spare.
inline bool useSpare(Details& d) {
  if (d.spare[0] == '\0' || d.pictures.url[0] == '\0') return false;
  char was[60];
  int n = 0;
  for (const char* s = d.pictures.url + 8; *s != '\0' && *s != '/' && n + 1 < static_cast<int>(sizeof was); ++s) was[n++] = *s;
  was[n] = '\0';
  swapServer(d.pictures.url, d.spare);
  swapServer(d.cover, d.spare);
  copy(d.spare, sizeof d.spare, was);
  return true;
}

// ---- The lists -----------------------------------------------------------------------------

struct Language {
  const char* code;
  const char* name;
  const char* three;  // as libraries write it
};
constexpr Language kLanguages[] = {
    {"en", "English", "eng"}, {"fr", "French", "fre"},     {"de", "German", "ger"},  {"es", "Spanish", "spa"}, {"it", "Italian", "ita"},
    {"pt", "Portuguese", "por"}, {"nl", "Dutch", "dut"},   {"fi", "Finnish", "fin"}, {"sv", "Swedish", "swe"}, {"da", "Danish", "dan"},
    {"hu", "Hungarian", "hun"}, {"pl", "Polish", "pol"},   {"el", "Greek", "gre"},   {"la", "Latin", "lat"},   {"eo", "Esperanto", "epo"},
    {"zh", "Chinese", "chi"},
};
constexpr int kLanguageCount = static_cast<int>(sizeof kLanguages / sizeof kLanguages[0]);

struct Subject {
  uint16_t shelf;
  const char* name;
};
// Project Gutenberg's own main categories, in its order.
constexpr Subject kSubjects[] = {
    {644, "Adventure"},
    {654, "American literature"},
    {653, "British literature"},
    {652, "French literature"},
    {651, "German literature"},
    {650, "Russian literature"},
    {649, "Classics"},
    {643, "Biographies"},
    {645, "Novels"},
    {634, "Short stories"},
    {637, "Poetry"},
    {642, "Plays and films"},
    {639, "Romance"},
    {638, "Science fiction and fantasy"},
    {640, "Crime and mystery"},
    {646, "Myths and folklore"},
    {641, "Humour"},
    {636, "Children and young adults"},
    {656, "History, American"},
    {657, "History, British"},
    {658, "History, European"},
    {659, "History, ancient"},
    {660, "History, medieval"},
    {661, "History, early modern"},
    {662, "History, modern"},
    {665, "History, warfare"},
    {686, "Archaeology"},
    {647, "Essays and letters"},
    {691, "Philosophy"},
    {692, "Religion"},
    {688, "Psychology"},
    {693, "Sociology"},
    {694, "Politics"},
    {696, "Economics"},
    {675, "Art"},
    {674, "Architecture"},
    {677, "Music"},
    {678, "Cooking and drinking"},
    {680, "Sports and hobbies"},
    {679, "How to"},
    {648, "Travel"},
    {683, "Nature and gardening"},
    {681, "Health"},
    {672, "Mathematics"},
    {667, "Physics"},
    {668, "Chemistry"},
    {669, "Biology"},
    {670, "Earth and farming"},
    {671, "Engineering"},
    {697, "Reference"},
};
constexpr int kSubjectCount = static_cast<int>(sizeof kSubjects / sizeof kSubjects[0]);

// Where to look next for a page of books at random when `page` was past the
// end of its list; -1 when even the first was empty.
inline int nearer(const int page) { return page > 0 ? page / 3 : -1; }

// ---- Files --------------------------------------------------------------------------------------

// "Title - Author.epub", in letters every card and computer takes.
inline void fileName(const char* title, const char* author, char* out, const int cap) {
  int n = 0;
  bool gap = false;
  const auto add = [&](const char* s, const int most) {
    const int from = n;
    int word = n;  // where the last whole word ended
    for (; *s != '\0'; ++s) {
      const char c = *s;
      const bool bad = c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|';
      if (bad || isSpace(c) || static_cast<uint8_t>(c) < 32) {
        // "Emma: a novel" keeps a dash where the colon was.
        if (!gap && n > from) word = n;
        if ((c == ':' || c == '/') && n > from && s[1] != '\0' && n + 2 < cap) {
          out[n++] = ' ';
          out[n++] = '-';
        }
        gap = n > from;
        continue;
      }
      if (n - from + 2 >= most) {
        n = word;
        while (word == from && n < from + most / 2) ++n;  // one word longer than there is room for
        break;
      }
      if (gap) out[n++] = ' ';
      gap = false;
      out[n++] = c;
    }
    gap = false;
    while (n > from && (out[n - 1] == ' ' || out[n - 1] == '.' || out[n - 1] == ',' || out[n - 1] == ';' || out[n - 1] == '-')) --n;
  };
  const auto put = [&](const char* s) {
    for (; *s != '\0' && n + 1 < cap; ++s) out[n++] = *s;
  };
  while (*title == '.' || *title == ' ') ++title;
  add(title, 90);
  if (n == 0) put("Book");
  if (author[0] != '\0') {
    put(" - ");
    const int was = n;
    add(author, 48);
    if (n == was) n -= 3;
  }
  put(".epub");
  out[n] = '\0';
}

// Finds a folder for books in the listing of the card's top level, whatever
// its capitals; "" for none. `out` gets "/Books/".
inline void bookFolder(const char* listing, char* out, const int cap) {
  static const char* const kNames[] = {"books/", "ebooks/", "library/", nullptr};
  copy(out, cap, "/");
  for (int k = 0; kNames[k] != nullptr; ++k) {
    for (const char* p = listing; *p != '\0';) {
      const char* end = p;
      while (*end != '\0' && *end != '\n') ++end;
      if (end - p == length(kNames[k]) && starts(p, kNames[k])) {
        int i = 1;
        for (; p < end && i + 1 < cap; ++p) out[i++] = *p;
        out[i] = '\0';
        return;
      }
      p = *end == '\0' ? end : end + 1;
    }
  }
}

}  // namespace books
