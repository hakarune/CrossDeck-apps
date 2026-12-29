// Bible's reading of SWORD modules: a module's .conf, its verse markup, and a
// chapter from its files. After CrossRetro's src/apps_local/bible, made to keep
// nothing but the words: a verse's markup goes as it is read. GPL-3.0-or-later.
#pragma once

#include <initializer_list>
#include <stdint.h>

#include "BibleCanon.h"
#include "BibleCipher.h"
#include "inflate.h"

namespace bible {

// ---- A module's .conf ------------------------------------------------------------

enum class Driver : uint8_t { None, Raw, Raw4, Packed, Packed4 };
enum class Markup : uint8_t { Plain, Xml, Gbf };
enum class Packing : uint8_t { Zip, Lzss, Other };

struct Conf {
  char name[24];
  char about[72];  // Description=
  char path[80];   // DataPath=, without "./" and ending in '/'
  char key[32];    // CipherKey=
  const Canon* canon;
  Driver driver;
  Markup markup;
  Packing packing;
  bool utf8;
  bool locked;
  bool longKey;
  char letter;  // of the data files' names: b, c or v
};

inline char low(const char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; }
inline bool same(const char* a, const char* b) {
  for (; *a != '\0' || *b != '\0'; ++a, ++b) {
    if (low(*a) != low(*b)) return false;
  }
  return true;
}
inline bool copy(char* out, const int cap, const char* s) {
  int n = 0;
  while (s[n] != '\0' && n + 1 < cap) {
    out[n] = s[n];
    ++n;
  }
  const bool all = s[n] == '\0';
  // Not half a letter.
  while (!all && n > 0 && (s[n] & 0xC0) == 0x80) --n;
  out[n] = '\0';
  return all;
}

// Takes a .conf a letter at a time.
struct ConfReader {
  Conf conf;
  char line[300];
  int n;

  void open() {
    conf = Conf{};
    conf.canon = &kjv();  // SWORD's defaults: the KJV's numbering and Latin-1
    conf.letter = 'b';
    n = 0;
  }
  void put(const char c) {
    if (c == '\n') {
      // A line that ends in a backslash goes on in the next.
      if (n > 0 && line[n - 1] == '\\') {
        --n;
      } else {
        end();
      }
    } else if (c != '\r' && n + 1 < static_cast<int>(sizeof line)) {
      line[n++] = c;
    }
  }
  static char* trim(char* s, char* e) {
    while (e > s && (e[-1] == ' ' || e[-1] == '\t')) --e;
    *e = '\0';
    while (*s == ' ' || *s == '\t') ++s;
    return s;
  }
  void end() {
    char* s = trim(line, line + n);
    n = 0;
    if (*s == '[' && conf.name[0] == '\0') {
      char* e = s + 1;
      while (*e != '\0' && *e != ']') ++e;
      copy(conf.name, sizeof conf.name, trim(s + 1, e));
      return;
    }
    char* e = s;
    while (*e != '\0' && *e != '=') ++e;
    if (*e == '\0' || *s == '#') return;
    char* v = e + 1;
    while (*v != '\0') ++v;
    v = trim(e + 1, v);
    s = trim(s, e);
    if (same(s, "Description")) copy(conf.about, sizeof conf.about, v);
    if (same(s, "DataPath")) {
      while (*v == '/' || (*v == '.' && v[1] == '/')) ++v;
      if (!copy(conf.path, sizeof conf.path - 1, v)) conf.path[0] = '\0';
      int k = 0;
      while (conf.path[k] != '\0') ++k;
      if (k > 0 && conf.path[k - 1] != '/') {
        conf.path[k] = '/';
        conf.path[k + 1] = '\0';
      }
    }
    if (same(s, "ModDrv")) {
      conf.driver = same(v, "RawText") ? Driver::Raw : same(v, "RawText4") ? Driver::Raw4 : same(v, "zText") ? Driver::Packed
                    : same(v, "zText4") ? Driver::Packed4 : Driver::None;
    }
    if (same(s, "SourceType")) {
      conf.markup = same(v, "GBF") ? Markup::Gbf : same(v, "OSIS") || same(v, "ThML") || same(v, "TEI") ? Markup::Xml : Markup::Plain;
    }
    if (same(s, "Encoding")) conf.utf8 = same(v, "UTF-8") || same(v, "UTF8");
    if (same(s, "Versification")) conf.canon = findCanon(v);
    if (same(s, "CompressType")) {
      conf.packing = same(v, "ZIP") || *v == '\0' ? Packing::Zip : same(v, "LZSS") ? Packing::Lzss : Packing::Other;
    }
    if (same(s, "BlockType")) conf.letter = same(v, "CHAPTER") ? 'c' : same(v, "VERSE") ? 'v' : 'b';
    if (same(s, "CipherKey")) {
      conf.locked = true;
      conf.longKey = !copy(conf.key, sizeof conf.key, v);
    }
  }
  // False when it was not a module's.
  bool close() {
    end();
    if (conf.about[0] == '\0') copy(conf.about, sizeof conf.about, conf.name);
    return conf.name[0] != '\0';
  }
};

// Why a module cannot be opened, or nullptr.
inline const char* problem(const Conf& c) {
  if (c.locked && c.key[0] == '\0') return "This Bible is locked. Unlock it in the app it came from and copy its .conf file again.";
  int dashes = 0;
  for (const char* p = c.key; *p != '\0'; ++p) dashes += *p == '-';
  if (c.locked && (dashes == 4 || c.longKey)) return "This Bible is locked with a personal key, which cannot be used here.";
  if (c.canon == nullptr) return "This Bible numbers its verses in a way that is not known here.";
  if ((c.driver == Driver::Packed || c.driver == Driver::Packed4) && c.packing == Packing::Other) {
    return "This Bible is packed in a way that cannot be read here.";
  }
  if (c.path[0] == '\0') return "This Bible's .conf file does not say where its text is.";
  return nullptr;
}

// ---- A chapter's words -------------------------------------------------------------

constexpr int kMaxVerses = 176;  // Psalm 119
constexpr int kTextMax = 24 * 1024;  // Psalm 119 in Cyrillic, two bytes to a letter, is 23 KB

// Takes each verse's markup a letter at a time and keeps the words: a
// paragraph to a verse, headings on lines of their own above it. Notes, cross
// references and variant readings are dropped; the divine name is in capitals.
struct Chapter {
  char text[kTextMax];
  int size;
  bool full;
  int start[kMaxVerses + 2];  // where each verse is in `text`, -1 when left out
  int verses;                 // how many had words

  Markup markup;
  bool utf8;
  int verse;
  int from;  // where the verse being taken starts
  char heading[300];
  int headingSize;
  bool space[2];  // a space is owed: to the words, to the heading
  int skip;
  int caps;
  bool inHeading;
  enum : uint8_t { Words, Tag, Entity } in;
  char part[24];  // the name of the tag, or the entity, being read
  int partSize;
  bool named;
  char last;
  uint8_t letter[4];  // a letter of several bytes
  int have;

  void open(const Markup m, const bool isUtf8) {
    size = verses = 0;
    full = false;
    for (int& s : start) s = -1;
    markup = m;
    utf8 = isUtf8;
  }

  void begin(const int v) {
    verse = v;
    from = size;
    headingSize = skip = caps = partSize = have = 0;
    space[0] = space[1] = inHeading = false;
    in = Words;
    if (v > 0) {
      char digits[4];
      int k = 0;
      for (int n = v; n > 0; n /= 10) digits[k++] = static_cast<char>('0' + n % 10);
      while (k > 0) raw(digits[--k]);
      raw(' ');
      raw(' ');
    }
    wordsFrom = size;
  }
  int wordsFrom;

  void raw(const char c) {
    if (size + 1 < kTextMax) {
      text[size++] = c;
    } else {
      full = true;
    }
  }
  // One letter, whole, to the words or the heading.
  void add(const char* s, const int n) {
    if (inHeading) {
      if (headingSize + n + 2 > static_cast<int>(sizeof heading)) return;
    } else if (size + n + 2 > kTextMax) {
      full = true;
      return;
    }
    if (*s == ' ' || *s == '\t' || *s == '\n' || *s == '\r') {
      space[inHeading] = inHeading ? headingSize > 0 : size > wordsFrom;
      return;
    }
    char* out = inHeading ? heading : text;
    int& at = inHeading ? headingSize : size;
    const char c = *s;
    // No space before closing punctuation, which a dropped note can leave.
    const bool closing = c == ',' || c == '.' || c == ';' || c == ':' || c == '!' || c == '?' || c == ')';
    if (space[inHeading] && !closing) out[at++] = ' ';
    space[inHeading] = false;
    for (int i = 0; i < n; ++i) out[at++] = caps > 0 && s[i] >= 'a' && s[i] <= 'z' ? static_cast<char>(s[i] - 32) : s[i];
  }
  void code(const uint32_t c) {
    char s[4];
    int n = 0;
    if (c < 0x80) {
      s[n++] = static_cast<char>(c);
    } else if (c < 0x800) {
      s[n++] = static_cast<char>(0xC0 | c >> 6);
      s[n++] = static_cast<char>(0x80 | (c & 0x3F));
    } else if (c < 0x10000) {
      s[n++] = static_cast<char>(0xE0 | c >> 12);
      s[n++] = static_cast<char>(0x80 | (c >> 6 & 0x3F));
      s[n++] = static_cast<char>(0x80 | (c & 0x3F));
    } else if (c < 0x110000) {
      s[n++] = static_cast<char>(0xF0 | c >> 18);
      s[n++] = static_cast<char>(0x80 | (c >> 12 & 0x3F));
      s[n++] = static_cast<char>(0x80 | (c >> 6 & 0x3F));
      s[n++] = static_cast<char>(0x80 | (c & 0x3F));
    }
    if (n > 0) add(s, n);
  }
  // A byte that is a letter by itself: Latin-1, with Windows' extra ones.
  void latin(const uint8_t c) {
    static const uint16_t kExtra[32] = {0x20AC, 0,      0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160,
                                        0x2039, 0x0152, 0,      0x017D, 0,      0,      0x2018, 0x2019, 0x201C, 0x201D, 0x2022,
                                        0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0,      0x017E, 0x0178};
    const uint32_t v = c >= 0x80 && c < 0xA0 ? kExtra[c - 0x80] : c;
    if (v != 0) code(v);
  }
  // Letters that were not whole are taken as Latin-1.
  void flush() {
    const int n = have;
    have = 0;
    for (int i = 0; i < n; ++i) latin(letter[i]);
  }
  void byte(const uint8_t c) {
    if (skip > 0) return;
    if (have > 0) {
      if ((c & 0xC0) == 0x80) {
        letter[have++] = c;
        const int want = letter[0] < 0xE0 ? 2 : letter[0] < 0xF0 ? 3 : 4;
        if (have == want) {
          have = 0;
          add(reinterpret_cast<const char*>(letter), want);
        }
        return;
      }
      flush();
    }
    if (c < 0x80) {
      const char s = static_cast<char>(c);
      add(&s, 1);
    } else if (utf8 && c >= 0xC2 && c <= 0xF4) {
      letter[have++] = c;
    } else {
      latin(c);
    }
  }

  bool is(const char* name) const {
    int i = 0;
    for (; i < partSize && name[i] != '\0'; ++i) {
      if ((markup == Markup::Gbf ? part[i] : low(part[i])) != name[i]) return false;
    }
    return i == partSize && name[i] == '\0';
  }
  // Whether the tag parts words: a line or paragraph does, italics do not.
  bool breaks() const {
    if (markup == Markup::Gbf) return partSize > 0 && (part[0] == 'C' || part[0] == 'P');
    for (const char* inside : {"w", "q", "transchange", "seg", "hi", "foreign", "name", "i", "b", "em", "font", "span", "sup",
                               "sync", "a", "added", "rs", "inscription"}) {
      if (is(inside)) return false;
    }
    return true;
  }
  void tag() {
    flush();
    const bool gbf = markup == Markup::Gbf;
    const bool closing = !gbf && partSize > 0 && part[0] == '/';
    if (closing) {
      for (int i = 1; i < partSize; ++i) part[i - 1] = part[i];
      --partSize;
    }
    const bool alone = !gbf && last == '/';
    const bool note = gbf ? is("RF") : is("note") || is("rdg") || is("scripref");
    if (skip > 0) {
      if (gbf ? is("Rf") : note && closing) {
        --skip;
      } else if (note && !alone) {
        ++skip;
      }
      return;
    }
    if (note && !closing && !alone) {
      skip = 1;
    } else if (gbf ? is("TS") : (is("title") || is("head")) && !closing && !alone) {
      if (headingSize > 0) space[1] = true;
      inHeading = true;
    } else if (gbf ? is("Ts") : (is("title") || is("head")) && closing) {
      inHeading = false;
    } else if (!gbf && is("divinename")) {
      if (!alone) caps += closing ? -1 : 1;
      if (caps < 0) caps = 0;
    } else if (breaks()) {
      const char s = ' ';
      add(&s, 1);
    }
  }
  void entity() {
    struct Named {
      const char* name;
      char is;
    };
    static const Named kNamed[] = {{"amp", '&'}, {"lt", '<'}, {"gt", '>'}, {"quot", '"'}, {"apos", '\''}, {"nbsp", ' '}};
    if (skip > 0) return;
    if (partSize > 1 && part[0] == '#') {
      const bool hex = low(part[1]) == 'x';
      uint32_t v = 0;
      for (int i = hex ? 2 : 1; i < partSize && v < 0x110000; ++i) {
        const char c = low(part[i]);
        const int d = c >= '0' && c <= '9' ? c - '0' : hex && c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
        if (d < 0) return;
        v = v * (hex ? 16 : 10) + static_cast<uint32_t>(d);
      }
      if (v > 0) code(v);
      return;
    }
    for (const Named& e : kNamed) {
      if (is(e.name)) add(&e.is, 1);
    }
  }
  void put(const uint8_t b) {
    const char c = static_cast<char>(b);
    if (in == Tag) {
      if (c == '>') {
        in = Words;
        tag();
        return;
      }
      if (c == ' ' || c == '\t' || c == '\n' || (c == '/' && partSize > 0)) named = true;
      if (!named && partSize < static_cast<int>(sizeof part)) part[partSize++] = c;
      last = c;
      return;
    }
    if (in == Entity) {
      if (c == ';') {
        in = Words;
        entity();
        return;
      }
      const bool word = (c >= '0' && c <= '9') || (low(c) >= 'a' && low(c) <= 'z') || c == '#';
      if (word && partSize < 9) {
        part[partSize++] = c;
        return;
      }
      // Only an ampersand after all.
      in = Words;
      byte('&');
      for (int i = 0; i < partSize; ++i) byte(static_cast<uint8_t>(part[i]));
    }
    if (markup != Markup::Plain && (c == '<' || c == '&')) {
      flush();
      in = c == '<' ? Tag : Entity;
      partSize = 0;
      named = false;
      last = '\0';
      return;
    }
    byte(b);
  }

  static void turn(char* s, int a, int b) {
    for (--b; a < b; ++a, --b) {
      const char t = s[a];
      s[a] = s[b];
      s[b] = t;
    }
  }
  // Swaps [a, b) and [b, e).
  static void swap(char* s, const int a, const int b, const int e) {
    turn(s, a, b);
    turn(s, b, e);
    turn(s, a, e);
  }

  // The verse is whole: finishes its paragraph.
  void end() {
    if (in == Entity) {
      in = Words;
      byte('&');
      for (int i = 0; i < partSize; ++i) byte(static_cast<uint8_t>(part[i]));
    }
    flush();
    const bool words = size > wordsFrom;
    if (!words) size = from;
    if (words) {
      raw('\n');
      if (verse > 0) ++verses;
    }
    if (headingSize > 0 && size + headingSize + 3 < kTextMax) {
      const int body = size;
      raw('\n');
      for (int i = 0; i < headingSize; ++i) raw(heading[i]);
      raw('\n');
      swap(text, from, body, size);
    }
    if (size == from) return;
    start[verse] = from;
    // Verses come in the file's order. Nearly always that is their own.
    int to = -1;
    for (int v = verse + 1; v <= kMaxVerses; ++v) {
      if (start[v] >= 0 && start[v] < from && (to < 0 || start[v] < to)) to = start[v];
    }
    if (to < 0) return;
    const int moved = size - from;
    swap(text, to, from, size);
    for (int v = verse + 1; v <= kMaxVerses; ++v) {
      if (start[v] >= to) start[v] += moved;
    }
    start[verse] = to;
  }

  void close() {
    while (size > 0 && text[size - 1] == '\n') --size;
    text[size] = '\0';
  }
  // Where verse v is, or the next one there is.
  int placeOf(const int v) const {
    for (int i = v; i <= kMaxVerses; ++i) {
      if (start[i] >= 0) return start[i];
    }
    return 0;
  }
  // The verse a page that starts at `at` starts in or before.
  int verseAt(const int at) const {
    int best = 1;
    for (int v = 1; v <= kMaxVerses; ++v) {
      if (start[v] >= 0 && start[v] <= at) best = v;
    }
    return best;
  }
};

// ---- A module's files --------------------------------------------------------------

enum class Result : uint8_t { Good, NoChapter, Missing, Damaged };

// Reads a chapter into `out`. Card has
//   int read(const char* path, uint32_t from, void* to, uint32_t size)
// which answers how much it read, or less than 0 when there is no such file.
//
// A testament is a list of entries, one to a verse, in <ot|nt>.vss (where its
// text is in the file <ot|nt>, and how long) or .bzv (which block, where in it,
// how long); .bzs says where each block is in .bzz.
template <class Card>
struct Loader {
  struct Entry {
    uint32_t block;
    uint32_t start;
    uint32_t size;  // 0: none, or the same text as an earlier verse
  };
  Entry entries[kMaxVerses + 1];
  int16_t order[kMaxVerses + 1];
  uint8_t piece[1024];
  char path[300];
  char file[300];
  Inflate unpack;
  Sapphire master;
  Sapphire cipher;

  Card* card;
  bool locked;
  uint32_t offset;
  uint32_t left;
  int at;
  int got;
  bool failed;

  const char* name(const char* folder, const char* testament, const char* rest) {
    int n = 0;
    for (const char* s : {folder, testament, rest}) {
      while (*s != '\0' && n + 1 < static_cast<int>(sizeof path)) path[n++] = *s++;
    }
    path[n] = '\0';
    return path;
  }
  void openPiece(const uint32_t from, const uint32_t size) {
    offset = from;
    left = size;
    at = got = 0;
    failed = false;
    if (locked) cipher = master;
  }
  int next() {
    if (at == got) {
      if (left == 0 || failed) return -1;
      const uint32_t want = left < sizeof piece ? left : static_cast<uint32_t>(sizeof piece);
      got = card->read(file, offset, piece, want);
      at = 0;
      if (got <= 0) {
        got = 0;
        failed = true;
        return -1;
      }
      offset += static_cast<uint32_t>(got);
      left -= static_cast<uint32_t>(got);
      if (locked) {
        for (int i = 0; i < got; ++i) piece[i] = cipher.decrypt(piece[i]);
      }
    }
    return piece[at++];
  }
  static uint32_t number(const uint8_t* p, const int n) {
    uint32_t v = 0;
    for (int i = n; i > 0; --i) v = v << 8 | p[i - 1];
    return v;
  }

  Result load(Card& from, const Conf& conf, const char* folder, const int book, const int chapter, Chapter& out) {
    card = &from;
    const Canon& canon = *conf.canon;
    out.open(conf.markup, conf.utf8);
    const int verses = versesIn(canon, book, chapter);
    if (verses <= 0 || verses > kMaxVerses) return Result::NoChapter;
    const char* testament = testamentOf(canon, book) == 0 ? "ot" : "nt";
    const bool packed = conf.driver == Driver::Packed || conf.driver == Driver::Packed4;
    const bool wide = conf.driver == Driver::Raw4 || conf.driver == Driver::Packed4;
    locked = conf.locked;
    if (locked) {
      int n = 0;
      while (conf.key[n] != '\0') ++n;
      master.initialize(reinterpret_cast<const uint8_t*>(conf.key), static_cast<size_t>(n));
    }

    const int count = verses + 1;  // the chapter's own heading, and its verses
    uint8_t* index = unpack.window;  // not needed yet
    const int width = (packed ? 8 : 4) + (wide ? 4 : 2);
    char ending[5] = {'.', conf.letter, 'z', 'v', '\0'};
    const int read = card->read(name(folder, testament, packed ? ending : ".vss"),
                                indexOf(canon, book, chapter, 0) * static_cast<uint32_t>(width), index,
                                static_cast<uint32_t>(count * width));
    if (read < 0) return Result::Missing;
    for (int i = 0; i < count; ++i) {
      Entry& e = entries[i];
      e = Entry{0, 0, 0};
      if ((i + 1) * width > read) continue;
      const uint8_t* p = index + i * width;
      if (packed) {
        e.block = number(p, 4);
        p += 4;
      }
      e.start = number(p, 4);
      e.size = number(p + 4, wide ? 4 : 2);
      if (e.size > 256 * 1024) return Result::Damaged;
      // Verses made one paragraph have the same text: it is shown once, under
      // the first.
      for (int k = 0; k < i && e.size > 0; ++k) {
        if (entries[k].size == e.size && entries[k].start == e.start && entries[k].block == e.block) e.size = 0;
      }
    }

    if (!packed) {
      name(folder, testament, "");
      copy(file, sizeof file, path);
      for (int i = 0; i < count; ++i) {
        if (entries[i].size == 0) continue;
        openPiece(entries[i].start, entries[i].size);
        out.begin(i);
        for (int c = next(); c >= 0; c = next()) out.put(static_cast<uint8_t>(c));
        out.end();
        if (failed) return Result::Missing;
      }
      out.close();
      return Result::Good;
    }

    // Block by block, and in each only as far as the last verse wanted.
    for (int first = 0; first < count; ++first) {
      if (entries[first].size == 0) continue;
      const uint32_t block = entries[first].block;
      int n = 0;
      for (int i = first; i < count; ++i) {
        if (entries[i].size == 0 || entries[i].block != block) continue;
        int k = n++;
        while (k > 0 && entries[order[k - 1]].start > entries[i].start) {
          order[k] = order[k - 1];
          --k;
        }
        order[k] = static_cast<int16_t>(i);
      }
      uint8_t record[12];
      ending[3] = 's';
      if (card->read(name(folder, testament, ending), block * 12, record, 12) != 12) return Result::Missing;
      ending[3] = 'z';
      name(folder, testament, ending);
      copy(file, sizeof file, path);
      openPiece(number(record, 4), number(record + 4, 4));
      uint32_t seen = 0;
      int k = 0;
      bool begun = false;
      const auto sink = [&](const uint8_t* data, const int size) {
        const uint32_t to = seen + static_cast<uint32_t>(size);
        while (k < n) {
          const Entry& e = entries[order[k]];
          if (e.start >= to) break;
          if (!begun) out.begin(order[k]);
          begun = true;
          const uint32_t a = e.start > seen ? e.start : seen;
          const uint32_t b = e.start + e.size < to ? e.start + e.size : to;
          for (uint32_t i = a; i < b; ++i) out.put(data[i - seen]);
          if (e.start + e.size > to) break;
          out.end();
          begun = false;
          ++k;
        }
        seen = to;
        return k < n;
      };
      const auto source = [this] { return next(); };
      const bool ok = conf.packing == Packing::Lzss ? unpack.runLzss(source, sink) : unpack.run(source, sink);
      if (failed) return Result::Missing;
      if (!ok || k < n) return Result::Damaged;
      for (int i = 0; i < n; ++i) entries[order[i]].size = 0;
    }
    out.close();
    return Result::Good;
  }
};

}  // namespace bible
