// Bible for CrossDeck: reads SWORD Bible modules from the card. After
// CrossRetro's Bible. GPL-3.0-or-later.
#include "kit.h"
#include "logic.h"

namespace {

namespace b = bible;

enum : int { kGoTo = 1, kBibles, kTab, kBook = 100, kNumber = 200 };

constexpr uint32_t kMagic = 0x31424942u;
constexpr int kMaxModules = 20;

struct Module {
  b::Conf conf;
  uint8_t root;
};
struct Saved {
  uint32_t magic;
  char module[32];
  b::Place place;
};

struct Card {
  int read(const char* path, const uint32_t from, void* to, const uint32_t size) {
    return dsn_fs_read_at(path, ui::len(path), from, to, size);
  }
};

const char* const kRoots[] = {"/Bible/", "/sword/"};
Module modules[kMaxModules];
int moduleCount = 0;
b::ConfReader reader;
b::Loader<Card> loader;
b::Chapter chapter;
Card card;
kit::List list;
kit::Pages pages;
Saved saved = {kMagic, "", {}};
int current = -1;  // the open module
char note[120];  // said above the chapter
int tab = 0;
int gridPage = 0;
b::Place browse;

const b::Canon& canon() { return *modules[current].conf.canon; }
void save() { store::save("bible.sav", &saved, sizeof saved); }

// ---- The library -------------------------------------------------------------

void scan() {
  moduleCount = 0;
  for (int root = 0; root < 2; ++root) {
    char dir[24];
    int n = deck_append(dir, 0, sizeof dir, kRoots[root]);
    n = deck_append(dir, n, sizeof dir, "mods.d");
    // The chapter's room holds the list of names for now.
    char* names = chapter.text;
    const int size = dsn_fs_list(dir, static_cast<uint32_t>(n), names, sizeof chapter.text);
    const char* end = names + (size > 0 ? size : 0);
    for (const char* p = names; p < end && moduleCount < kMaxModules;) {
      const char* e = p;
      while (e < end && *e != '\n') ++e;
      const int len = static_cast<int>(e - p);
      if (len > 5 && p[0] != '.' && e[-5] == '.' && b::low(e[-4]) == 'c' && b::low(e[-3]) == 'o' && b::low(e[-2]) == 'n' &&
          b::low(e[-1]) == 'f' && len < 120) {
        char path[160];
        int at = deck_append(path, 0, sizeof path, dir);
        path[at++] = '/';
        deck_memcpy(path + at, p, static_cast<size_t>(len));
        path[at + len] = '\0';
        reader.open();
        static char piece[1024];
        for (uint32_t from = 0; from < 64 * 1024;) {
          const int got = card.read(path, from, piece, sizeof piece);
          for (int i = 0; i < got; ++i) reader.put(piece[i]);
          if (got < static_cast<int>(sizeof piece)) break;
          from += static_cast<uint32_t>(got);
        }
        bool wanted = reader.close() && reader.conf.driver != b::Driver::None;
        for (int i = 0; i < moduleCount; ++i) wanted = wanted && !b::same(modules[i].conf.name, reader.conf.name);
        if (wanted) {
          int k = moduleCount++;
          while (k > 0 && deck_compare(modules[k - 1].conf.name, reader.conf.name) > 0) {
            modules[k] = modules[k - 1];
            --k;
          }
          modules[k].conf = reader.conf;
          modules[k].root = static_cast<uint8_t>(root);
        }
      }
      p = e + 1;
    }
  }
}

const char* moduleName(const int i) { return modules[i].conf.about; }
const char* moduleValue(const int i) { return b::problem(modules[i].conf) != nullptr ? (modules[i].conf.locked ? "Locked" : "No") : modules[i].conf.name; }

void drawLibrary() {
  kit::begin("BIBLE");
  if (moduleCount == 0) {
    ui::text(ui::Rect{kit::kMargin, kit::kBarH + 20, kit::inner(), kit::bottom() - kit::kBarH - 40},
             "No Bibles on the card yet. This app reads the ones made for SWORD, which AndBible and other apps also use. "
             "Make a folder named Bible on the card and copy the library's two folders, mods.d and modules, into it.",
             DSN_FONT_BODY, DSN_ALIGN_CENTER, 12);
    return;
  }
  list.count = moduleCount;
  list.draw(kit::kBarH + 8, kit::bottom() - 4, moduleName, moduleValue, kBook, 76);
}

// ---- Reading -----------------------------------------------------------------

const char* title(const b::Place& p) {
  static ui::Str<48> s;
  return s.clear().add(b::kBooks[p.book].name).add(" ").add(p.chapter).c_str();
}

ui::Rect body() {
  return ui::Rect{kit::kMargin, kit::kBarH + 14, kit::inner(), kit::footerTop() - kit::kBarH - 24};
}

b::Result fetch(const int m, const b::Place& at) {
  char folder[180];
  int n = deck_append(folder, 0, sizeof folder, kRoots[modules[m].root]);
  deck_append(folder, n, sizeof folder, modules[m].conf.path);
  return loader.load(card, modules[m].conf, folder, at.book, at.chapter, chapter);
}

// Opens a chapter at a verse, or at its last page. False when it could not.
bool open(const int m, const b::Place& wanted, const bool last) {
  if (const char* why = b::problem(modules[m].conf)) {
    kit::tell(modules[m].conf.name, why);
    return false;
  }
  b::Place at = wanted;
  const b::Canon& c = *modules[m].conf.canon;
  const bool moved = !b::nearest(c, at);
  kit::busy(modules[m].conf.name, "Opening the chapter...");
  b::Result r = fetch(m, at);
  if (r == b::Result::Missing && current < 0) {
    // Some have one testament only: start at the other's beginning.
    const int other = b::testamentOf(c, at.book) == 0 ? c.oldTestament : 0;
    if (other < b::bookCount(c)) {
      at = b::Place{c.books[other].book, 1, 1};
      r = fetch(m, at);
    }
  }
  if (r != b::Result::Good) {
    kit::tell(modules[m].conf.name,
              r == b::Result::Missing ? "This part of the Bible is not on the card. If it should be, copy the module's folder again."
                                      : "This chapter could not be read. The module may be damaged.");
    // What was open is gone from memory: read it again.
    if (current >= 0) return fetch(current, saved.place) == b::Result::Good;
    return false;
  }
  note[0] = '\0';
  if (moved) {
    ui::Str<120> s;
    s.add(modules[m].conf.name).add(" has no ").add(b::kBooks[wanted.book].name);
    if (b::hasBook(c, wanted.book)) s.add(" ").add(wanted.chapter).add(":").add(wanted.verse);
    deck_copy(note, sizeof note, s.add(".").c_str());
  } else if (chapter.verses == 0) {
    deck_copy(note, sizeof note, "This Bible does not have this chapter.");
  } else if (chapter.full) {
    deck_copy(note, sizeof note, "This chapter is too long to show to its end.");
  }
  current = m;
  saved.place = at;
  deck_copy(saved.module, sizeof saved.module, modules[m].conf.name);
  // Page by page to the one with the verse, so that the way back is right.
  pages.open();
  const int target = last ? chapter.size : chapter.placeOf(at.verse);
  while (pages.at + 1 < kit::Pages::kMax) {
    const int next = kit::page(chapter.text, chapter.size, pages.start[pages.at], body(), DSN_FONT_BODY, false);
    if (next >= chapter.size || next > target || next <= pages.start[pages.at]) break;
    pages.start[++pages.at] = next;
  }
  save();
  return true;
}

void drawReader() {
  kit::begin(title(saved.place), modules[current].conf.name);
  pages.draw(chapter.text, chapter.size, body(), DSN_FONT_BODY);
  const kit::Choice c[] = {{"GO TO", kGoTo, false}, {"BIBLES", kBibles, false}};
  kit::footer(c, 2);
}

// ---- Going to a place ----------------------------------------------------------

int tabOf(const int book) { return book >= b::kStandardBooks ? 2 : book < b::kStandardOldTestament ? 0 : 1; }
int booksOn(const int t) {
  int n = 0;
  for (int i = 0; i < b::bookCount(canon()); ++i) n += tabOf(canon().books[i].book) == t;
  return n;
}

void tile(const ui::Rect& r, const char* label, const int id, const bool here) {
  if (here) {
    kit::button(r, label, id, true, DSN_FONT_SMALL);
    return;
  }
  ui::frame(r, DSN_COLOR_BLACK, 1, 8);
  ui::text(ui::Rect{r.x + 2, r.y + 4, r.w - 4, r.h - 8}, label, DSN_FONT_SMALL);
  kit::pick(r, id);
}

void drawBooks() {
  kit::begin("GO TO");
  static const char* const kNames[] = {"OLD", "NEW", "MORE"};
  int shown[3];
  int n = 0;
  for (int t = 0; t < 3; ++t) {
    if (booksOn(t) > 0) shown[n++] = t;
  }
  int y = kit::kBarH + 12;
  const int w = (kit::inner() - (n - 1) * 8) / n;
  for (int i = 0; i < n; ++i) {
    kit::button(ui::Rect{kit::kMargin + i * (w + 8), y, w, 52}, kNames[shown[i]], kTab + shown[i], shown[i] == tab,
                DSN_FONT_SMALL);
  }
  y += 64;
  const int count = booksOn(tab);
  const int cols = 4;
  const int rows = (count + cols - 1) / cols;
  int h = (kit::bottom() - 8 - y) / (rows > 0 ? rows : 1) - 8;
  if (h > 60) h = 60;
  const int tw = (kit::inner() - (cols - 1) * 8) / cols;
  int i = 0;
  for (int k = 0; k < b::bookCount(canon()); ++k) {
    const int book = canon().books[k].book;
    if (tabOf(book) != tab) continue;
    tile(ui::Rect{kit::kMargin + i % cols * (tw + 8), y + i / cols * (h + 8), tw, h}, b::kBooks[book].label, kBook + book,
         book == saved.place.book);
    ++i;
  }
}

bool verses = false;  // the grid shows verses, not chapters
constexpr int kAcross = 6;
constexpr int kDown = 9;

int gridCount() {
  return verses ? b::versesIn(canon(), browse.book, browse.chapter) : b::chaptersIn(canon(), browse.book);
}
void drawNumbers() {
  kit::begin(verses ? title(browse) : b::kBooks[browse.book].name, verses ? "Verse" : "Chapter");
  const int count = gridCount();
  const int y = kit::kBarH + 14;
  const int w = (kit::inner() - (kAcross - 1) * 8) / kAcross;
  const int h = (kit::bottom() - 36 - y) / kDown - 8;
  const bool here = browse.book == saved.place.book && (!verses || browse.chapter == saved.place.chapter);
  for (int i = 0; i < kAcross * kDown; ++i) {
    const int v = gridPage * kAcross * kDown + i + 1;
    if (v > count) break;
    ui::Str<8> s;
    tile(ui::Rect{kit::kMargin + i % kAcross * (w + 8), y + i / kAcross * (h + 8), w, h}, s.add(v).c_str(), kNumber + v,
         here && v == (verses ? saved.place.verse : saved.place.chapter));
  }
  const int all = (count + kAcross * kDown - 1) / (kAcross * kDown);
  if (all > 1) {
    kit::pages = true;
    ui::Str<16> s;
    s.add(gridPage + 1).add(" / ").add(all);
    ui::text(ui::Rect{kit::kMargin, kit::bottom() - 32, kit::inner(), 28}, s.c_str(), DSN_FONT_SMALL);
  }
}

// Answers the number picked, or 0.
int number(const int now) {
  const int per = kAcross * kDown;
  gridPage = now > 0 ? (now - 1) / per : 0;
  kit::focus = 0;
  kit::focusId = kNumber + now;
  for (;;) {
    const int a = kit::ask(drawNumbers);
    const int all = (gridCount() + per - 1) / per;
    if (a == kit::kBack) return 0;
    if (a == kit::kPageDown) gridPage = (gridPage + 1) % all;
    if (a == kit::kPageUp) gridPage = (gridPage + all - 1) % all;
    if (a > kNumber) return a - kNumber;
  }
}

// Book, chapter, verse. False when it was left.
bool goTo() {
  tab = tabOf(saved.place.book);
  kit::focusId = kBook + saved.place.book;
  for (;;) {
    const int a = kit::ask(drawBooks);
    if (a == kit::kBack) return false;
    if (a >= kTab && a < kTab + 3) {
      tab = a - kTab;
      continue;
    }
    if (a < kBook) continue;
    browse = b::Place{static_cast<uint8_t>(a - kBook), 0, 0};
    const bool same = browse.book == saved.place.book;
    const bool single = b::chaptersIn(canon(), browse.book) == 1;
    int c = same ? saved.place.chapter : 1;
    for (;;) {
      verses = false;
      if (!single) c = number(c);
      if (c == 0) break;
      browse.chapter = static_cast<uint8_t>(single ? 1 : c);
      verses = true;
      const int v = number(same && c == saved.place.chapter ? saved.place.verse : 1);
      if (v > 0) {
        browse.verse = static_cast<uint8_t>(v);
        return open(current, browse, false);
      }
      if (single) break;
    }
    kit::focusId = a;
  }
}

// Reads until the reader leaves for the list.
void read() {
  kit::focus = 0;
  for (;;) {
    if (note[0] != '\0') {
      kit::tell(title(saved.place), note);
      note[0] = '\0';
    }
    const int a = kit::ask(drawReader);
    if (a == kit::kBack || a == kBibles) return;
    if (a == kGoTo) {
      goTo();
      kit::focusId = kGoTo;
      continue;
    }
    if (pages.turn(a, chapter.size)) {
      // The first verse that starts on this page, so that coming back finds
      // the same page; in a very long verse, that one.
      const int from = pages.start[pages.at];
      const int next = kit::page(chapter.text, chapter.size, from, body(), DSN_FONT_BODY, false);
      int v = chapter.verseAt(from);
      if (chapter.placeOf(v) < from && v < b::kMaxVerses && chapter.start[v + 1] >= from && chapter.start[v + 1] < next) ++v;
      saved.place.verse = static_cast<uint8_t>(v);
      save();
      continue;
    }
    b::Place to = saved.place;
    if (a == kit::kPageDown && b::nextChapter(canon(), to) && !open(current, to, false)) return;
    if (a == kit::kPageUp && b::previousChapter(canon(), to) && !open(current, to, true)) return;
  }
}

}  // namespace

int main() {
  Saved had;
  if (store::load("bible.sav", &had, sizeof had) == static_cast<int>(sizeof had) && had.magic == kMagic &&
      had.place.book < b::kCatalogBooks) {
    had.module[sizeof had.module - 1] = '\0';
    saved = had;
  }
  kit::busy("BIBLE", "Looking for Bibles...");
  scan();
  // Straight back to the place last read.
  for (int i = 0; i < moduleCount; ++i) {
    if (b::same(modules[i].conf.name, saved.module) && open(i, saved.place, false)) {
      read();
      kit::focusId = kBook + i;
      break;
    }
  }
  for (;;) {
    const int a = kit::ask(drawLibrary);
    if (a == kit::kBack) return 0;
    if (list.turn(a) || a < kBook) continue;
    if (open(a - kBook, saved.place, false)) read();
    kit::focusId = a;
  }
}
