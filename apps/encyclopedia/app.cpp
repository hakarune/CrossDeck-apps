// Encyclopedia for CrossDeck: reads Wikipedia from a pack on the card, with no
// internet. After CrossRetro's Encyclopedia. GPL-3.0-or-later.
#include "json.h"
#include "kit.h"
#include "logic.h"
#include "zstd.h"

namespace {

namespace e = ency;

enum : int { kSearch = 1, kContinue, kRandom, kLanguages, kContents, kLinks, kHome, kRow = 100, kLink = 2000 };
enum : uint32_t { kTitles = 3 };  // the pool's files after the decoder's three; one more for the second index

constexpr uint32_t kMagic = 0x31434E45u;
constexpr uint32_t kUnpackedMagic = 0x32434E45u;  // in pieces of 4 KB
constexpr int kMaxPacks = 8;
constexpr int kMaxRows = 48;
constexpr int kMaxRecent = 8;
constexpr int kMaxPages = 1200;
constexpr int kMaxLinks = 48;
constexpr int kMaxHistory = 10;

struct Pack {
  char folder[16];  // "" for /wikipedia itself
  char name[32];
  char date[12];
  uint32_t built;  // tells two builds apart
  uint32_t articles;
  uint32_t dictionary;  // its size
  int titles;           // index files
};
struct Spot {
  uint32_t locator;
  uint32_t at;  // the place in the markup its page starts, 0 for the first
  char title[72];
};
struct Saved {
  uint32_t magic;
  uint32_t built;
  Spot current;
  int recents;
  Spot recent[kMaxRecent];
};
// Which block the unpacked files hold.
struct Unpacked {
  uint32_t magic;
  char folder[16];
  uint32_t built;
  uint32_t block;
  uint32_t size;
};

Pack packs[kMaxPacks];
int packCount = 0;
int pack = -1;
char framePath[64];
uint32_t frameFrom = 0;
char dictionaryPath[48];
char titlePath[2][48];
char scratchPath[180];
int scratchBase = 0;  // where the number goes in it

struct Card {
  static int readAt(const char* path, const uint32_t from, void* to, const uint32_t n) {
    return dsn_fs_read_at(path, ui::len(path), from, to, n);
  }
  static const char* piece(const int chunk) {
    int n = deck_append(scratchPath, scratchBase, sizeof scratchPath, "unpacked.");
    deck_itoa(chunk, scratchPath + n, static_cast<uint32_t>(static_cast<int>(sizeof scratchPath) - n));
    return scratchPath;
  }
  int read(uint32_t file, uint32_t page, uint8_t* to);
  bool write(const int chunk, const uint8_t* data, const int size) {
    const char* p = piece(chunk);
    return dsn_fs_write(p, ui::len(p), data, static_cast<uint32_t>(size)) == size;
  }
};
using Pages = zstd::Pool<Card, 6>;
using Decoder = zstd::Decoder<Pages, Card>;

Card card;
Pages pool;
Decoder decoder;

int Card::read(const uint32_t file, const uint32_t page, uint8_t* to) {
  constexpr uint32_t kIn = Decoder::kChunk / zstd::kPage;
  if (file == zstd::kFrame) return readAt(framePath, frameFrom + page * zstd::kPage, to, zstd::kPage);
  if (file == zstd::kDictionary) return readAt(dictionaryPath, page * zstd::kPage, to, zstd::kPage);
  if (file == zstd::kOutput) return readAt(piece(static_cast<int>(page / kIn)), page % kIn * zstd::kPage, to, zstd::kPage);
  return readAt(titlePath[file - kTitles], page * zstd::kPage, to, zstd::kPage);
}

struct Font {
  static uint8_t face(const uint8_t style) { return (style & e::kHeading) != 0 ? DSN_FONT_TITLE : DSN_FONT_BODY; }
  static uint8_t flags(const uint8_t style) { return (style & e::kBold) != 0 ? DSN_TEXT_BOLD : 0; }
  int heights[2] = {};
  int spaces[2] = {};
  int height(const uint8_t style) {
    int& h = heights[(style & e::kHeading) != 0];
    if (h == 0) h = ui::lineHeight(face(style));
    return h;
  }
  int space(const uint8_t style) {
    int& s = spaces[(style & e::kHeading) != 0];
    if (s == 0) s = ui::textWidth("n n", 3, face(style), 0) - 2 * ui::textWidth("n", 1, face(style), 0);
    return s;
  }
  int width(const char* s, const int n, const uint8_t style) {
    return ui::textWidth(s, static_cast<unsigned>(n), face(style), flags(style));
  }
};

e::Titles<Pages> titles;
e::Article<Pages> article;
e::Layout<Font> layout;
Unpacked unpacked;
Saved saved;
kit::List list;
e::Row rows[kMaxRows];
int rowCount = 0;
bool moreRows = false;
char query[80];

// The pages found so far: where each starts.
struct Start {
  uint32_t at : 24;
  uint32_t style : 8;
  uint32_t href;
};
Start starts[kMaxPages];
int startCount = 0;  // pages known; the one after the last known is starts[startCount] when !whole
int page = 0;
bool whole = false;
uint32_t openLocator = 0;

struct Link {
  uint32_t href;
  char text[48];
};
Link links[kMaxLinks];
int linkCount = 0;
Spot history[kMaxHistory];
int historyCount = 0;

// ---- Packs ---------------------------------------------------------------------

int packPath(char* out, const int cap, const char* folder, const char* file) {
  int n = deck_append(out, 0, cap, "/wikipedia/");
  if (folder[0] != '\0') {
    n = deck_append(out, n, cap, folder);
    n = deck_append(out, n, cap, "/");
  }
  return deck_append(out, n, cap, file);
}

uint32_t mix(const char* s) {
  uint32_t h = 2166136261u;
  for (; *s != '\0'; ++s) h = (h ^ static_cast<uint8_t>(*s)) * 16777619u;
  return h;
}

// The pool's room holds the text of a manifest while it is read.
char* spare() { return reinterpret_cast<char*>(pool.data); }
constexpr uint32_t kSpare = sizeof pool.data;

void month(char* out, const int cap, const char* date) {
  static const char* const kMonths[] = {"January", "February", "March",     "April",   "May",      "June",
                                        "July",    "August",   "September", "October", "November", "December"};
  const int m = ui::len(date) >= 7 ? (date[5] - '0') * 10 + date[6] - '0' : 0;
  int n = 0;
  if (m >= 1 && m <= 12) {
    n = deck_append(out, n, cap, kMonths[m - 1]);
    n = deck_append(out, n, cap, " ");
  }
  char year[5] = {};
  for (int i = 0; i < 4 && date[i] != '\0'; ++i) year[i] = date[i];
  deck_append(out, n, cap, year);
}

void addPack(const char* folder) {
  char path[64];
  const int n = packPath(path, sizeof path, folder, "manifest.json");
  char* s = spare();
  const int got = Card::readAt(path, 0, s, kSpare - 1);
  if (n <= 0 || got <= 0 || packCount == kMaxPacks) return;
  s[got] = '\0';
  // A long list of parts may be cut off: what is read here comes before it.
  if (json::number(json::get(s, "format")) != 1) return;
  Pack& p = packs[packCount];
  deck_copy(p.folder, sizeof p.folder, folder);
  char code[16];
  json::text(json::get(s, "pack"), code, sizeof code);
  if (json::text(json::get(s, "name"), p.name, sizeof p.name) == 0) {
    deck_copy(p.name, sizeof p.name, html::same(code, "en") ? "English" : code);
  }
  json::text(json::get(s, "snapshot"), p.date, sizeof p.date);
  char built[32];
  json::text(json::get(s, "built"), built, sizeof built);
  p.built = mix(built) ^ mix(code);
  p.articles = static_cast<uint32_t>(json::number(json::get(s, "articles")));
  p.dictionary = static_cast<uint32_t>(json::number(json::get(json::get(s, "dict"), "bytes")));
  p.titles = 0;
  for (const char* t = json::first(json::get(s, "titles")); t != nullptr; t = json::next(t)) ++p.titles;
  if (p.titles > 2) p.titles = 2;
  if (p.titles == 0) p.titles = 1;
  ++packCount;
}

void findPacks() {
  packCount = 0;
  addPack("");
  static char names[640];
  const int size = dsn_fs_list("/wikipedia", 10, names, sizeof names);
  const char* end = names + (size > 0 ? size : 0);
  for (const char* p = names; p < end;) {
    const char* q = p;
    while (q < end && *q != '\n') ++q;
    const int n = static_cast<int>(q - p) - 1;
    if (n > 0 && p[n] == '/' && e::isPackFolder(p, n)) {
      char folder[16];
      deck_memcpy(folder, p, static_cast<size_t>(n));
      folder[n] = '\0';
      addPack(folder);
    }
    p = q + 1;
  }
}

const char* saveName() {
  static ui::Str<24> s;
  return s.clear().add(packs[pack].folder[0] != '\0' ? packs[pack].folder : "main").add(".sav").c_str();
}
void save() { store::save(saveName(), &saved, sizeof saved); }

bool openPack(const int i) {
  pack = i;
  const Pack& p = packs[i];
  pool.open(card);
  packPath(dictionaryPath, sizeof dictionaryPath, p.folder, "dict.zst");
  titles.files = 0;
  for (int k = 0; k < p.titles; ++k) {
    packPath(titlePath[k], sizeof titlePath[k], p.folder, k == 0 ? "titles.0.idx" : "titles.1.idx");
    if (!titles.index[k].open(pool, kTitles + static_cast<uint32_t>(k))) break;
    ++titles.files;
  }
  pool.failed = false;
  if (store::load(saveName(), &saved, sizeof saved) != static_cast<int>(sizeof saved) || saved.magic != kMagic ||
      saved.built != p.built || saved.recents < 0 || saved.recents > kMaxRecent) {
    deck_memset(&saved, 0, sizeof saved);
    saved.magic = kMagic;
    saved.built = p.built;
  }
  store::save("last.sav", p.folder, sizeof p.folder);
  return titles.files > 0;
}

// ---- Articles --------------------------------------------------------------------

enum class Got : uint8_t { Good, Absent, Damaged };

// Unpacks a block onto the card, unless it is the one there already.
Got unpack(const uint32_t block) {
  if (unpacked.magic == kUnpackedMagic && unpacked.block == block && unpacked.built == packs[pack].built &&
      deck_compare(unpacked.folder, packs[pack].folder) == 0) {
    return Got::Good;
  }
  char path[64];
  packPath(path, sizeof path, packs[pack].folder, "blocks.dir");
  uint8_t r[16];
  if (Card::readAt(path, e::kDirectoryHead + block * 16, r, 16) != 16) return Got::Absent;
  const int shard = static_cast<int>(e::le(r, 2));
  char name[24] = "shards/000.blk";
  name[7] = static_cast<char>('0' + shard / 100 % 10);
  name[8] = static_cast<char>('0' + shard / 10 % 10);
  name[9] = static_cast<char>('0' + shard % 10);
  packPath(framePath, sizeof framePath, packs[pack].folder, name);
  frameFrom = e::le(r + 4, 4);
  const uint32_t size = e::le(r + 8, 4);
  if (size == 0 || Card::readAt(framePath, frameFrom + size - 1, r, 1) != 1) return Got::Absent;
  unpacked.magic = 0;
  store::save("unpacked.sav", &unpacked, sizeof unpacked);
  pool.forget(zstd::kFrame);
  pool.forget(zstd::kOutput);
  pool.failed = false;
  const int out = decoder.run(pool, card, 0, size, packs[pack].dictionary);
  if (out <= 0 || static_cast<uint32_t>(out) != e::le(r + 12, 4)) {
    pool.failed = false;
    return Got::Damaged;
  }
  unpacked.magic = kUnpackedMagic;
  deck_copy(unpacked.folder, sizeof unpacked.folder, packs[pack].folder);
  unpacked.built = packs[pack].built;
  unpacked.block = block;
  unpacked.size = static_cast<uint32_t>(out);
  store::save("unpacked.sav", &unpacked, sizeof unpacked);
  return Got::Good;
}

ui::Rect body() { return ui::Rect{kit::kMargin, kit::kBarH + 12, kit::inner(), kit::footerTop() - kit::kBarH - 20}; }
e::Box box() {
  const ui::Rect r = body();
  return e::Box{r.x, r.y, r.w, r.h};
}

struct Nothing {
  void piece(const char*, int, int, int, int, int, uint8_t, uint32_t) {}
};
struct Screen {
  void piece(const char* s, const int n, const int x, const int y, const int w, const int h, const uint8_t style, const uint32_t href) {
    dsn_text_box(static_cast<int16_t>(x), static_cast<int16_t>(y), static_cast<int16_t>(w + 12), static_cast<int16_t>(h), s,
                 static_cast<uint32_t>(n), Font::face(style), DSN_ALIGN_LEFT, 1, Font::flags(style));
    if (href == 0) return;
    ui::fill(ui::Rect{x, y + h - 3, w, 1}, DSN_COLOR_BLACK);
    int i = 0;
    while (i < linkCount && links[i].href != href) ++i;
    if (i == kMaxLinks) return;
    if (i == linkCount) {
      links[i].href = href;
      links[i].text[0] = '\0';
      ++linkCount;
    }
    if (ui::hasTouch()) kit::pick(ui::Rect{x - 4, y - 4, w + 8, h + 8}, kLink + i);
  }
};

e::Place placeOf(const int i) { return e::Place{starts[i].at, starts[i].href, static_cast<uint8_t>(starts[i].style)}; }

// Remembers where the page after `i` starts, if there is one.
void follow(const int i, const e::Place& next) {
  if (i + 1 != startCount || whole) return;
  if (next.at >= article.end || startCount == kMaxPages || next.at <= starts[i].at) {
    whole = true;
    return;
  }
  starts[startCount++] = Start{next.at, next.style, next.href};
}

// Goes to the page that holds a place in the markup.
void seek(const uint32_t at) {
  Nothing out;
  page = 0;
  for (;;) {
    while (page + 1 < startCount && starts[page + 1].at <= at) ++page;
    if (page + 1 < startCount || whole) return;
    follow(page, layout.page(article, placeOf(page), box(), out));
  }
}

void remember() {
  saved.current.locator = openLocator;
  saved.current.at = page == 0 ? 0 : starts[page].at;
  e::putTitle(saved.current.title, sizeof saved.current.title, article.title);
  int at = 0;
  while (at < saved.recents && saved.recent[at].locator != openLocator) ++at;
  if (at == saved.recents && saved.recents < kMaxRecent) ++saved.recents;
  if (at == kMaxRecent) --at;
  for (; at > 0; --at) saved.recent[at] = saved.recent[at - 1];
  saved.recent[0] = saved.current;
  save();
}

// Opens an article at a place in it. False when it could not.
bool open(const uint32_t locator, const char* title, const uint32_t at) {
  ui::Str<120> s;
  s.add("Opening ").add(title[0] != '\0' ? title : "an article").add("...");
  kit::busy("ENCYCLOPEDIA", s.c_str());
  const Got got = unpack(e::blockOf(locator));
  if (got == Got::Good && article.open(pool, zstd::kOutput, unpacked.size, e::slotOf(locator)) && !pool.failed) {
    openLocator = locator;
    starts[0] = Start{article.start, 0, 0};
    startCount = 1;
    page = 0;
    whole = false;
    if (at > 0) seek(at);
    remember();
    return true;
  }
  if (got != Got::Absent) {
    unpacked.magic = 0;
    store::save("unpacked.sav", &unpacked, sizeof unpacked);
  }
  pool.failed = false;
  kit::tell("ENCYCLOPEDIA", got == Got::Absent ? "This article is in a part of the pack that is not on the card."
                                               : "This article could not be read. The pack may be damaged, or the card full.");
  return false;
}

void drawArticle() {
  const uint32_t length = article.end - article.start;
  ui::Str<16> s;
  s.add(page + 1);
  if (whole) {
    s.add(" / ").add(startCount);
  } else {
    s.add(" (").add(static_cast<int>((starts[page].at - article.start) / (length / 100 + 1))).add("%)");
  }
  kit::begin(article.title, s.c_str());
  linkCount = 0;
  Screen out;
  // The way down first: a link never takes the place of a button.
  const kit::Choice c[] = {{"CONTENTS", kContents, false}, {"LINKS", kLinks, false}, {"HOME", kHome, false}};
  kit::footer(c, 3);
  follow(page, layout.page(article, placeOf(page), box(), out));
  kit::pages = true;
}

const char* sectionName(const int i) {
  static char name[72];
  article.section(i, name, sizeof name);
  return name;
}
void drawContents() {
  kit::begin("CONTENTS");
  list.count = article.sections;
  if (list.count == 0) {
    ui::text(ui::Rect{kit::kMargin, kit::kBarH + 20, kit::inner(), 200}, "This article has no sections.", DSN_FONT_BODY,
             DSN_ALIGN_CENTER, 3);
    return;
  }
  list.draw(kit::kBarH + 8, kit::bottom() - 4, sectionName, nullptr, kRow);
}

const char* linkName(const int i) {
  if (links[i].text[0] == '\0') article.attribute(links[i].href, links[i].text, sizeof links[i].text);
  return links[i].text;
}
void drawLinks() {
  kit::begin("LINKS ON THIS PAGE");
  list.count = linkCount;
  if (list.count == 0) {
    ui::text(ui::Rect{kit::kMargin, kit::kBarH + 20, kit::inner(), 200}, "No links on this page.", DSN_FONT_BODY, DSN_ALIGN_CENTER, 3);
    return;
  }
  list.draw(kit::kBarH + 8, kit::bottom() - 4, linkName, nullptr, kRow);
}

int choose(void (*draw)()) {
  list.top = 0;
  kit::focus = 0;
  for (;;) {
    const int a = kit::ask(draw);
    if (a == kit::kBack) return -1;
    if (list.turn(a) || a < kRow) continue;
    return a - kRow;
  }
}

bool followLink(const int i) {
  static char title[e::kTitle];
  const int n = article.attribute(links[i].href, title, sizeof title);
  uint32_t locator = 0;
  if (n == 0 || !titles.find(title, n, locator)) {
    pool.failed = false;
    ui::Str<200> s;
    kit::tell("NOT HERE", s.add("This pack has no article named ").add(title).add(".").c_str());
    return true;
  }
  if (historyCount == kMaxHistory) {
    for (int k = 1; k < kMaxHistory; ++k) history[k - 1] = history[k];
    --historyCount;
  }
  history[historyCount++] = saved.current;
  if (open(locator, title, 0)) return true;
  // Back to the article the link was in.
  const Spot back = history[--historyCount];
  return open(back.locator, back.title, back.at);
}

void read() {
  historyCount = 0;
  kit::focus = 0;
  for (;;) {
    const int a = kit::ask(drawArticle);
    if (a == kHome) return;
    if (a == kit::kBack) {
      if (historyCount == 0) return;
      const Spot back = history[--historyCount];
      if (!open(back.locator, back.title, back.at)) return;
    } else if (a == kit::kPageDown && page + 1 < startCount) {
      ++page;
      remember();
    } else if (a == kit::kPageUp && page > 0) {
      --page;
      remember();
    } else if (a == kContents) {
      const int i = choose(drawContents);
      if (i >= 0) {
        kit::busy("CONTENTS", "Finding the section...");
        seek(article.headingAt(i));
        remember();
      }
      kit::focusId = kContents;
    } else if (a == kLinks) {
      const int i = choose(drawLinks);
      kit::focusId = kLinks;
      if (i >= 0 && !followLink(i)) return;
    } else if (a >= kLink && !followLink(a - kLink)) {
      return;
    }
  }
}

// ---- Finding an article --------------------------------------------------------------

const char* rowName(const int i) { return rows[i].title; }
void drawResults() {
  kit::begin("SEARCH", "NEW", kSearch);
  list.count = rowCount;
  ui::Str<140> s;
  if (rowCount == 0) {
    s.add("No title begins with ").add(query).add(".");
  } else if (moreRows) {
    s.add("The first ").add(rowCount).add(" that begin with ").add(query);
  } else {
    s.add(rowCount).add(rowCount == 1 ? " title begins with " : " titles begin with ").add(query);
  }
  ui::text(ui::Rect{kit::kMargin, kit::kBarH + 8, kit::inner(), 40}, s.c_str(), DSN_FONT_SMALL);
  if (rowCount > 0) list.draw(kit::kBarH + 52, kit::bottom() - 4, rowName, nullptr, kRow);
}

bool ask() {
  if (!kit::type("Find an article", query, sizeof query)) return false;
  kit::busy("SEARCH", "Looking...");
  rowCount = titles.search(query, static_cast<int>(ui::len(query)), rows, kMaxRows, moreRows);
  pool.failed = false;
  list.top = 0;
  kit::focus = 0;
  return true;
}
void search() {
  if (!ask()) return;
  for (;;) {
    const int a = kit::ask(drawResults);
    if (a == kit::kBack) return;
    if (a == kSearch) {
      ask();
      continue;
    }
    if (list.turn(a) || a < kRow) continue;
    if (open(rows[a - kRow].locator, rows[a - kRow].title, 0)) read();
    kit::focusId = a;
  }
}

// Any article of the first part of the pack.
void random() {
  char path[64];
  packPath(path, sizeof path, packs[pack].folder, "blocks.dir");
  uint8_t r[16];
  if (Card::readAt(path, 0, r, 12) != 12) return;
  uint32_t blocks = e::le(r + 8, 4);
  if (blocks == 0) return;
  // The later parts may not be on the card: a few tries find one that is.
  for (int i = 0; i < 8; ++i) {
    const uint32_t block = dsn_random() % blocks;
    if (Card::readAt(path, e::kDirectoryHead + block * 16, r, 16) != 16) continue;
    const uint32_t slots = e::le(r + 2, 2);
    if (slots == 0) continue;
    if (i < 7 && e::le(r, 2) != 0) {
      char part[64];
      char name[24] = "shards/000.blk";
      const int shard = static_cast<int>(e::le(r, 2));
      name[7] = static_cast<char>('0' + shard / 100 % 10);
      name[8] = static_cast<char>('0' + shard / 10 % 10);
      name[9] = static_cast<char>('0' + shard % 10);
      packPath(part, sizeof part, packs[pack].folder, name);
      if (Card::readAt(part, e::le(r + 4, 4), r, 1) != 1) continue;
    }
    if (open(block << 12 | dsn_random() % slots, "", 0)) read();
    return;
  }
}

// ---- Home -----------------------------------------------------------------------------

const char* recentName(const int i) { return saved.recent[i].title; }

void drawHome() {
  const Pack& p = packs[pack];
  kit::begin("ENCYCLOPEDIA", packCount > 1 ? "LANGUAGE" : nullptr, packCount > 1 ? static_cast<int>(kLanguages) : static_cast<int>(kit::kNothing));
  int y = kit::kBarH + 16;
  const int half = (kit::inner() - kit::kGap) / 2;
  kit::button(ui::Rect{kit::kMargin, y, half, kit::kButtonH}, "SEARCH", kSearch, true);
  kit::button(ui::Rect{kit::kMargin + half + kit::kGap, y, half, kit::kButtonH}, "RANDOM", kRandom);
  y += kit::kButtonH + 16;
  if (saved.recents > 0) {
    ui::text(ui::Rect{kit::kMargin, y, kit::inner(), 30}, "READ LATELY", DSN_FONT_SMALL, DSN_ALIGN_LEFT);
    list.count = saved.recents;
    list.top = 0;
    const int end = kit::bottom() - 44;
    int fit = (end - y - 34) / kit::kRowH;
    if (list.count > fit) list.count = fit;
    list.draw(y + 34, end, recentName, nullptr, kRow);
  } else {
    ui::text(ui::Rect{kit::kMargin, y + 20, kit::inner(), 160}, "Search for an article by the beginning of its title.",
             DSN_FONT_BODY, DSN_ALIGN_CENTER, 4);
  }
  ui::Str<100> s;
  char when[24];
  month(when, sizeof when, p.date);
  if (packCount > 1) s.add(p.name).add(": ");
  s.add(static_cast<int>(p.articles)).add(p.articles == 1 ? " article" : " articles");
  if (when[0] != '\0') s.add(", ").add(when);
  ui::text(ui::Rect{kit::kMargin, kit::bottom() - 38, kit::inner(), 32}, s.c_str(), DSN_FONT_SMALL);
}

const char* packName(const int i) { return packs[i].name; }
void drawPacks() {
  kit::begin("LANGUAGE");
  list.count = packCount;
  list.draw(kit::kBarH + 8, kit::bottom() - 4, packName, nullptr, kRow);
}

void home() {
  kit::focus = 0;
  for (;;) {
    const int a = kit::ask(drawHome);
    if (a == kit::kBack) return;
    if (a == kSearch) search();
    if (a == kRandom) random();
    if (a == kLanguages) {
      const int i = choose(drawPacks);
      if (i >= 0) openPack(i);
    }
    if (a >= kRow && a < kRow + saved.recents) {
      const Spot s = saved.recent[a - kRow];
      if (open(s.locator, s.title, s.at)) read();
      kit::focus = 0;
      continue;
    }
    kit::focusId = a;
  }
}

void drawEmpty() {
  kit::begin("ENCYCLOPEDIA");
  ui::text(ui::Rect{kit::kMargin, kit::kBarH + 20, kit::inner(), kit::bottom() - kit::kBarH - 40},
           "No pack on the card yet. This app reads Wikipedia from a folder named wikipedia at the top of the card. You make "
           "it on a computer from a file by Kiwix: the app's page tells how.\n\nhakarune.github.io/CrossDeck-apps",
           DSN_FONT_BODY, DSN_ALIGN_CENTER, 14);
}

}  // namespace

int main() {
  const int n = dsn_fs_app_dir(scratchPath, sizeof scratchPath);
  if (n <= 0) return 1;
  scratchBase = n;
  if (scratchPath[n - 1] != '/') scratchBase = deck_append(scratchPath, n, sizeof scratchPath, "/");
  kit::busy("ENCYCLOPEDIA", "Looking at the card...");
  findPacks();
  if (packCount == 0) {
    while (kit::ask(drawEmpty) != kit::kBack) {
    }
    return 0;
  }
  if (store::load("unpacked.sav", &unpacked, sizeof unpacked) != static_cast<int>(sizeof unpacked)) unpacked.magic = 0;
  char last[16] = "";
  int chosen = 0;
  if (store::load("last.sav", last, sizeof last) == static_cast<int>(sizeof last)) {
    last[15] = '\0';
    for (int i = 0; i < packCount; ++i) {
      if (deck_compare(packs[i].folder, last) == 0) chosen = i;
    }
  }
  if (!openPack(chosen)) {
    kit::tell("ENCYCLOPEDIA", "The pack's list of titles is missing. Copy the wikipedia folder to the card again.");
    return 0;
  }
  home();
  return 0;
}
