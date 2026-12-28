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

enum Site : uint8_t { Gutenberg, Standard, Faded, Glashan, Wikisource, kSites };
// A book is known by a number: Gutenberg's own, or one made from what the
// other sites call it, which is out of its way.
struct Book {
  uint32_t number;
  char id[kId];  // where the site has it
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

// Wikisource's list: objects with the names below.
struct JsonLister : Json<JsonLister> {
  Book* books;
  int order[kPerPage];  // Wikisource answers in no order, but says it
  int count;
  bool more;
  bool isAnswer;
  bool inAnswer;
  int inBook;   // the depth of the one being read; 0 for none
  bool skip;
  int index;
  Book now;
  char word[12];
  Line line;
  void open(Book* to) {
    start();
    wantKey = false;
    books = to;
    count = inBook = 0;
    more = isAnswer = inAnswer = false;
    line.out = nullptr;
  }
  void open(const int at) {
    if (inBook != 0) return;
    if (at == 2 && same(key, "query")) inAnswer = isAnswer = true;
    if (!inAnswer || at != 4) return;
    inBook = at;
    skip = false;
    index = 0;
    now.number = 0;
    now.id[0] = now.title[0] = now.author[0] = '\0';
  }
  void begin(const char* k, int) {
    if (inBook == 0) {
      if (same(k, "gsroffset")) more = true;
      if (same(k, "batchcomplete")) isAnswer = true;  // also when nothing was found
      return;
    }
    if (same(k, "title") && now.title[0] == '\0') line.open(now.title, kTitle);
    if (same(k, "description") && now.author[0] == '\0') line.open(now.author, kAuthor);
    if (same(k, "pageid") || same(k, "index")) line.open(word, sizeof word);
    if (same(k, "disambiguation")) skip = true;
  }
  void letter(const char c) {
    if (line.isOpen()) line.put(c);
  }
  void end() {
    if (!line.isOpen()) return;
    line.close();
    if (same(key, "pageid")) now.number = 200000000u + number(word) % 20000000u;
    if (same(key, "index")) index = static_cast<int>(number(word));
  }
  void close(const int at) {
    if (at == 2) inAnswer = false;
    if (at != inBook || inBook == 0) return;
    inBook = 0;
    // Pages below another are chapters.
    for (const char* c = now.title; *c != '\0'; ++c) skip = skip || *c == '/';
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

// ---- Standard Ebooks and Faded Page, whose answers are web pages ---------------------------

// A number for a book the site calls by a name.
inline uint32_t numberOf(const char* id) {
  uint32_t h = 2166136261u;
  for (const char* s = id; *s != '\0'; ++s) h = (h ^ static_cast<uint8_t>(*s)) * 16777619u;
  return 600000000u + h % 300000000u;
}
inline bool endsWith(const char* s, const char* with) {
  const int n = length(s);
  const int k = length(with);
  return n >= k && same(s + n - k, with);
}

struct StandardLister : Xml<StandardLister> {
  Book* books;
  int count;
  bool more;
  bool isAnswer;
  bool inBook;
  Book now;
  Line line;
  void open(Book* to) {
    books = to;
    count = n = 0;
    more = isAnswer = inBook = inTag = false;
    line.out = nullptr;
  }
  void text(const char c) {
    if (line.isOpen()) line.put(c);
  }
  void element(const char* t) {
    line.close();
    char s[kId + 40];
    if (is(t, "form")) {
      value(t, "action", s, sizeof s);
      if (same(s, "/ebooks")) isAnswer = true;
    } else if (is(t, "a")) {
      value(t, "rel", s, sizeof s);
      if (same(s, "next")) more = true;
    } else if (is(t, "li")) {
      value(t, "about", s, sizeof s);
      if (!starts(s, "/ebooks/")) return;
      inBook = length(s) < kId;
      copy(now.id, kId, s);
      now.number = numberOf(s);
      now.title[0] = now.author[0] = '\0';
    } else if (is(t, "/li")) {
      if (inBook && now.title[0] != '\0' && count < kPerPage) books[count++] = now;
      inBook = false;
    } else if (inBook && is(t, "div")) {
      // Books still to be made, or not free yet, are listed without a cover.
      value(t, "class", s, sizeof s);
      if (same(s, "placeholder-cover")) inBook = false;
    } else if (inBook && is(t, "span")) {
      value(t, "property", s, sizeof s);
      if (!same(s, "schema:name")) return;
      if (now.title[0] == '\0') {
        line.open(now.title, kTitle);
      } else if (now.author[0] == '\0') {
        line.open(now.author, kAuthor);
      }
    }
  }
};

constexpr char kStandard[] = "https://standardebooks.org";
constexpr char kFaded[] = "https://www.fadedpage.com/";
constexpr char kGlashan[] = "https://freeread.de/@RGLibrary/";

struct PageReader : Xml<PageReader> {
  Details* d;
  Site site;
  char label[24];
  char next;  // what the next cell of the table is about
  bool about;  // in Standard Ebooks' description
  Line line;
  void open(Details* to, const Site which) {
    d = to;
    *d = Details{};
    site = which;
    n = 0;
    label[0] = next = '\0';
    inTag = about = false;
    line.out = nullptr;
  }
  void text(const char c) {
    if (line.isOpen()) line.put(c);
  }
  void join(char* out, const char* a, const char* b, const char* c) {
    int k = 0;
    for (const char* s : {a, b, c}) k += copy(out + k, kUrl - k, s);
    if (k >= kUrl - 1) out[0] = '\0';
  }
  void element(const char* t) {
    if (is(t, "h1") && d->title[0] == '\0') line.open(d->title, kTitle);
    if (is(t, "/h1")) line.close();
    if (site == Standard) {
      standard(t);
    } else {
      faded(t);
    }
  }
  void standard(const char* t) {
    char s[kUrl];
    if (is(t, "div")) {
      value(t, "property", s, sizeof s);
      if (same(s, "schema:description") && d->summary[0] == '\0') line.open(d->summary, sizeof d->summary);
    } else if (is(t, "/div")) {
      line.close();
    } else if (is(t, "p") && line.isOpen()) {
      line.put(' ');
    } else if (is(t, "meta")) {
      value(t, "property", s, sizeof s);
      if (same(s, "schema:thumbnailUrl")) value(t, "content", d->cover, sizeof d->cover);
    } else if (is(t, "a") && d->pictures.url[0] == '\0') {
      value(t, "class", s, sizeof s);
      if (!same(s, "epub")) return;
      value(t, "href", s, sizeof s);
      // The address alone is a page that thanks for the download and then
      // sends the browser on to this one.
      if (starts(s, "/ebooks/") && endsWith(s, ".epub")) join(d->pictures.url, kStandard, s, "?source=download");
    }
  }
  void faded(const char* t) {
    if (is(t, "td")) {
      if (next == 'D') {
        line.open(d->summary, sizeof d->summary);
      } else if (next == 'T') {
        line.open(d->subjects, sizeof d->subjects);
      } else {
        line.open(label, sizeof label);
      }
      next = '\0';
    } else if (is(t, "/td")) {
      if (line.out == label) {
        line.close();
        next = same(label, "Description:") ? 'D' : same(label, "Tags:") ? 'T' : '\0';
      }
      line.close();
    } else if (is(t, "span")) {
      line.close();  // a link to suggest another description
    } else if (is(t, "a") && d->pictures.url[0] == '\0') {
      char s[80];
      value(t, "href", s, sizeof s);
      if (starts(s, "link.php?file=") && endsWith(s, ".epub")) join(d->pictures.url, kFaded, s, "");
    }
  }
};

// ---- The books this app has a list of -----------------------------------------------------

// Letters without their accents and capitals; spaces for what is none. The
// apostrophe goes, so that alices finds Alice's.
inline int fold(const char* s, char* out, const int cap) {
  static const char kPlain[] = "aaaaaaaceeeeiiiidnooooo ouuuuypsaaaaaaaceeeeiiiidnooooo ouuuuypy";
  int n = 0;
  while (*s != '\0' && n + 1 < cap) {
    const uint8_t c = static_cast<uint8_t>(*s);
    const uint8_t two = static_cast<uint8_t>(s[1]);
    if (c == 0xC3 && two >= 0x80 && two < 0xC0) {
      out[n++] = kPlain[two - 0x80];
      s += 2;
    } else if (c == 0xE2 && two == 0x80 && s[2] != '\0') {
      const uint8_t three = static_cast<uint8_t>(s[2]);
      if (three != 0x98 && three != 0x99) out[n++] = ' ';
      s += 3;
    } else {
      const char l = lower(*s++);
      if (l == '\'') continue;
      out[n++] = (l >= 'a' && l <= 'z') || (l >= '0' && l <= '9') || c >= 0x80 ? l : ' ';
    }
  }
  out[n] = '\0';
  return n;
}

// Keeps where the lines of a list are that have every word, those with all of
// them in the title first. The lists are long and the reader is slow, so only
// the longest word is looked for; the lines that have it are looked at closely.
// A line with accents or apostrophes has its words again without them at its end.
struct Finder {
  static constexpr int kMost = 400;
  static constexpr int kWords = 8;
  static constexpr int kRow = 800;
  char asked[110];
  const char* word[kWords];
  int words;
  const char* probe;
  uint32_t titled[kMost];
  uint32_t others[kMost];
  int inTitle;
  int elsewhere;
  char row[kRow];
  char plain[kRow];
  uint32_t at;
  void open(const char* query) {
    words = inTitle = elsewhere = 0;
    at = 0;
    probe = "";
    fold(query, asked, sizeof asked);
    for (char* s = asked; *s != '\0';) {
      if (*s == ' ') {
        *s++ = '\0';
        continue;
      }
      const char* const begin = s;
      while (*s != '\0' && *s != ' ') ++s;
      if (words == kWords) continue;
      word[words++] = begin;
    }
    for (int i = 0; i < words; ++i) {
      if (length(word[i]) > length(probe)) probe = word[i];
    }
  }
  // The other way to use one: the books with the highest numbers, which Faded
  // Page makes from the day a book came. others[] has the numbers meanwhile.
  void openNewest() {
    inTitle = elsewhere = 0;
    at = 0;
  }
  int feedNewest(const char* s, const int size) {
    int begin = 0;
    for (int i = 0; i < size; ++i) {
      // Four letters at a time while none of them ends a line.
      for (uint32_t four; i + 4 <= size && reinterpret_cast<uintptr_t>(s + i) % 4 == 0; i += 4) {
        __builtin_memcpy(&four, __builtin_assume_aligned(s + i, 4), 4);
        four ^= 0x0A0A0A0Au;
        if (((four - 0x01010101u) & ~four & 0x80808080u) != 0) break;
      }
      if (i >= size) break;
      if (s[i] != '\n') continue;
      const uint32_t v = i > begin ? number(s + begin + 1) : 0;
      if (v != 0 && (inTitle < kMost || v > others[kMost - 1])) {
        int k = inTitle < kMost ? inTitle++ : kMost - 1;
        for (; k > 0 && others[k - 1] < v; --k) others[k] = others[k - 1], titled[k] = titled[k - 1];
        others[k] = v;
        titled[k] = at + static_cast<uint32_t>(begin);
      }
      begin = i + 1;
    }
    at += static_cast<uint32_t>(begin);
    return begin;
  }
  int count() const { return inTitle + elsewhere; }
  uint32_t where(const int i) const { return i < inTitle ? titled[i] : others[i - inTitle]; }
  // Words are found by how they begin: aust finds Austen, and emma no Gemma.
  static bool hasWord(const char* text, const char* w) {
    for (const char* s = text; *s != '\0'; ++s) {
      if ((s == text || s[-1] == ' ') && starts(s, w)) return true;
    }
    return false;
  }
  bool all(const char* text) const {
    for (int i = 0; i < words; ++i) {
      if (!hasWord(text, word[i])) return false;
    }
    return words > 0;
  }
  void look(const char* s, const int size, const uint32_t rowAt) {
    int n = 0;
    while (n < size && n + 1 < kRow) row[n] = s[n], ++n;
    row[n] = '\0';
    char* title = row;
    while (*title != '\0' && *title != '\t') ++title;
    fold(title, plain, sizeof plain);
    if (!all(plain)) return;
    char* end = title + (*title != '\0');
    while (*end != '\0' && *end != '\t') ++end;
    *end = '\0';
    fold(title, plain, sizeof plain);
    if (all(plain)) {
      if (inTitle < kMost) titled[inTitle++] = rowAt;
    } else if (elsewhere < kMost) {
      others[elsewhere++] = rowAt;
    }
  }
  // Takes the whole lines `s` begins with and answers how much that was; what
  // is left has to come again with more after it.
  int feed(const char* s, const int size) {
    int whole = size;
    while (whole > 0 && s[whole - 1] != '\n') --whole;
    const char* const end = s + whole;
    const char first = probe[0];
    for (const char* p = s; p < end && first != '\0'; ++p) {
      // A capital and its small letter are 32 apart.
      if ((*p | 32) != first) continue;
      const char* a = p + 1;
      const char* b = probe + 1;
      while (*b != '\0' && a < end && ((*a | 32) == *b || *a == *b)) ++a, ++b;
      if (*b != '\0') continue;
      if (p > s) {
        const char l = lower(p[-1]);
        if ((l >= 'a' && l <= 'z') || (l >= '0' && l <= '9')) continue;
      }
      const char* from = p;
      while (from > s && from[-1] != '\n') --from;
      while (*p != '\n') ++p;
      look(from, static_cast<int>(p - from), at + static_cast<uint32_t>(from - s));
    }
    at += static_cast<uint32_t>(whole);
    return whole;
  }
};

// Makes a book of a line of the list; what follows the line is left alone.
inline bool readRow(const char* s, Book& b) {
  const char site = *s;
  if (site == '\0' || site == '\n') return false;
  ++s;
  b = Book{};
  char year[8] = {};
  const auto part = [&s](char* out, const int cap) {
    char all[kTitle + 260];
    int n = 0;
    for (; *s != '\0' && *s != '\n' && *s != '\t'; ++s) {
      if (n + 1 < static_cast<int>(sizeof all)) all[n++] = *s;
    }
    all[n] = '\0';
    if (*s == '\t') ++s;
    copy(out, cap, all);
    return n < cap;
  };
  if (!part(b.id, kId)) return false;
  part(b.title, kTitle);
  part(b.author, kAuthor - 6);
  part(year, sizeof year);
  if (year[0] != '\0') {
    int n = length(b.author);
    if (n > 0) n += copy(b.author + n, kAuthor - n, ", ");
    copy(b.author + n, kAuthor - n, year);
  }
  b.number = site == 'F' && b.id[0] >= '1' && b.id[0] <= '9' ? number(b.id) : numberOf(b.id);
  return b.title[0] != '\0';
}
// "Edgar Rice Burroughs, 1912" without the year.
inline void withoutYear(char* s) {
  const int n = length(s);
  int i = n;
  while (i > 0 && s[i - 1] >= '0' && s[i - 1] <= '9') --i;
  if (n - i != 4) return;
  if (i == 0) s[0] = '\0';
  if (i > 2 && s[i - 1] == ' ' && s[i - 2] == ',') s[i - 2] = '\0';
}

// Where a file of Roy Glashan's Library is.
inline void glashan(const char* path, char* out) {
  int n = copy(out, kUrl, kGlashan);
  for (; *path != '\0' && n + 4 < kUrl; ++path) {
    const uint8_t c = static_cast<uint8_t>(*path);
    const char l = lower(*path);
    if ((l >= 'a' && l <= 'z') || (c >= '0' && c <= '9') || c == '/' || c == '@' || c == '-' || c == '_' || c == '.') {
      out[n++] = *path;
      continue;
    }
    out[n++] = '%';
    out[n++] = "0123456789ABCDEF"[c >> 4];
    out[n++] = "0123456789ABCDEF"[c & 15];
  }
  out[*path != '\0' ? 0 : n] = '\0';
}

// ---- The lists -----------------------------------------------------------------------------

struct Language {
  const char* code;
  const char* name;
};
constexpr Language kLanguages[] = {
    {"en", "English"}, {"fr", "French"}, {"de", "German"}, {"es", "Spanish"},
    {"it", "Italian"}, {"pt", "Portuguese"}, {"nl", "Dutch"}, {"fi", "Finnish"},
    {"sv", "Swedish"}, {"da", "Danish"}, {"hu", "Hungarian"}, {"pl", "Polish"},
    {"el", "Greek"}, {"la", "Latin"}, {"eo", "Esperanto"}, {"zh", "Chinese"},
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

// Standard Ebooks' own subjects, without the two that nearly every book has.
struct Shelf {
  const char* key;
  const char* name;
};
constexpr Shelf kStandardShelves[] = {
    {"adventure", "Adventure"}, {"autobiography", "Autobiography"}, {"biography", "Biography"},
    {"childrens", "Children's"}, {"comedy", "Comedy"}, {"drama", "Drama"}, {"fantasy", "Fantasy"},
    {"horror", "Horror"}, {"memoir", "Memoir"}, {"mystery", "Mystery"}, {"nonfiction", "Nonfiction"},
    {"philosophy", "Philosophy"}, {"poetry", "Poetry"}, {"satire", "Satire"},
    {"science-fiction", "Science fiction"}, {"shorts", "Short stories"},
    {"spirituality", "Spirituality"}, {"travel", "Travel"},
};
constexpr int kStandardShelfCount = static_cast<int>(sizeof kStandardShelves / sizeof kStandardShelves[0]);
constexpr int kStandardPages = 60;  // it had 65 pages of 24 books in December 2026

// Categories of the English Wikisource, as an address has them.
constexpr Shelf kWikiShelves[] = {
    {"Novels", "Novels"}, {"Short%20stories", "Short stories"}, {"Autobiographies", "Autobiographies"},
    {"Essays", "Essays"}, {"Fantasy", "Fantasy"}, {"Ghost%20stories", "Ghost stories"}, {"Plays", "Plays"},
    {"Poems", "Poems"}, {"Poetry", "Poetry"}, {"Science%20fiction", "Science fiction"},
};
constexpr int kWikiShelfCount = static_cast<int>(sizeof kWikiShelves / sizeof kWikiShelves[0]);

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
