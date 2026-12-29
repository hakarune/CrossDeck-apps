// Book Finder for CrossDeck: free books from Project Gutenberg, Standard Ebooks,
// Faded Page, Roy Glashan's Library and Wikisource, found by name, by subject or
// by chance, and saved to the library. GPL-3.0-or-later.
#include "bmp.h"
#include "kit.h"
#include "logic.h"

namespace bk = books;

namespace {

enum : int {
  kSearch = 1, kPopular, kSubjects, kSurprise, kNewest, kEasy, kShort, kMine, kLanguage,
  kMore, kEarlier, kShuffle, kGet, kGetWords, kRead, kAuthor,
  kBook = 100, kPlace = 150, kSubject = 200, kTongue = 300, kOwned = 1000
};

constexpr char kSite[] = "https://www.gutenberg.org";
constexpr char kTitleBar[] = "BOOK FINDER";
constexpr uint32_t kMagic = 0x314B4642u;
constexpr int kPiece = 2048;
constexpr int kCoverH = 240;
constexpr int kCoverMax = 10 * 1024;
constexpr int kLogMax = 10 * 1024;
constexpr int kMaxOwned = 100;

struct Settings {
  uint32_t magic;
  int language;
};
Settings settings;

bk::Book found[bk::kPerPage];
int count = 0;
bool more = false;
// Reads what a site sent: a list of books, or the page of one.
union Lister {
  bk::ListReader xml;
  bk::JsonLister json;
  bk::StandardLister standard;
  bk::DetailReader book;
  bk::PageReader page;
  Lister() {}
} lister;

struct Place {
  const char* name;
  const char* what;
};
constexpr Place kPlaces[bk::kSites] = {
    {"Project Gutenberg", "75,000 books, corrected by people"},
    {"Standard Ebooks", "The classics, carefully made"},
    {"Faded Page", "Later books too, free in Canada"},
    {"Roy Glashan's Library", "Adventure, mystery, old science fiction"},
    {"Wikisource", "Books and stories typed in by volunteers"},
};
bk::Site site = bk::Gutenberg;
char words[100];  // what is looked for
bk::Finder finder;
bool haveFound = false;  // it holds what is in the list for these words
bool newest = false;     // it is for the latest books, not for words

// The list being shown: an address on the site without its place in it.
char path[400];
char listTitle[bk::kAuthor + 8];
int start = 1;
bool canShuffle = false;
bool shuffled = false;

kit::List list;
kit::List subjectList;
kit::List tongueList;
kit::List ownedList;

int chosen = 0;
bk::Details details;
char about[2600];
int aboutSize = 0;
kit::Pages pages;
// Room for one thing at a time: the cover of the book being shown, the list of
// books saved, or a piece of one of the app's own lists.
union Room {
  uint8_t cover[kCoverMax];
  char log[kLogMax];
  char big[8192];
} room;
uint8_t (&cover)[kCoverMax] = room.cover;
char (&log_)[kLogMax] = room.log;
char (&big)[8192] = room.big;
bmp::Picture picture;  // no width for no cover
bool hasCover = false;  // there is one in cover.bmp

// The books this app has saved: "number<tab>path" to a line, oldest first.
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

// Faded Page gives a book to a visitor who has seen its page, and knows one by
// a cookie: this one, made up when the app starts.
int request(char* head, const int cap, const char* url) {
  static uint32_t visit[2];
  int n = deck_append(head, 0, cap, "GET ");
  n = deck_append(head, n, cap, url);
  if (!bk::starts(url, bk::kFaded)) return n;
  if (visit[0] == 0) visit[0] = dsn_random() | 1, visit[1] = dsn_random();
  ui::Str<60> s;
  s.add("\nCookie: PHPSESSID=bookfinder");
  for (const uint32_t v : visit) {
    for (int i = 0; i < 8; ++i) s.add(static_cast<int>(v >> (4 * i) & 7));
  }
  return deck_append(head, n, cap, s.c_str());
}
int fetch(const char* url, const char* to) {
  static char head[700];
  const int n = request(head, sizeof head, url);
  return dsn_fetch_to_sd(head, static_cast<uint32_t>(n), to, ui::len(to));
}
int fetchTo(const char* url, const char* name) {
  char p[200];
  if (!store::path(p, sizeof p, name)) return DSN_ERR_INVALID;
  return fetch(url, p);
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
  loadLog();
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
  loadLog();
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

// The lists that came with the app.
bool ownList(char* p, const int cap) { return store::path(p, cap, site == bk::Faded ? "faded.lst" : "glashan.lst"); }

// Books from anywhere in one.
int loadOwnByChance() {
  char p[200];
  if (!ownList(p, sizeof p)) return DSN_ERR_IO;
  // Its size, by looking for the end.
  uint32_t size = 0;
  for (uint32_t step = 1u << 21; step > 0; step >>= 1) {
    if (dsn_fs_read_at(p, ui::len(p), size + step - 1, piece, 1) == 1) size += step;
  }
  if (size < 4 * kPiece) return DSN_ERR_IO;
  count = 0;
  more = false;
  start = 1;
  for (int tries = 0; count < bk::kPerPage && tries < 4 * bk::kPerPage; ++tries) {
    const int n = dsn_fs_read_at(p, ui::len(p), dsn_random() % (size - kPiece), piece, kPiece - 1);
    if (n <= 0) return DSN_ERR_IO;
    piece[n] = '\0';
    const char* s = piece;
    while (*s != '\0' && *s != '\n') ++s;
    if (*s == '\0' || !bk::readRow(s + 1, found[count])) continue;
    bool twice = false;
    for (int i = 0; i < count; ++i) twice = twice || found[i].number == found[count].number;
    if (!twice) ++count;
  }
  return count;
}

// The same as load(), from one.
int loadOwn(const int from) {
  char p[200];
  if (!ownList(p, sizeof p)) return DSN_ERR_IO;
  if (!haveFound) {
    newest ? finder.openNewest() : finder.open(words);
    for (;;) {
      const int n = dsn_fs_read_at(p, ui::len(p), finder.at, big, sizeof big);
      if (n < 0 || (n == 0 && finder.at == 0)) return DSN_ERR_IO;
      if (n == 0 || (newest ? finder.feedNewest(big, n) : finder.feed(big, n)) == 0) break;
    }
    haveFound = true;
  }
  count = 0;
  for (int i = from - 1; i < finder.count() && i < from - 1 + bk::kPerPage; ++i) {
    const int n = dsn_fs_read_at(p, ui::len(p), finder.where(i), piece, kPiece - 1);
    if (n <= 0) return DSN_ERR_IO;
    piece[n] = '\0';
    if (bk::readRow(piece, found[count])) ++count;
  }
  more = finder.count() >= from + bk::kPerPage;
  start = from;
  return count;
}

bool isOwn() { return site == bk::Faded || site == bk::Glashan; }

// Reads the list from book `from`, or a page Wikisource makes up by chance.
// Answers how many books came, or an error.
int load(const int from, const bool chance = false) {
  if (isOwn()) return loadOwn(from);
  ui::Str<620> url;
  if (site == bk::Wikisource) {
    url.add("https://").add(bk::kLanguages[settings.language].code).add(".wikisource.org").add(path);
    if (from > 1) url.add("&gsroffset=").add(from - 1);
    if (chance) url.add("&gsrsort=random");
  } else if (site == bk::Standard) {
    url.add(bk::kStandard).add(path).add("&page=").add((from - 1) / bk::kPerPage + 1);
  } else {
    url.add(kSite).add(path);
  }
  if (site == bk::Gutenberg && from > 1) {
    bool query = false;
    for (const char* s = path; *s != '\0'; ++s) query = query || *s == '?';
    url.add(query ? "&" : "?").add("start_index=").add(from);
  }
  const int got = fetchTo(url.c_str(), "list.xml");
  if (got <= 0) return got == 0 ? DSN_ERR_IO : got;
  bool isList;
  if (site == bk::Gutenberg) {
    lister.xml.open(found);
    readFile("list.xml", lister.xml);
    isList = lister.xml.isFeed;
    count = lister.xml.count;
    more = lister.xml.more;
  } else if (site == bk::Standard) {
    lister.standard.open(found);
    readFile("list.xml", lister.standard);
    isList = lister.standard.isAnswer;
    count = lister.standard.count;
    more = lister.standard.more;
  } else {
    lister.json.open(found);
    readFile("list.xml", lister.json);
    isList = lister.json.isAnswer;
    count = lister.json.count;
    more = lister.json.more;
    // Each language of Wikisource counts its pages for itself.
    for (int i = 0; i < count; ++i) found[i].number += static_cast<uint32_t>(settings.language) * 20000000u;
  }
  store::remove("list.xml");
  if (!isList) {
    count = 0;
    return DSN_ERR_FORMAT;
  }
  start = from;
  return count;
}

// Whether the card takes a file as large as `size`, a megabyte at the most.
bool cardTakes(const uint32_t size) {
  char p[200];
  if (!store::path(p, sizeof p, "room.tmp")) return false;
  const uint32_t most = size < 65536 ? 65536 : size > 1024 * 1024 ? 1024 * 1024 : size;
  bool good = true;
  for (uint32_t at = 0; good && at < most; at += kPiece) good = dsn_fs_write_at(p, ui::len(p), at, piece, kPiece) == kPiece;
  store::remove("room.tmp");
  return good;
}

// Says why something did not come. The reader's download call only says that
// it did not, so the site is asked once more, for the first letters.
void sayFailed(const int error, const char* url = nullptr, const uint32_t size = 0) {
  if (error == DSN_ERR_CANCELLED) return;
  const char* name = kPlaces[site].name;
  ui::Str<260> s;
  if (error == DSN_ERR_FORMAT) {
    s.add(name).add(" sent something else than was asked for. It may be busy: try again in a minute.");
    kit::tell(kTitleBar, s.c_str());
    return;
  }
  int status = 0;
  int got = DSN_ERR_IO;
  if (url != nullptr) {
    kit::busy(kTitleBar, "That did not work. Finding out why...");
    static char head[700];
    int n = request(head, sizeof head, url);
    n = deck_append(head, n, sizeof head, "\nRange: bytes=0-255");
    got = dsn_net_request(head, static_cast<uint32_t>(n), nullptr, 0, piece, kPiece);
    if (got == DSN_ERR_CANCELLED) return;
    // An answer too long for the room given is the file itself.
    if (got >= 4) status = static_cast<uint8_t>(piece[0]) | static_cast<uint8_t>(piece[1]) << 8;
    if (got == DSN_ERR_TOO_BIG) status = 200;
  }
  if (status == 0) {
    s.add(name).add(" could not be reached. The Wi-Fi may be weak, or the site down.");
  } else if (status == 404 || status == 410) {
    s.add(name).add(" does not have this file (").add(status).add(").");
  } else if (status == 401 || status == 403) {
    s.add(name).add(" does not let the reader have this (").add(status).add(").");
  } else if (status == 429 || status == 503) {
    s.add(name).add(" is busy (").add(status).add("). Try again in a few minutes.");
  } else if (status >= 500) {
    s.add(name).add(" has a problem of its own (").add(status).add("). Try again later.");
  } else if (status >= 300) {
    s.add(name).add(" gave an answer this app does not know (").add(status).add(").");
  } else if (!cardTakes(size)) {
    s.add("The SD card is full or cannot be written to.");
  } else {
    s.add("The connection broke before all of it had come. Try again, nearer to the Wi-Fi if you can.");
  }
  kit::tell(kTitleBar, s.c_str());
}

// Fills the list; at random when asked. False when there is nothing to show.
bool open(const int from, const bool random) {
  if (!isOwn() && !kit::online(kTitleBar)) return false;
  ui::Str<64> asking;
  asking.add(isOwn() ? "Looking through " : "Asking ").add(kPlaces[site].name).add("...");
  kit::busy(listTitle, random ? "Picking some books..." : asking.c_str());
  int got;
  if (random && isOwn()) {
    got = loadOwnByChance();
  } else if (random && site == bk::Wikisource) {
    got = load(1, true);
  } else if (random) {
    int page = static_cast<int>(dsn_random() % static_cast<uint32_t>(site == bk::Standard ? bk::kStandardPages : bk::kLastPage));
    do {
      got = load(1 + page * bk::kPerPage);
      page = bk::nearer(page);
    } while (got == 0 && page >= 0);
  } else {
    int at = from;
    got = load(at);
    // A page of nothing but chapters is passed over.
    for (int k = 0; k < 3 && got == 0 && more; ++k) got = load(at += bk::kPerPage);
  }
  list.top = 0;
  kit::focus = 0;
  if (got < 0 && isOwn()) {
    kit::tell(kTitleBar, "The list of books that belongs to this app could not be read. Get the app again from the store.");
    return false;
  }
  if (got < 0) {
    sayFailed(got, site == bk::Gutenberg ? "https://www.gutenberg.org/ebooks/11.opds"
                   : site == bk::Standard ? "https://standardebooks.org/about"
                                         : "https://en.wikisource.org/w/api.php");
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

// Takes the cover back from the card, after its room was used for the log.
void loadCover() {
  picture = bmp::Picture{};
  char made[200];
  if (!hasCover || !store::path(made, sizeof made, "cover.bmp")) return;
  const int n = dsn_fs_read(made, ui::len(made), cover, sizeof cover);
  if (!bmp::open(cover, n, picture) || picture.width > 200 || picture.height > kCoverH) picture = bmp::Picture{};
}

// The cover as the reader's picture maker leaves it.
void readCover() {
  hasCover = false;
  char web[200];
  char made[200];
  if (details.cover[0] == '\0' || !store::path(web, sizeof web, "cover.jpg") || !store::path(made, sizeof made, "cover.bmp")) return;
  hasCover = fetch(details.cover, web) > 0 && dsn_image_convert(web, ui::len(web), made, ui::len(made), kCoverH) > 0;
  store::remove("cover.jpg");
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

// Wikisource makes a book when it is asked for one, from its pages; its lists
// have all there is to say.
void aboutWikisource(const bk::Book& b) {
  details = bk::Details{};
  bk::copy(details.title, sizeof details.title, b.title);
  char* url = details.pictures.url;
  int n = 0;
  for (const char* s : {"https://ws-export.wmcloud.org/?format=epub-3&lang=", bk::kLanguages[settings.language].code, "&page="}) {
    n = deck_append(url, n, bk::kUrl, s);
  }
  // What does not fit would be another book.
  int need = n;
  for (const char* s = b.title; *s != '\0'; ++s) need += 3;
  if (need + 4 < bk::kUrl) {
    kit::addEscaped(url, n, bk::kUrl, b.title);
  } else {
    url[0] = '\0';
  }
}

bool loadBook(const bk::Book& b) {
  if (site == bk::Wikisource) {
    aboutWikisource(b);
  } else if (site == bk::Glashan) {
    details = bk::Details{};
    bk::copy(details.title, sizeof details.title, b.title);
    bk::glashan(b.id, details.pictures.url);
  } else {
    if (!kit::online(kTitleBar)) return false;
    kit::busy(kTitleBar, "Reading about the book...");
    ui::Str<180> url;
    if (site == bk::Standard) {
      url.add(bk::kStandard).add(b.id);
    } else if (site == bk::Faded) {
      url.add(bk::kFaded).add("showbook.php?pid=").add(b.id);
    } else {
      url.add(kSite).add("/ebooks/").add(static_cast<int>(b.number)).add(".opds");
    }
    const int got = fetchTo(url.c_str(), "book.xml");
    if (got <= 0) {
      sayFailed(got, url.c_str());
      return false;
    }
    if (site == bk::Standard || site == bk::Faded) {
      lister.page.open(&details, site);
      readFile("book.xml", lister.page);
      if (site == bk::Faded) {
        ui::Str<bk::kUrl> s;
        s.add(bk::kFaded).add("books/").add(b.id).add("/cover.jpg");
        deck_copy(details.cover, sizeof details.cover, s.c_str());
      }
    } else {
      lister.book.open(&details);
      readFile("book.xml", lister.book);
      bk::straight(details.pictures.url);
      bk::straight(details.words.url);
    }
    store::remove("book.xml");
    if (details.title[0] == '\0') {
      sayFailed(DSN_ERR_FORMAT);
      return false;
    }
  }
  readCover();
  aboutSize = 0;
  about[0] = '\0';
  part("", details.summary);
  part("Subjects: ", details.subjects);
  part("Written by ", details.author);
  part("Language: ", details.language);
  part("", details.level);
  if (site == bk::Faded) part("", "This book is free of copyright in Canada. In other countries it may not be: check your own country's rules first.");
  if (site == bk::Glashan) part("", "Roy Glashan's Library makes its books by hand and says no more about them here. They may be shared, but not sold.");
  if (site == bk::Wikisource) part("", "Volunteers typed this in from a printed copy. Wikisource puts the book together when you ask for it, which can take a minute.");
  if (aboutSize == 0) part("", "The site says nothing about this book.");
  pages.open();
  findOnCard(b.number);
  loadCover();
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
  const int head = picture.width > 0 && picture.height > 150 ? picture.height + 4 : 180;
  ui::text(ui::Rect{x, top, w, head - 80}, b.title, DSN_FONT_BODY, DSN_ALIGN_LEFT, 5, DSN_TEXT_BOLD);
  ui::text(ui::Rect{x, top + head - 78, w, 50}, b.author, DSN_FONT_SMALL, DSN_ALIGN_LEFT, 2);
  ui::Str<120> s;
  if (bookPath[0] != '\0') {
    s.add("On the card");
  } else if (site != bk::Gutenberg && hasPictures()) {
    if (details.pictures.size > 0) {
      addSize(s, details.pictures.size);
    } else {
      s.add(kPlaces[site].name);
    }
  } else if (hasPictures() || details.words.url[0] != '\0') {
    addSize(s, hasPictures() ? details.pictures.size : details.words.size);
    if (hasPictures() && offerWords()) {
      s.add(", or ");
      addSize(s, details.words.size);
    }
  } else {
    s.add(site == bk::Gutenberg ? "No EPUB: it may be a recording" : "No EPUB to download");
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
  // Wikisource has a line about the book in the writer's place.
  char writer[120];
  bk::copy(writer, sizeof writer, site == bk::Wikisource ? "" : b.author);
  if (isOwn()) bk::withoutYear(writer);
  bk::fileName(b.title, writer, name, sizeof name);
  // The list of the card's top level is only looked through for a folder, so
  // what does not fit does not matter much.
  int n = dsn_fs_list("/", 1, big, sizeof big - 1);
  big[n > 0 ? n : 0] = '\0';
  char folder[24];
  bk::bookFolder(big, folder, sizeof folder);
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
  if (e.size > 0) {
    addSize(size, e.size);
    s.add(", ").add(size.c_str());
  }
  s.add("...");
  kit::busy(kTitleBar, s.c_str());
  const int got = fetch(e.url, to);
  if (got == DSN_ERR_CANCELLED) return;
  uint8_t head[2] = {0, 0};
  if (got > 0) dsn_fs_read_at(to, ui::len(to), 0, head, 2);
  if (got <= 0) {
    sayFailed(got, e.url, e.size);
    return;
  }
  if (head[0] != 'P' || head[1] != 'K') {
    dsn_fs_delete(to, ui::len(to));
    sayFailed(DSN_ERR_FORMAT);
    return;
  }
  addToLog(b.number, to);
  loadCover();
  deck_copy(bookPath, sizeof bookPath, to);
  s.clear().add("It is in your library, as ").add(to + 1).add(".");
  if (kit::tell("SAVED", s.c_str(), "READ IT", "BACK") == 0) dsn_open_book(bookPath, ui::len(bookPath));
}

// False when the author's books took the list's place.
bool showBook() {
  if (!loadBook(found[chosen])) return true;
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

// Wikisource's question for a list, but for what to look for, which comes last.
constexpr char kWikiAsk[] =
    "/w/api.php?action=query&format=json&formatversion=2&generator=search&gsrnamespace=0&gsrlimit=25"
    "&prop=description%7Cpageprops&ppprop=disambiguation&gsrsearch=";
// Without chapters, and pages that only list editions.
constexpr char kWikiWhole[] = "%20-incategory%3ASubpages%20-incategory%3A%22Versions%20pages%22";

void showWiki(const char* title, const char* category, const bool random) {
  ui::Str<sizeof path> p;
  p.add(kWikiAsk).add("incategory%3A%22").add(category).add("%22").add(kWikiWhole);
  deck_copy(path, sizeof path, p.c_str());
  deck_copy(listTitle, sizeof listTitle, title);
  canShuffle = true;
  showList(random);
}

// One of the site's lists of everything it has.
void showOrder(const int which) {
  const bool random = which == kSurprise;
  haveFound = false;
  newest = which == kNewest;
  ui::Str<sizeof path> p;
  if (site == bk::Wikisource) {
    showWiki("SURPRISE ME", bk::kWikiShelves[0].key, true);
    return;
  }
  if (site == bk::Gutenberg) {
    p.add("/ebooks/search.opds/?query=l.").add(bk::kLanguages[settings.language].code).add("&sort_order=");
    p.add(newest ? "release_date" : "downloads");
  } else if (site == bk::Standard) {
    p.add("/ebooks?per-page=24&sort=");
    p.add(which == kPopular ? "popularity" : which == kEasy ? "reading-ease" : which == kShort ? "length" : "default");
  }
  deck_copy(path, sizeof path, p.c_str());
  deck_copy(listTitle, sizeof listTitle,
            random ? "SURPRISE ME" : newest ? "NEWEST" : which == kEasy ? "EASIEST FIRST" : which == kShort ? "SHORTEST FIRST" : "MOST READ");
  canShuffle = random;
  showList(random);
}

// Makes the address of the list of `words` on the site.
void lookFor() {
  haveFound = newest = false;
  const char* code = bk::kLanguages[settings.language].code;
  int n = 0;
  if (site == bk::Gutenberg) {
    n = deck_append(path, 0, sizeof path, "/ebooks/search.opds/?query=");
    kit::addEscaped(path, n, sizeof path, words);
  } else if (site == bk::Wikisource) {
    n = deck_append(path, 0, sizeof path, kWikiAsk);
    n = kit::addEscaped(path, n, sizeof path - 90, words);
    // Other languages have other names for those, and are sorted by what they are called.
    if (code[0] == 'e' && code[1] == 'n') deck_append(path, n, sizeof path, kWikiWhole);
  } else if (site == bk::Standard) {
    n = deck_append(path, 0, sizeof path, "/ebooks?per-page=24&query=");
    kit::addEscaped(path, n, sizeof path, words);
  }
  deck_copy(listTitle, sizeof listTitle, words);
}

void drawPlaces() {
  kit::begin("WHERE TO LOOK");
  ui::Str<120> s;
  s.add("For \"").add(words).add("\"");
  int y = kit::kBarH + 12;
  ui::text(ui::Rect{kit::kMargin, y, kit::inner(), 36}, s.c_str(), DSN_FONT_BODY);
  y += 52;
  const int h = 104;
  for (int i = 0; i < bk::kSites; ++i) {
    ui::text(ui::Rect{kit::kMargin + 8, y + 10, kit::inner() - 16, 40}, kPlaces[i].name, DSN_FONT_BODY, DSN_ALIGN_LEFT, 1, DSN_TEXT_BOLD);
    ui::text(ui::Rect{kit::kMargin + 8, y + 54, kit::inner() - 16, 30}, kPlaces[i].what, DSN_FONT_SMALL, DSN_ALIGN_LEFT);
    ui::fill(ui::Rect{kit::kMargin, y + h - 1, kit::inner(), 1}, DSN_COLOR_BLACK);
    kit::pick(ui::Rect{kit::kMargin, y, kit::inner(), h}, kPlace + i);
    y += h;
  }
}
void searchHere() {
  lookFor();
  canShuffle = false;
  showList(false);
}
// The same words can be looked for on one site after the other.
void search() {
  if (!kit::type("A title, an author, or both", words, sizeof words)) return;
  kit::focus = 0;
  for (;;) {
    const int a = kit::ask(drawPlaces);
    if (a == kit::kBack) return;
    if (a < kPlace || a >= kPlace + bk::kSites) continue;
    site = static_cast<bk::Site>(a - kPlace);
    searchHere();
    kit::focusId = a;
  }
}

// ---- Menus ---------------------------------------------------------------------------------

const char* subjectName(const int i) {
  return site == bk::Gutenberg ? bk::kSubjects[i].name : site == bk::Standard ? bk::kStandardShelves[i].name : bk::kWikiShelves[i].name;
}
void drawSubjects() {
  kit::begin("SUBJECTS");
  subjectList.count = site == bk::Gutenberg ? bk::kSubjectCount : site == bk::Standard ? bk::kStandardShelfCount : bk::kWikiShelfCount;
  subjectList.draw(kit::kBarH + 8, kit::bottom() - 4, subjectName, nullptr, kSubject);
}
void subjects() {
  subjectList.top = 0;
  kit::focus = 0;
  for (;;) {
    const int a = kit::ask(drawSubjects);
    if (a == kit::kBack) return;
    if (subjectList.turn(a) || a < kSubject) continue;
    const int i = a - kSubject;
    if (site == bk::Wikisource) {
      showWiki(bk::kWikiShelves[i].name, bk::kWikiShelves[i].key, false);
    } else {
      ui::Str<sizeof path> p;
      if (site == bk::Gutenberg) {
        p.add("/ebooks/bookshelf/").add(bk::kSubjects[i].shelf).add(".opds");
      } else {
        p.add("/subjects/").add(bk::kStandardShelves[i].key).add("?per-page=24&sort=popularity");
      }
      deck_copy(path, sizeof path, p.c_str());
      deck_copy(listTitle, sizeof listTitle, subjectName(i));
      canShuffle = site == bk::Gutenberg;
      showList(false);
    }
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
  loadLog();  // The lines are cut up where they lie.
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
}

void entry(int& y, const char* name, const char* what, const int id) {
  const int h = 84;
  ui::text(ui::Rect{kit::kMargin + 8, y + 6, kit::inner() - 16, 42}, name, DSN_FONT_BODY, DSN_ALIGN_LEFT, 1, DSN_TEXT_BOLD);
  ui::text(ui::Rect{kit::kMargin + 8, y + 48, kit::inner() - 16, 26}, what, DSN_FONT_SMALL, DSN_ALIGN_LEFT);
  ui::fill(ui::Rect{kit::kMargin, y + h - 1, kit::inner(), 1}, DSN_COLOR_BLACK);
  kit::pick(ui::Rect{kit::kMargin, y, kit::inner(), h}, id);
  y += h;
}

// Wikisource sorts its books in every language by names of its own; the app
// knows the English ones. In another it is for searching only.
bool hasLists(const int which) { return which != bk::Wikisource || settings.language == 0; }

void drawSite() {
  kit::begin(kPlaces[site].name);
  int y = kit::kBarH + 8;
  if (site == bk::Gutenberg || site == bk::Standard) entry(y, "Most read", "The books people download most", kPopular);
  if (site != bk::Glashan && site != bk::Wikisource) entry(y, "Newest", "The latest arrivals", kNewest);
  if (site == bk::Gutenberg) entry(y, "Subjects", "Fifty shelves, from adventure to physics", kSubjects);
  if (site == bk::Standard) entry(y, "Subjects", "From adventure to travel, most read first", kSubjects);
  if (site == bk::Wikisource) entry(y, "Subjects", "Novels, plays, ghost stories and more", kSubjects);
  if (site == bk::Standard) {
    entry(y, "Easiest first", "By how hard they are to read", kEasy);
    entry(y, "Shortest first", "For an evening, or less", kShort);
  }
  entry(y, "Surprise me", site == bk::Wikisource ? "Twenty-five novels by chance" : "Twenty-five books by chance", kSurprise);
  entry(y, "Search here", "By title or author, on this site only", kSearch);
}
void showSite() {
  const bk::Site here = site;
  kit::focus = 0;
  for (;;) {
    site = here;
    const int a = kit::ask(drawSite);
    if (a == kit::kBack) return;
    if (a == kSearch) {
      if (kit::type("A title, an author, or both", words, sizeof words)) searchHere();
    } else if (a == kSubjects) {
      subjects();
    } else {
      showOrder(a);
    }
    kit::focusId = a;
  }
}

void drawMenu() {
  kit::begin(kTitleBar);
  int y = kit::kBarH + 8;
  entry(y, "Search", "By title or author, on five sites", kSearch);
  for (int i = 0; i < bk::kSites; ++i) {
    if (hasLists(i)) entry(y, kPlaces[i].name, kPlaces[i].what, kPlace + i);
  }
  entry(y, "Downloaded", "The books you got here", kMine);
  kit::row(ui::Rect{kit::kMargin, y, kit::inner(), kit::kRowH}, "Books in", bk::kLanguages[settings.language].name, kLanguage);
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
  for (;;) {
    const int a = kit::ask(drawMenu);
    if (a == kit::kBack) {
      store::remove("cover.bmp");
      return 0;
    }
    if (a == kSearch) search();
    if (a >= kPlace && a < kPlace + bk::kSites) {
      site = static_cast<bk::Site>(a - kPlace);
      showSite();
    }
    if (a == kMine) showOwned();
    if (a == kLanguage) chooseLanguage();
    kit::focusId = a;
  }
}
