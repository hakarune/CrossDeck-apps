// Host test of Bible: modules in every layout SWORD has are written here, with
// made-up verses, and every chapter read back. GPL-3.0-or-later.
#include "logic.h"

#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

using namespace bible;

static int checks = 0;
static int failures = 0;
#define CHECK(c) (++checks, (c) ? 0 : (++failures, std::printf("FAIL line %d: %s\n", __LINE__, #c)))

static Chapter ch;

static std::string words(const std::string& raw, const Markup m, const bool utf8 = true) {
  ch.open(m, utf8);
  ch.begin(0);
  for (const char c : raw) ch.put(static_cast<uint8_t>(c));
  ch.end();
  ch.close();
  return ch.text;
}

static void markup() {
  const Markup X = Markup::Xml;
  CHECK(words("<title type=\"section\">The Word</title><w lemma=\"strong:G1722\">In</w> <w lemma=\"x\">the beginning</w> was the "
              "Word<note type=\"study\">or, <reference osisRef=\"Gen.1.1\">Gen 1:1</reference></note>, and with "
              "<divineName>God</divineName> &amp; more.",
              X) == "\nThe Word\nIn the beginning was the Word, and with GOD & more.");
  CHECK(words("<milestone type=\"x-p\"/>And<lb/>he said", X) == "And he said");
  CHECK(words("a<note>x<note>y</note>z</note> b", X) == "a b");
  CHECK(words("one <rdg>two</rdg> three", X) == "one three");
  CHECK(words("one <note/>two", X) == "one two");
  CHECK(words("\"<q who=\"Jesus\">Come</q>\" he said", X) == "\"Come\" he said");
  CHECK(words("caf&#233; &#x2013; end", X) == "caf\xC3\xA9 \xE2\x80\x93 end");
  CHECK(words("salt & light &c; fish &chips", X) == "salt & light fish &chips");
  CHECK(words("<sync type=\"Strongs\" value=\"G1\"/>Blessed <note>n</note>are they<br/>that mourn", X) ==
        "Blessed are they that mourn");
  CHECK(words("<TS>Heading<Ts>In the <FI>beginning<Fi><WH7225> God<RF>a note<Rf> created", Markup::Gbf) ==
        "\nHeading\nIn the beginning God created");
  const std::string latin = "caf\xE9 \x93x\x94";
  const std::string right = "caf\xC3\xA9 \xE2\x80\x9Cx\xE2\x80\x9D";
  CHECK(words(latin, Markup::Plain, false) == right && words(latin, Markup::Plain, true) == right);
  CHECK(words(right, Markup::Plain, true) == right);
  CHECK(words("cut \xE2\x80", X) == "cut \xC3\xA2\xE2\x82\xAC");
  CHECK(words("  spaced   out ,  a < b  ", Markup::Plain) == "spaced out, a < b");
  CHECK(words("", X).empty() && words("<note>only</note>", X).empty());
}

static Conf conf(const char* s) {
  static ConfReader r;
  r.open();
  for (; *s != '\0'; ++s) r.put(*s);
  r.close();
  return r.conf;
}

static void confs() {
  Conf c = conf("[KJV]\r\nDataPath=./modules/texts/ztext/kjv\r\nModDrv=zText\r\nBlockType=BOOK\r\nCompressType=ZIP\r\n"
                "SourceType=OSIS\r\nEncoding=UTF-8\r\nDescription=King James Version (1769)\r\nAbout=A long text \\\r\n"
                "ModDrv=nonsense\r\nVersification=KJV");
  CHECK(!std::strcmp(c.name, "KJV") && !std::strcmp(c.path, "modules/texts/ztext/kjv/") && c.driver == Driver::Packed);
  CHECK(c.letter == 'b' && c.markup == Markup::Xml && c.utf8 && c.canon == &kjv() && problem(c) == nullptr);
  CHECK(!std::strcmp(c.about, "King James Version (1769)"));
  c = conf("[Web]\nDataPath=./modules/web/\nModDrv=RawText\nSourceType=GBF\n");
  CHECK(c.driver == Driver::Raw && !c.utf8 && c.markup == Markup::Gbf && !std::strcmp(c.about, "Web") && !problem(c));
  c = conf("[X]\nDataPath=a/\nModDrv=zText4\nBlockType=CHAPTER\nVersification=vulg");
  CHECK(c.driver == Driver::Packed4 && c.letter == 'c' && c.canon == findCanon("Vulg") && !problem(c));
  CHECK(problem(conf("[P]\nDataPath=a/\nModDrv=zText\nCipherKey=\n")) != nullptr);
  c = conf("[P]\nDataPath=a/\nModDrv=zText\nCipherKey=abcd1234\n");
  CHECK(c.locked && !std::strcmp(c.key, "abcd1234") && !problem(c));
  CHECK(problem(conf("[P]\nDataPath=a/\nModDrv=zText\nCipherKey=abcd-efgh-ijkl-mnop-qrst\n")) != nullptr);
  CHECK(problem(conf("[X]\nDataPath=a/\nModDrv=zText\nVersification=Martian\n")) != nullptr);
  CHECK(problem(conf("[X]\nDataPath=a/\nModDrv=zText\nCompressType=BZIP2\n")) != nullptr);
  CHECK(problem(conf("[X]\nModDrv=zText\n")) != nullptr);
  CHECK(conf("[MHC]\nDataPath=a/\nModDrv=zCom\n").driver == Driver::None);
  CHECK(conf("no section").name[0] == '\0');
  CHECK(std::strlen(conf(("[L]\nDescription=" + std::string(900, 'x')).c_str()).about) == 71);
}

// ---- Writing modules ---------------------------------------------------------------

struct Card {
  std::map<std::string, std::string> files;
  size_t bytes = 0;
  int read(const char* path, const uint32_t from, void* to, const uint32_t size) {
    const auto it = files.find(path);
    if (it == files.end()) return -1;
    if (from >= it->second.size()) return 0;
    const std::string s = it->second.substr(from, size);
    std::memcpy(to, s.data(), s.size());
    bytes += s.size();
    return static_cast<int>(s.size());
  }
};

static void add(std::string& s, uint32_t v, const int n) {
  for (int i = 0; i < n; ++i, v >>= 8) s += static_cast<char>(v & 255);
}

// The last place these three letters were, within `reach`.
struct Matches {
  std::map<std::string, size_t> seen;
  size_t find(const std::string& in, const size_t i, const size_t reach, const size_t longest, size_t& from) {
    size_t n = 0;
    const auto it = seen.find(in.substr(i, 3));
    if (i + 3 <= in.size() && it != seen.end() && i - it->second <= reach) {
      from = it->second;
      while (n < longest && i + n < in.size() && in[from + n] == in[i + n]) ++n;
    }
    if (i + 3 <= in.size()) seen[in.substr(i, 3)] = i;
    return n >= 3 ? n : 0;
  }
};

// A zlib stream with the fixed codes; every third block is stored as it is.
static std::string zip(const std::string& in) {
  std::string out = "\x78\x9C";
  static int turn = 0;
  if (++turn % 3 == 0 && in.size() < 65536) {
    out += '\x01';
    add(out, static_cast<uint32_t>(in.size()), 2);
    add(out, ~static_cast<uint32_t>(in.size()), 2);
    return out + in + "sums";
  }
  uint32_t hold = 0;
  int bits = 0;
  const auto put = [&](const uint32_t v, const int n) {
    for (int i = 0; i < n; ++i) {
      hold |= (v >> i & 1) << bits;
      if (++bits == 8) {
        out += static_cast<char>(hold);
        hold = 0;
        bits = 0;
      }
    }
  };
  const auto code = [&](const uint32_t v, const int n) {
    for (int i = n - 1; i >= 0; --i) put(v >> i & 1, 1);
  };
  const auto letter = [&](const unsigned s) {
    if (s < 144) return code(0x30 + s, 8);
    if (s < 256) return code(0x190 + s - 144, 9);
    if (s < 280) return code(s - 256, 7);
    code(0xC0 + s - 280, 8);
  };
  put(1, 1);
  put(1, 2);
  Matches m;
  for (size_t i = 0; i < in.size();) {
    size_t from = 0;
    const size_t n = m.find(in, i, 32768, 10, from);
    if (n == 0) {
      letter(static_cast<uint8_t>(in[i++]));
      continue;
    }
    letter(static_cast<unsigned>(254 + n));
    const unsigned back = static_cast<unsigned>(i - from);
    unsigned d = 0;
    unsigned base = 1;
    unsigned extra = 0;
    while (back >= base + (1u << extra)) {
      base += 1u << extra;
      ++d;
      extra = d < 4 ? 0 : d / 2 - 1;
    }
    code(d, 5);
    put(back - base, static_cast<int>(extra));
    i += n;
  }
  letter(256);
  put(0, 7);
  return out + "sums";
}

static std::string lzss(const std::string& in) {
  std::string out;
  Matches m;
  for (size_t i = 0; i < in.size();) {
    const size_t flags = out.size();
    out += '\0';
    for (int item = 0; item < 8 && i < in.size(); ++item) {
      size_t from = 0;
      const size_t n = m.find(in, i, 4000, 18, from);
      if (n == 0) {
        out[flags] = static_cast<char>(out[flags] | 1 << item);
        out += in[i++];
      } else {
        const size_t at = (from + 4096 - 18) & 4095;
        out += static_cast<char>(at & 255);
        out += static_cast<char>((at >> 4 & 0xF0) | (n - 3));
        i += n;
      }
    }
  }
  return out;
}

struct Kind {
  const char* driver = "zText";
  const char* block = "BOOK";
  const char* packing = "ZIP";
  const char* canon = "KJV";
  const char* key = "";
};

static std::string verse(const int b, const int c, const int v) {
  if (b == 5 && c == 2 && v == 3) return "";
  char s[100];
  std::snprintf(s, sizeof s, "<w lemma=\"x\">Verse</w> %s %d:%d.", kBooks[b].osis, c, v);
  return s;
}

static std::string locked(std::string s, const Kind& k) {
  if (*k.key == '\0') return s;
  Sapphire cipher;
  cipher.initialize(reinterpret_cast<const uint8_t*>(k.key), std::strlen(k.key));
  for (char& c : s) c = static_cast<char>(cipher.encrypt(static_cast<uint8_t>(c)));
  return s;
}

static Conf write(Card& card, const Kind& k) {
  std::string text = std::string("[T]\nDataPath=m/\nSourceType=OSIS\nEncoding=UTF-8\nModDrv=") + k.driver + "\nBlockType=" +
                     k.block + "\nCompressType=" + k.packing + "\nVersification=" + k.canon;
  if (*k.key != '\0') text += std::string("\nCipherKey=") + k.key;
  const Conf made = conf(text.c_str());
  const Canon& canon = *made.canon;
  const bool wide = made.driver == Driver::Raw4 || made.driver == Driver::Packed4;
  const bool packed = made.driver == Driver::Packed || made.driver == Driver::Packed4;
  for (int t = 0; t < 2; ++t) {
    std::vector<std::string> entries(entriesIn(canon, t));
    std::vector<int> block(entries.size(), 0);
    int blocks = 0;
    const int from = t == 0 ? 0 : canon.oldTestament;
    for (int i = from; i < (t == 0 ? canon.oldTestament : bookCount(canon)); ++i) {
      const int b = canon.books[i].book;
      if (made.letter == 'b' && i != from) ++blocks;
      block[indexOf(canon, b, 0, 0)] = blocks;
      for (int c = 1; c <= chaptersIn(canon, b); ++c) {
        if (made.letter == 'c') ++blocks;
        for (int v = 0; v <= versesIn(canon, b, c); ++v) {
          if (made.letter == 'v') ++blocks;
          entries[indexOf(canon, b, c, v)] = v > 0 ? verse(b, c, v) : c == 2 ? "<title>Heading</title>" : "";
          block[indexOf(canon, b, c, v)] = blocks;
        }
      }
    }
    std::string index, table, data;
    std::vector<std::string> bodies(static_cast<size_t>(blocks) + 1);
    for (size_t i = 0; i < entries.size(); ++i) {
      std::string& body = packed ? bodies[static_cast<size_t>(block[i])] : data;
      if (packed) add(index, static_cast<uint32_t>(block[i]), 4);
      add(index, static_cast<uint32_t>(body.size()), 4);
      add(index, static_cast<uint32_t>(entries[i].size()), wide ? 4 : 2);
      body += packed ? entries[i] : locked(entries[i], k);
    }
    const std::string base = std::string("/Bible/m/") + (t == 0 ? "ot" : "nt");
    if (!packed) {
      card.files[base + ".vss"] = index;
      card.files[base] = data;
      continue;
    }
    for (const std::string& body : bodies) {
      const std::string z = locked(made.packing == Packing::Lzss ? lzss(body) : zip(body), k);
      add(table, static_cast<uint32_t>(data.size()), 4);
      add(table, static_cast<uint32_t>(z.size()), 4);
      add(table, static_cast<uint32_t>(body.size()), 4);
      data += z;
    }
    const std::string name = base + "." + made.letter + "z";
    card.files[name + "v"] = index;
    card.files[name + "s"] = table;
    card.files[name + "z"] = data;
  }
  return made;
}

static Loader<Card> loader;

static Result load(Card& card, const Conf& c, const int b, const int chapter) {
  return loader.load(card, c, "/Bible/m/", b, chapter, ch);
}

static bool right(Card& card, const Conf& c, const int b, const int chapter) {
  std::string want = chapter == 2 ? "\nHeading\n" : "";
  int n = 0;
  for (int v = 1; v <= versesIn(*c.canon, b, chapter); ++v) {
    if (verse(b, chapter, v).empty()) continue;
    char s[60];
    std::snprintf(s, sizeof s, "%d  Verse %s %d:%d.\n", v, kBooks[b].osis, chapter, v);
    want += s;
    ++n;
  }
  want.pop_back();
  return load(card, c, b, chapter) == Result::Good && want == ch.text && ch.verses == n && !ch.full;
}

static void modules() {
  const Kind kinds[] = {{"RawText"},
                        {"RawText4"},
                        {},
                        {"zText", "CHAPTER"},
                        {"zText", "VERSE"},
                        {"zText4"},
                        {"zText", "BOOK", "LZSS"},
                        {"zText", "CHAPTER", "LZSS", "NRSVA"},
                        {"zText", "BOOK", "ZIP", "KJV", "unlock-me"},
                        {"RawText", "BOOK", "", "KJV", "Sapphire"},
                        {"zText", "BOOK", "LZSS", "KJV", "both"},
                        {"zText", "BOOK", "ZIP", "Vulg"}};
  for (const Kind& k : kinds) {
    Card card;
    const Conf c = write(card, k);
    CHECK(problem(c) == nullptr);
    int wrong = 0;
    for (int i = 0; i < bookCount(*c.canon); ++i) {
      const int b = c.canon->books[i].book;
      for (int n = 1; n <= chaptersIn(*c.canon, b); ++n) {
        ++checks;
        wrong += !right(card, c, b, n);
      }
    }
    CHECK(wrong == 0);
  }
  for (const Canon& canon : kCanons) {
    Kind k;
    k.canon = canon.name;
    Card card;
    const Conf c = write(card, k);
    for (int i = 0; i < bookCount(canon); ++i) {
      const int b = canon.books[i].book;
      CHECK(right(card, c, b, 1) && right(card, c, b, chaptersIn(canon, b)));
    }
  }
}

static void trouble() {
  Card card;
  const Conf c = write(card, Kind{});
  const int john = findBook("John");
  // Genesis 1 does not read the whole of Genesis.
  CHECK(load(card, c, 0, 1) == Result::Good);
  const size_t first = card.bytes;
  card.bytes = 0;
  CHECK(load(card, c, 0, 50) == Result::Good && first * 4 < card.bytes);
  CHECK(load(card, c, 0, 99) == Result::NoChapter && load(card, c, findBook("Tob"), 1) == Result::NoChapter);
  Conf wrong = c;
  wrong.locked = true;
  std::strcpy(wrong.key, "wrong");
  CHECK(load(card, wrong, john, 3) == Result::Damaged);
  // John 3:3 and 3:4 made one paragraph with 3:2, and 3:6 stored before 3:5.
  std::string& index = card.files["/Bible/m/nt.bzv"];
  const size_t two = indexOf(kjv(), john, 3, 2) * 10;
  index.replace(two + 10, 10, index.substr(two, 10));
  index.replace(two + 20, 10, index.substr(two, 10));
  const std::string five = index.substr(two + 30, 10);
  index.replace(two + 30, 10, index.substr(two + 40, 10));
  index.replace(two + 40, 10, five);
  CHECK(load(card, c, john, 3) == Result::Good);
  const std::string s = ch.text;
  CHECK(s.find("2  Verse John 3:2.\n5  Verse John 3:6.\n6  Verse John 3:5.\n7  Verse John 3:7.") != std::string::npos);
  CHECK(ch.placeOf(3) == ch.placeOf(5) && s.compare(static_cast<size_t>(ch.placeOf(6)), 2, "6 ") == 0);
  CHECK(ch.verseAt(ch.placeOf(7)) == 7 && ch.verseAt(ch.placeOf(7) - 1) == 6 && ch.verseAt(0) == 1);
  // Files missing, cut short, or damaged anywhere: an answer, and no fault.
  card.files.erase("/Bible/m/nt.bzz");
  CHECK(load(card, c, john, 3) == Result::Missing);
  std::string& data = card.files["/Bible/m/ot.bzz"];
  const std::string whole = data;
  data.resize(data.size() - 200);
  CHECK(load(card, c, findBook("Mal"), 4) != Result::Good);
  uint32_t seed = 9;
  for (int i = 0; i < 3000; ++i) {
    data = whole;
    for (int k = 0; k < 3; ++k) {
      seed = seed * 1664525u + 1013904223u;
      data[(seed >> 8) % 3000] = static_cast<char>(seed >> 24);
    }
    load(card, c, 0, 1 + i % 50);
    ++checks;
  }
}

int main() {
  int verses[2] = {0, 0};
  for (int b = 0; b < kStandardBooks; ++b) {
    for (int c = 1; c <= chaptersIn(kjv(), b); ++c) verses[testamentOf(kjv(), b)] += versesIn(kjv(), b, c);
  }
  CHECK(verses[0] == 23145 && verses[1] == 7957);
  // The sizes of real modules' indexes.
  CHECK(entriesIn(kjv(), 0) == 24115 && entriesIn(kjv(), 1) == 8246 && entriesIn(*findCanon("Vulg"), 0) == 28985);
  CHECK(indexOf(kjv(), findBook("Exod"), 1, 1) == 1588 && versesIn(kjv(), findBook("Ps"), 119) == kMaxVerses);
  Place p{0, 50, 26};
  CHECK(nextChapter(kjv(), p) && p.book == 1 && p.chapter == 1 && previousChapter(kjv(), p) && p.chapter == 50);
  p = Place{static_cast<uint8_t>(findBook("Tob")), 3, 2};
  CHECK(!nearest(kjv(), p) && p.book == 0 && p.chapter == 1);
  markup();
  confs();
  modules();
  trouble();
  std::printf("bible: %d checks, %d failed\n", checks, failures);
  return failures != 0;
}
