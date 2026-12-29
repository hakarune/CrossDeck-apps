// RSS for CrossDeck: the sites you read, newest first, as text on the card.
// After CrossRetro's RSS. GPL-3.0-or-later.
#include "kit.h"
#include "logic.h"

namespace {

enum : int { kRefresh = 1, kFeeds, kSaved, kAdd, kRemove, kSave, kWhole, kDelete, kPost = 100, kFeed = 1000, kKept = 1100 };

constexpr uint32_t kMagic = 0x32535352u;
constexpr int kMaxPosts = rss::kFeeds * rss::kPerFeed;
constexpr int kMaxKept = 60;
constexpr int kPiece = 2048;

struct FeedInfo {
  char url[rss::kUrl];
  char title[64];
  bool failed;
};
struct Index {
  uint32_t magic;
  int count;
  rss::Post posts[kMaxPosts];
};
struct Kept {
  uint32_t id;
  char title[72];
};

FeedInfo feeds[rss::kFeeds];
int feedCount = 0;
int only = -1;  // the feed the list is narrowed to
short view[kMaxPosts];
int viewCount = 0;
kit::List list;
kit::List feedList;
kit::List keptList;
// The posts' index, or words: a post being read, a list of names. Whoever
// writes to `text` calls loadIndex() when done with it.
struct Saved {
  Kept kept[kMaxKept];
  char names[sizeof(Index) - sizeof kept];
};
union Room {
  Index all;
  char text[sizeof(Index)];
  Saved saved;
} room;
Index& all = room.all;
char (&text)[sizeof(Index)] = room.text;
constexpr int kTextMax = sizeof(Index);
rss::Post opened;  // the post being read
int textSize = 0;
kit::Pages pages;
uint32_t openKept = 0;  // or the saved one
bool isKept = false;
bool wholePage = false;
Kept (&kept)[kMaxKept] = room.saved.kept;
int keptCount = 0;
rss::Feed reader;
rss::Post fresh[rss::kPerFeed];
char piece[kPiece];

// ---- Files -------------------------------------------------------------------
// A feed's own file is named after its address, so taking one feed away moves
// no other's.

const char* fileName(const char* start, const uint32_t id, const char* end) {
  static ui::Str<40> s;
  s.clear().add(start);
  for (int shift = 28; shift >= 0; shift -= 4) {
    const char digit[2] = {"0123456789abcdef"[id >> shift & 15], '\0'};
    s.add(digit);
  }
  return s.add(end).c_str();
}
const char* feedFile(const int f) { return fileName("feed-", rss::hash(feeds[f].url), ".xml"); }

void saveIndex() {
  store::save("posts.dat", &all, static_cast<unsigned>(reinterpret_cast<char*>(all.posts + all.count) - reinterpret_cast<char*>(&all)));
}

// feeds.txt may have been changed on a computer since the index was written.
void loadIndex() {
  const int n = store::load("posts.dat", &all, sizeof all);
  const int head = static_cast<int>(reinterpret_cast<char*>(all.posts) - reinterpret_cast<char*>(&all));
  if (n < head || all.magic != kMagic || all.count < 0 || all.count > kMaxPosts ||
      n != head + all.count * static_cast<int>(sizeof(rss::Post))) {
    all.count = 0;
  }
  all.magic = kMagic;
  int k = 0;
  for (int i = 0; i < all.count; ++i) {
    for (int f = 0; f < feedCount; ++f) {
      if (rss::hash(feeds[f].url) != all.posts[i].source) continue;
      all.posts[k] = all.posts[i];
      all.posts[k++].feed = static_cast<uint8_t>(f);
      break;
    }
  }
  all.count = k;
}

// The index is saved: this uses its room.
void saveFeeds() {
  int n = 0;
  text[0] = '\0';
  for (int i = 0; i < feedCount; ++i) {
    n = deck_append(text, n, kTextMax, feeds[i].url);
    n = deck_append(text, n, kTextMax, "\t");
    n = deck_append(text, n, kTextMax, feeds[i].title);
    n = deck_append(text, n, kTextMax, "\n");
  }
  store::save("feeds.txt", text, static_cast<unsigned>(n));
  loadIndex();
}

// One address a line, with the feed's title after a tab once it is known; a
// list of plain addresses written on a computer reads just as well.
void loadFeeds() {
  const int n = store::load("feeds.txt", text, kTextMax - 1);
  feedCount = 0;
  text[n > 0 ? n : 0] = '\0';
  for (char* p = text; *p != '\0' && feedCount < rss::kFeeds;) {
    char* end = p;
    char* tab = nullptr;
    while (*end != '\0' && *end != '\n') {
      if (*end == '\t' && tab == nullptr) tab = end;
      ++end;
    }
    char* next = *end != '\0' ? end + 1 : end;
    if (end > p && end[-1] == '\r') --end;
    *end = '\0';
    if (tab != nullptr) *tab = '\0';
    FeedInfo& f = feeds[feedCount];
    f = FeedInfo{};
    if (rss::address(p, f.url)) {
      if (tab != nullptr) deck_copy(f.title, sizeof f.title, tab + 1);
      if (f.title[0] == '\0') rss::host(f.url, f.title, sizeof f.title);
      ++feedCount;
    }
    p = next;
  }
}

// Gives a card file's bytes from `at`, `size` of them, to `eat`, which answers
// false when it has had enough.
template <class Eat>
void readFile(const char* name, uint32_t at, uint32_t size, Eat eat) {
  char path[200];
  if (!store::path(path, sizeof path, name)) return;
  while (size > 0) {
    const uint32_t want = size < kPiece ? size : static_cast<uint32_t>(kPiece);
    const int n = dsn_fs_read_at(path, ui::len(path), at, piece, want);
    if (n <= 0 || !eat(piece, n)) return;
    at += static_cast<uint32_t>(n);
    size -= static_cast<uint32_t>(n);
  }
}
constexpr uint32_t kWholeFile = 4u * 1024 * 1024;

// ---- The posts ---------------------------------------------------------------

void makeView() {
  viewCount = 0;
  for (int i = 0; i < all.count; ++i) {
    if (only < 0 || all.posts[i].feed == only) view[viewCount++] = static_cast<short>(i);
  }
  list.count = viewCount;
}

int unread(const int f) {
  int n = 0;
  for (int i = 0; i < all.count; ++i) n += all.posts[i].feed == f && !all.posts[i].read;
  return n;
}

void dropPosts(const int f) {
  int n = 0;
  for (int i = 0; i < all.count; ++i) {
    if (all.posts[i].feed != f) all.posts[n++] = all.posts[i];
  }
  all.count = n;
}

// Puts what the reader found in feed f's place, keeping what had been read.
void takeIn(const int f) {
  for (int i = 0; i < reader.count; ++i) {
    fresh[i].feed = static_cast<uint8_t>(f);
    fresh[i].source = rss::hash(feeds[f].url);
    for (int k = 0; k < all.count; ++k) {
      const rss::Post& old = all.posts[k];
      if (old.feed != f || old.id != fresh[i].id) continue;
      fresh[i].read = old.read;
      // A feed without dates keeps the day a post was first seen.
      if (fresh[i].date == 0) fresh[i].date = old.date;
    }
    if (fresh[i].date == 0 && dsn_time() > 0) fresh[i].date = static_cast<uint32_t>(dsn_time());
  }
  dropPosts(f);
  for (int i = 0; i < reader.count && all.count < kMaxPosts; ++i) all.posts[all.count++] = fresh[i];
  rss::sort(all.posts, all.count);
  if (reader.title[0] != '\0') deck_copy(feeds[f].title, sizeof feeds[f].title, reader.title);
}

int fetchTo(const char* url, const char* name) {
  char path[200];
  if (!store::path(path, sizeof path, name)) return DSN_ERR_INVALID;
  return kit::fetch(url, path);
}

bool parse(const char* name) {
  reader.open(fresh);
  readFile(name, 0, kWholeFile, [](const char* p, const int n) {
    reader.feedBytes(p, n);
    return !reader.full();
  });
  return reader.feed;
}

void refresh() {
  if (feedCount == 0 || !kit::online("RSS")) return;
  for (int f = 0; f < feedCount; ++f) {
    ui::Str<120> s;
    s.add("Reading ").add(feeds[f].title).add("... ").add(f + 1).add(" of ").add(feedCount);
    kit::busy("RSS", s.c_str());
    const int got = fetchTo(feeds[f].url, feedFile(f));
    if (got == DSN_ERR_CANCELLED) break;
    feeds[f].failed = got <= 0 || !parse(feedFile(f));
    if (!feeds[f].failed) {
      takeIn(f);
      saveIndex();
    }
  }
  saveFeeds();
  makeView();
  list.top = 0;
  kit::focus = 0;
  kit::finish = true;
}

void add() {
  if (feedCount >= rss::kFeeds) {
    kit::tell("RSS", "There is room for twelve feeds. Remove one first.");
    return;
  }
  char typed[200];
  if (!kit::type("The address of a site or a feed", typed, sizeof typed)) return;
  char url[rss::kUrl];
  if (!rss::address(typed, url)) {
    kit::tell("RSS", "That is not an address. They look like example.org.");
    return;
  }
  if (!kit::online("RSS")) return;
  kit::busy("RSS", "Looking for the feed...");
  int got = fetchTo(url, "page.tmp");
  if (got > 0 && !parse("page.tmp")) {
    // A site's page: it names its feed.
    static rss::FeedLink finder;
    finder = rss::FeedLink{};
    readFile("page.tmp", 0, kWholeFile, [](const char* p, const int n) {
      finder.feedBytes(p, n);
      return !finder.found;
    });
    char next[rss::kUrl];
    if (finder.found && rss::resolve(url, finder.href, next)) {
      deck_copy(url, sizeof url, next);
      got = fetchTo(url, "page.tmp");
      if (got > 0) parse("page.tmp");
    }
  }
  store::remove("page.tmp");
  if (got == DSN_ERR_CANCELLED) return;
  if (got <= 0 || !reader.feed) {
    kit::tell("RSS", got <= 0 ? "The site did not answer." : "No feed was found at that address.");
    return;
  }
  for (int i = 0; i < feedCount; ++i) {
    if (rss::same(feeds[i].url, url)) {
      kit::tell("RSS", "That feed is already here.");
      return;
    }
  }
  FeedInfo& f = feeds[feedCount];
  f = FeedInfo{};
  deck_copy(f.url, sizeof f.url, url);
  rss::host(url, f.title, sizeof f.title);
  const int at = feedCount++;
  if (fetchTo(url, feedFile(at)) > 0 && parse(feedFile(at))) {
    takeIn(at);
    saveIndex();
  } else {
    f.failed = true;
  }
  saveFeeds();
  makeView();
}

void removeFeed(const int f) {
  store::remove(feedFile(f));
  dropPosts(f);
  for (int i = 0; i < all.count; ++i) {
    if (all.posts[i].feed > f) --all.posts[i].feed;
  }
  for (int i = f; i + 1 < feedCount; ++i) feeds[i] = feeds[i + 1];
  --feedCount;
  saveIndex();
  saveFeeds();
}

// ---- Reading -----------------------------------------------------------------

rss::Words words;

void startWords(const char* title, const char* root) {
  // The title stands over the text as its first paragraph.
  textSize = deck_append(text, 0, kTextMax, title);
  textSize = deck_append(text, textSize, kTextMax, "\n\n");
  words.open(text + textSize, kTextMax - textSize, root);
}
void endWords() { textSize += words.finish(); }

void loadPost(const rss::Post& p) {
  startWords(p.title, nullptr);
  static rss::Inner inner;
  inner = rss::Inner{};
  inner.words = &words;
  if (p.size > 0) {
    readFile(feedFile(p.feed), p.text, p.size, [](const char* s, const int n) {
      for (int i = 0; i < n; ++i) inner.put(s[i]);
      return !words.full;
    });
    inner.once.end([](const char l) { words.put(l); });
  }
  endWords();
  if (words.n == 0) {
    textSize = deck_append(text, textSize, kTextMax,
                           p.linkSize > 0 ? "The feed has no words for this post. FULL PAGE looks for them on the site."
                                          : "The feed has no words for this post.");
  }
  pages.open();
}

bool linkOf(const rss::Post& p, char* url) {
  static char raw[1000];
  int n = 0;
  readFile(feedFile(p.feed), p.link, p.linkSize, [&n](const char* s, const int k) {
    for (int i = 0; i < k && n < 1000; ++i) raw[n++] = s[i];
    return true;
  });
  char line[rss::kUrl];
  if (rss::plain(raw, n, line, sizeof line) == 0) return false;
  return rss::resolve(feeds[p.feed].url, line, url);
}

void readPage(const rss::Post& p) {
  char url[rss::kUrl];
  if (!linkOf(p, url)) {
    kit::tell("RSS", "This post has no address to read.");
    return;
  }
  if (!kit::online("RSS")) return;
  kit::busy("RSS", "Reading the page...");
  const int got = fetchTo(url, "page.tmp");
  if (got <= 0) {
    if (got != DSN_ERR_CANCELLED) kit::tell("RSS", "The site did not answer, or does not let the reader in.");
    return;
  }
  static const char* const kRoots[] = {"article", "main", "body"};
  for (const char* root : kRoots) {
    startWords(p.title, root);
    readFile("page.tmp", 0, kWholeFile, [](const char* s, const int n) {
      for (int i = 0; i < n; ++i) words.put(s[i]);
      return !words.full;
    });
    endWords();
    if (words.n > 600) break;
  }
  store::remove("page.tmp");
  if (words.n < 100) {
    kit::tell("RSS", "No article was found on that page. Some sites only work in a browser.");
    loadPost(p);
    return;
  }
  // Most articles open with their own title: once is enough.
  const int head = static_cast<int>(deck_strlen(p.title)) + 2;
  int k = 0;
  while (k < head - 2 && text[head + k] == p.title[k]) ++k;
  if (k == head - 2) {
    while (text[head + k] == '\n') ++k;
    deck_memmove(text + head, text + head + k, static_cast<size_t>(textSize - head - k + 1));
    textSize -= k;
  }
  wholePage = true;
  pages.open();
}

void drawReading() {
  kit::begin(isKept ? "SAVED" : feeds[opened.feed].title);
  const int foot = kit::footerTop();
  pages.draw(text, textSize, ui::Rect{kit::kMargin, kit::kBarH + 12, kit::inner(), foot - kit::kBarH - 46}, DSN_FONT_BODY);
  ui::Str<48> s;
  s.add("Page ").add(pages.at + 1);
  if (pages.next >= textSize) s.add(", the last");
  ui::text(ui::Rect{kit::kMargin, foot - 30, kit::inner(), 26}, s.c_str(), DSN_FONT_SMALL);
  if (isKept) {
    const kit::Choice c[] = {{"DELETE", kDelete, false}};
    kit::footer(c, 1);
    return;
  }
  kit::Choice c[2];
  int n = 0;
  if (!wholePage && opened.linkSize > 0) c[n++] = kit::Choice{"FULL PAGE", kWhole, true};
  c[n++] = kit::Choice{"SAVE", kSave, false};
  kit::footer(c, n);
}

const char* keptFile(const uint32_t id) { return fileName("saved-", id, ".txt"); }

void read() {
  kit::focus = 0;
  for (;;) {
    const int a = kit::ask(drawReading);
    if (a == kit::kBack) return;
    if (pages.turn(a, textSize)) continue;
    if (a == kWhole) readPage(opened);
    if (a == kSave) {
      const bool ok = store::save(keptFile(opened.id), text, static_cast<unsigned>(textSize));
      kit::tell("RSS", ok ? "Saved. It stays on the card, under SAVED, until you delete it." : "It could not be saved.");
    }
    if (a == kDelete && kit::tell("SAVED", "Delete this from the card?", "DELETE", "KEEP") == 0) {
      store::remove(keptFile(openKept));
      return;
    }
  }
}

void openPost(const int i) {
  if (!all.posts[i].read) {
    all.posts[i].read = true;
    saveIndex();
  }
  opened = all.posts[i];
  isKept = wholePage = false;
  loadPost(opened);
  read();
  loadIndex();
}

// ---- Saved posts -------------------------------------------------------------

void findKept() {
  keptCount = 0;
  char dir[160];
  if (dsn_fs_app_dir(dir, sizeof dir) <= 0) return;
  char* names = room.saved.names;
  const int n = dsn_fs_list(dir, ui::len(dir), names, sizeof room.saved.names - 1);
  names[n > 0 ? n : 0] = '\0';
  for (const char* p = names; *p != '\0' && keptCount < kMaxKept;) {
    if (rss::starts(p, "saved-")) {
      uint32_t id = 0;
      int k = 6;
      for (; k < 14; ++k) {
        const char c = rss::lower(p[k]);
        const int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
        if (d < 0) break;
        id = id << 4 | static_cast<uint32_t>(d);
      }
      if (k == 14 && rss::starts(p + 14, ".txt")) kept[keptCount++].id = id;
    }
    while (*p != '\0' && *p != '\n') ++p;
    if (*p == '\n') ++p;
  }
  for (int i = 0; i < keptCount; ++i) {
    kept[i].title[0] = '\0';
    readFile(keptFile(kept[i].id), 0, sizeof kept[i].title - 4, [i](const char* s, const int size) {
      int k = 0;
      while (k < size && s[k] != '\n') ++k;
      const bool cut = k == size;
      while (cut && k > 0 && (s[k - 1] & 0xC0) == 0x80) --k;
      if (cut && k > 0 && (s[k - 1] & 0x80) != 0) --k;
      deck_memcpy(kept[i].title, s, static_cast<size_t>(k));
      kept[i].title[k] = '\0';
      if (cut) deck_append(kept[i].title, k, sizeof kept[i].title, "...");
      return false;
    });
  }
}

void drawKept() {
  kit::begin("SAVED");
  if (keptCount == 0) {
    ui::text(ui::Rect{kit::kMargin, kit::kBarH, kit::inner(), 300}, "Nothing saved yet. SAVE on a post keeps it here.",
             DSN_FONT_BODY, DSN_ALIGN_CENTER, 4);
    return;
  }
  keptList.count = keptCount;
  keptList.draw(kit::kBarH + 8, kit::bottom() - 4, [](const int i) { return static_cast<const char*>(kept[i].title); },
                nullptr, kKept, 80);
}

void showKept() {
  kit::focus = 0;
  for (;;) {
    findKept();
    const int a = kit::ask(drawKept);
    if (a == kit::kBack) break;
    if (keptList.turn(a) || a < kKept) continue;
    openKept = kept[a - kKept].id;
    textSize = store::load(keptFile(openKept), text, kTextMax);
    if (textSize <= 0) continue;
    isKept = true;
    pages.open();
    read();
    isKept = false;
  }
  loadIndex();
}

// ---- Lists -------------------------------------------------------------------

void drawPosts() {
  if (only >= 0) {
    kit::begin(feeds[only].title, "REMOVE", kRemove);
  } else {
    kit::begin("RSS");
  }
  const int foot = only >= 0 ? kit::bottom() - 4 : kit::footerTop() - 8;
  const int top = kit::kBarH + 6;
  if (viewCount == 0) {
    const char* s = feedCount == 0 ? "Add the sites you read: under FEEDS, type a site's address and its feed is found."
                                   : "No posts yet. UPDATE reads your feeds over Wi-Fi.";
    if (only >= 0) s = "Nothing has been read from this feed yet.";
    ui::text(ui::Rect{kit::kMargin, top, kit::inner(), foot - top}, s, DSN_FONT_BODY, DSN_ALIGN_CENTER, 5);
  } else {
    const int h = 90;
    const bool paged = viewCount * h > foot - top;
    list.rows = (foot - top - (paged ? 30 : 0)) / h;
    if (list.top >= viewCount) list.top = 0;
    for (int i = 0; i < list.rows && list.top + i < viewCount; ++i) {
      const rss::Post& p = all.posts[view[list.top + i]];
      const ui::Rect r{kit::kMargin, top + i * h, kit::inner(), h};
      // A mark in the margin for what has not been opened.
      if (!p.read) ui::fill(ui::Rect{4, r.y + 28, 10, 10}, DSN_COLOR_BLACK);
      ui::text(ui::Rect{r.x + 4, r.y + 2, r.w - 8, 60}, p.title, DSN_FONT_BODY, DSN_ALIGN_LEFT, 2);
      ui::text(ui::Rect{r.x + 4, r.y + 62, r.w - 8, 24}, feeds[p.feed].title, DSN_FONT_SMALL, DSN_ALIGN_LEFT);
      ui::fill(ui::Rect{r.x, r.y + h - 1, r.w, 1}, DSN_COLOR_BLACK);
      kit::pick(ui::Rect{r.x - 6, r.y, r.w + 12, r.h}, kPost + list.top + i);
    }
    if (paged) {
      kit::pages = true;
      ui::Str<32> s;
      s.add(list.top / list.rows + 1).add(" / ").add((viewCount + list.rows - 1) / list.rows);
      ui::text(ui::Rect{kit::kMargin, foot - 28, kit::inner(), 26}, s.c_str(), DSN_FONT_SMALL);
    }
  }
  if (only >= 0) return;
  const kit::Choice c[] = {{"UPDATE", kRefresh, true}, {"FEEDS", kFeeds, false}, {"SAVED", kSaved, false}};
  kit::footer(c, 3);
}

const char* feedValue(const int i) {
  static ui::Str<24> s;
  s.clear();
  if (feeds[i].failed) return s.add("FAILED").c_str();
  const int n = unread(i);
  return n > 0 ? s.add(n).add(" new").c_str() : "";
}

void drawFeeds() {
  kit::begin("FEEDS");
  feedList.count = feedCount;
  if (feedCount == 0) {
    ui::text(ui::Rect{kit::kMargin, kit::kBarH + 10, kit::inner(), 300},
             "No feeds yet. A list can also be put on the card as feeds.txt in this app's folder, one address a line.",
             DSN_FONT_BODY, DSN_ALIGN_CENTER, 6);
  }
  feedList.draw(kit::kBarH + 8, kit::footerTop() - 8, [](const int i) { return static_cast<const char*>(feeds[i].title); },
                feedValue, kFeed);
  const kit::Choice c[] = {{"ADD A FEED", kAdd, true}};
  kit::footer(c, 1);
}

// The list, of one feed or of all. Answers when it is left.
void posts() {
  makeView();
  list.top = 0;
  kit::focus = 0;
  for (;;) {
    const int a = kit::ask(drawPosts);
    if (a == kit::kBack) return;
    if (list.turn(a)) continue;
    if (a == kRefresh) refresh();
    if (a == kRemove) {
      if (kit::tell(feeds[only].title, "Remove this feed and its posts? Saved posts stay.", "REMOVE", "KEEP") != 0) continue;
      removeFeed(only);
      return;
    }
    if (a == kSaved) {
      showKept();
      kit::focusId = kSaved;
    }
    if (a == kFeeds) {
      kit::focus = 0;
      for (;;) {
        const int b = kit::ask(drawFeeds);
        if (b == kit::kBack) break;
        if (feedList.turn(b)) continue;
        if (b == kAdd) add();
        if (b >= kFeed) {
          only = b - kFeed;
          posts();
          only = -1;
          kit::focusId = b;
        }
      }
      makeView();
      kit::focusId = kFeeds;
    }
    if (a >= kPost && a < kFeed) {
      openPost(view[a - kPost]);
      kit::focusId = a;
    }
  }
}

}  // namespace

int main() {
  loadFeeds();
  loadIndex();
  posts();
  return 0;
}
