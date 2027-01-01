// Read Later for CrossDeck: the articles saved on a wallabag or Readeck server
// or in Readwise Reader, kept on the card as books. GPL-3.0-or-later.
#include "kit.h"
#include "logic.h"

inline void* operator new(decltype(sizeof 0), void* place) noexcept { return place; }

namespace {

using later::Out;
using later::same;

enum : int {
  kSync = 1, kServer, kRead, kDone, kDelete, kService, kAddress, kUser, kPassword, kClient, kSecret, kToken, kHowMany,
  kRow = 100
};

// Where the books go. A reader before CrossDeck 1.15.1 makes no folders for an
// app: without that folder they go to the top of the card.
constexpr const char* kFolders[] = {"/Read Later/", "/"};
constexpr int kMost = 200;
constexpr uint32_t kMagic = 0x314C4452u;

struct Names {
  const char* name;
  const char* address;
};
constexpr Names kNames[later::kServices] = {{"wallabag", ""}, {"Readeck", ""}, {"Readwise Reader", "https://readwise.io"}};

struct Account {
  int service;
  int most;
  char address[160];
  char user[64];
  char password[100];
  char client[100];
  char secret[100];
  char token[120];
};
Account account;

struct Setting {
  const char* name;
  char* value;
  int cap;
};
constexpr Setting kSettings[] = {{"address", account.address, sizeof account.address}, {"user", account.user, sizeof account.user},
                                 {"password", account.password, sizeof account.password}, {"client", account.client, sizeof account.client},
                                 {"secret", account.secret, sizeof account.secret}, {"token", account.token, sizeof account.token}};

// ---- What is on the card ----------------------------------------------------------
// articles.dat: a head, then one record for each article. A free one is used again.

enum State : uint8_t {
  kFree,
  kHere,     // its book is on the card
  kFinished  // done with; the server is still to be told
};

struct Head {
  uint32_t magic;
  uint32_t account;  // whose articles these are
};
struct Record {
  uint64_t key;
  uint32_t created;
  uint16_t minutes;
  uint8_t state;
  uint8_t folder;  // of kFolders
  char id[40];
  char title[140];
  char site[44];
  char file[88];
};
static_assert(sizeof(Record) == 328, "as it is on the card");

struct Entry {
  uint64_t key;
  uint32_t created;
  uint8_t state;
  bool seen;
};
Entry entries[kMost];
int count = 0;  // of records in the file
uint32_t owner = 0;
short order[kMost];  // the ones here, newest first
int shown = 0;
Record record;  // the one being looked at
int recordAt = -1;

uint32_t whose() {
  uint64_t h = later::hash(account.address) * 31 + static_cast<uint64_t>(account.service);
  h = h * 31 + later::hash(account.service == later::kWallabag ? account.user : account.token);
  return static_cast<uint32_t>(h ^ h >> 32);
}

bool indexPath(char* out, const unsigned cap) { return store::path(out, cap, "articles.dat"); }

bool loadRecord(const int i) {
  char path[160];
  recordAt = i;
  return indexPath(path, sizeof path) &&
         dsn_fs_read_at(path, ui::len(path), static_cast<uint32_t>(sizeof(Head) + sizeof(Record) * static_cast<unsigned>(i)), &record,
                        sizeof record) == static_cast<int>(sizeof record);
}

bool keepRecord(const int i) {
  char path[160];
  recordAt = i;
  entries[i] = Entry{record.key, record.created, record.state, entries[i].seen};
  if (i >= count) count = i + 1;
  return indexPath(path, sizeof path) &&
         dsn_fs_write_at(path, ui::len(path), static_cast<uint32_t>(sizeof(Head) + sizeof(Record) * static_cast<unsigned>(i)), &record,
                         sizeof record) == static_cast<int>(sizeof record);
}

void keepHead() {
  char path[160];
  const Head h{kMagic, owner};
  if (indexPath(path, sizeof path)) dsn_fs_write_at(path, ui::len(path), 0, &h, sizeof h);
}

void loadIndex() {
  Head h{};
  char path[160];
  count = 0;
  if (!indexPath(path, sizeof path)) return;
  if (dsn_fs_read_at(path, ui::len(path), 0, &h, sizeof h) != static_cast<int>(sizeof h) || h.magic != kMagic) {
    owner = whose();
    const Head first{kMagic, owner};
    dsn_fs_write(path, ui::len(path), &first, sizeof first);
    return;
  }
  owner = h.account;
  while (count < kMost && loadRecord(count)) {
    entries[count] = Entry{record.key, record.created, record.state, false};
    ++count;
  }
  recordAt = -1;
}

bool onCard(const char* path) {
  char c;
  return dsn_fs_read_at(path, ui::len(path), 0, &c, 1) >= 0;
}

void bookPath(char* out, const unsigned cap, const char* file, const int folder) {
  const int n = deck_append(out, 0, cap, kFolders[folder == 1]);
  deck_append(out, n, cap, file);
}

int folder;  // for new books
// Finds one that takes files.
bool findFolder() {
  for (folder = 0; folder < 2; ++folder) {
    char path[160];
    bookPath(path, sizeof path, "read-later.tmp", folder);
    const bool wrote = dsn_fs_write(path, ui::len(path), "1", 1) == 1;
    dsn_fs_delete(path, ui::len(path));
    if (wrote) return true;
  }
  return false;
}

void makeOrder() {
  shown = 0;
  for (int i = 0; i < count; ++i) {
    if (entries[i].state != kHere) continue;
    int at = shown++;
    while (at > 0 && entries[order[at - 1]].created < entries[i].created) {
      order[at] = order[at - 1];
      --at;
    }
    order[at] = static_cast<short>(i);
  }
}

// ---- Settings -------------------------------------------------------------------------

bool ready() {
  if (account.service == later::kWallabag) {
    return account.address[0] != '\0' && account.user[0] != '\0' && account.password[0] != '\0' && account.client[0] != '\0' && account.secret[0] != '\0';
  }
  return account.token[0] != '\0' && (account.service == later::kReadwise || account.address[0] != '\0');
}

void wholeAddress() {
  char* a = account.address;
  if (a[0] != '\0' && !html::starts(a, "http://") && !html::starts(a, "https://")) {
    char was[sizeof account.address];
    deck_copy(was, sizeof was, a);
    Out o(a, sizeof account.address);
    o.add("https://").add(was);
  }
  int n = later::length(a);
  while (n > 0 && a[n - 1] == '/') a[--n] = '\0';
}

void readAccount() {
  static char text[1000];
  account.most = 25;
  const int size = store::load("server.txt", text, sizeof text - 1);
  for (int at = 0; at < size;) {
    int end = at;
    while (end < size && text[end] != '\n') ++end;
    int stop = end;
    while (stop > at && static_cast<uint8_t>(text[stop - 1]) <= ' ') --stop;
    int k = at;
    while (k < stop && text[k] != '=' && text[k] != ' ') ++k;
    int v = k;
    while (v < stop && (text[v] == ' ' || text[v] == '=')) ++v;
    text[k] = '\0';
    if (v > k) {
      for (const Setting& s : kSettings) {
        if (same(text + at, s.name)) later::copy(s.value, s.cap, text + v, stop - v);
      }
      if (same(text + at, "service")) {
        const char c = later::lower(text[v]);
        account.service = c == 'w' ? later::kWallabag : stop - v >= 5 && later::lower(text[v + 4]) == 'e' ? later::kReadeck : later::kReadwise;
      }
      if (same(text + at, "newest")) {
        int n = 0;
        for (int i = v; i < stop && text[i] >= '0' && text[i] <= '9'; ++i) n = n * 10 + text[i] - '0';
        if (n > 0) account.most = n < 100 ? n : 100;
      }
    }
    at = end + 1;
  }
  wholeAddress();
}

void keepAccount() {
  static char text[1000];
  Out o(text, sizeof text);
  o.add("service = ").add(kNames[account.service].name).add('\n');
  for (const Setting& s : kSettings) {
    if (s.value[0] != '\0') o.add(s.name).add(" = ").add(s.value).add('\n');
  }
  o.add("newest = ").number(account.most).add('\n');
  if (!store::save("server.txt", text, static_cast<unsigned>(o.n))) kit::tell("SERVER", "The settings could not be written to the card.");
}

// ---- Requests -----------------------------------------------------------------------------

char head[1000];
char bearer[300];  // the Authorization header's value
char answerPath[160];

// Bytes of the last answer.
struct Answer {
  int next = 0;
  int have = 0;
  int pos = 0;
  char buf[512];
  void open() { next = have = pos = 0; }
  int get() {
    if (pos >= have) {
      have = dsn_fs_read_at(answerPath, ui::len(answerPath), static_cast<uint32_t>(next), buf, sizeof buf);
      pos = 0;
      if (have <= 0) return have = 0, -1;
      next += have;
    }
    return static_cast<uint8_t>(buf[pos++]);
  }
} answer;

int build(const char* method, const char* path, const bool json) {
  Out o(head, sizeof head);
  o.add(method).add(' ').add(account.service == later::kReadwise ? kNames[later::kReadwise].address : account.address).add(path);
  o.add("\nAccept: application/json, application/epub+zip");
  if (bearer[0] != '\0') o.add("\nAuthorization: ").add(bearer);
  if (json) o.add("\nContent-Type: application/json");
  return o.n;
}

int lastStatus;

// Answers the status, or less than 0.
int send(const char* method, const char* path, const char* body = "") {
  const int n = build(method, path, body[0] != '\0');
  answer.open();
  return lastStatus = dsn_request_to_sd(head, static_cast<uint32_t>(n), body, ui::len(body), answerPath, ui::len(answerPath));
}
bool good(const int status) { return status >= 200 && status < 300; }

enum Trouble : int { kFine, kNoAnswer, kRefused, kOdd, kStopped, kCard, kNoBooks };
Trouble troubleOf(const int status) {
  return status == DSN_ERR_CANCELLED ? kStopped : status < 0 ? kNoAnswer : status == 400 || status == 401 || status == 403 ? kRefused : kOdd;
}

void quoted(Out& o, const char* s) {
  o.add('"');
  for (; *s != '\0'; ++s) {
    if (*s == '"' || *s == '\\') o.add('\\');
    o.add(*s);
  }
  o.add('"');
}

Trouble signIn() {
  bearer[0] = '\0';
  Out o(bearer, sizeof bearer);
  if (account.service != later::kWallabag) {
    o.add(account.service == later::kReadeck ? "Bearer " : "Token ").add(account.token);
    return kFine;
  }
  static char body[700];
  Out b(body, sizeof body);
  b.add("{\"grant_type\":\"password\",\"client_id\":");
  quoted(b, account.client);
  b.add(",\"client_secret\":");
  quoted(b, account.secret);
  b.add(",\"username\":");
  quoted(b, account.user);
  b.add(",\"password\":");
  quoted(b, account.password);
  b.add('}');
  const int s = send("POST", "/oauth/v2/token", body);
  if (!good(s)) return troubleOf(s);
  later::Json<Answer> json(answer);
  for (later::Token t; (t = json.next()) != later::kBad;) {
    if (t != later::kKey || !same(json.text, "access_token")) continue;
    if (json.next() != later::kString || json.size + 1 >= static_cast<int>(sizeof json.text)) return kOdd;
    o.add("Bearer ").add(json.text);
    return kFine;
  }
  return kOdd;
}

void wait(const uint32_t ms) { dsn_wait_event_timeout(ms); }

// Readwise allows twenty of these in a minute: one that comes too soon is
// sent again when the minute is over.
int ask(const char* path) {
  int s = send("GET", path);
  if (s == 429) {
    wait(61000);
    s = send("GET", path);
  }
  return s;
}

Trouble finishOnServer(const char* id) {
  char path[120];
  Out o(path, sizeof path);
  const char* body = "{\"archive\":1}";
  if (account.service == later::kWallabag) {
    o.add("/api/entries/").add(id).add(".json");
  } else if (account.service == later::kReadeck) {
    o.add("/api/bookmarks/").add(id);
    body = "{\"is_archived\":true}";
  } else {
    o.add("/api/v3/update/").add(id).add('/');
    body = "{\"location\":\"archive\"}";
  }
  const int s = send("PATCH", path, body);
  return good(s) || s == 404 || s == 410 ? kFine : troubleOf(s);
}

// ---- Fetching an article ----------------------------------------------------------------------

struct BookFile {
  char path[160];
  bool write(const int at, const uint8_t* p, const int n) {
    if (at == 0) return dsn_fs_write(path, ui::len(path), p, static_cast<uint32_t>(n)) == n;
    return dsn_fs_write_at(path, ui::len(path), static_cast<uint32_t>(at), p, static_cast<uint32_t>(n)) == n;
  }
} bookFile;
later::Book<BookFile> book(bookFile);  // made by the compiler: nothing runs before main()

bool makeOwn;  // the server's own books did not come: the rest are made here at once

// Puts a book together from HTML. `letters(next)` gives it, and answers whether
// it came to its end.
template <class Letters>
Trouble makeBook(const later::Article& a, Letters letters) {
  static later::Clean clean;
  clean = later::Clean{};
  book.file = -1;
  book.have = book.at = 0;
  book.good = true;
  book.open(a.title, a.site, a.id);
  const auto put = [](const char c) { book.put(c); };
  const bool whole = letters([&put](const char c) { clean.put(c, put); });
  clean.finish(put);
  if (whole && book.close()) return kFine;
  dsn_fs_delete(bookFile.path, ui::len(bookFile.path));
  return whole ? kCard : kNoAnswer;
}

// The article's words, from the server's answer.
Trouble fetchWords(const later::Article& a) {
  char path[120];
  Out o(path, sizeof path);
  const char* name = "content";
  int depth = 1;
  if (account.service == later::kWallabag) {
    o.add("/api/entries/").add(a.id).add(".json");
  } else if (account.service == later::kReadeck) {
    o.add("/api/bookmarks/").add(a.id).add("/article");
  } else {
    o.add("/api/v3/list/?withHtmlContent=true&id=").add(a.id);
    name = "html_content";
    depth = 3;
  }
  const int s = ask(path);
  if (!good(s)) return troubleOf(s);
  if (account.service == later::kReadeck) {  // the page itself
    return makeBook(a, [](auto next) {
      for (int c; (c = answer.get()) >= 0;) next(static_cast<char>(c));
      return true;
    });
  }
  later::Json<Answer> json(answer);
  bool wanted = false;
  for (later::Token t; (t = json.next(true)) != later::kBad;) {
    if (t == later::kKey) {
      wanted = same(json.text, name) && json.depth == depth;
      continue;
    }
    if (t != later::kString) continue;
    if (!wanted) {
      if (!json.string([](char) {})) break;
      continue;
    }
    return makeBook(a, [&json](auto next) { return json.string(next); });
  }
  return kOdd;
}

// The server's own book, which has the pictures too. It makes one for each
// request, which can take long or fail for one article and not for the next.
Trouble fetchBook(const later::Article& a) {
  if (account.service != later::kReadwise && !makeOwn) {
    char path[120];
    Out o(path, sizeof path);
    if (account.service == later::kWallabag) {
      o.add("/api/entries/").add(a.id).add("/export.epub");
    } else {
      o.add("/api/bookmarks/").add(a.id).add("/article.epub");
    }
    const int n = build("GET", path, false);
    lastStatus = dsn_request_to_sd(head, static_cast<uint32_t>(n), "", 0, bookFile.path, ui::len(bookFile.path));
    if (lastStatus == DSN_ERR_CANCELLED) return kStopped;
    char start[2] = {};
    if (good(lastStatus) && dsn_fs_read_at(bookFile.path, ui::len(bookFile.path), 0, start, 2) == 2 && start[0] == 'P' && start[1] == 'K') return kFine;
    if (lastStatus > 0) dsn_fs_delete(bookFile.path, ui::len(bookFile.path));
    if (lastStatus < 0) makeOwn = true;  // do not wait as long for each of the others
  }
  return fetchWords(a);
}

// A name no other article has.
void nameFile(const char* title) {
  char name[72];
  later::fileName(title, name, sizeof name);
  for (int k = 1; k < 100; ++k) {
    Out o(record.file, sizeof record.file);
    o.add(name);
    if (k > 1) o.add(' ').number(k);
    o.add(".epub");
    bookPath(bookFile.path, sizeof bookFile.path, record.file, folder);
    if (!onCard(bookFile.path)) return;
  }
}

// ---- Sync ------------------------------------------------------------------------------------------

int came;
int went;
int told;
int failed;
int misses;  // articles in a row that did not come
int failedWith;  // the server's answer for the last of them
bool signedIn;
int seen;  // unread articles in the server's list, up to as many as are wanted
uint32_t oldest;

void removeBook(const int i) {
  char path[160];
  if (!loadRecord(i)) return;
  bookPath(path, sizeof path, record.file, record.folder);
  dsn_fs_delete(path, ui::len(path));
}

int entryOf(const uint64_t key) {
  for (int i = 0; i < count; ++i) {
    if (entries[i].state != kFree && entries[i].key == key) return i;
  }
  return -1;
}

void progress(const char* title) {
  ui::Str<200> s;
  s.add("Article ").add(seen).add(" of the newest ").add(account.most).add("\n\n").add(title);
  kit::busy("READ LATER", s.c_str());
}

Trouble take(const later::Article& a) {
  const uint64_t key = later::hash(a.id);
  const int was = entryOf(key);
  ++seen;
  if (a.created != 0 && a.created < oldest) oldest = a.created;
  if (was >= 0) {
    entries[was].seen = true;
    if (entries[was].state == kHere) {
      char path[160];
      if (!loadRecord(was)) return kCard;
      bookPath(path, sizeof path, record.file, record.folder);
      if (onCard(path)) return kFine;
    } else {
      return kFine;
    }
  }
  int at = was;
  for (int i = 0; i < count && at < 0; ++i) {
    if (entries[i].state == kFree) at = i;
  }
  if (at < 0) at = count;
  if (at >= kMost) {
    ++failed;
    return kFine;
  }
  progress(a.title);
  record = Record{};
  nameFile(a.title);
  const Trouble t = fetchBook(a);
  if (t == kOdd || t == kRefused || t == kNoAnswer) {  // this one cannot be had; the others may
    ++failed;
    failedWith = lastStatus;
    return ++misses >= 3 ? kNoBooks : kFine;
  }
  if (t != kFine) return t;
  misses = 0;
  record.key = key;
  record.created = a.created;
  record.minutes = a.minutes;
  record.state = kHere;
  record.folder = static_cast<uint8_t>(folder);
  deck_copy(record.id, sizeof record.id, a.id);
  deck_copy(record.title, sizeof record.title, a.title);
  deck_copy(record.site, sizeof record.site, a.site);
  entries[at].seen = true;
  ++came;
  return keepRecord(at) ? kFine : kCard;
}

// The list is kept in a file of its own while its articles are fetched.
char listPath[160];
struct ListBytes {
  int next = 0;
  int have = 0;
  int pos = 0;
  char buf[512];
  int get() {
    if (pos >= have) {
      have = dsn_fs_read_at(listPath, ui::len(listPath), static_cast<uint32_t>(next), buf, sizeof buf);
      pos = 0;
      if (have <= 0) return have = 0, -1;
      next += have;
    }
    return static_cast<uint8_t>(buf[pos++]);
  }
} listBytes;

// All pages of one list. `all` turns false when it was left before its end.
Trouble takeList(const char* where, bool& all) {
  static char cursor[120];
  cursor[0] = '\0';
  int got = 0;
  for (int page = 1;; ++page) {
    char path[300];
    Out o(path, sizeof path);
    if (account.service == later::kWallabag) {
      o.add("/api/entries.json?archive=0&sort=created&order=desc&detail=metadata&perPage=25&page=").number(page);
    } else if (account.service == later::kReadeck) {
      o.add("/api/bookmarks?is_archived=0&type=article&sort=-created&limit=25&offset=").number(got);
    } else {
      o.add("/api/v3/list/?limit=100&location=").add(where);
      if (cursor[0] != '\0') {
        o.add("&pageCursor=");
        for (const char* c = cursor; *c != '\0'; ++c) {
          const bool plain = (*c >= '0' && *c <= '9') || (later::lower(*c) >= 'a' && later::lower(*c) <= 'z') || *c == '-' || *c == '_' || *c == '.' || *c == '~';
          if (plain) {
            o.add(*c);
          } else {
            o.add('%').add("0123456789ABCDEF"[static_cast<uint8_t>(*c) >> 4]).add("0123456789ABCDEF"[*c & 15]);
          }
        }
      }
    }
    kit::busy("READ LATER", "Reading the list...");
    char was[160];
    deck_copy(was, sizeof was, answerPath);
    deck_copy(answerPath, sizeof answerPath, listPath);
    const int s = ask(path);
    deck_copy(answerPath, sizeof answerPath, was);
    if (s == 404 && page > 1) return kFine;
    if (!good(s)) return troubleOf(s);
    listBytes.next = listBytes.have = listBytes.pos = 0;
    static later::Article a;
    alignas(8) static char room[sizeof(later::Lister<ListBytes>)];
    auto& list = *new (room) later::Lister<ListBytes>(listBytes, static_cast<later::Service>(account.service));
    int here = 0;
    while (list.next()) {
      ++here;
      if (!list.a.usable) continue;
      if (seen >= account.most) {
        all = false;
        return kFine;
      }
      a = list.a;
      const Trouble t = take(a);
      if (t != kFine) return t;
    }
    if (!list.whole) return kNoAnswer;
    got += here;
    if (here == 0) return kFine;
    if (account.service == later::kWallabag && page >= list.pages) return kFine;
    if (account.service == later::kReadeck && here < 25) return kFine;
    if (account.service == later::kReadwise) {
      if (list.cursor[0] == '\0') return kFine;
      deck_copy(cursor, sizeof cursor, list.cursor);
    }
  }
}

ui::Str<260> outcome;

Trouble work() {
  came = went = told = failed = misses = seen = failedWith = 0;
  oldest = 0xFFFFFFFFu;
  signedIn = makeOwn = false;
  Trouble t = signIn();
  if (t != kFine) return t;
  signedIn = account.service == later::kWallabag;  // the others say so with the list
  if (owner != whose()) {
    // Another server: what is here from the old one stays, and is no longer its.
    for (int i = 0; i < count; ++i) {
      if (entries[i].state == kFree || !loadRecord(i)) continue;
      record.key = ~record.key;
      if (record.state == kFinished) record.state = kFree;
      record.id[0] = '\0';
      keepRecord(i);
    }
    owner = whose();
    keepHead();
  }
  for (int i = 0; i < count; ++i) {
    entries[i].seen = false;
    if (entries[i].state != kFinished) continue;
    if (!loadRecord(i)) return kCard;
    t = finishOnServer(record.id);
    if (t == kOdd) {
      ++failed;
      continue;
    }
    if (t != kFine) return t;
    ++told;
    record.state = kFree;
    keepRecord(i);
  }
  bool all = true;
  if (account.service == later::kReadwise) {
    static constexpr const char* kPlaces[] = {"new", "later", "shortlist"};
    for (const char* where : kPlaces) {
      t = takeList(where, all);
      if (t != kFine) return t;
    }
  } else {
    t = takeList("", all);
    if (t != kFine) return t;
  }
  // What is no longer unread there goes from here too. Behind the end of the
  // part that was read nobody knows.
  for (int i = 0; i < count; ++i) {
    if (entries[i].state != kHere || entries[i].seen || !loadRecord(i) || record.id[0] == '\0') continue;
    if (!all && (account.service == later::kReadwise || entries[i].created <= oldest)) continue;
    removeBook(i);
    record.state = kFree;
    keepRecord(i);
    ++went;
  }
  return kFine;
}

void syncNow() {
  outcome.clear();
  if (!ready()) {
    outcome.add("Fill in the server first.");
    return;
  }
  if (!kit::online("READ LATER")) return;
  kit::busy("READ LATER", "Signing in...");
  const Trouble t = findFolder() ? work() : kCard;
  const auto say = [](const int n, const char* a, const char* b) {
    if (n > 0) outcome.add(outcome.n > 0 ? " " : "").add(n).add(n == 1 ? a : b);
  };
  switch (t) {
    case kNoAnswer:
      outcome.add(signedIn ? "Signed in, but then the server did not answer, or not to the end. Try again."
                           : "The server did not answer, or not to the end. Try again.");
      break;
    case kRefused:
      outcome.add(signedIn ? "Signed in, but the server refused the articles" : "The server refused the sign-in").add(" (").add(lastStatus).add(").");
      if (!signedIn) outcome.add(" Look at the settings under Server.");
      break;
    case kOdd:
      outcome.add(signedIn ? "Signed in, but the server's next answer" : "The server's answer").add(" (").add(lastStatus).add(") was not what this app knows. Is the address right?");
      break;
    case kNoBooks: outcome.add("The list came, but the articles did not. Try again later."); break;
    case kCard: outcome.add("The card could not be read or written. It may be full."); break;
    case kStopped: outcome.add("Stopped."); break;
    default: break;
  }
  say(came, " new article.", " new articles.");
  say(told, " was archived there.", " were archived there.");
  say(went, " was read elsewhere and is gone from here.", " were read elsewhere and are gone from here.");
  if (failed > 0) {
    outcome.add(outcome.n > 0 ? " " : "").add(failed).add(" could not be had");
    if (failedWith > 0) outcome.add(" (server's answer: ").add(failedWith).add(")");
    if (failedWith < 0) outcome.add(" (no answer)");
    outcome.add(".");
  }
  if (outcome.n == 0) outcome.add("Nothing new.");
  dsn_fs_delete(answerPath, ui::len(answerPath));
  dsn_fs_delete(listPath, ui::len(listPath));
  makeOrder();
}

// ---- Screens -------------------------------------------------------------------------------------------

int top = 0;      // the first article on the page
int perPage = 1;

void drawHome() {
  kit::begin("READ LATER");
  const int foot = kit::footerTop();
  const int lh = ui::lineHeight(DSN_FONT_BODY);
  const int small = ui::lineHeight(DSN_FONT_SMALL);
  int y = kit::kBarH + 6;
  if (outcome.n > 0) {
    const int lines = ui::textFits(outcome.c_str(), kit::inner(), 1, DSN_FONT_SMALL, 0) ? 1 : ui::textFits(outcome.c_str(), kit::inner(), 2, DSN_FONT_SMALL, 0) ? 2 : 4;
    ui::text(ui::Rect{kit::kMargin, y, kit::inner(), lines * small + 4}, outcome.c_str(), DSN_FONT_SMALL, DSN_ALIGN_LEFT, static_cast<uint8_t>(lines));
    y += lines * small + 10;
    ui::fill(ui::Rect{kit::kMargin, y - 3, kit::inner(), 1}, DSN_COLOR_BLACK);
  }
  if (shown == 0) {
    ui::text(ui::Rect{kit::kMargin, y, kit::inner(), foot - y - 8},
             ready() ? "No articles here. Sync brings the unread ones from your server and keeps them on the card."
                     : "Reads what you saved with wallabag, Readeck or Readwise Reader, without Wi-Fi once it is here. Start with Server.",
             DSN_FONT_BODY, DSN_ALIGN_CENTER, 9);
  }
  const int h = lh + small + 20;
  perPage = (foot - 34 - y) / h;
  if (perPage < 1) perPage = 1;
  if (top >= shown) top = 0;
  for (int i = top; i < shown && i < top + perPage; ++i, y += h) {
    if (!loadRecord(order[i])) continue;
    // Long titles end in dots: smaller letters for some would make the list uneven.
    dsn_text_box(static_cast<int16_t>(kit::kMargin + 6), static_cast<int16_t>(y + 8), static_cast<int16_t>(kit::inner() - 12), static_cast<int16_t>(lh),
                 record.title, ui::len(record.title), DSN_FONT_BODY, DSN_ALIGN_LEFT, 1, 0);
    ui::Str<80> s;
    s.add(record.site);
    if (record.minutes > 0) s.add(s.n > 0 ? ", " : "").add(static_cast<int>(record.minutes)).add(" min");
    if (s.n > 0) ui::text(ui::Rect{kit::kMargin + 6, y + 10 + lh, kit::inner() - 12, small}, s.c_str(), DSN_FONT_SMALL, DSN_ALIGN_LEFT);
    kit::pick(ui::Rect{kit::kMargin - 8, y + 2, kit::inner() + 16, h - 4}, kRow + i);
    ui::fill(ui::Rect{kit::kMargin, y + h - 1, kit::inner(), 1}, DSN_COLOR_BLACK);
  }
  kit::pages = shown > perPage;
  if (kit::pages) {
    ui::Str<48> s;
    s.add("Page ").add(top / perPage + 1).add(" of ").add((shown + perPage - 1) / perPage);
    ui::text(ui::Rect{kit::kMargin, foot - 31, kit::inner(), 27}, s.c_str(), DSN_FONT_SMALL);
  }
  const kit::Choice c[] = {{"SYNC", kSync, ready()}, {"SERVER", kServer, !ready()}};
  kit::footer(c, 2);
}

void drawArticle() {
  kit::begin("Article");
  const int foot = kit::footerTop();
  ui::Str<100> s;
  s.add(record.site);
  if (record.minutes > 0) s.add(s.n > 0 ? "\n" : "").add("About ").add(static_cast<int>(record.minutes)).add(record.minutes == 1 ? " minute" : " minutes");
  const int y = kit::kBarH + 20;
  const int rows = foot - 8 - 2 * kit::kRowH;
  const int note = 2 * ui::lineHeight(DSN_FONT_BODY) + 10;
  int lines = (rows - y - note - 20) / ui::lineHeight(DSN_FONT_TITLE);
  if (lines > 7) lines = 7;
  if (lines < 1) lines = 1;
  ui::text(ui::Rect{kit::kMargin, y, kit::inner(), rows - y - note - 10}, record.title, DSN_FONT_TITLE, DSN_ALIGN_CENTER, static_cast<uint8_t>(lines));
  if (s.n > 0) ui::text(ui::Rect{kit::kMargin, rows - note, kit::inner(), note}, s.c_str(), DSN_FONT_BODY, DSN_ALIGN_CENTER, 2);
  kit::row(ui::Rect{kit::kMargin, rows, kit::inner(), kit::kRowH}, "Done with it", record.id[0] != '\0' ? "archive" : "", kDone);
  kit::row(ui::Rect{kit::kMargin, rows + kit::kRowH, kit::inner(), kit::kRowH}, "Only take it off the card", "", kDelete);
  const kit::Choice c[] = {{"READ", kRead, true}};
  kit::footer(c, 1);
}

void look(const int i) {
  if (!loadRecord(i)) return;
  kit::focus = 0;
  kit::focusId = kRead;
  const int a = kit::ask(drawArticle);
  char path[160];
  bookPath(path, sizeof path, record.file, record.folder);
  if (a == kRead) {
    if (dsn_open_book(path, ui::len(path)) < 0) kit::tell("READ LATER", "The article could not be opened. Sync brings it again.");
  } else if (a == kDone) {
    dsn_fs_delete(path, ui::len(path));
    record.state = record.id[0] != '\0' ? kFinished : kFree;
    keepRecord(i);
    outcome.clear();
    if (record.state == kFinished) outcome.add("The next sync archives it on the server.");
  } else if (a == kDelete) {
    if (kit::tell("READ LATER", "Take it off the card? The next sync brings it again if it is still unread on the server.", "TAKE OFF", "KEEP") == 0) {
      dsn_fs_delete(path, ui::len(path));
      record.state = kFree;
      keepRecord(i);
    }
  }
  makeOrder();
}

void drawServer() {
  kit::begin("SERVER");
  int y = kit::kBarH + 8;
  const auto row = [&y](const char* name, const char* value, const int id) {
    kit::row(ui::Rect{kit::kMargin, y, kit::inner(), kit::kRowH}, name, value, id);
    y += kit::kRowH;
  };
  const auto set = [](const char* v) { return v[0] != '\0' ? "Set" : "None"; };
  row("Service", kNames[account.service].name, kService);
  if (account.service != later::kReadwise) {
    const char* host = account.address + (html::starts(account.address, "https://") ? 8 : 0);
    row("Address", account.address[0] != '\0' ? host : "None", kAddress);
  }
  if (account.service == later::kWallabag) {
    row("User", account.user[0] != '\0' ? account.user : "None", kUser);
    row("Password", set(account.password), kPassword);
    row("Client ID", set(account.client), kClient);
    row("Client secret", set(account.secret), kSecret);
  } else {
    row("Token", set(account.token), kToken);
  }
  ui::Str<16> n;
  n.add(account.most);
  row("Keep the newest", n.c_str(), kHowMany);
  const int foot = kit::bottom() - 8;
  const char* s = account.service == later::kWallabag  ? "wallabag gives the ID and secret under API clients management. A file server.txt from a computer is easier: see this app's page."
                  : account.service == later::kReadeck ? "Readeck makes a token in your profile, under API Tokens. A file server.txt from a computer is easier: see this app's page."
                                                       : "Get the token at readwise.io/access_token. A file server.txt from a computer is easier: see this app's page.";
  ui::text(ui::Rect{kit::kMargin, y + 10, kit::inner(), foot - y - 10}, s, DSN_FONT_SMALL, DSN_ALIGN_LEFT, 6);
}

void serverScreen() {
  kit::focus = 0;
  for (;;) {
    const int a = kit::ask(drawServer);
    if (a == kit::kBack) return;
    const int i = a == kAddress ? 0 : a == kUser ? 1 : a == kPassword ? 2 : a == kClient ? 3 : a == kSecret ? 4 : a == kToken ? 5 : -1;
    static constexpr const char* kAsk[] = {"The server's address", "The user's name", "The password", "The client ID", "The client secret", "The token"};
    if (i >= 0) {
      if (!kit::type(kAsk[i], kSettings[i].value, static_cast<unsigned>(kSettings[i].cap))) continue;
      wholeAddress();
    } else if (a == kService) {
      account.service = (account.service + 1) % later::kServices;
    } else if (a == kHowMany) {
      account.most = account.most < 10 ? 10 : account.most < 25 ? 25 : account.most < 50 ? 50 : account.most < 100 ? 100 : 10;
    }
    keepAccount();
    kit::focusId = a;
  }
}

}  // namespace

int main() {
  if (!store::path(answerPath, sizeof answerPath, "answer.tmp") || !store::path(listPath, sizeof listPath, "list.tmp")) return 1;
  readAccount();
  loadIndex();
  makeOrder();
  kit::focusId = shown > 0 ? kRow : ready() ? kSync : kServer;
  for (;;) {
    const int a = kit::ask(drawHome);
    if (a == kit::kBack) return 0;
    if (a == kit::kPageDown) {
      if (top + perPage < shown) top += perPage;
      kit::focus = 0;
    } else if (a == kit::kPageUp) {
      top = top > perPage ? top - perPage : 0;
    } else if (a == kSync) {
      syncNow();
      top = 0;
      kit::focusId = kSync;
    } else if (a == kServer) {
      serverScreen();
      kit::focusId = ready() ? kSync : kServer;
    } else if (a >= kRow) {
      const int row = a - kRow;
      look(order[row]);
      kit::focusId = kRow + (row < shown ? row : row > 0 ? row - 1 : 0);
    }
  }
}
