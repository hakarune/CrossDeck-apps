// Cards' files: the list of cards, Catima's exports and the zip they come in,
// and the sizes of pictures. GPL-3.0-or-later.
#pragma once

#include <stdint.h>

#include <initializer_list>

#include "codes.h"

namespace cards {

using codes::length;

inline char lower(const char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; }
inline bool same(const char* a, const char* b) {
  while (*a != '\0' && *a == *b) ++a, ++b;
  return *a == *b;
}
inline bool sameLoosely(const char* a, const char* b) {
  while (*a != '\0' && lower(*a) == lower(*b)) ++a, ++b;
  return lower(*a) == lower(*b);
}
inline bool ends(const char* s, const char* with) {
  const int a = length(s);
  const int b = length(with);
  return a >= b && sameLoosely(s + a - b, with);
}

// ---- The list ---------------------------------------------------------------------

enum Field : uint8_t { Store, Note, Number, Code, Kind, Balance, Unit, Expiry, Front, Back, Company, Photo, Logo, Section, Group, Id, Archive, Background, kFields };
constexpr int kSaved = Id;  // the fields before it are written to cards.csv

struct Column {
  const char* name;
  Field field;
};
// cards.csv uses Catima's names where there are any; the rest are what one
// would call them.
constexpr Column kColumns[] = {
    {"store", Store},   {"note", Note},     {"cardid", Number},   {"barcodeid", Code},    {"barcodetype", Kind},
    {"balance", Balance}, {"balancetype", Unit}, {"expiry", Expiry}, {"front", Front},    {"back", Back},
    {"company", Company}, {"photo", Photo}, {"logo", Logo},       {"category", Section},  {"group", Group},
    {"_id", Id},        {"archive", Archive},
    {"name", Store},    {"title", Note},    {"role", Note},       {"number", Number},     {"id", Number},
    {"code", Code},     {"type", Kind},     {"background", Background},
};

struct Item {
  const char* f[kFields];
  bool badge;
};

// Reads a CSV that lies in memory, cutting its fields up where they are.
struct Csv {
  char* p;
  explicit Csv(char* text) : p(text) {
    if (static_cast<uint8_t>(p[0]) == 0xEF && static_cast<uint8_t>(p[1]) == 0xBB) p += 3;
  }
  // The next line's fields, at most `cap`; -1 at the end. An empty line is one
  // empty field.
  int line(char** out, const int cap) {
    if (*p == '\0') return -1;
    int n = 0;
    for (;;) {
      char* to = p;
      char* start = p;
      bool quoted = false;
      while (*p == ' ') ++p;
      if (*p == '"') {
        quoted = true;
        ++p;
      } else {
        p = start;
      }
      while (*p != '\0') {
        if (quoted) {
          if (*p == '"') {
            if (p[1] != '"') {
              quoted = false;
              ++p;
              continue;
            }
            ++p;
          }
        } else if (*p == ',' || *p == '\n' || *p == '\r') {
          break;
        }
        *to++ = *p++;
      }
      const char stop = *p;
      if (stop != '\0') ++p;
      if (stop == '\r' && *p == '\n') ++p;
      *to = '\0';
      if (n < cap) out[n++] = start;
      if (stop != ',') return n;
    }
  }
};

// The table a Catima export ends with: which card is in which group. The first
// of a card's groups counts.
inline void groups(Csv& csv, char** cells, Item* items, const int count) {
  for (int n = csv.line(cells, 2); n >= 0; n = csv.line(cells, 2)) {
    for (int i = 0; n == 2 && i < count; ++i) {
      if (items[i].f[Group][0] == '\0' && same(items[i].f[Id], cells[0])) items[i].f[Group] = cells[1];
    }
  }
}

// Reads the cards out of a CSV with a line of column names, after whatever
// else a Catima export has before them. Answers how many.
inline int parse(char* text, Item* out, const int cap, const bool badges) {
  static char* cells[32];
  static int8_t which[32];
  Csv csv(text);
  int columns = 0;
  int count = 0;
  bool catima = false;
  for (int n = csv.line(cells, 32); n >= 0; n = csv.line(cells, 32)) {
    if (columns == 0) {
      bool named = false;
      bool other = false;
      for (int i = 0; i < n; ++i) {
        which[i] = -1;
        for (const Column& c : kColumns) {
          if (which[i] < 0 && sameLoosely(cells[i], c.name)) which[i] = static_cast<int8_t>(c.field);
        }
        catima = catima || which[i] == Id;
        named = named || which[i] == Store;
        other = other || (which[i] >= 0 && which[i] != Store);
      }
      if (named && (other || badges)) columns = n;
      continue;
    }
    if (n == 1 && cells[0][0] == '\0') {
      if (catima && count > 0) {
        groups(csv, cells, out, count);
        break;
      }
      continue;
    }
    if (count == cap) break;
    Item& it = out[count];
    for (const char*& f : it.f) f = "";
    it.badge = badges;
    for (int i = 0; i < n && i < columns; ++i) {
      if (which[i] >= 0) it.f[which[i]] = cells[i];
    }
    if (it.f[Store][0] != '\0' || it.f[Number][0] != '\0') ++count;
  }
  return count;
}

// ---- Categories -------------------------------------------------------------------

enum Known : int8_t { Ids, Loyalty, Memberships, Tickets, kKnown };
struct Category {
  const char* id;  // as cards.csv has it
  const char* title;
};
constexpr Category kCategories[kKnown] = {
    {"IDs", "IDs and badges"}, {"Loyalty", "Loyalty and rewards"}, {"Memberships", "Memberships"}, {"Tickets", "Tickets and passes"}};

inline bool has(const char* s, const char* word) {
  for (; *s != '\0'; ++s) {
    int i = 0;
    while (word[i] != '\0' && lower(s[i]) == word[i]) ++i;
    if (word[i] == '\0') return true;
  }
  return false;
}
// The category a name means, or -1 for one of the reader's own.
inline int known(const char* s) {
  if (sameLoosely(s, "id") || sameLoosely(s, "ids") || ends(s, " id") || ends(s, " ids") || has(s, "badge") || has(s, "licen") || has(s, "passport") || has(s, "identi")) return Ids;
  if (has(s, "member")) return Memberships;
  if (has(s, "loyal") || has(s, "reward")) return Loyalty;
  if (has(s, "ticket") || sameLoosely(s, "pass") || has(s, "passes")) return Tickets;
  return -1;
}
// Finds a place for a card new from Catima: by its group there if that says
// enough, or else by its name. Loyalty cards need nothing.
inline void sortIn(Item& it) {
  const char* group = it.f[Group];
  if (group[0] != '\0') {
    const int k = known(group);
    if (k >= 0) {
      it.f[Section] = kCategories[k].id;
      it.f[Group] = "";
    } else if (sameLoosely(group, "work") || sameLoosely(group, "personal") || sameLoosely(group, "driving")) {
      it.f[Section] = kCategories[Ids].id;
    }
    if (it.f[Section][0] == '\0' || known(it.f[Section]) != Ids) return;
    if (it.f[Group][0] != '\0') return;
  }
  const char* s = it.f[Store];
  const bool insurance = has(s, "insurance");
  const bool driving = has(s, "driver") || has(s, "driving") || has(s, "vehicle") ||
                       (insurance && (has(s, "car ") || has(s, "auto") || has(s, "truck") || has(s, "motor")));
  const bool id = driving || insurance || known(s) == Ids || has(s, "voter") || has(s, "permit") || has(s, "firearm") || has(s, "medicare") ||
                  has(s, "social security") || has(s, "vaccin") || has(s, "id card");
  if (id || group[0] != '\0') {
    it.f[Section] = kCategories[Ids].id;
    it.f[Group] = driving ? "Driving" : id ? "Personal" : "";
  } else if (known(s) >= 0) {
    it.f[Section] = kCategories[known(s)].id;
  }
}
// A card's category by the name it is kept under.
inline const char* section(const Item& it) {
  if (it.f[Section][0] == '\0') return kCategories[it.badge ? Ids : Loyalty].id;
  const int k = known(it.f[Section]);
  return k >= 0 ? kCategories[k].id : it.f[Section];
}
inline const char* sectionTitle(const char* id) {
  for (const Category& c : kCategories) {
    if (same(id, c.id)) return c.title;
  }
  return id;
}

// What a card is listed under when jumping by letter: 'A' to 'Z', '0' for any
// number, and '#' for the rest.
inline char initial(const char* s) {
  while (*s == ' ') ++s;
  const char c = lower(*s);
  if (c >= 'a' && c <= 'z') return static_cast<char>(c - 32);
  return codes::isDigit(c) ? '0' : '#';
}
inline const char* title(const Item& it) { return it.f[Store][0] != '\0' ? it.f[Store] : it.f[Number]; }

// Writes one field of a CSV line, quoted when it has to be. Answers the new
// length, or -1 when there is no room.
inline int write(char* out, int n, const int cap, const char* s, const char end) {
  bool quote = false;
  for (const char* q = s; *q != '\0'; ++q) quote = quote || *q == ',' || *q == '"' || *q == '\n' || *q == '\r' || *q == ' ';
  const auto put = [&](const char c) {
    if (n + 1 >= cap) return false;
    out[n++] = c;
    return true;
  };
  if (quote && !put('"')) return -1;
  for (; *s != '\0'; ++s) {
    if (*s == '"' && !put('"')) return -1;
    if (!put(*s)) return -1;
  }
  if (quote && !put('"')) return -1;
  if (!put(end)) return -1;
  out[n] = '\0';
  return n;
}
inline int writeHead(char* out, const int cap) {
  int n = 0;
  for (int f = 0; f < kSaved && n >= 0; ++f) n = write(out, n, cap, kColumns[f].name, f + 1 < kSaved ? ',' : '\n');
  return n;
}
inline int writeItem(char* out, int n, const int cap, const Item& it) {
  for (int f = 0; f < kSaved && n >= 0; ++f) n = write(out, n, cap, it.f[f], f + 1 < kSaved ? ',' : '\n');
  return n;
}

// ---- What is in a card ---------------------------------------------------------------

inline codes::Type kind(const char* s) {
  for (int i = 1; i < codes::kTypes; ++i) {
    if (sameLoosely(s, codes::kNames[i].id) || sameLoosely(s, codes::kNames[i].title)) return static_cast<codes::Type>(i);
  }
  if (sameLoosely(s, "qr")) return codes::Qr;
  return codes::None;
}
// What the barcode holds: often the card's number, sometimes its own.
inline const char* coded(const Item& it) { return it.f[Code][0] != '\0' ? it.f[Code] : it.f[Number]; }

// "2027-01-31" from what a card says about its end: Catima writes
// milliseconds since 1970; anything else stays as it is.
inline void day(const char* s, char* out, const int cap) {
  int n = 0;
  if (!codes::allDigits(s) || length(s) < 9) {
    for (; s[n] != '\0' && n + 1 < cap; ++n) out[n] = s[n];
    out[n] = '\0';
    return;
  }
  uint32_t v = 0;
  for (int i = 0; i < length(s) - 3 && i < 10; ++i) v = v * 10 + static_cast<uint32_t>(s[i] - '0');
  // The day is the owner's: midnight there may be the evening before in
  // Greenwich, so round to the nearest one.
  int32_t days = static_cast<int32_t>((v + 43200) / 86400);
  int y = 1970;
  const auto leap = [](const int year) { return (year % 4 == 0 && year % 100 != 0) || year % 400 == 0; };
  while (days >= (leap(y) ? 366 : 365)) days -= leap(y) ? 366 : 365, ++y;
  static const uint8_t kDays[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  int m = 0;
  while (days >= kDays[m] + (m == 1 && leap(y))) days -= kDays[m] + (m == 1 && leap(y)), ++m;
  const int d = days + 1;
  const char text[] = {static_cast<char>('0' + y / 1000 % 10), static_cast<char>('0' + y / 100 % 10), static_cast<char>('0' + y / 10 % 10),
                       static_cast<char>('0' + y % 10), '-', static_cast<char>('0' + (m + 1) / 10), static_cast<char>('0' + (m + 1) % 10), '-',
                       static_cast<char>('0' + d / 10), static_cast<char>('0' + d % 10), '\0'};
  for (; text[n] != '\0' && n + 1 < cap; ++n) out[n] = text[n];
  out[n] = '\0';
}

inline int compare(const char* a, const char* b) {
  while (*a != '\0' && lower(*a) == lower(*b)) ++a, ++b;
  return static_cast<uint8_t>(lower(*a)) - static_cast<uint8_t>(lower(*b));
}
// By name.
inline void sort(Item* it, const int n) {
  for (int i = 1; i < n; ++i) {
    const Item moving = it[i];
    int k = i;
    for (; k > 0; --k) {
      const Item& before = it[k - 1];
      if (compare(title(before), title(moving)) <= 0) break;
      it[k] = before;
    }
    it[k] = moving;
  }
}

inline bool isPicture(const char* name) { return ends(name, ".png") || ends(name, ".jpg") || ends(name, ".jpeg") || ends(name, ".bmp"); }

// ---- Zip files ----------------------------------------------------------------------------

// Everything is read through at(offset, to, size), which answers the bytes it
// got, so that a zip of any size can stay on the card.
struct Entry {
  char name[64];
  uint32_t header;
  uint32_t packed;
  uint32_t size;
  uint16_t method;
  bool locked;
};

inline uint32_t le(const uint8_t* p, const int bytes) {
  uint32_t v = 0;
  for (int i = bytes - 1; i >= 0; --i) v = v << 8 | p[i];
  return v;
}

// Calls each(entry) for the files of a zip `size` long until it answers
// false. False when it is no zip.
template <class At, class Each>
bool entries(const uint32_t size, At at, Each each) {
  uint8_t b[256];
  // The end record is the last 22 bytes, or further up when a comment follows.
  if (size < 22) return false;
  uint32_t end = size - 22;
  for (;; --end) {
    if (at(end, b, 22) != 22) return false;
    if (le(b, 4) == 0x06054B50) break;
    if (end == 0 || size - end > 300) return false;
  }
  int count = static_cast<int>(le(b + 10, 2));
  uint32_t pos = le(b + 16, 4);
  Entry e;
  for (; count > 0; --count) {
    if (at(pos, b, 46) != 46 || le(b, 4) != 0x02014B50) return false;
    e.locked = (b[8] & 1) != 0;
    e.method = static_cast<uint16_t>(le(b + 10, 2));
    e.packed = le(b + 20, 4);
    e.size = le(b + 24, 4);
    e.header = le(b + 42, 4);
    const uint32_t name = le(b + 28, 2);
    const uint32_t next = pos + 46 + name + le(b + 30, 2) + le(b + 32, 2);
    const uint32_t want = name < sizeof e.name - 1 ? name : static_cast<uint32_t>(sizeof e.name - 1);
    if (at(pos + 46, b, want) != static_cast<int>(want)) return false;
    for (uint32_t i = 0; i < want; ++i) e.name[i] = static_cast<char>(b[i]);
    e.name[want] = '\0';
    if (!each(e)) return true;
    pos = next;
  }
  return true;
}

constexpr int kWindow = 32768;

// Unpacks deflated data (RFC 1951). in() answers the next byte or -1, and
// out(bytes, size) takes a full window at a time, answering false to stop.
template <class In, class Out>
struct Inflate {
  In in;
  Out out;
  uint8_t* window;  // kWindow bytes
  int fill = 0;
  uint32_t held = 0;
  int count = 0;
  bool bad = false;

  int bits(const int n) {
    while (count < n) {
      const int c = in();
      if (c < 0) {
        bad = true;
        return 0;
      }
      held |= static_cast<uint32_t>(c) << count;
      count += 8;
    }
    const int v = static_cast<int>(held & ((1u << n) - 1));
    held >>= n;
    count -= n;
    return v;
  }
  void put(const uint8_t c) {
    window[fill++] = c;
    if (fill < kWindow) return;
    fill = 0;
    if (!out(window, kWindow)) bad = true;
  }
  struct Codes {
    uint16_t many[16];
    uint16_t symbol[288];
    bool make(const uint8_t* lengths, const int n) {
      for (uint16_t& m : many) m = 0;
      for (int i = 0; i < n; ++i) ++many[lengths[i]];
      many[0] = 0;
      int left = 1;
      uint16_t from[16];
      from[1] = 0;
      for (int k = 1; k < 16; ++k) {
        left = left * 2 - many[k];
        if (left < 0) return false;
        if (k < 15) from[k + 1] = static_cast<uint16_t>(from[k] + many[k]);
      }
      for (int i = 0; i < n; ++i) {
        if (lengths[i] != 0) symbol[from[lengths[i]]++] = static_cast<uint16_t>(i);
      }
      return true;
    }
  };
  int symbol(const Codes& c) {
    int code = 0;
    int first = 0;
    int index = 0;
    for (int k = 1; k < 16; ++k) {
      code |= bits(1);
      if (bad) return 256;
      const int m = c.many[k];
      if (code - m < first) return c.symbol[index + code - first];
      index += m;
      first = (first + m) * 2;
      code *= 2;
    }
    bad = true;
    return 256;
  }
  // `room` is a pair of tables too big for an app's stack.
  bool run(Codes* room) {
    static const uint16_t kBase[] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
    static const uint8_t kMore[] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
    static const uint16_t kFar[] = {1,   2,   3,   4,   5,   7,    9,    13,   17,   25,   33,   49,   65,    97,    129,
                                    193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
    static const uint8_t kFarMore[] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
    static const uint8_t kOrder[] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
    bool last = false;
    while (!last && !bad) {
      last = bits(1) != 0;
      const int type = bits(2);
      if (type == 0) {
        held = 0;
        count = 0;
        const int n = bits(16);
        if (bits(16) != (n ^ 0xFFFF)) return false;
        for (int i = 0; i < n && !bad; ++i) put(static_cast<uint8_t>(bits(8)));
        continue;
      }
      if (type == 3) return false;
      uint8_t lengths[320];
      int literals = 288;
      int far = 30;
      if (type == 1) {
        for (int i = 0; i < 288; ++i) lengths[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
        for (int i = 0; i < 30; ++i) lengths[288 + i] = 5;
      } else {
        literals = bits(5) + 257;
        far = bits(5) + 1;
        const int n = bits(4) + 4;
        if (literals > 286 || far > 30) return false;
        for (int i = 0; i < 19; ++i) lengths[kOrder[i]] = static_cast<uint8_t>(i < n ? bits(3) : 0);
        if (!room[0].make(lengths, 19)) return false;
        for (int i = 0; i < literals + far && !bad;) {
          const int s = symbol(room[0]);
          if (s < 16) {
            lengths[i++] = static_cast<uint8_t>(s);
            continue;
          }
          if (s > 18 || (s == 16 && i == 0)) return false;
          const uint8_t v = s == 16 ? lengths[i - 1] : 0;
          int again = s == 16 ? 3 + bits(2) : s == 17 ? 3 + bits(3) : 11 + bits(7);
          if (i + again > literals + far) return false;
          while (again-- > 0) lengths[i++] = v;
        }
      }
      if (bad || !room[0].make(lengths, literals) || !room[1].make(lengths + literals, far)) return false;
      for (;;) {
        int s = symbol(room[0]);
        if (bad || s == 256) break;
        if (s < 256) {
          put(static_cast<uint8_t>(s));
          continue;
        }
        s -= 257;
        if (s > 28) return false;
        int n = kBase[s] + bits(kMore[s]);
        const int d = symbol(room[1]);
        if (bad || d > 29) return false;
        const int back = kFar[d] + bits(kFarMore[d]);
        while (n-- > 0 && !bad) put(window[(fill - back) & (kWindow - 1)]);
      }
    }
    if (bad) return false;
    return fill == 0 || out(window, fill);
  }
};

// ---- Pictures --------------------------------------------------------------------------------------

// The size of a PNG, JPEG or BMP, read through at(offset, to, size).
template <class At>
bool pictureSize(At at, int& w, int& h) {
  uint8_t b[32];
  if (at(0, b, 26) != 26) return false;
  const auto be = [](const uint8_t* p, const int n) {
    int v = 0;
    for (int i = 0; i < n; ++i) v = v << 8 | p[i];
    return v;
  };
  if (b[0] == 0x89 && b[1] == 'P') {
    w = be(b + 16, 4);
    h = be(b + 20, 4);
  } else if (b[0] == 'B' && b[1] == 'M') {
    w = static_cast<int>(le(b + 18, 4));
    h = static_cast<int>(le(b + 22, 4));
    if (h < 0) h = -h;
  } else if (b[0] == 0xFF && b[1] == 0xD8) {
    w = h = 0;
    uint32_t pos = 2;
    for (int i = 0; i < 100; ++i) {
      if (at(pos, b, 9) != 9 || b[0] != 0xFF) return false;
      if (b[1] == 0xFF) {
        ++pos;
        continue;
      }
      if (b[1] >= 0xC0 && b[1] <= 0xCF && b[1] != 0xC4 && b[1] != 0xC8 && b[1] != 0xCC) {
        h = be(b + 5, 2);
        w = be(b + 7, 2);
        break;
      }
      pos += 2u + static_cast<uint32_t>(be(b + 2, 2));
    }
  } else {
    return false;
  }
  return w > 0 && h > 0 && w < 20000 && h < 20000;
}

// What height to ask dsn_image_convert for so that a w x h picture fills a
// box without leaving it: the call makes the picture cover a box 0.6 as wide
// as that height.
inline int heightToAsk(const int w, const int h, const int boxW, const int boxH) {
  int nw = boxW;
  int nh = h * boxW / w;
  if (nh > boxH) {
    nh = boxH;
    nw = w * boxH / h;
  }
  const int byWidth = nw * 10 / 6;
  const int ask = byWidth < nh ? byWidth : nh;
  return ask < 2 ? 2 : ask > 2048 ? 2048 : ask;
}

// ---- A badge --------------------------------------------------------------------------------------

// What a badge has, and how tall each part would like to be; 0 for none.
struct Parts {
  int logo = 0;   // as wide as the badge
  int photo = 0;  // at most kPhoto
  bool company = false, name = false, role = false, number = false;
  bool code = false, square = false;
};
// How tall each part gets, from top to bottom.
struct Shape {
  int logo = 0, company = 0, photo = 0, name = 0, role = 0, number = 0, code = 0;
  int letters = 0;        // 0 small, 1 middling, 2 large
  bool headline = false;  // the company stands where the logo would
  bool big = false;       // the name in the largest letters
};
constexpr int kLogo = 280;      // the tallest logo
constexpr int kTallLogo = 320;  // and where no company is named, or no photo shown
constexpr int kPhoto = 320;
constexpr int kLeastPhoto = 150;
constexpr int kSquare = 170;  // a QR code: 200 without a number above it, or without a logo
constexpr int kBadgeGap = 8;

// Shares out `room` rows. With a logo and a photo the letters are small. The
// room of a missing company goes to the logo, that of a missing number to the
// code, and what is left makes the rest larger.
inline Shape shape(const Parts& p, const int room) {
  constexpr int kCompany[] = {40, 46, 58};
  constexpr int kName[] = {42, 60, 60};
  constexpr int kRole[] = {28, 44, 58};
  constexpr int kNumber[] = {26, 28, 40};
  const auto least = [](const int a, const int b) { return a < b ? a : b; };
  const auto most = [](const int a, const int b) { return a > b ? a : b; };
  Shape s;
  s.headline = p.company && p.logo == 0;
  const auto words = [&](const int size) {
    s.letters = size;
    s.company = !p.company ? 0 : s.headline ? 96 : kCompany[size];
    s.name = p.name ? kName[size] : 0;
    s.role = p.role ? kRole[size] : 0;
    // Without a barcode the number is what gets read.
    s.number = !p.number ? 0 : p.code ? kNumber[size] : 60;
    return s.company + s.name + s.role + s.number;
  };
  s.code = !p.code ? 0 : p.square ? kSquare + (p.number && p.logo > 0 ? 0 : 30) : p.number ? 110 : 140;
  const int free = room - 6 * kBadgeGap - s.code;
  int left = free - words(0);
  // Letters one size up, as long as `rest` rows stay free.
  const auto grow = [&](const int rest) {
    const int before = s.letters;
    if (before == 2) return;
    const int now = free - s.logo - s.photo - words(before + 1);
    if (now >= rest) {
      left = now;
    } else {
      words(before);
    }
  };
  if (p.photo > 0) {
    s.logo = least(least(p.logo, p.company ? kLogo : kTallLogo), most(left - kLeastPhoto, 0));
    left -= s.logo;
    grow(190);
    s.photo = least(p.photo, left);
    left -= s.photo;
    const int more = least(p.logo - s.logo, left);
    s.logo += more;
    left -= more;
    if (s.letters == 1) grow(0);
  } else {
    s.logo = least(p.logo, left);
    left -= s.logo;
    grow(0);
    if (s.letters == 1) grow(0);
    // One line of the largest letters, or two.
    for (const int step : {50, 74}) {
      if (!p.name || s.letters < 2 || left < step) break;
      s.big = true;
      s.name += step;
      left -= step;
    }
  }
  if (p.code && left > 0) s.code = least(s.code + left, p.square ? 340 : 160);
  return s;
}

// What is around a badge.
enum Look : uint8_t { Plain, Double, Stripes, Dots, Checks, Zigzag, Diamonds, Black, kLooks };
struct LookName {
  const char* id;
  const char* title;
};
constexpr LookName kLookNames[] = {{"plain", "Plain"},   {"double", "Double line"}, {"stripes", "Stripes"},   {"dots", "Dots"},
                                   {"checks", "Checks"}, {"zigzag", "Zigzag"},      {"diamonds", "Diamonds"}, {"black", "Black"}};
// Anything else is the name of a picture: kLooks.
inline Look look(const char* s) {
  if (s[0] == '\0') return Plain;
  for (int i = 0; i < kLooks; ++i) {
    if (sameLoosely(s, kLookNames[i].id)) return static_cast<Look>(i);
  }
  return isPicture(s) ? kLooks : Plain;
}
// Whether a pattern is black at a place; it repeats every 16 pixels.
constexpr bool inked(const Look l, const int x, const int y) {
  const int dx = x % 16 < 8 ? 8 - x % 16 : x % 16 - 8;
  const int dy = y % 16 < 8 ? 8 - y % 16 : y % 16 - 8;
  return l == Stripes    ? (x + y) % 16 < 8
         : l == Dots     ? dx * dx + dy * dy < 26
         : l == Checks   ? (x % 16 < 8) != (y % 16 < 8)
         : l == Zigzag   ? (y + dx) % 16 < 7
         : l == Diamonds ? dx + dy < 7
                         : l == Black;
}
// How far the space for the badge itself is from the edges of the screen.
constexpr int inset(const Look l) { return l == Plain ? 12 : l == kLooks ? 40 : 28; }

}  // namespace cards
