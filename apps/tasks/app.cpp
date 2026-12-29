// Tasks for CrossDeck: what there is to do, by day and by list, kept as one
// todo.txt file that a computer or a phone can read. GPL-3.0-or-later.
#include "kit.h"
#include "logic.h"
#include "sync.h"

inline void* operator new(decltype(sizeof 0), void* place) noexcept { return place; }

namespace {

using tasks::kNoDay;

enum : int {
  kAdd = 1, kClear, kMenu, kDue, kRepeat, kList, kPriority, kWords, kDelete, kTick, kNoDue, kEarlier, kLater, kNewList,
  kSync, kSyncNow, kForget, kAddress, kUser, kPassword, kInbox,
  kToday = 40, kWeek, kAll, kDone,  // the views
  kListRow = 100, kDayCell = 200, kChoice = 300, kRow = 1000, kOpen = 2000
};

constexpr int kCap = 24 * 1024;
constexpr char kSeal[] = "\n#whole";
constexpr int kSealLength = 7;
constexpr int kMaxRows = 24;  // on one page
constexpr int kBox = 34;

tasks::Task task;   // the one being looked at
tasks::Task spare;  // for everything passing

// The file and what is made of it, or while it syncs, the sync: an X4 has no
// room for both. Afterwards the file is read again.
struct Card {
  using Engine = caldav::Sync<Card>;
  int read(int which, int at, char* to, int n);
  bool write(int which, int at, const char* s, int n);
  int request(const char* head, int headSize, const char* body, int size, int to);
  void progress(int at, int of);
};
struct Plan {
  tasks::File file;
  char doc[kCap + 16];
  short shown[tasks::kItems];
  short nextOf[tasks::kItems];  // by row: the next time of a repeating task ticked just now, or -1
  short pageStart[tasks::kItems];
};
union Room {
  Plan plan;
  alignas(8) char sync[sizeof(Card::Engine)];
  char names[4 * 1024];
  constexpr Room() : names{} {}
} room;
static_assert(sizeof(Card::Engine) <= sizeof(Plan), "the sync has the room of the file");
tasks::File& file = room.plan.file;
char (&doc)[kCap + 16] = room.plan.doc;
short (&shown)[tasks::kItems] = room.plan.shown;
short (&nextOf)[tasks::kItems] = room.plan.nextOf;
short (&pageStart)[tasks::kItems] = room.plan.pageStart;
Card card;
caldav::Account account;
char folder[160];  // "/tasks/", or the app's own folder when the card has none
int32_t today = kNoDay;

int view = kToday;
int viewList = 0;  // of the lists, when view is kList
int shownCount = 0;
int pageAt = 0;
int pageNext = 0;
int openAt = -1;  // the task being looked at
int monthShown = 0;  // years * 12 + month
kit::List home;
kit::List picks;

// ---- The file ------------------------------------------------------------------

void pathOf(char* out, const unsigned cap, const char* name) {
  const int n = deck_append(out, 0, cap, folder);
  deck_append(out, n, cap, name);
}

int readFile(const char* name) {
  char path[200];
  pathOf(path, sizeof path, name);
  return dsn_fs_read(path, ui::len(path), doc, sizeof doc);
}

bool writeFile(const char* name, const int n) {
  char path[200];
  pathOf(path, sizeof path, name);
  return dsn_fs_write(path, ui::len(path), doc, static_cast<uint32_t>(n)) == n;
}

void removeFile(const char* name) {
  char path[200];
  pathOf(path, sizeof path, name);
  dsn_fs_delete(path, ui::len(path));
}

// A sealed spare goes first, so that a power cut always leaves a whole file.
bool keep() {
  deck_memcpy(doc + file.size, kSeal, kSealLength);
  if (writeFile("todo.part", file.size + kSealLength) && writeFile("todo.txt", file.size)) {
    removeFile("todo.part");
    return true;
  }
  kit::tell("TASKS", "Your tasks could not be written. The card may be full or missing.");
  return false;
}

bool sealed(const int n) {
  if (n < kSealLength) return false;
  for (int i = 0; i < kSealLength; ++i) {
    if (doc[n - kSealLength + i] != kSeal[i]) return false;
  }
  return true;
}

bool load() {
  int n = readFile("todo.part");
  if (n <= kCap + kSealLength && sealed(n)) {
    file.size = n - kSealLength;
    if (writeFile("todo.txt", file.size)) removeFile("todo.part");
  } else {
    n = readFile("todo.txt");
    if (n == DSN_ERR_TOO_BIG || n > kCap) {
      kit::tell("TASKS", "todo.txt is too long to open here: the most is 24 KB. Move old tasks to another file on a computer.");
      return false;
    }
    file.size = n > 0 ? n : 0;
  }
  file.s = doc;
  file.cap = kCap;
  file.index(spare);
  if (file.more) kit::tell("TASKS", "There are more tasks here than this shows: the first 400, in 80 lists. The others stay in the file.");
  return true;
}

void full() { kit::tell("TASKS", "There is no room for this. Clear some ticked tasks first."); }

void readClock() {
  DsnClock c;
  today = dsn_clock(&c, static_cast<uint32_t>(sizeof c)) >= 0 && c.year >= 2020 ? tasks::days(c.year, c.month, c.day) : kNoDay;
}

// Remembers for the next sync that a task was taken out here.
void bury(const char kind, const char* link) {
  if (link[0] == '\0' || account.address[0] == '\0') return;
  char s[16] = {kind, ' '};
  tasks::copy(s + 2, 12, link);
  s[12] = '\n';
  int at = 0;
  char was[13];
  while (card.read(caldav::kGoneFile, at, was, sizeof was) == static_cast<int>(sizeof was)) at += static_cast<int>(sizeof was);
  card.write(caldav::kGoneFile, at, s, 13);
}

// A repeat that only the server knows can be ticked only there.
bool tickable(const tasks::Task& t) {
  if (t.done || !tasks::same(t.repeat, "own")) return true;
  kit::tell("TASKS", "This task repeats in a way that only your server knows. Tick it there, then sync.");
  return false;
}

// ---- What a view shows -------------------------------------------------------------

bool belongs(const tasks::Item& it, const int v, const int list) {
  if (v == kDone) return it.done;
  if (it.done) return false;
  if (v == kAll) return true;
  if (v == kList) return it.list == list;
  if (it.due == kNoDay || today == kNoDay) return false;
  return it.due <= (v == kToday ? today : today + 7);
}

int countOf(const int v, const int list = 0) {
  int n = 0;
  for (int i = 0; i < file.count; ++i) n += belongs(file.items[i], v, list);
  return n;
}

void makeView() {
  shownCount = 0;
  for (int i = 0; i < file.count; ++i) {
    if (!belongs(file.items[i], view, viewList)) continue;
    int at = shownCount++;
    while (at > 0 && tasks::before(file, i, shown[at - 1])) {
      shown[at] = shown[at - 1];
      --at;
    }
    shown[at] = static_cast<short>(i);
  }
  for (short& n : nextOf) n = -1;
}

const char* nameOfList(const int l) {
  static char name[tasks::kListMax];
  if (l == 0) return "Inbox";
  tasks::listName(file.lists[l], name, sizeof name);
  return name;
}

const char* viewTitle() {
  return view == kToday ? "Today" : view == kWeek ? "Next 7 Days" : view == kAll ? "All" : view == kDone ? "Done" : nameOfList(viewList);
}

// ---- The first screen ------------------------------------------------------------------

struct HomeRow {
  int view;
  int list;
};
HomeRow homeRows[tasks::kLists + 4];
int homeCount = 0;

void makeHome() {
  homeCount = 0;
  if (today != kNoDay) {
    homeRows[homeCount++] = {kToday, 0};
    homeRows[homeCount++] = {kWeek, 0};
  }
  homeRows[homeCount++] = {kAll, 0};
  if (file.listCount > 1) {
    for (int l = 0; l < file.listCount; ++l) {
      if (countOf(kList, l) > 0) homeRows[homeCount++] = {kList, l};
    }
  }
  if (countOf(kDone) > 0) homeRows[homeCount++] = {kDone, 0};
}

const char* homeName(const int i) {
  const HomeRow& r = homeRows[i];
  return r.view == kToday ? "Today" : r.view == kWeek ? "Next 7 Days" : r.view == kAll ? "All" : r.view == kDone ? "Done" : nameOfList(r.list);
}
const char* homeValue(const int i) {
  static ui::Str<32> s;
  const HomeRow& r = homeRows[i];
  s.clear();
  if (r.view == kToday) {
    int late = 0;
    for (int k = 0; k < file.count; ++k) late += !file.items[k].done && file.items[k].due != kNoDay && file.items[k].due < today;
    if (late > 0) s.add(late).add(" late, ");
  }
  return s.add(countOf(r.view, r.list)).c_str();
}

void drawHome() {
  kit::begin("TASKS");
  const int foot = kit::footerTop();
  home.count = homeCount;
  home.draw(kit::kBarH + 8, foot - 8, homeName, homeValue, kListRow);
  const kit::Choice c[] = {{"+ TASK", kAdd, true}, {"SYNC", kSync, false}};
  kit::footer(c, 2);
}

// ---- A list of tasks ------------------------------------------------------------------------

void drawTick(const ui::Rect& b, const bool done) {
  ui::frame(b, DSN_COLOR_BLACK, 3, 6);
  if (!done) return;
  dsn_line(static_cast<int16_t>(b.x + 8), static_cast<int16_t>(b.y + 18), static_cast<int16_t>(b.x + 15),
           static_cast<int16_t>(b.y + 25), 4, DSN_COLOR_BLACK);
  dsn_line(static_cast<int16_t>(b.x + 15), static_cast<int16_t>(b.y + 25), static_cast<int16_t>(b.x + 27),
           static_cast<int16_t>(b.y + 9), 4, DSN_COLOR_BLACK);
}

// The small line under a task: when, how often, and where it belongs.
void details(const tasks::Task& t, ui::Str<160>& s) {
  char part[64];
  const auto add = [&s](const char* words) {
    if (words[0] == '\0') return;
    if (s.n > 0) s.add(", ");
    s.add(words);
  };
  if (t.due != kNoDay) {
    tasks::dayWords(t.due, today, part, sizeof part);
    add(part);
    if (t.minute >= 0) {
      tasks::Out o(part, sizeof part);
      tasks::writeTime(o, t.minute);
      s.add(" ").add(part);
    }
    if (!t.done && today != kNoDay && t.due < today) add("late");
  }
  tasks::repeatWords(t.repeat, part, sizeof part);
  add(part);
  if (view != kList && t.list[0] != '\0') {
    tasks::listName(t.list, part, sizeof part);
    add(part);
  }
  if (!t.done && t.priority != 0) {
    const char p[] = {'(', t.priority, ')', '\0'};
    if (s.n > 0) s.add(" ");
    s.add(p);
  }
}

// One page of the view from task `from`; answers where the next one starts.
int drawRows(const int from, const int top, const int end) {
  const int lh = ui::lineHeight(DSN_FONT_BODY);
  const int small = ui::lineHeight(DSN_FONT_SMALL);
  const int x = kit::kMargin + kBox + 16;
  const int w = kit::inner() - kBox - 20;
  const bool touch = ui::hasTouch();
  int y = top;
  int at = from;
  for (; at < shownCount && at - from < kMaxRows; ++at) {
    file.read(shown[at], spare);
    ui::Str<160> under;
    details(spare, under);
    const int size = tasks::length(spare.text);
    int lines = 0;
    for (int p = 0; p < size && lines < 3; ++lines) p += kit::lineBytes(spare.text + p, spare.text + size, w, DSN_FONT_BODY);
    if (lines == 0) lines = 1;
    const int h = lines * lh + (under.n > 0 ? small : 0) + 20;
    if (y + h > end && at > from) break;
    drawTick(ui::Rect{kit::kMargin, y + 10 + (lh - kBox) / 2, kBox, kBox}, spare.done);
    int p = 0;
    int ly = y + 10;
    for (int l = 0; l < lines; ++l, ly += lh) {
      int n = kit::lineBytes(spare.text + p, spare.text + size, w, DSN_FONT_BODY);
      if (l + 1 == lines && p + n < size) {  // more than fits
        n = kit::lineBytes(spare.text + p, spare.text + p + n, w - 40, DSN_FONT_BODY);
        while (n > 0 && spare.text[p + n - 1] == ' ') --n;
        tasks::copy(spare.text + p + n, 4, "...");
        n += 3;
      }
      dsn_text_box(static_cast<int16_t>(x), static_cast<int16_t>(ly), static_cast<int16_t>(w + 8), static_cast<int16_t>(lh),
                   spare.text + p, static_cast<uint32_t>(n), DSN_FONT_BODY, DSN_ALIGN_LEFT, 1, 0);
      if (spare.done) {
        int m = n;
        while (m > 0 && spare.text[p + m - 1] == ' ') --m;
        int wide = ui::textWidth(spare.text + p, static_cast<unsigned>(m), DSN_FONT_BODY, 0);
        if (wide > w) wide = w;
        ui::fill(ui::Rect{x, ly + lh / 2, wide, 2}, DSN_COLOR_BLACK);
      }
      p += n;
    }
    if (under.n > 0) {
      const int n = kit::lineBytes(under.buf, under.buf + under.n, w, DSN_FONT_SMALL);
      if (n < under.n) {
        under.n = kit::lineBytes(under.buf, under.buf + n, w - 30, DSN_FONT_SMALL);
        under.add("...");
      }
      ui::text(ui::Rect{x, ly, w, small}, under.c_str(), DSN_FONT_SMALL, DSN_ALIGN_LEFT);
    }
    if (touch) {
      kit::pick(ui::Rect{0, y, x - 6, h}, kRow + at);
      kit::pick(ui::Rect{x - 6, y, ui::width() - x + 6, h}, kOpen + at);
    } else {
      kit::pick(ui::Rect{kit::kMargin - 8, y + 2, kit::inner() + 16, h - 4}, kRow + at);
    }
    y += h;
    ui::fill(ui::Rect{kit::kMargin, y - 1, kit::inner(), 1}, DSN_COLOR_BLACK);
  }
  return at;
}

void drawView() {
  kit::begin(viewTitle());
  const int foot = kit::footerTop();
  if (shownCount == 0) {
    ui::text(ui::Rect{kit::kMargin, kit::kBarH, kit::inner(), foot - kit::kBarH},
             view == kToday ? "Nothing to do today." : "Nothing here.", DSN_FONT_BODY, DSN_ALIGN_CENTER, 3);
  } else {
    if (pageAt > 0 && pageStart[pageAt] >= shownCount) pageAt = 0;
    pageNext = drawRows(pageStart[pageAt], kit::kBarH + 2, foot - 34);
    kit::pages = pageAt > 0 || pageNext < shownCount;
    ui::Str<48> s;
    if (kit::pages) s.add("Page ").add(pageAt + 1);
    if (!ui::hasTouch()) s.add(s.n > 0 ? "  -  " : "").add("Hold Select to open a task");
    ui::text(ui::Rect{kit::kMargin, foot - 31, kit::inner(), 27}, s.c_str(), DSN_FONT_SMALL);
  }
  const bool ticked = view == kDone && shownCount > 0;
  const kit::Choice c[] = {{ticked ? "CLEAR DONE" : "+ TASK", ticked ? kClear : kAdd, !ticked}};
  kit::footer(c, 1);
}

// ---- One task ----------------------------------------------------------------------------------

void drawTask() {
  kit::begin("Task");
  const int foot = kit::footerTop();
  const int lh = ui::lineHeight(DSN_FONT_BODY);
  char part[64];
  int y = kit::kBarH + 12;
  const int rowsTop = foot - 8 - 5 * kit::kRowH;
  int lines = (rowsTop - y - 12) / lh;
  if (lines < 1) lines = 1;
  kit::page(task.text, tasks::length(task.text), 0, ui::Rect{kit::kMargin, y, kit::inner(), lines * lh}, DSN_FONT_BODY);
  y = rowsTop;
  const auto row = [&y](const char* name, const char* value, const int id) {
    kit::row(ui::Rect{kit::kMargin, y, kit::inner(), kit::kRowH}, name, value, id);
    y += kit::kRowH;
  };
  tasks::dayWords(task.due, today, part, sizeof part);
  if (task.due != kNoDay && task.minute >= 0) {
    const int n = tasks::length(part);
    part[n] = ' ';
    tasks::Out o(part + n + 1, 8);
    tasks::writeTime(o, task.minute);
  }
  row("Due", part[0] != '\0' ? part : "None", kDue);
  tasks::repeatWords(task.repeat, part, sizeof part);
  row("Repeats", part[0] != '\0' ? part : "Never", kRepeat);
  tasks::listName(task.list, part, sizeof part);
  row("List", part[0] != '\0' ? part : "Inbox", kList);
  const char p[] = {task.priority, '\0'};
  row("Priority", task.priority != 0 ? p : "None", kPriority);
  row("Write it anew", "", kWords);
  const kit::Choice c[] = {{task.done ? "NOT DONE" : "DONE", kTick, true}, {"DELETE", kDelete, false}};
  kit::footer(c, 2);
}

void drawMonth() {
  static constexpr const char* kMonths[] = {"January", "February", "March", "April", "May", "June",
                                            "July", "August", "September", "October", "November", "December"};
  static constexpr const char* kLetters[] = {"S", "M", "T", "W", "T", "F", "S"};
  const int year = monthShown / 12;
  const int month = monthShown % 12 + 1;
  ui::Str<32> title;
  title.add(kMonths[month - 1]).add(" ").add(year);
  kit::begin(title.c_str());
  kit::pages = true;
  const int foot = kit::footerTop();
  const int top = kit::kBarH + 44;
  const int w = kit::inner() / 7;
  int h = (foot - top - 8) / 6;
  if (h > 88) h = 88;
  const int32_t first = tasks::days(year, month, 1);
  const int lead = tasks::weekday(first);
  for (int i = 0; i < 7; ++i) {
    ui::text(ui::Rect{kit::kMargin + i * w, kit::kBarH + 10, w, 30}, kLetters[i], DSN_FONT_SMALL);
  }
  const int last = tasks::monthDays(year, month);
  for (int d = 1; d <= last; ++d) {
    const int cell = lead + d - 1;
    const ui::Rect r{kit::kMargin + cell % 7 * w + 2, top + cell / 7 * h + 2, w - 4, h - 4};
    const int32_t day = first + d - 1;
    const bool on = day == task.due;
    if (on) dsn_fill_round(static_cast<int16_t>(r.x), static_cast<int16_t>(r.y), static_cast<int16_t>(r.w), static_cast<int16_t>(r.h), DSN_COLOR_BLACK, 8, 15);
    if (day == today) ui::frame(r, DSN_COLOR_BLACK, 3, 8);
    ui::Str<4> s;
    s.add(d);
    ui::text(r, s.c_str(), DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, on ? DSN_TEXT_INVERTED : 0);
    kit::pick(r, kDayCell + d, on);
  }
  const kit::Choice c[] = {{"< MONTH", kEarlier, false}, {"NO DATE", kNoDue, false}, {"MONTH >", kLater, false}};
  kit::footer(c, 3);
}

// Answers whether the day was chosen.
bool chooseDay() {
  if (task.due == kNoDay && today == kNoDay) {
    kit::tell("Due", "The clock is not set. Join Wi-Fi once from the reader's settings to set it.");
    return false;
  }
  const tasks::Date from = tasks::date(task.due != kNoDay ? task.due : today);
  monthShown = from.y * 12 + from.m - 1;
  kit::focusId = kDayCell + from.d;
  for (;;) {
    const int a = kit::ask(drawMonth);
    if (a == kit::kBack) return false;
    if (a == kEarlier || a == kit::kPageUp) {
      if (monthShown > 1970 * 12) --monthShown;
      if (a == kEarlier) kit::focusId = a;
    } else if (a == kLater || a == kit::kPageDown) {
      if (monthShown < 2099 * 12 + 11) ++monthShown;
      if (a == kLater) kit::focusId = a;
    } else if (a == kNoDue) {
      task.due = kNoDay;
      task.minute = -1;
      task.repeat[0] = '\0';
      return true;
    } else if (a > kDayCell && a <= kDayCell + 31) {
      task.due = tasks::days(monthShown / 12, monthShown % 12 + 1, a - kDayCell);
      return true;
    }
  }
}

constexpr const char* kRepeats[] = {"", "1d", "1b", "1w", "2w", "1m", "3m", "1y"};
constexpr int kRepeatCount = sizeof kRepeats / sizeof kRepeats[0];
const char* repeatName(const int i) {
  static char s[32];
  tasks::repeatWords(kRepeats[i], s, sizeof s);
  if (s[0] == '\0') return "never";
  return s;
}
const char* repeatValue(const int i) { return tasks::same(kRepeats[i], task.repeat) ? "now" : ""; }
void drawRepeats() {
  kit::begin("Repeats");
  picks.count = kRepeatCount;
  picks.draw(kit::kBarH + 8, kit::bottom() - 8, repeatName, repeatValue, kChoice);
}

const char* listPickName(const int i) { return nameOfList(i); }
const char* listPickValue(const int i) { return tasks::same(file.lists[i], task.list) ? "now" : ""; }
void drawLists() {
  kit::begin("List");
  picks.count = file.listCount;
  picks.draw(kit::kBarH + 8, kit::footerTop() - 8, listPickName, listPickValue, kChoice);
  const kit::Choice c[] = {{"+ LIST", kNewList, true}};
  kit::footer(c, 1);
}

// What was picked, or a negative answer.
int pickFrom(void (*draw)()) {
  picks.top = 0;
  kit::focus = 0;
  for (;;) {
    const int a = kit::ask(draw);
    if (!picks.turn(a)) return a;
  }
}

bool chooseList() {
  const int a = pickFrom(drawLists);
  if (a >= kChoice) {
    tasks::copy(task.list, sizeof task.list, file.lists[a - kChoice]);
    return true;
  }
  if (a != kNewList) return false;
  char typed[tasks::kListMax];
  if (!kit::type("The new list's name", typed, sizeof typed)) return false;
  char word[tasks::kListMax];
  if (!tasks::listWord(typed, word)) return false;
  if (tasks::same(word, "Inbox")) word[0] = '\0';
  if (file.listAt(word, false) < 0 && file.listCount >= tasks::kLists) {
    kit::tell("List", "There are 80 lists here, the most this keeps.");
    return false;
  }
  tasks::copy(task.list, sizeof task.list, word);
  return true;
}

// The keyboard's text as task's words. False when it was left empty.
bool typeWords(const char* prompt) {
  static char typed[512];
  if (!kit::type(prompt, typed, sizeof typed)) return false;
  return tasks::oneLine(typed, task.text, sizeof task.text) > 0;
}

void look(const int i) {
  openAt = i;
  kit::focus = 0;
  for (;;) {
    file.read(openAt, task);
    const int a = kit::ask(drawTask);
    bool changed = false;
    if (a == kit::kBack) return;
    if (a == kDue) {
      changed = chooseDay();
    } else if (a == kRepeat) {
      const int r = pickFrom(drawRepeats);
      if (r >= kChoice) {
        // What repeats needs a day to repeat from.
        const bool dated = task.due != kNoDay || r == kChoice || chooseDay();
        if (dated && (task.due != kNoDay || r == kChoice)) {
          tasks::copy(task.repeat, sizeof task.repeat, kRepeats[r - kChoice]);
          changed = true;
        }
      }
    } else if (a == kList) {
      changed = chooseList();
    } else if (a == kPriority) {
      task.priority = task.priority == 0 ? 'A' : task.priority < 'C' ? static_cast<char>(task.priority + 1) : '\0';
      changed = true;
    } else if (a == kWords) {
      changed = typeWords("The task, written anew");
    } else if (a == kTick) {
      if (!tickable(task)) continue;
      tasks::toggle(file, openAt, today, spare);
      keep();
      return;
    } else if (a == kDelete) {
      const bool twin = task.link[0] != '\0' && account.address[0] != '\0' && !task.done;
      if (kit::tell("Task", twin ? "Delete this task? The next sync deletes it on your server too." : "Delete this task? It cannot be brought back.",
                    "DELETE", "KEEP") == 0) {
        bury(task.done ? 'c' : 'd', task.link);
        file.remove(openAt);
        keep();
        return;
      }
    }
    if (changed) {
      if (file.put(openAt, task)) {
        keep();
      } else {
        full();
      }
    }
    kit::focusId = a;
  }
}

// ---- Adding and ticking ------------------------------------------------------------------------------

void addTask() {
  task.clear();
  if (!typeWords("What is there to do?")) return;
  task.made = today;
  if (view == kToday && today != kNoDay) task.due = today;
  if (view == kList) tasks::copy(task.list, sizeof task.list, file.lists[viewList]);
  if (file.append(task) < 0) {
    full();
  } else {
    keep();
  }
}

// Unticking a repeating task takes its next time away again.
void tick(const int row) {
  file.read(shown[row], spare);
  if (!tickable(spare)) return;
  const int next = nextOf[row];
  nextOf[row] = -1;
  if (next >= 0) {
    char repeat[tasks::kRepeatMax];
    char link[tasks::kLinkMax];
    file.read(next, spare);
    tasks::copy(link, sizeof link, spare.link);
    tasks::copy(repeat, sizeof repeat, spare.repeat);
    file.remove(next);
    for (short& n : nextOf) n = static_cast<short>(n > next ? n - 1 : n);
    file.read(shown[row], spare);
    tasks::copy(spare.repeat, sizeof spare.repeat, repeat);
    tasks::copy(spare.link, sizeof spare.link, link);
    file.put(shown[row], spare);
  }
  nextOf[row] = static_cast<short>(tasks::toggle(file, shown[row], today, spare));
  keep();
}

void clearDone() {
  if (kit::tell("Done", "Take the ticked tasks out of the file? They cannot be brought back.", "CLEAR", "KEEP") != 0) return;
  for (int i = file.count; i-- > 0;) {
    if (!file.items[i].done) continue;
    file.read(i, spare);
    bury('c', spare.link);
    file.remove(i);
  }
  keep();
}

void showView() {
  pageAt = 0;
  pageStart[0] = 0;
  kit::focus = 0;
  makeView();
  for (;;) {
    const int a = kit::ask(drawView, "Tick");
    if (a == kit::kBack) return;
    if (a == kit::kPageDown) {
      if (pageNext < shownCount) {
        pageStart[++pageAt] = static_cast<short>(pageNext);
        kit::focus = 0;
      }
    } else if (a == kit::kPageUp) {
      if (pageAt > 0) --pageAt;
    } else if (a == kAdd) {
      addTask();
      makeView();
      kit::focusId = kAdd;
    } else if (a == kClear) {
      clearDone();
      makeView();
    } else if (a >= kOpen || (a >= kRow && kit::held)) {
      const int row = a - (a >= kOpen ? kOpen : kRow);
      look(shown[row]);
      makeView();
      kit::focusId = kRow + row;
    } else if (a >= kRow) {
      // It stays where it is, so that a slip can be undone.
      tick(a - kRow);
    }
  }
}

// ---- Sync ------------------------------------------------------------------------------------------------

void fileName(char* out, const unsigned cap, const int which) {
  static constexpr const char* kNames[] = {"todo.txt", "todo.part", "sync-a.dat", "sync-b.dat", "deleted.txt", "answer.tmp"};
  if (which < caldav::kAnswer) {
    pathOf(out, cap, kNames[which]);
    return;
  }
  ui::Str<24> s;
  s.add("answer-").add(which - caldav::kAnswer).add(".tmp");
  pathOf(out, cap, s.c_str());
}

}  // namespace

int Card::read(const int which, const int at, char* to, const int n) {
  char path[200];
  fileName(path, sizeof path, which);
  const int got = dsn_fs_read_at(path, ui::len(path), static_cast<uint32_t>(at), to, static_cast<uint32_t>(n));
  return got < 0 && at == 0 ? 0 : got;  // a file that is not there is empty
}

bool Card::write(const int which, const int at, const char* s, const int n) {
  char path[200];
  fileName(path, sizeof path, which);
  // The state's head is written last, over the blank one.
  const bool over = at > 0 || ((which == caldav::kStateA || which == caldav::kStateB) && s[0] != '\0');
  if (over) return dsn_fs_write_at(path, ui::len(path), static_cast<uint32_t>(at), s, static_cast<uint32_t>(n)) == n;
  if (n == 0) {
    dsn_fs_delete(path, ui::len(path));
    return true;
  }
  return dsn_fs_write(path, ui::len(path), s, static_cast<uint32_t>(n)) == n;
}

int Card::request(const char* head, const int headSize, const char* body, const int size, const int to) {
  char path[200];
  fileName(path, sizeof path, to);
  return dsn_request_to_sd(head, static_cast<uint32_t>(headSize), body, static_cast<uint32_t>(size), path, ui::len(path));
}

void Card::progress(const int at, const int of) {
  if (at < 0) {
    kit::busy("SYNC", "Comparing tasks...");
    return;
  }
  ui::Str<48> s;
  s.add("Reading list ").add(at + 1).add(" of ").add(of).add("...");
  kit::busy("SYNC", s.c_str());
}

namespace {

// caldav.txt: a word and its value on each line, so that it can be written on
// a computer too.
struct Setting {
  const char* name;
  char* value;
  int cap;
};
const Setting kSettings[] = {{"address", account.address, sizeof account.address},
                             {"user", account.user, sizeof account.user},
                             {"password", account.password, sizeof account.password},
                             {"home", account.home, sizeof account.home},
                             {"inbox", account.inbox, sizeof account.inbox}};

void wholeAddress() {
  if (account.address[0] == '\0' || caldav::hostEnd(account.address) > 0) return;
  tasks::copy(spare.text, sizeof spare.text, account.address);
  tasks::Out o(account.address, sizeof account.address);
  o.add("https://").add(spare.text);
}

void readAccount() {
  char path[200];
  pathOf(path, sizeof path, "caldav.txt");
  const int size = dsn_fs_read(path, ui::len(path), spare.text, sizeof spare.text);
  const char* s = spare.text;
  for (int at = 0; at < size;) {
    int end = at;
    while (end < size && s[end] != '\n') ++end;
    int stop = end;
    while (stop > at && static_cast<uint8_t>(s[stop - 1]) <= ' ') --stop;
    for (const Setting& f : kSettings) {
      const int n = tasks::length(f.name);
      if (stop - at <= n || !tasks::keyed(s + at, stop - at, f.name)) continue;
      int v = at + n;
      while (v < stop && (s[v] == ' ' || s[v] == '=' || s[v] == ':')) ++v;
      if (v > at + n) tasks::copy(f.value, f.cap, s + v, stop - v);
    }
    at = end + 1;
  }
  wholeAddress();
}

void keepAccount() {
  tasks::Out o(spare.text, sizeof spare.text);
  for (const Setting& f : kSettings) {
    if (f.value[0] != '\0') o.add(f.name).add(" = ").add(f.value).add('\n');
  }
  char path[200];
  pathOf(path, sizeof path, "caldav.txt");
  if (dsn_fs_write(path, ui::len(path), spare.text, static_cast<uint32_t>(o.n)) != o.n) {
    kit::tell("SYNC", "The settings could not be written to the card.");
  }
}

ui::Str<240> outcome;  // of the last sync

void drawSync() {
  kit::begin("SYNC");
  int y = kit::kBarH + 8;
  const auto row = [&y](const char* name, const char* value, const int id) {
    kit::row(ui::Rect{kit::kMargin, y, kit::inner(), kit::kRowH}, name, value, id);
    y += kit::kRowH;
  };
  const char* host = account.address + (caldav::starts(account.address, "https://") ? 8 : 0);
  row("Server", account.address[0] != '\0' ? host : "None", kAddress);
  row("User", account.user[0] != '\0' ? account.user : "None", kUser);
  row("Password", account.password[0] != '\0' ? "Set" : "None", kPassword);
  if (account.inbox[0] != '\0') row("Tasks without a list", "Choose again", kInbox);
  const int foot = kit::footerTop();
  const char* s = outcome.n > 0 ? outcome.c_str()
                  : account.address[0] == '\0'
                      ? "Keeps your tasks in step with a CalDAV server, such as Nextcloud, Radicale or Vikunja. Type its address, or write caldav.txt on a computer."
                  : caldav::starts(account.address, "http://")
                      ? "Without https, others on the same network could read the password."
                      : "";
  if (s[0] != '\0') ui::text(ui::Rect{kit::kMargin, y + 12, kit::inner(), foot - y - 24}, s, DSN_FONT_BODY, DSN_ALIGN_CENTER, 9);
  const kit::Choice c[] = {{"SYNC NOW", kSyncNow, true}, {"FORGET", kForget, false}};
  kit::footer(c, account.address[0] != '\0' ? 2 : 1);
}

Card::Engine* engine;  // while it syncs
const char* inboxName(const int i) { return engine->lists[i].word; }
const char* inboxValue(const int) { return ""; }
void drawInbox() {
  kit::begin("SYNC");
  ui::text(ui::Rect{kit::kMargin, kit::kBarH + 8, kit::inner(), 70}, "Which list is for tasks without a list?", DSN_FONT_BODY, DSN_ALIGN_LEFT, 2);
  picks.count = engine->listCount;
  picks.draw(kit::kBarH + 84, kit::bottom() - 8, inboxName, inboxValue, kChoice);
}

const char* troubleWords(const caldav::Trouble t) {
  switch (t) {
    case caldav::kNoAnswer: return "The server did not answer. Nothing was changed.";
    case caldav::kDenied: return "The server refused the user or the password. Some servers want an app password.";
    case caldav::kNotCalDav: return "There is no CalDAV at this address. Try the one your server gives for calendar programs.";
    case caldav::kNoLists: return "The server has no list for tasks. Make one there first.";
    default: return "The card could not be read or written. It may be full.";
  }
}

void tellOutcome(const Card::Engine& e) {
  outcome.clear();
  const auto say = [](const int n, const char* one, const char* many) {
    if (n > 0) outcome.add(outcome.n > 0 ? " " : "").add(n).add(n == 1 ? one : many);
  };
  if (e.broken) outcome.add("The connection was lost on the way. Sync again for the rest.");
  say(e.got, " task came or changed.", " tasks came or changed.");
  say(e.sent, " change was sent.", " changes were sent.");
  say(e.removed, " was deleted there.", " were deleted there.");
  if (outcome.n == 0 && e.failed + e.unlisted + e.unmoved + e.left == 0) outcome.add("All is the same on both sides.");
  say(e.failed, " could not be sent.", " could not be sent.");
  say(e.unlisted, " waits: its list is not on the server.", " wait: their list is not on the server.");
  say(e.unmoved, " could not change its list.", " could not change their list.");
  say(e.left, " did not fit here.", " did not fit here.");
}

void syncNow() {
  outcome.clear();
  if (!kit::online("SYNC")) return;
  const int size = file.size;
  readClock();
  DsnClock c;
  int minute = 0;
  int offset = 0;
  const int now = dsn_time();
  if (today != kNoDay && now > 0 && dsn_clock(&c, static_cast<uint32_t>(sizeof c)) >= 0) {
    minute = c.hour * 60 + c.minute;
    offset = static_cast<int>(today - now / 86400) * 1440 + minute - now % 86400 / 60;
    // The two were read a moment apart; zones are whole quarters of an hour.
    offset = (offset + (offset < 0 ? -7 : 7)) / 15 * 15;
  }
  engine = new (room.sync) Card::Engine(task, spare);
  Card::Engine& e = *engine;
  kit::busy("SYNC", "Asking the server for its lists...");
  e.open(card, account, offset, today, minute);
  caldav::Trouble t = e.connect();
  bool stop = false;
  if (t == caldav::kFine) {
    if (e.inbox < 0) {
      const int a = pickFrom(drawInbox);
      if (a >= kChoice) {
        e.inbox = a - kChoice;
      } else {
        stop = true;
      }
    }
    if (!stop) {
      tasks::copy(account.inbox, sizeof account.inbox, e.lists[e.inbox].href);
      keepAccount();
      t = e.work(size, tasks::kItems, kCap);
    }
  }
  if (!stop && t == caldav::kFine && e.removed > 5 && e.removed * 2 > e.removed + e.linked) {
    ui::Str<160> s;
    s.add("The server no longer has ").add(e.removed).add(" of your tasks. Take them out here too?");
    stop = kit::tell("SYNC", s.c_str(), "TAKE OUT", "KEEP") != 0;
  }
  if (!stop && t == caldav::kFine && !e.finish(kSeal)) t = caldav::kCard;
  if (!stop) {
    if (t == caldav::kFine) {
      tellOutcome(e);
    } else {
      outcome.add(troubleWords(t));
    }
  }
  char path[200];
  for (int i = caldav::kScratch; i <= caldav::kAnswer + e.listCount; ++i) {
    fileName(path, sizeof path, i);
    dsn_fs_delete(path, ui::len(path));
  }
}

// False when the tasks could not be read again.
bool syncScreen() {
  outcome.clear();
  kit::focusId = account.address[0] != '\0' ? kSyncNow : kAddress;
  for (;;) {
    const int a = kit::ask(drawSync);
    if (a == kit::kBack) return true;
    const Setting* f = a == kAddress ? &kSettings[0] : a == kUser ? &kSettings[1] : a == kPassword ? &kSettings[2] : nullptr;
    const char* prompt = a == kAddress ? "The server's address" : a == kUser ? "The user's name" : "The password";
    if (f != nullptr) {
      if (kit::type(prompt, f->value, static_cast<unsigned>(f->cap))) {
        if (a != kPassword) account.home[0] = account.inbox[0] = '\0';
        wholeAddress();
        keepAccount();
        outcome.clear();
      }
    } else if (a == kInbox) {
      account.inbox[0] = '\0';
      keepAccount();
    } else if (a == kForget) {
      if (kit::tell("SYNC", "Forget the server and the password? Your tasks stay here and there.", "FORGET", "KEEP") == 0) {
        for (const Setting& s : kSettings) s.value[0] = '\0';
        removeFile("caldav.txt");
        removeFile("deleted.txt");
        outcome.clear();
      }
    } else if (a == kSyncNow) {
      if (account.address[0] == '\0') {
        kit::tell("SYNC", "Type the server's address first.");
      } else {
        syncNow();
        if (!load()) return false;
      }
    }
    kit::focusId = a;
  }
}

}  // namespace

int main() {
  const int n = dsn_fs_list("/tasks", 6, room.names, sizeof room.names);
  if (n >= 0 || n == DSN_ERR_TOO_BIG) {
    deck_copy(folder, sizeof folder, "/tasks/");
  } else if (!store::path(folder, sizeof folder, "")) {
    return 1;
  }
  readClock();
  readAccount();
  if (!load()) return 0;
  for (;;) {
    readClock();
    makeHome();
    const int a = kit::ask(drawHome);
    if (a == kit::kBack) return 0;
    if (home.turn(a)) continue;
    if (a == kAdd) {
      view = kAll;
      addTask();
      kit::focusId = kAdd;
    } else if (a == kSync) {
      if (!syncScreen()) return 0;
      kit::focusId = kSync;
    } else if (a >= kListRow) {
      view = homeRows[a - kListRow].view;
      viewList = homeRows[a - kListRow].list;
      showView();
      kit::focus = 0;
    }
  }
}
