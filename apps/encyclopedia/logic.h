// What Encyclopedia reads: a pack's title index, the articles in an unpacked
// block, and the article's markup laid out in pages. The format is CrossRetro's
// (docs/apps/wikipedia-pack-format.md there), version 1. Everything is read a
// few bytes at a time through one cache of pages, so an article may be far
// bigger than the reader's memory. GPL-3.0-or-later.
#pragma once

#include <stdint.h>

#include "TitleFold.h"
#include "html.h"

namespace ency {

constexpr uint32_t kNone = 0xFFFFFFFFu;
constexpr int kTitle = 256;
constexpr int kDirectoryHead = 12;

inline uint32_t blockOf(const uint32_t locator) { return locator >> 12; }
inline int slotOf(const uint32_t locator) { return static_cast<int>(locator & 0xFFF); }

inline uint32_t le(const uint8_t* p, const int n) {
  uint32_t v = 0;
  for (int i = n; i-- > 0;) v = v << 8 | p[i];
  return v;
}

inline int compare(const char* a, const int an, const char* b, const int bn) {
  for (int i = 0; i < an && i < bn; ++i) {
    const int d = static_cast<uint8_t>(a[i]) - static_cast<uint8_t>(b[i]);
    if (d != 0) return d;
  }
  return an - bn;
}

// "/wikipedia" for the first language, "/wikipedia/de" for others.
inline bool isPackFolder(const char* s, const int n) {
  if (n < 1 || n > 15 || s[0] < 'a' || s[0] > 'z') return false;
  for (int i = 1; i < n; ++i) {
    if (!((s[i] >= 'a' && s[i] <= 'z') || (s[i] >= '0' && s[i] <= '9') || s[i] == '-')) return false;
  }
  return compare(s, n, "shards", 6) != 0 && compare(s, n, "overlay", 7) != 0;
}

// ---- Titles --------------------------------------------------------------------

struct Entry {
  char title[kTitle];
  int size;
  uint32_t locator;
  bool redirect;
};

struct Key {
  char text[kTitle];
  int size;
  void set(const char* s, const int n) {
    size_t out = 0;
    wikipedia::foldTitle(s, static_cast<size_t>(n), text, sizeof text, &out);
    size = static_cast<int>(out);
  }
};

template <class Pages>
struct Index {
  static constexpr uint32_t kBlock = 4096;
  Pages* pages;
  uint32_t file;
  uint32_t blocks;

  bool open(Pages& p, const uint32_t which) {
    pages = &p;
    file = which;
    blocks = 0;
    uint8_t head[32];
    if (!p.copy(which, 0, head, 32) || le(head, 4) != 0x49544B57u || head[4] != 1 || le(head + 16, 4) != kBlock) return false;
    blocks = le(head + 12, 4);
    return blocks > 0;
  }

  // One place in the index, moving forward.
  struct Walk {
    uint32_t block;
    int left;
    uint32_t at;
    Entry entry;
  };
  bool start(Walk& w, const uint32_t block) {
    uint8_t n[2];
    w.block = block;
    w.at = 32 + block * kBlock;
    w.entry.size = 0;
    if (block >= blocks || !pages->copy(file, w.at, n, 2)) return false;
    w.left = static_cast<int>(le(n, 2));
    w.at += 2;
    return next(w);
  }
  bool next(Walk& w) {
    if (w.left == 0) return start(w, w.block + 1);
    uint8_t h[8];
    if (!pages->copy(file, w.at, h, 8)) return false;
    const int shared = h[0];
    const int rest = h[1];
    if (shared > w.entry.size || shared + rest >= kTitle ||
        w.at + 8 + static_cast<uint32_t>(rest) > 32 + (w.block + 1) * kBlock ||
        !pages->copy(file, w.at + 8, reinterpret_cast<uint8_t*>(w.entry.title) + shared, rest)) {
      return false;
    }
    w.entry.size = shared + rest;
    w.entry.title[w.entry.size] = '\0';
    w.entry.redirect = (h[2] & 1) != 0;
    w.entry.locator = le(h + 4, 4);
    w.at += 8 + static_cast<uint32_t>(rest);
    --w.left;
    return true;
  }
  // The first entry whose key is not below `key`.
  bool seek(Walk& w, const Key& key, Key& scratch) {
    uint32_t low = 0;
    uint32_t high = blocks;  // the answer's block starts below the key, or is block 0
    while (high - low > 1) {
      const uint32_t mid = low + (high - low) / 2;
      if (!start(w, mid)) return false;
      scratch.set(w.entry.title, w.entry.size);
      if (compare(scratch.text, scratch.size, key.text, key.size) < 0) {
        low = mid;
      } else {
        high = mid;
      }
    }
    bool good = start(w, low);
    while (good) {
      scratch.set(w.entry.title, w.entry.size);
      if (compare(scratch.text, scratch.size, key.text, key.size) >= 0) return true;
      good = next(w);
    }
    return false;
  }
};

struct Row {
  char title[80];
  uint32_t locator;
};

inline void putTitle(char* out, const int cap, const char* s) {
  int n = 0;
  while (s[n] != '\0' && n < cap - 1) {
    out[n] = s[n];
    ++n;
  }
  if (s[n] != '\0') {
    while (n > 0 && (s[n] & 0xC0) == 0x80) --n;
  }
  out[n] = '\0';
}

// Titles over every index of a pack.
template <class Pages>
struct Titles {
  static constexpr int kFiles = 2;
  Index<Pages> index[kFiles];
  int files;
  typename Index<Pages>::Walk walk[kFiles];
  Key key, other[kFiles];

  // An article by its title: the same letters if there is one, else the
  // first that differs only in capitals or accents.
  bool find(const char* title, const int n, uint32_t& locator) {
    key.set(title, n);
    bool any = false;
    for (int f = 0; f < files; ++f) {
      auto& w = walk[f];
      bool good = index[f].seek(w, key, other[f]);
      while (good && compare(other[f].text, other[f].size, key.text, key.size) == 0) {
        if (compare(w.entry.title, w.entry.size, title, n) == 0) {
          locator = w.entry.locator;
          return true;
        }
        if (!any) {
          any = true;
          locator = w.entry.locator;
        }
        good = index[f].next(w);
        if (good) other[f].set(w.entry.title, w.entry.size);
      }
    }
    return any;
  }

  // The titles that begin with `text`, in order, one row an article: by its
  // own title if that matched, else by the first name that did.
  int search(const char* text, const int n, Row* rows, const int max, bool& more) {
    key.set(text, n);
    more = false;
    int count = 0;
    if (key.size == 0) return 0;
    bool good[kFiles] = {};
    const auto matches = [&](const int f) {
      return other[f].size >= key.size && compare(other[f].text, key.size, key.text, key.size) == 0;
    };
    for (int f = 0; f < files; ++f) good[f] = index[f].seek(walk[f], key, other[f]) && matches(f);
    for (int steps = 0; steps < 4000; ++steps) {
      int f = -1;
      for (int i = 0; i < files; ++i) {
        if (good[i] && (f < 0 || compare(other[i].text, other[i].size, other[f].text, other[f].size) < 0)) f = i;
      }
      if (f < 0) break;
      const Entry& e = walk[f].entry;
      int at = 0;
      while (at < count && rows[at].locator != e.locator) ++at;
      if (at < count) {
        if (!e.redirect) putTitle(rows[at].title, sizeof rows[at].title, e.title);
      } else if (count == max) {
        more = true;
        break;
      } else {
        putTitle(rows[count].title, sizeof rows[count].title, e.title);
        rows[count++].locator = e.locator;
      }
      good[f] = index[f].next(walk[f]);
      if (good[f]) {
        other[f].set(walk[f].entry.title, walk[f].entry.size);
        good[f] = matches(f);
      }
    }
    return count;
  }
};

// ---- One article --------------------------------------------------------------

template <class Pages>
struct Article {
  static constexpr int kMaxSections = 250;
  Pages* pages;
  uint32_t file;
  char title[kTitle];
  int sections;
  uint32_t sectionsAt;
  uint32_t start, end;  // the markup

  // Article `slot` of a block of `size` bytes.
  bool open(Pages& p, const uint32_t which, const uint32_t size, const int slot) {
    pages = &p;
    file = which;
    sections = 0;
    uint8_t h[8];
    if (!p.copy(which, 0, h, 2) || slot >= static_cast<int>(le(h, 2))) return false;
    if (!p.copy(which, 4 + static_cast<uint32_t>(slot) * 4, h, 8)) return false;
    uint32_t at = le(h, 4);
    const uint32_t last = le(h + 4, 4);
    if (at >= last || last > size || !p.copy(which, at, h, 2)) return false;
    const int n = static_cast<int>(le(h, 2));
    if (n >= kTitle || !p.copy(which, at + 2, reinterpret_cast<uint8_t*>(title), n)) return false;
    title[n] = '\0';
    at += 2 + static_cast<uint32_t>(n);
    if (!p.copy(which, at, h, 2)) return false;
    int count = static_cast<int>(le(h, 2));
    at += 2;
    sectionsAt = at;
    sections = count > kMaxSections ? kMaxSections : count;
    for (; count > 0 && at < last; --count) at += 1u + static_cast<uint32_t>(p.byte(which, at));
    if (!p.copy(which, at, h, 4)) return false;
    start = at + 4;
    end = start + le(h, 4);
    return end <= last;
  }
  void section(int i, char* out, const int cap) {
    uint32_t at = sectionsAt;
    for (; i > 0; --i) at += 1u + static_cast<uint32_t>(pages->byte(file, at));
    char name[kTitle];
    const int n = pages->byte(file, at);
    if (n < 0 || !pages->copy(file, at + 1, reinterpret_cast<uint8_t*>(name), n)) {
      out[0] = '\0';
      return;
    }
    name[n] = '\0';
    putTitle(out, cap, name);
  }
  int byte(const uint32_t at) const { return at < end ? pages->byte(file, at) : -1; }
  // Where the markup has section i's heading.
  uint32_t headingAt(const int i) const {
    char want[12] = "id=\"s";
    int n = 5;
    char digits[4];
    int d = 0;
    for (int v = i + 1; v > 0; v /= 10) digits[d++] = static_cast<char>('0' + v % 10);
    while (d > 0) want[n++] = digits[--d];
    want[n++] = '"';
    int same = 0;
    for (uint32_t at = start; at < end; ++at) {
      const int c = byte(at);
      if (c < 0) break;
      same = c == want[same] ? same + 1 : c == want[0] ? 1 : 0;
      if (same == n) return at;
    }
    return start;
  }
  // The text of the attribute at `at`, up to its quote.
  int attribute(uint32_t at, char* out, const int cap) const {
    int n = 0;
    for (;;) {
      const int c = byte(at++);
      if (c < 0 || c == '"' || n + 5 > cap) break;
      if (c == '&') {
        n += html::utf8(entity(at), out + n);
      } else {
        out[n++] = static_cast<char>(c);
      }
    }
    out[n] = '\0';
    return n;
  }
  // The character an entity stands for; `at` is just past its '&', then past it.
  uint32_t entity(uint32_t& at) const {
    char name[12];
    int n = 0;
    uint32_t q = at;
    while (n < 11) {
      const int c = byte(q);
      if (c < 0 || c == '<' || c == '"' || c == ' ') return '&';
      ++q;
      if (c == ';') break;
      name[n++] = static_cast<char>(c);
    }
    if (n == 11) return '&';
    name[n] = '\0';
    const uint32_t v = html::entity(name);
    if (v == 0) return '&';
    at = q;
    return v;
  }
};

// ---- Markup to words -------------------------------------------------------------

enum : uint8_t { kBold = 1, kHeading = 2, kSmallHeading = 4, kItem = 8, kDataCell = 16, kHeadCell = 32 };

// A place in the markup and what holds there: enough to go on from.
struct Place {
  uint32_t at = 0;
  uint32_t href = 0;  // where the link's title begins, 0 outside links
  uint8_t style = 0;
};

struct Piece {
  int at;
  int size;
  int x;
  int w;
  uint32_t href;
  uint8_t style;
};

enum : uint8_t { kSpace, kLine, kParagraph };

struct Word {
  static constexpr int kPieces = 6;
  char text[200];
  int size;
  Piece piece[kPieces];
  int pieces;
  uint8_t gap;   // what comes before it
  Place before;  // before that gap
};

// Reads the next word, or as much of it as `limit` bytes hold; false at the
// end of the article.
template <class A>
bool nextWord(const A& a, Place& s, Word& w, const int limit = 180) {
  w.size = w.pieces = 0;
  w.gap = kSpace;
  w.before = s;
  const auto put = [&](const char* c, const int n) {
    if (w.pieces == 0 || w.piece[w.pieces - 1].style != s.style || w.piece[w.pieces - 1].href != s.href) {
      if (w.pieces == Word::kPieces) --w.pieces;
      w.piece[w.pieces++] = Piece{w.size, 0, 0, 0, s.href, s.style};
    }
    for (int i = 0; i < n; ++i) w.text[w.size++] = c[i];
    w.piece[w.pieces - 1].size = w.size - w.piece[w.pieces - 1].at;
  };
  for (;;) {
    const int c = a.byte(s.at);
    if (c < 0) return w.size > 0;
    if (c == ' ' || c == '\n' || c == '\t' || c == '\r') {
      if (w.size > 0) return true;
      ++s.at;
      continue;
    }
    if (c != '<') {
      if (w.size >= limit) return true;
      ++s.at;
      char u[4];
      if (c == '&') {
        const uint32_t v = a.entity(s.at);
        put(u, html::utf8(v, u));
        continue;
      }
      int n = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 1;
      u[0] = static_cast<char>(c);
      for (int i = 1; i < n; ++i) {
        const int b = a.byte(s.at);
        if (b < 0 || (b & 0xC0) != 0x80) n = i;
        else u[i] = static_cast<char>(b), ++s.at;
      }
      if (n == 2 && c == 0xC2 && static_cast<uint8_t>(u[1]) == 0xAD) continue;  // a soft hyphen
      put(u, n);
      continue;
    }
    // A tag: its name, and for a link where its title is.
    uint32_t q = s.at + 1;
    const bool closing = a.byte(q) == '/';
    if (closing) ++q;
    char name[8];
    int n = 0;
    int b = a.byte(q);
    while (((b >= 'a' && b <= 'z') || (b >= '0' && b <= '9')) && n < 7) {
      name[n++] = static_cast<char>(b);
      b = a.byte(++q);
    }
    name[n] = '\0';
    const bool link = name[0] == 'a' && n == 1;
    const bool row = html::same(name, "tr");
    const bool data = html::same(name, "td");
    const bool head = html::same(name, "th");
    const bool bold = html::same(name, "b");
    const bool plain = bold || link || html::same(name, "i");
    if (!plain && w.size > 0) return true;  // a block begins or ends: the word is over
    uint32_t href = 0;
    int quotes = 0;
    while (b >= 0 && b != '>') {
      if (b == '"' && ++quotes == 1) href = q + 1;
      b = a.byte(++q);
    }
    s.at = q + 1;
    if (bold) {
      s.style = static_cast<uint8_t>(closing ? s.style & ~kBold : s.style | kBold);
    } else if (link) {
      s.href = closing ? 0 : href;
    } else if (!plain) {
      const bool item = html::same(name, "li");
      if (!data && !head) {
        const bool big = name[0] == 'h' && (name[1] == '1' || name[1] == '2');
        const bool small = name[0] == 'h' && (name[1] == '3' || name[1] == '4');
        const uint8_t gap = item || row ? kLine : kParagraph;
        if (gap > w.gap) w.gap = gap;
        s.style = 0;
        s.href = 0;
        if (!closing) s.style = big ? kHeading | kBold : small ? kSmallHeading | kBold : item ? kItem : 0;
        if (item && !closing) {
          put("\xE2\x80\xA2", 3);
          return true;
        }
      } else if (!closing) {
        // Cells side by side: a name and its value, or columns with a bar between.
        const uint8_t mark = data ? kDataCell : kHeadCell;
        const bool bar = (s.style & mark) != 0;
        s.style = static_cast<uint8_t>(mark | (head ? kBold : 0));
        if (bar) {
          put("|", 1);
          return true;
        }
      } else {
        s.style &= static_cast<uint8_t>(~kBold);
      }
    }
  }
}

// ---- Words to pages ----------------------------------------------------------------

struct Box {
  int x, y, w, h;
};

// Font answers height(style) and width(text, size, style); Out takes
// piece(text, size, x, y, w, h, style, href) for each run of one kind.
template <class Font>
struct Layout {
  static constexpr int kIndent = 26;
  Font font;
  char text[720];
  int size;
  Piece piece[72];
  int pieces;
  Word word;

  template <class Out>
  void flush(const Box& r, const int y, const int h, Out& out) {
    int x = r.x + (pieces > 0 && (piece[0].style & kItem) != 0 && !bullet ? kIndent : 0);
    for (int i = 0; i < pieces; ++i) {
      const Piece& p = piece[i];
      const int w = font.width(text + p.at, p.size, p.style);
      out.piece(text + p.at, p.size, x, y, w, h, p.style, p.href);
      x += w;
      if (i == 0 && bullet) x = r.x + kIndent;
    }
    pieces = size = 0;
    bullet = false;
  }
  bool bullet;

  void add(const char* s, const int n, const Piece& like, const bool space) {
    if (size + n + 1 > static_cast<int>(sizeof text)) return;
    const bool joins = pieces > 0 && piece[pieces - 1].style == like.style && piece[pieces - 1].href == like.href && !(bullet && pieces == 1);
    if (!joins && pieces == 72) return;
    // A space goes with what is plain, so that no line runs under it.
    const bool after = !joins && pieces > 0 && piece[pieces - 1].href != 0 && like.href == 0;
    if (space && pieces > 0 && !after) {
      text[size++] = ' ';
      ++piece[pieces - 1].size;
    }
    if (!joins) piece[pieces++] = Piece{size, 0, 0, 0, like.href, like.style};
    if (space && after) {
      text[size++] = ' ';
      ++piece[pieces - 1].size;
    }
    for (int i = 0; i < n; ++i) text[size++] = s[i];
    piece[pieces - 1].size += n;
  }

  // Sets one page from `from`; answers where the next one starts. At the
  // end of the article `from.at` is its end.
  template <class A, class Out>
  Place page(const A& a, const Place& from, const Box& r, Out& out) {
    Place s = from;
    int y = r.y;
    int x = 0;       // the width used on this line
    int high = 0;    // this line's height
    bool open = false;  // a line is begun
    size = pieces = 0;
    bullet = false;
    const int bottom = r.y + r.h;
    while (nextWord(a, s, word)) {
      const uint8_t style = word.piece[0].style;
      const bool isBullet = (style & kItem) != 0 && word.gap != kSpace && word.size == 3;
      int w = 0;
      for (int i = 0; i < word.pieces; ++i) {
        word.piece[i].w = font.width(word.text + word.piece[i].at, word.piece[i].size, word.piece[i].style);
        w += word.piece[i].w;
      }
      const int room = r.w - ((style & kItem) != 0 && !isBullet ? kIndent : 0);
      const int space = font.space(style);
      if (open && (word.gap != kSpace || x + space + w > room)) {
        flush(r, y, high, out);
        y += high;
        open = false;
        x = 0;
      }
      if (!open) {
        high = font.height(style);
        if (word.gap == kParagraph && y > r.y) y += (style & (kHeading | kSmallHeading)) != 0 ? high * 2 / 3 : high / 2;
        // A heading takes two lines below it along.
        const int need = (style & (kHeading | kSmallHeading)) != 0 && word.gap != kSpace && y > r.y ? high * 3 : high;
        if (y + need > bottom) return word.before;
        open = true;
        if (w > room) {
          // Wider than the page: as many letters as fit, the rest on the next line.
          const Piece& p = word.piece[0];
          int n = p.size;
          while (n > 1 && font.width(word.text + p.at, n, p.style) > room) {
            --n;
            while (n > 1 && (word.text[p.at + n] & 0xC0) == 0x80) --n;
          }
          s = word.before;
          nextWord(a, s, word, n);
          add(word.text, word.size, word.piece[0], false);
          flush(r, y, high, out);
          y += high;
          open = false;
          continue;
        }
      } else {
        x += space;
      }
      for (int i = 0; i < word.pieces; ++i) {
        add(word.text + word.piece[i].at, word.piece[i].size, word.piece[i], i == 0 && x > 0);
      }
      if (isBullet) {
        bullet = true;
        x = 0;
      } else {
        x += w;
      }
    }
    if (open) flush(r, y, high, out);
    s.at = a.end;
    return s;
  }
};

}  // namespace ency
