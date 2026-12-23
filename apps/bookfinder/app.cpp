// Book Finder for CrossDeck: Project Gutenberg's free books, found by name,
// by subject or by chance, and saved to the library. GPL-3.0-or-later.
#include "bmp.h"
#include "kit.h"
#include "logic.h"

namespace bk = books;

namespace {

enum : int {
  kSearch = 1, kPopular, kSubjects, kSurprise, kNewest, kMine, kLanguage,
  kMore, kEarlier, kShuffle, kGet, kGetWords, kRead, kAuthor,
  kBook = 100, kSubject = 200, kTongue = 300, kOwned = 1000
};

constexpr char kSite[] = "https://www.gutenberg.org";
constexpr char kTitleBar[] = "BOOK FINDER";
constexpr uint32_t kMagic = 0x314B4642u;
constexpr int kPiece = 2048;
constexpr int kCoverH = 240;
constexpr int kCoverMax = 10 * 1024;
constexpr int kLogMax = 12 * 1024;
constexpr int kMaxOwned = 100;

struct Settings {
  uint32_t magic;
  int language;
};
Settings settings;

bk::Book found[bk::kPerPage];
int count = 0;
bool more = false;
bk::ListReader lister;

// The list being shown: an address on the site without its place in it.
char path[260];
char listTitle[bk::kAuthor + 8];
int start = 1;
bool canShuffle = false;
bool shuffled = false;

kit::List list;
kit::List subjectList;
kit::List tongueList;
kit::List ownedList;

int chosen = 0;
bk::DetailReader detailer;
bk::Details details;
char about[2600];
int aboutSize = 0;
kit::Pages pages;
uint8_t cover[kCoverMax];
bmp::Picture picture;  // no width for no cover

// The books this app has saved: "number<tab>path" to a line, oldest first.
char log_[kLogMax];
int logSize = 0;
struct Owned {
  const char* path;  // into log_
  const char* name;
};
Owned owned[kMaxOwned];
int ownedCount = 0;
char bookPath[260];  // where the book being looked at is; "" when it is not
char piece[kPiece];

// ---- Files -------------------------------------------------------------------

template <class To>
void readFile(const char* name, To& to) {
  char p[200];
  if (!store::path(p, sizeof p, name)) return;
  for (uint32_t at = 0;;) {
    const int n = dsn_fs_read_at(p, ui::len(p), at, piece, kPiece);
    if (n <= 0) return;
    to.feed(piece, n);
    at += static_cast<uint32_t>(n);
  }
}

int fetchTo(const char* url, const char* name) {
  char p[200];
  if (!store::path(p, sizeof p, name)) return DSN_ERR_INVALID;
  return kit::fetch(url, p);
}

bool onCard(const char* p) {
  uint8_t head[2];
  return dsn_fs_read_at(p, ui::len(p), 0, head, 2) == 2;
}

void loadLog() {
  const int n = store::load("books.txt", log_, kLogMax - 1);
  logSize = n > 0 ? n : 0;
  log_[logSize] = '\0';
}

// Sets bookPath to where book `number` was saved, if it is still there.
void findOnCard(const uint32_t number) {
  bookPath[0] = '\0';
  for (const char* p = log_; *p != '\0';) {
    const char* tab = p;
    while (*tab != '\0' && *tab != '\t' && *tab != '\n') ++tab;
    const char* end = tab;
    while (*end != '\0' && *end != '\n') ++end;
    if (*tab == '\t' && bk::number(p) == number) {
      int n = 0;
      for (const char* s = tab + 1; s < end && n + 1 < static_cast<int>(sizeof bookPath); ++s) bookPath[n++] = *s;
      bookPath[n] = '\0';
      if (!onCard(bookPath)) bookPath[0] = '\0';
    }
    p = *end != '\0' ? end + 1 : end;
  }
}

void addToLog(const uint32_t number, const char* where) {
  ui::Str<300> line;
  line.add(static_cast<int>(number)).add("\t").add(where).add("\n");
  while (logSize > 0 && logSize + line.n + 1 >= kLogMax) {
    int k = 0;
    while (k < logSize && log_[k] != '\n') ++k;
    if (k < logSize) ++k;
    logSize -= k;
    deck_memmove(log_, log_ + k, static_cast<size_t>(logSize + 1));
  }
  logSize = deck_append(log_, logSize, kLogMax, line.c_str());
  store::save("books.txt", log_, static_cast<unsigned>(logSize));
}

// ---- Lists from the site --------------------------------------------------------

// Reads the list from book `from`. Answers how many books came, or an error.
int load(const int from) {
  ui::Str<360> url;
  url.add(kSite).add(path);
  if (from > 1) {
    bool query = false;
    for (const char* s = path; *s != '\0'; ++s) query = query || *s == '?';
    url.add(query ? "&" : "?").add("start_index=").add(from);
  }
  const int got = fetchTo(url.c_str(), "list.xml");
  if (got <= 0) return got == 0 ? DSN_ERR_IO : got;
  lister.open(found);
  readFile("list.xml", lister);
  store::remove("list.xml");
  if (!lister.isFeed) {
    count = 0;
    return DSN_ERR_FORMAT;
  }
  count = lister.count;
  more = lister.more;
  start = from;
  return count;
}

void sayFailed(const int error) {
  if (error == DSN_ERR_CANCELLED) return;
  kit::tell(kTitleBar, "Project Gutenberg did not answer. It may be busy: try again in a minute.");
}

// Fills the list; at random when asked. False when there is nothing to show.
bool open(const int from, const bool random) {
  if (!kit::online(kTitleBar)) return false;
  kit::busy(listTitle, random ? "Picking some books..." : "Asking Project Gutenberg...");
  int got;
  if (random) {
    int page = static_cast<int>(dsn_random() % static_cast<uint32_t>(bk::kLastPage));
    do {
      got = load(1 + page * bk::kPerPage);
      page = bk::nearer(page);
    } while (got == 0 && page >= 0);
  } else {
    got = load(from);
  }
  list.top = 0;
  kit::focus = 0;
  if (got < 0) {
    sayFailed(got);
    return false;
  }
  if (got == 0) {
    kit::tell(listTitle, "No books were found.");
    return false;
  }
  shuffled = random;
  return true;
}

// ---- One book ------------------------------------------------------------------------

// The cover as the reader's picture maker leaves it.
void readCover() {
  picture = bmp::Picture{};
  char web[200];
  char made[200];
  if (details.cover[0] == '\0' || !store::path(web, sizeof web, "cover.jpg") || !store::path(made, sizeof made, "cover.bmp")) return;
  if (kit::fetch(details.cover, web) > 0 && dsn_image_convert(web, ui::len(web), made, ui::len(made), kCoverH) > 0) {
    const int n = dsn_fs_read(made, ui::len(made), cover, sizeof cover);
    if (!bmp::open(cover, n, picture) || picture.width > 200 || picture.height > kCoverH) picture = bmp::Picture{};
  }
  store::remove("cover.jpg");
  store::remove("cover.bmp");
}

void addSize(ui::Str<120>& s, const uint32_t bytes) {
  if (bytes < 1024 * 1024) {
    s.add(static_cast<int>((bytes + 1023) / 1024)).add(" KB");
  } else {
    s.add(static_cast<int>(bytes >> 20)).add(".").add(static_cast<int>((bytes & 0xFFFFF) * 10 >> 20)).add(" MB");
  }
}

void part(const char* name, const char* s) {
  if (s[0] == '\0') return;
  if (aboutSize > 0) aboutSize = deck_append(about, aboutSize, sizeof about, "\n\n");
  aboutSize = deck_append(about, aboutSize, sizeof about, name);
  aboutSize = deck_append(about, aboutSize, sizeof about, s);
}

bool loadBook(const uint32_t number) {
  if (!kit::online(kTitleBar)) return false;
  kit::busy(kTitleBar, "Reading about the book...");
  ui::Str<80> url;
  url.add(kSite).add("/ebooks/").add(static_cast<int>(number)).add(".opds");
  const int got = fetchTo(url.c_str(), "book.xml");
  if (got <= 0) {
    sayFailed(got);
    return false;
  }
  detailer.open(&details);
  readFile("book.xml", detailer);
  store::remove("book.xml");
  if (details.title[0] == '\0') {
    sayFailed(DSN_ERR_IO);
    return false;
  }
  readCover();
  aboutSize = 0;
  about[0] = '\0';
  part("", details.summary);
  part("Subjects: ", details.subjects);
  part("Written by ", details.author);
  part("Language: ", details.language);
  part("", details.level);
  if (aboutSize == 0) part("", "The site says nothing about this book.");
  pages.open();
  findOnCard(number);
  return true;
}

bool hasPictures() { return details.pictures.url[0] != '\0'; }
// The plain edition is worth offering when it saves a third of a megabyte.
bool offerWords() {
  return details.words.url[0] != '\0' && (!hasPictures() || details.pictures.size > details.words.size + 350u * 1024);
}

void drawBook() {
  const bk::Book& b = found[chosen];
  kit::begin(kTitleBar);
  const int top = kit::kBarH + 14;
  const int foot = kit::footerTop();
  int x = kit::kMargin;
  if (picture.width > 0) {
    const int across = picture.stride * 8;
    ui::picture(ui::Rect{x + 2, top + 2, across, picture.height}, cover + picture.from, across, picture.height);
    ui::frame(ui::Rect{x, top, picture.width + 4, picture.height + 4}, DSN_COLOR_BLACK, 2);
    x += picture.width + 22;
  }
  const int w = ui::width() - x - kit::kMargin;
  const int head = picture.width > 0 ? picture.height + 4 : 180;
  ui::text(ui::Rect{x, top, w, head - 80}, b.title, DSN_FONT_BODY, DSN_ALIGN_LEFT, 5, DSN_TEXT_BOLD);
  ui::text(ui::Rect{x, top + head - 78, w, 50}, b.author, DSN_FONT_SMALL, DSN_ALIGN_LEFT, 2);
  ui::Str<120> s;
  if (bookPath[0] != '\0') {
    s.add("On the card");
  } else if (hasPictures() || details.words.url[0] != '\0') {
    addSize(s, hasPictures() ? details.pictures.size : details.words.size);
    if (hasPictures() && offerWords()) {
      s.add(", or ");
      addSize(s, details.words.size);
    }
  } else {
    s.add("No EPUB: it may be a recording");
  }
  ui::text(ui::Rect{x, top + head - 26, w, 26}, s.c_str(), DSN_FONT_SMALL, DSN_ALIGN_LEFT);
  const int y = top + head + 14;
  pages.draw(about, aboutSize, ui::Rect{kit::kMargin, y, kit::inner(), foot - y - 34}, DSN_FONT_SMALL);
  if (pages.at > 0 || pages.next < aboutSize) {
    ui::Str<40> p;
    p.add("Page ").add(pages.at + 1);
    if (pages.next >= aboutSize) p.add(", the last");
    ui::text(ui::Rect{kit::kMargin, foot - 32, kit::inner(), 26}, p.c_str(), DSN_FONT_SMALL);
  }
  kit::Choice c[3];
  int n = 0;
  if (bookPath[0] != '\0') {
    c[n++] = kit::Choice{"READ", kRead, true};
  } else {
    if (hasPictures()) c[n++] = kit::Choice{"DOWNLOAD", kGet, true};
    if (offerWords()) c[n++] = kit::Choice{hasPictures() ? "WORDS ONLY" : "DOWNLOAD", kGetWords, !hasPictures()};
  }
  if (details.authorNumber != 0) c[n++] = kit::Choice{"BY AUTHOR", kAuthor, false};
  if (n > 0) kit::footer(c, n);
}

void download(const bk::Edition& e) {
  const bk::Book& b = found[chosen];
  char name[170];
  bk::fileName(b.title, b.author, name, sizeof name);
  // The list of the card's top level is only looked through for a folder, so
  // what does not fit does not matter much.
  static char listing[8192];
  int n = dsn_fs_list("/", 1, listing, sizeof listing - 1);
  listing[n > 0 ? n : 0] = '\0';
  char folder[24];
  bk::bookFolder(listing, folder, sizeof folder);
  char to[260];
  n = deck_append(to, 0, sizeof to, folder);
  n = deck_append(to, n, sizeof to, name);
  if (onCard(to)) {
    // Another edition has the name: this one gets its number too.
    ui::Str<24> tail;
    tail.add(" (").add(static_cast<int>(b.number)).add(").epub");
    deck_append(to, n - 5, sizeof to, tail.c_str());
  }
  if (!kit::online(kTitleBar)) return;
  ui::Str<400> s;
  s.add("Downloading ").add(b.title);
  ui::Str<120> size;
  addSize(size, e.size);
  s.add(", ").add(size.c_str()).add("...");
  kit::busy(kTitleBar, s.c_str());
  const int got = kit::fetch(e.url, to);
  if (got == DSN_ERR_CANCELLED) return;
  uint8_t head[2] = {0, 0};
  if (got > 0) dsn_fs_read_at(to, ui::len(to), 0, head, 2);
  if (got <= 0 || head[0] != 'P' || head[1] != 'K') {
    if (got > 0) dsn_fs_delete(to, ui::len(to));
    kit::tell(kTitleBar, "The book did not arrive. The site may be busy, or the card full. Try again in a minute.");
    return;
  }
  addToLog(b.number, to);
  deck_copy(bookPath, sizeof bookPath, to);
  s.clear().add("It is in your library, as ").add(to + 1).add(".");
  if (kit::tell("SAVED", s.c_str(), "READ IT", "BACK") == 0) dsn_open_book(bookPath, ui::len(bookPath));
}

// False when the author's books took the list's place.
bool showBook() {
  if (!loadBook(found[chosen].number)) return true;
  kit::focus = 0;
  kit::finish = true;
  for (;;) {
    const int a = kit::ask(drawBook);
    if (a == kit::kBack) return true;
    if (pages.turn(a, aboutSize)) continue;
    if (a == kGet) download(details.pictures);
    if (a == kGetWords) download(details.words);
    if (a == kRead && dsn_open_book(bookPath, ui::len(bookPath)) < 0) {
      kit::tell(kTitleBar, "The book could not be opened from here. It is in your library.");
    }
    if (a == kAuthor) {
      ui::Str<sizeof path> p;
      p.add("/ebooks/author/").add(static_cast<int>(details.authorNumber)).add(".opds");
      deck_copy(path, sizeof path, p.c_str());
      deck_copy(listTitle, sizeof listTitle, found[chosen].author);
      canShuffle = false;
      return false;
    }
  }
}

// ---- The list ----------------------------------------------------------------------------

void drawList() {
  kit::begin(listTitle);
  kit::Choice c[2];
  int n = 0;
  if (shuffled) {
    c[n++] = kit::Choice{"SHUFFLE", kShuffle, true};
  } else {
    if (more) c[n++] = kit::Choice{"NEXT 25", kMore, true};
    if (canShuffle) c[n++] = kit::Choice{"SHUFFLE", kShuffle, false};
    if (start > 1 && n < 2) c[n++] = kit::Choice{"FIRST 25", kEarlier, false};
  }
  const int top = kit::kBarH + 6;
  const int foot = n > 0 ? kit::footerTop() - 8 : kit::bottom() - 4;
  const int h = 90;
  list.count = count;
  list.rows = (foot - top - 30) / h;
  if (count * h <= foot - top) list.rows = (foot - top) / h;
  if (list.top >= count) list.top = 0;
  for (int i = 0; i < list.rows && list.top + i < count; ++i) {
    const bk::Book& b = found[list.top + i];
    const ui::Rect r{kit::kMargin, top + i * h, kit::inner(), h};
    ui::text(ui::Rect{r.x + 4, r.y + 2, r.w - 8, 58}, b.title, DSN_FONT_BODY, DSN_ALIGN_LEFT, 2);
    ui::text(ui::Rect{r.x + 4, r.y + 56, r.w - 8, 26}, b.author, DSN_FONT_SMALL, DSN_ALIGN_LEFT);
    ui::fill(ui::Rect{r.x, r.y + h - 1, r.w, 1}, DSN_COLOR_BLACK);
    kit::pick(ui::Rect{r.x - 6, r.y, r.w + 12, r.h}, kBook + list.top + i);
  }
  if (count > list.rows) {
    kit::pages = true;
    ui::Str<48> s;
    s.add("Books ").add(start + list.top).add(" to ").add(start + (list.top + list.rows < count ? list.top + list.rows : count) - 1);
    ui::text(ui::Rect{kit::kMargin, foot - 28, kit::inner(), 26}, s.c_str(), DSN_FONT_SMALL);
  }
  if (n > 0) kit::footer(c, n);
}

void showList(const bool random) {
  if (!open(1, random)) return;
  for (;;) {
    const int a = kit::ask(drawList);
    if (a == kit::kBack) return;
    if (list.turn(a)) continue;
    // The books of a list that did not come are gone from the screen's memory
    // only when another came, so going on is always safe.
    if (a == kMore) open(start + bk::kPerPage, false);
    if (a == kEarlier) open(1, false);
    if (a == kShuffle) open(1, true);
    if (a >= kBook && a < kSubject) {
      chosen = a - kBook;
      if (showBook()) {
        kit::focusId = a;
      } else if (!open(1, false)) {
        return;
      }
    }
    if (count == 0) return;
  }
}

void showSearchOrder(const char* title, const char* order, const bool random) {
  ui::Str<sizeof path> p;
  p.add("/ebooks/search.opds/?query=l.").add(bk::kLanguages[settings.language].code).add("&sort_order=").add(order);
  deck_copy(path, sizeof path, p.c_str());
  deck_copy(listTitle, sizeof listTitle, title);
  canShuffle = random;
  showList(random);
}

void search() {
  char typed[100];
  if (!kit::type("A title, an author, or both", typed, sizeof typed)) return;
  int n = deck_append(path, 0, sizeof path, "/ebooks/search.opds/?query=");
  kit::addEscaped(path, n, sizeof path, typed);
  deck_copy(listTitle, sizeof listTitle, typed);
  canShuffle = false;
  showList(false);
}

// ---- Menus ---------------------------------------------------------------------------------

void drawSubjects() {
  kit::begin("SUBJECTS");
  subjectList.count = bk::kSubjectCount;
  subjectList.draw(kit::kBarH + 8, kit::bottom() - 4, [](const int i) { return bk::kSubjects[i].name; }, nullptr, kSubject);
}
void subjects() {
  kit::focus = 0;
  for (;;) {
    const int a = kit::ask(drawSubjects);
    if (a == kit::kBack) return;
    if (subjectList.turn(a) || a < kSubject) continue;
    const bk::Subject& s = bk::kSubjects[a - kSubject];
    ui::Str<sizeof path> p;
    p.add("/ebooks/bookshelf/").add(s.shelf).add(".opds");
    deck_copy(path, sizeof path, p.c_str());
    deck_copy(listTitle, sizeof listTitle, s.name);
    canShuffle = true;
    showList(false);
    kit::focusId = a;
  }
}

void drawTongues() {
  kit::begin("LANGUAGE");
  tongueList.count = bk::kLanguageCount;
  tongueList.draw(kit::kBarH + 8, kit::bottom() - 4, [](const int i) { return bk::kLanguages[i].name; },
                  [](const int i) { return i == settings.language ? "CHOSEN" : ""; }, kTongue);
}
void chooseLanguage() {
  kit::focus = 0;
  for (;;) {
    const int a = kit::ask(drawTongues);
    if (a == kit::kBack) return;
    if (tongueList.turn(a) || a < kTongue) continue;
    settings.language = a - kTongue;
    store::save("settings.dat", &settings, sizeof settings);
    return;
  }
}

void drawOwned() {
  kit::begin("DOWNLOADED");
  ownedList.count = ownedCount;
  if (ownedCount == 0) {
    ui::text(ui::Rect{kit::kMargin, kit::kBarH + 10, kit::inner(), 300},
             "Nothing yet. The books you download with this app are listed here.", DSN_FONT_BODY, DSN_ALIGN_CENTER, 5);
    return;
  }
  ownedList.draw(kit::kBarH + 8, kit::bottom() - 4, [](const int i) { return owned[i].name; }, nullptr, kOwned, 90);
}
void showOwned() {
  // The lines are cut up where they lie; loadLog() puts them back.
  ownedCount = 0;
  const char* paths[kMaxOwned];
  int n = 0;
  for (char* p = log_; *p != '\0';) {
    char* tab = p;
    while (*tab != '\0' && *tab != '\t' && *tab != '\n') ++tab;
    char* end = tab;
    while (*end != '\0' && *end != '\n') ++end;
    char* next = *end != '\0' ? end + 1 : end;
    *end = '\0';
    if (*tab == '\t' && onCard(tab + 1)) {
      if (n == kMaxOwned) {
        for (int i = 1; i < n; ++i) paths[i - 1] = paths[i];
        --n;
      }
      paths[n++] = tab + 1;
    }
    p = next;
  }
  // Newest first, by file name without its ending.
  for (int i = n - 1; i >= 0; --i) {
    char* s = const_cast<char*>(paths[i]);
    char* name = s;
    for (char* q = s; *q != '\0'; ++q) {
      if (*q == '/') name = q + 1;
    }
    owned[ownedCount++] = Owned{s, name};
  }
  kit::focus = 0;
  for (;;) {
    const int a = kit::ask(drawOwned);
    if (a == kit::kBack) break;
    if (ownedList.turn(a) || a < kOwned) continue;
    const char* s = owned[a - kOwned].path;
    if (dsn_open_book(s, ui::len(s)) < 0) kit::tell(kTitleBar, "The book could not be opened from here. It is in your library.");
  }
  loadLog();
}

void drawMenu() {
  kit::begin(kTitleBar);
  struct Item {
    const char* name;
    const char* what;
    int id;
  };
  static const Item kItems[] = {
      {"Search", "By title or author", kSearch},
      {"Most read", "The books people download most", kPopular},
      {"Subjects", "Fifty shelves, from adventure to physics", kSubjects},
      {"Surprise me", "Twenty-five books by chance", kSurprise},
      {"Newest", "The latest arrivals", kNewest},
      {"Downloaded", "The books you got here", kMine},
  };
  const int h = 84;
  int y = kit::kBarH + 8;
  for (const Item& i : kItems) {
    ui::text(ui::Rect{kit::kMargin + 8, y + 6, kit::inner() - 16, 42}, i.name, DSN_FONT_BODY, DSN_ALIGN_LEFT, 1, DSN_TEXT_BOLD);
    ui::text(ui::Rect{kit::kMargin + 8, y + 48, kit::inner() - 16, 26}, i.what, DSN_FONT_SMALL, DSN_ALIGN_LEFT);
    ui::fill(ui::Rect{kit::kMargin, y + h - 1, kit::inner(), 1}, DSN_COLOR_BLACK);
    kit::pick(ui::Rect{kit::kMargin, y, kit::inner(), h}, i.id);
    y += h;
  }
  kit::row(ui::Rect{kit::kMargin, y, kit::inner(), kit::kRowH}, "Books in", bk::kLanguages[settings.language].name, kLanguage);
  ui::text(ui::Rect{kit::kMargin, y + kit::kRowH + 6, kit::inner(), 28}, "Free books from Project Gutenberg", DSN_FONT_SMALL);
}

}  // namespace

int main() {
  if (store::load("settings.dat", &settings, sizeof settings) != static_cast<int>(sizeof settings) || settings.magic != kMagic ||
      settings.language < 0 || settings.language >= bk::kLanguageCount) {
    settings.magic = kMagic;
    settings.language = 0;
    char code[16] = {};
    if (dsn_locale(code, sizeof code - 1) >= 2) {
      for (int i = 0; i < bk::kLanguageCount; ++i) {
        if (bk::kLanguages[i].code[0] == code[0] && bk::kLanguages[i].code[1] == code[1]) settings.language = i;
      }
    }
  }
  loadLog();
  for (;;) {
    const int a = kit::ask(drawMenu);
    if (a == kit::kBack) return 0;
    if (a == kSearch) search();
    if (a == kPopular) showSearchOrder("MOST READ", "downloads", false);
    if (a == kSubjects) subjects();
    if (a == kSurprise) showSearchOrder("SURPRISE ME", "downloads", true);
    if (a == kNewest) showSearchOrder("NEWEST", "release_date", false);
    if (a == kMine) showOwned();
    if (a == kLanguage) chooseLanguage();
    kit::focusId = a;
  }
}
