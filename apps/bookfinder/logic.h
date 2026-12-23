// Book Finder's reading of Project Gutenberg's OPDS catalogue, a piece of a
// file at a time, and the names books get on the card. GPL-3.0-or-later.
#pragma once

#include <stdint.h>

#include "html.h"

namespace books {

using namespace html;

constexpr int kPerPage = 25;
constexpr int kTitle = 160;
constexpr int kAuthor = 72;
constexpr int kUrl = 200;
constexpr int kLastPage = 190;  // the site answers no list much past 5,000 books

struct Book {
  uint32_t number;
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

// ---- The lists -----------------------------------------------------------------------------

struct Language {
  const char* code;
  const char* name;
};
constexpr Language kLanguages[] = {
    {"en", "English"}, {"fr", "French"},     {"de", "German"},  {"es", "Spanish"}, {"it", "Italian"},
    {"pt", "Portuguese"}, {"nl", "Dutch"},   {"fi", "Finnish"}, {"sv", "Swedish"}, {"da", "Danish"},
    {"hu", "Hungarian"}, {"pl", "Polish"},   {"el", "Greek"},   {"la", "Latin"},   {"eo", "Esperanto"},
    {"zh", "Chinese"},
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
