// Host test of Encyclopedia: unpacks and reads every article of the made-up
// packs in screens/card, and damaged copies of them. Another pack's folder may
// be given instead. GPL-3.0-or-later.
#include "logic.h"
#include "zstd.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <vector>

using namespace ency;

static int checks = 0;
static int failures = 0;
#define CHECK(c) (++checks, (c) ? 0 : (++failures, std::printf("FAIL line %d: %s\n", __LINE__, #c)))

using Bytes = std::vector<uint8_t>;
static Bytes slurp(const std::string& path) {
  std::ifstream f(path, std::ios::binary);
  return Bytes(std::istreambuf_iterator<char>(f), {});
}

constexpr size_t kOutPiece = 4096;
struct Files {
  Bytes file[5];  // the frame, the dictionary, the output, two indexes
  int read(const uint32_t which, const uint32_t page, uint8_t* to) {
    const Bytes& b = file[which];
    const size_t at = static_cast<size_t>(page) * zstd::kPage;
    int n = 0;
    while (n < zstd::kPage && at + static_cast<size_t>(n) < b.size()) to[n] = b[at + static_cast<size_t>(n)], ++n;
    return n;
  }
  bool write(const int chunk, const uint8_t* p, const int n) {
    const size_t at = static_cast<size_t>(chunk) * kOutPiece;
    file[2].resize(at + static_cast<size_t>(n));
    for (int i = 0; i < n; ++i) file[2][at + static_cast<size_t>(i)] = p[i];
    return true;
  }
};
using Pages = zstd::Pool<Files, 6>;
static Files files;
static Pages pool;
static zstd::Decoder<Pages, Files> decoder;
static_assert(decltype(decoder)::kChunk == kOutPiece, "the size of a piece");
static Titles<Pages> titles;
static Article<Pages> article;

// Letters 7 to 13 wide, a little wider when bold.
struct Font {
  int height(const uint8_t style) { return (style & kHeading) != 0 ? 40 : 28; }
  int space(uint8_t) { return 6; }
  int width(const char* s, const int n, const uint8_t style) {
    int w = 0;
    for (int i = 0; i < n; ++i) {
      if ((s[i] & 0xC0) != 0x80) w += s[i] == ' ' ? 6 : 7 + s[i] % 7 + ((style & kBold) != 0 ? 1 : 0);
    }
    return w;
  }
};
static Layout<Font> layout;

struct Text {
  std::string all;
  Box box;
  bool inside = true;
  int links = 0;
  void piece(const char* s, const int n, const int x, const int y, const int w, const int h, uint8_t, const uint32_t href) {
    all.append(s, static_cast<size_t>(n));
    all += ' ';
    if (x < box.x || y < box.y || x + w > box.x + box.w + 7 || y + h > box.y + box.h) inside = false;
    if (href != 0) ++links;
  }
};
static std::string tight(const std::string& s) {
  std::string out;
  for (const char c : s) {
    if (c != ' ') out += c;
  }
  return out;
}

static void readArticle(const std::string& want) {
  CHECK(want.empty() || want == article.title);
  // Every word, one after another.
  std::string words;
  static Word w;
  for (Place s{article.start, 0, 0}; nextWord(article, s, w);) words.append(w.text, static_cast<size_t>(w.size));
  CHECK(words.size() > 10);
  const int widths[] = {432, 300, 90};
  for (const int width : widths) {
    Text t;
    t.box = Box{24, 84, width, 560};
    Place s{article.start, 0, 0};
    int count = 0;
    while (s.at < article.end && count < 4000) {
      const Place next = layout.page(article, s, t.box, t);
      if (next.at <= s.at) break;
      s = next;
      ++count;
    }
    CHECK(s.at == article.end);
    CHECK(t.inside);
    CHECK(tight(t.all) == tight(words));
  }
  uint32_t before = article.start;
  for (int i = 0; i < article.sections; ++i) {
    char name[80];
    article.section(i, name, sizeof name);
    const uint32_t at = article.headingAt(i);
    CHECK(name[0] != '\0' && at > before);
    before = at;
    Place s{at, 0, 0};
    while (article.byte(s.at) != '>') ++s.at;
    ++s.at;
    nextWord(article, s, w);
    CHECK(std::string(name).compare(0, static_cast<size_t>(w.size), w.text, static_cast<size_t>(w.size)) == 0 || w.size > 60);
  }
}

static void readPack(const std::string& folder, const bool damage) {
  const Bytes dir = slurp(folder + "/blocks.dir");
  CHECK(dir.size() > kDirectoryHead);
  if (dir.size() <= kDirectoryHead) return;
  const uint32_t blocks = le(dir.data() + 8, 4);
  files.file[1] = slurp(folder + "/dict.zst");
  files.file[3] = slurp(folder + "/titles.0.idx");
  files.file[4] = slurp(folder + "/titles.1.idx");
  pool.open(files);
  titles.files = files.file[4].empty() ? 1 : 2;
  for (int i = 0; i < titles.files; ++i) CHECK(titles.index[i].open(pool, 3 + static_cast<uint32_t>(i)));
  std::map<uint32_t, std::string> names;
  std::vector<std::pair<std::string, uint32_t>> links;
  for (uint32_t b = 0; b < blocks; ++b) {
    const uint8_t* r = dir.data() + kDirectoryHead + b * 16;
    char shard[24];
    std::snprintf(shard, sizeof shard, "/shards/%03d.blk", static_cast<int>(le(r, 2)));
    const Bytes all = slurp(folder + shard);
    const uint32_t from = le(r + 4, 4);
    const uint32_t size = le(r + 8, 4);
    CHECK(from + size <= all.size());
    files.file[0].assign(all.begin() + from, all.begin() + from + size);
    pool.forget(0);
    pool.forget(2);
    const int got = decoder.run(pool, files, 0, size, static_cast<uint32_t>(files.file[1].size()));
    CHECK(got == static_cast<int>(le(r + 12, 4)));
    if (got <= 0) continue;
    const Bytes good = files.file[2];
    for (int slot = 0; slot < static_cast<int>(le(r + 2, 2)); ++slot) {
      const bool open = article.open(pool, 2, static_cast<uint32_t>(got), slot);
      CHECK(open);
      if (!open) continue;
      names[b << 12 | static_cast<uint32_t>(slot)] = article.title;
      readArticle("");
      static Word w;
      uint32_t last = 0;
      for (Place s{article.start, 0, 0}; nextWord(article, s, w);) {
        if (s.href == 0 || s.href == last) continue;
        last = s.href;
        char t[kTitle];
        const int n = article.attribute(s.href, t, sizeof t);
        links.emplace_back(std::string(t, static_cast<size_t>(n)), 0);
      }
    }
    CHECK(!article.open(pool, 2, static_cast<uint32_t>(got), static_cast<int>(le(r + 2, 2))));
    // A damaged frame is refused, or gives what it should.
    if (!damage) continue;
    const Bytes frame = files.file[0];
    for (int k = 0; k < 400; ++k) {
      files.file[0] = frame;
      if (k % 4 == 3) {
        files.file[0].resize(static_cast<size_t>(k) * 97 % size);
      } else {
        files.file[0][static_cast<size_t>(k) * 7919 % size] ^= static_cast<uint8_t>(1 << k % 8);
      }
      pool.forget(0);
      pool.forget(2);
      const int now = decoder.run(pool, files, 0, size, static_cast<uint32_t>(files.file[1].size()));
      CHECK(now == -1 || files.file[2] == good);
    }
    // So is any text that an undetected fault could leave: it must end.
    for (int k = 0; k < 60; ++k) {
      files.file[2] = good;
      for (int i = 0; i < 30; ++i) files.file[2][static_cast<size_t>(k * 131 + i * 7577) % good.size()] = static_cast<uint8_t>("<>\"&;a/ \xC3\x00"[(k + i) % 10]);
      pool.forget(2);
      if (!article.open(pool, 2, static_cast<uint32_t>(got), 0)) continue;
      Text t;
      t.box = Box{24, 84, 432, 560};
      Place s{article.start, 0, 0};
      int n = 0;
      for (; s.at < article.end && n < 4000; ++n) {
        const Place next = layout.page(article, s, t.box, t);
        if (next.at <= s.at) break;
        s = next;
      }
      CHECK(s.at >= article.end);
      for (int i = 0; i < article.sections; ++i) article.headingAt(i);
    }
  }
  for (const auto& l : links) {
    uint32_t at = 0;
    CHECK(titles.find(l.first.data(), static_cast<int>(l.first.size()), at) && names.count(at) == 1);
  }
  // The index: every entry is found by its title, and in order.
  std::vector<std::string> keys;
  int entries = 0;
  for (int f = 0; f < titles.files; ++f) {
    typename Index<Pages>::Walk w;
    Key last{};
    int n = 0;
    for (bool good = titles.index[f].start(w, 0); good; good = titles.index[f].next(w)) {
      Key k;
      k.set(w.entry.title, w.entry.size);
      CHECK(compare(last.text, last.size, k.text, k.size) <= 0);
      last = k;
      keys.emplace_back(k.text, static_cast<size_t>(k.size));
      ++n;
      uint32_t at = 0;
      CHECK(titles.find(w.entry.title, w.entry.size, at) && at == w.entry.locator);
      CHECK(names.count(w.entry.locator) == 1);
      if (!w.entry.redirect) CHECK(names[w.entry.locator] == w.entry.title);
    }
    CHECK(n == static_cast<int>(le(files.file[3 + f].data() + 8, 4)));
    entries += n;
  }
  // Searching finds what going through all the titles finds.
  static Row rows[300];
  for (const std::string& key : keys) {
    for (size_t n = 1; n <= key.size() && n < 9; ++n) {
      if (n < key.size() && (key[n] & 0xC0) == 0x80) continue;
      const std::string part = key.substr(0, n);
      if (part.back() == ' ') continue;
      std::map<uint32_t, int> want;
      for (int f = 0; f < titles.files; ++f) {
        typename Index<Pages>::Walk w;
        for (bool good = titles.index[f].start(w, 0); good; good = titles.index[f].next(w)) {
          Key k;
          k.set(w.entry.title, w.entry.size);
          if (std::string(k.text, static_cast<size_t>(k.size)).compare(0, n, part) == 0) ++want[w.entry.locator];
        }
      }
      bool more = false;
      const int got = titles.search(part.data(), static_cast<int>(n), rows, 300, more);
      CHECK(got == static_cast<int>(want.size()) && !more);
      if (got > 1) CHECK(titles.search(part.data(), static_cast<int>(n), rows, got - 1, more) == got - 1 && more);
    }
  }
  std::printf("%s: %zu articles, %d titles, %zu links\n", folder.c_str(), names.size(), entries, links.size());
}

struct Markup {
  std::string s;
  uint32_t end = 0;
  int byte(const uint32_t at) const { return at < s.size() ? static_cast<uint8_t>(s[at]) : -1; }
  uint32_t entity(uint32_t& at) const {
    const size_t q = s.find(';', at);
    if (q == std::string::npos || q > at + 9) return '&';
    const uint32_t v = html::entity(s.substr(at, q - at).c_str());
    if (v == 0) return '&';
    at = static_cast<uint32_t>(q) + 1;
    return v;
  }
};
static std::string words(const std::string& s) {
  Markup m{s, static_cast<uint32_t>(s.size())};
  static Word w;
  std::string out;
  for (Place p; nextWord(m, p, w);) {
    out += w.gap == kParagraph ? "\n\n" : w.gap == kLine ? "\n" : " ";
    for (int i = 0; i < w.pieces; ++i) {
      const Piece& q = w.piece[i];
      const std::string t(w.text + q.at, static_cast<size_t>(q.size));
      out += q.href != 0 ? "[" + t + "]" : (q.style & kBold) != 0 ? "*" + t + "*" : t;
    }
  }
  return out;
}

int main(const int argc, char** argv) {
  CHECK(words("<html><body><h1>A B</h1><p>one <b>two</b>, <a href=\"X\">three four</a>.</p></body></html>") ==
        "\n\n*A* *B*\n\none *two*, [three] [four].");
  CHECK(words("<ul><li>a</li><li>b c</li></ul>") == "\n\n\xE2\x80\xA2 a\n\xE2\x80\xA2 b c");
  CHECK(words("<table><tr><th>Key</th><td>Value</td></tr><tr><td>1</td><td>2</td></tr></table>") == "\n\n*Key* Value\n1 | 2");
  CHECK(words("<table><tr><th>A</th><th>B</th></tr></table>") == "\n\n*A* *|* *B*");
  CHECK(words("fish &amp; chips &lt;3 a\xC2\xAD" "b &unknown; x&") == " fish & chips <3 ab &unknown; x&");
  CHECK(words("") == "" && words("<p></p>") == "" && words("<p") == "");
  CHECK(isPackFolder("de", 2) && isPackFolder("zh-min-nan", 10) && !isPackFolder("shards", 6) && !isPackFolder("De", 2) && !isPackFolder("", 0));
  if (argc > 1) {
    readPack(argv[1], false);
  } else {
    readPack("apps/encyclopedia/screens/card/wikipedia", true);
    readPack("apps/encyclopedia/screens/card/wikipedia/xx", true);
  }
  std::printf("encyclopedia logic: %s (%d checks)\n", failures == 0 ? "passed" : "FAILED", checks);
  return failures == 0 ? 0 : 1;
}
