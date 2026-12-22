// Notes for CrossDeck: lists to tick and pages of words, kept as Markdown
// files a computer can read. After CrossRetro's Notes. GPL-3.0-or-later.
#include "kit.h"
#include "logic.h"

namespace {

enum : int { kNewList = 1, kNewPage, kMenu, kAdd, kClear, kRename, kKind, kDelete, kNote = 100, kLine = 1000 };

constexpr int kMaxNotes = 80;
constexpr int kCap = 24 * 1024;  // the longest note that opens
constexpr int kMaxLines = 64;    // rows on one page, more than fit

struct Entry {
  char name[notes::kNameMax];
  char value[20];
};

Entry entries[kMaxNotes];
int entryCount = 0;
char folder[160];  // "/notes/", or the app's own folder when the card has none
char names[8 * 1024];
char doc[kCap + 256];
int size = 0;
char current[notes::kNameMax];
bool isList = true;
kit::List deck;
kit::Pages reading;
int pageStart[200];  // where each page of a list starts
int pageAt = 0;
int pageNext = 0;

bool pathOf(char* out, const unsigned cap, const char* name, const char* ending) {
  int n = deck_append(out, 0, cap, folder);
  n = deck_append(out, n, cap, name);
  n = deck_append(out, n, cap, ending);
  return static_cast<unsigned>(n) + 1 < cap;
}

int readFile(const char* path, char* out, const int cap) {
  return dsn_fs_read(path, ui::len(path), out, static_cast<uint32_t>(cap));
}

bool writeNote(const char* name, const char* data, const int n) {
  char path[240];
  char spare[240];
  if (!pathOf(path, sizeof path, name, ".md") || !pathOf(spare, sizeof spare, name, ".part")) return false;
  // The seal goes just past the note's end in the same buffer.
  char kept[notes::kSealLength];
  char* end = const_cast<char*>(data) + n;
  deck_memcpy(kept, end, notes::kSealLength);
  deck_memcpy(end, notes::kSeal, notes::kSealLength);
  const int whole = n + notes::kSealLength;
  const bool ok = dsn_fs_write(spare, ui::len(spare), data, static_cast<uint32_t>(whole)) == whole;
  deck_memcpy(end, kept, notes::kSealLength);
  if (!ok) {
    dsn_fs_delete(spare, ui::len(spare));
    return false;
  }
  if (dsn_fs_write(path, ui::len(path), data, static_cast<uint32_t>(n)) != n) return false;
  dsn_fs_delete(spare, ui::len(spare));
  return true;
}

bool keep() {
  if (writeNote(current, doc, size)) return true;
  kit::tell("NOTES", "The note could not be written. The card may be full or missing.");
  return false;
}

bool openNote(const char* name) {
  char path[240];
  if (!pathOf(path, sizeof path, name, ".md")) return false;
  const int n = readFile(path, doc, kCap + 1);
  if (n < 0 || n > kCap) {
    kit::tell("NOTES", n < 0 ? "The note could not be read." : "This note is too long to open here: the most is 24 KB.");
    return false;
  }
  size = n;
  return true;
}

// A spare file left by a power cut: whole, it is the newer note.
void recover(const char* name) {
  char path[240];
  if (!pathOf(path, sizeof path, name, ".part")) return;
  const int n = readFile(path, doc, static_cast<int>(sizeof doc));
  if (notes::sealed(doc, n) && !writeNote(name, doc, n - notes::kSealLength)) return;
  dsn_fs_delete(path, ui::len(path));
}

void scan() {
  entryCount = 0;
  int n = dsn_fs_list(folder, ui::len(folder), names, sizeof names);
  const char* p = names;
  const char* end = names + (n > 0 ? n : 0);
  bool recovered = false;
  while (p < end) {
    const char* e = p;
    while (e < end && *e != '\n') ++e;
    const int len = static_cast<int>(e - p);
    if (len > 5 && len - 5 < notes::kNameMax && e[-5] == '.' && e[-4] == 'p' && e[-3] == 'a' && e[-2] == 'r' && e[-1] == 't') {
      char name[notes::kNameMax];
      deck_memcpy(name, p, static_cast<size_t>(len - 5));
      name[len - 5] = '\0';
      recover(name);
      recovered = true;
    }
    p = e + 1;
  }
  if (recovered) n = dsn_fs_list(folder, ui::len(folder), names, sizeof names);
  end = names + (n > 0 ? n : 0);
  for (p = names; p < end && entryCount < kMaxNotes;) {
    const char* e = p;
    while (e < end && *e != '\n') ++e;
    const int len = notes::stem(p, static_cast<int>(e - p));
    if (len > 0) {
      Entry made = {};
      deck_memcpy(made.name, p, static_cast<size_t>(len));
      int at = entryCount++;
      while (at > 0 && notes::order(entries[at - 1].name, made.name) > 0) {
        entries[at] = entries[at - 1];
        --at;
      }
      entries[at] = made;
    }
    p = e + 1;
  }
  for (int i = 0; i < entryCount; ++i) {
    char path[240];
    if (!pathOf(path, sizeof path, entries[i].name, ".md")) continue;
    const int got = readFile(path, doc, kCap);
    ui::Str<20> v;
    if (got > 0) {
      const notes::Counts c = notes::counts(doc, got);
      if (c.list) {
        v.add(c.done).add(" of ").add(c.total);
      } else {
        v.add("Note");
      }
    } else {
      v.add(got == 0 ? "Empty" : "");
    }
    deck_copy(entries[i].value, sizeof entries[i].value, v.c_str());
  }
}

const char* nameAt(const int i) { return entries[i].name; }
const char* valueAt(const int i) { return entries[i].value; }

void drawDeck() {
  kit::begin("NOTES");
  const kit::Choice c[] = {{"+ LIST", kNewList, true}, {"+ NOTE", kNewPage, true}};
  const int foot = kit::footerTop();
  if (entryCount == 0) {
    ui::text(ui::Rect{kit::kMargin, kit::kBarH, kit::inner(), foot - kit::kBarH},
             "Nothing here yet. Start a list to tick, or a note.", DSN_FONT_BODY, DSN_ALIGN_CENTER, 4);
  }
  deck.count = entryCount;
  deck.draw(kit::kBarH + 8, foot - 8, nameAt, valueAt, kNote);
  kit::footer(c, 2);
}

// The rows of one page of the list, from `from`; answers where the next page
// starts. Draws and names them when `draw`.
int rows(const int from, const int top, const int end, const bool draw) {
  const int lh = ui::lineHeight(DSN_FONT_BODY);
  const int box = 34;
  const int w = kit::inner() - box - 20;
  int y = top;
  int at = from;
  int shown = 0;
  while (at < size && shown < kMaxLines) {
    int next = 0;
    const notes::Line l = notes::line(doc, size, at, next);
    if (notes::blank(doc, l)) {
      at = next;
      continue;
    }
    const int room = end - y - 22;
    // As many lines as the words need, or as fit a page of their own.
    int h = 0;
    for (int p = l.text; p < l.end && h + lh <= end - top - 22; h += lh) {
      p += kit::lineBytes(doc + p, doc + l.end, w, DSN_FONT_BODY);
    }
    if (h > room) break;
    if (draw) {
      const ui::Rect b{kit::kMargin, y + 10 + (lh - box) / 2, box, box};
      ui::frame(b, DSN_COLOR_BLACK, 3, 6);
      if (l.checked) {
        dsn_line(static_cast<int16_t>(b.x + 8), static_cast<int16_t>(b.y + 18), static_cast<int16_t>(b.x + 15),
                 static_cast<int16_t>(b.y + 25), 4, DSN_COLOR_BLACK);
        dsn_line(static_cast<int16_t>(b.x + 15), static_cast<int16_t>(b.y + 25), static_cast<int16_t>(b.x + 27),
                 static_cast<int16_t>(b.y + 9), 4, DSN_COLOR_BLACK);
      }
      int ly = y + 10;
      for (int p = l.text; p < l.end && ly + lh <= y + 10 + h; ly += lh) {
        const int n = kit::lineBytes(doc + p, doc + l.end, w, DSN_FONT_BODY);
        int k = n;
        while (k > 0 && doc[p + k - 1] == ' ') --k;
        const int x = kit::kMargin + box + 16;
        dsn_text_box(static_cast<int16_t>(x), static_cast<int16_t>(ly), static_cast<int16_t>(w + 8), static_cast<int16_t>(lh),
                     doc + p, static_cast<uint32_t>(k), DSN_FONT_BODY, DSN_ALIGN_LEFT, 1, 0);
        if (l.checked) {
          ui::fill(ui::Rect{x, ly + lh / 2, ui::textWidth(doc + p, static_cast<unsigned>(k), DSN_FONT_BODY, 0), 2},
                   DSN_COLOR_BLACK);
        }
        p += n;
      }
      kit::pick(ui::Rect{kit::kMargin - 8, y + 2, kit::inner() + 16, h + 16}, kLine + shown);
      static_assert(kLine > kNote + kMaxNotes, "ids overlap");
    }
    y += h + 22;
    ++shown;
    at = next;
  }
  return at;
}

void drawWords(const notes::Counts& c, const int foot) {
  if (c.total == 0) {
    ui::text(ui::Rect{kit::kMargin, kit::kBarH, kit::inner(), foot - kit::kBarH}, "Empty so far.", DSN_FONT_BODY);
    return;
  }
  if (!isList) {
    reading.draw(doc, size, ui::Rect{kit::kMargin, kit::kBarH + 14, kit::inner(), foot - kit::kBarH - 24}, DSN_FONT_BODY);
    return;
  }
  ui::Str<32> s;
  s.add(c.total - c.done).add(" left of ").add(c.total);
  ui::text(ui::Rect{kit::kMargin, kit::kBarH + 6, 200, 28}, s.c_str(), DSN_FONT_SMALL, DSN_ALIGN_LEFT);
  const ui::Rect bar{kit::kMargin + 200, kit::kBarH + 14, kit::inner() - 200, 14};
  ui::frame(bar, DSN_COLOR_BLACK, 2);
  if (c.done > 0) ui::fill(ui::Rect{bar.x, bar.y, bar.w * c.done / c.total, bar.h}, DSN_COLOR_BLACK);
  const int top = kit::kBarH + 38;
  pageNext = rows(pageStart[pageAt], top, foot - 32, true);
  if (pageAt > 0 || pageNext < size) {
    kit::pages = true;
    ui::Str<24> p;
    p.add("Page ").add(pageAt + 1);
    ui::text(ui::Rect{kit::kMargin, foot - 30, kit::inner(), 26}, p.c_str(), DSN_FONT_SMALL);
  }
}

void drawNote() {
  kit::begin(current, "MENU", kMenu);
  const notes::Counts c = notes::counts(doc, size);
  drawWords(c, kit::footerTop());
  if (isList && c.done > 0) {
    const kit::Choice choices[] = {{"ADD", kAdd, true}, {"CLEAR DONE", kClear, false}};
    kit::footer(choices, 2);
  } else {
    const kit::Choice choices[] = {{isList ? "ADD" : "ADD A LINE", kAdd, true}};
    kit::footer(choices, 1);
  }
}

// The byte where the row picked on this page starts.
int lineOf(int row) {
  int next = 0;
  for (int at = pageStart[pageAt]; at < size; at = next) {
    const notes::Line l = notes::line(doc, size, at, next);
    if (notes::blank(doc, l)) continue;
    if (row-- == 0) return at;
  }
  return -1;
}

void drawMenu() {
  kit::begin(current);
  int y = kit::kBarH + 24;
  const auto add = [&](const char* label, const int id) {
    kit::button(ui::Rect{kit::kMargin, y, kit::inner(), 84}, label, id);
    y += 100;
  };
  add("RENAME", kRename);
  add(isList ? "MAKE IT A NOTE" : "MAKE IT A LIST", kKind);
  const kit::Choice c[] = {{"DELETE", kDelete, false}};
  kit::footer(c, 1);
}

bool taken(const char* name) {
  for (int i = 0; i < entryCount; ++i) {
    if (notes::order(entries[i].name, name) == 0) return true;
  }
  return false;
}

// Asks for a name no other note has.
bool askName(char* out, const char* except) {
  char typed[96];
  if (!kit::type("Its name", typed, sizeof typed)) return false;
  if (!notes::fileName(typed, out)) {
    kit::tell("NOTES", "That name cannot be used for a file.");
    return false;
  }
  if (taken(out) && !(except != nullptr && notes::order(out, except) == 0)) {
    kit::tell("NOTES", "There is already a note of that name.");
    return false;
  }
  return true;
}

// False when the note is gone.
bool menu() {
  kit::focus = 0;
  const int a = kit::ask(drawMenu);
  if (a == kRename) {
    char name[notes::kNameMax];
    if (!askName(name, current)) return true;
    if (deck_compare(name, current) == 0) return true;
    // The card holds one name in either case, so a change of case goes by way
    // of removing the old file first; the spare file keeps the note meanwhile.
    char old[240];
    pathOf(old, sizeof old, current, ".md");
    const bool sameFile = notes::order(name, current) == 0;
    if (sameFile) {
      char spare[240];
      pathOf(spare, sizeof spare, name, ".part");
      deck_memcpy(doc + size, notes::kSeal, notes::kSealLength);
      const int whole = size + notes::kSealLength;
      if (dsn_fs_write(spare, ui::len(spare), doc, static_cast<uint32_t>(whole)) != whole) return true;
      dsn_fs_delete(old, ui::len(old));
    }
    if (!writeNote(name, doc, size)) {
      kit::tell("NOTES", "The note could not be renamed.");
      return true;
    }
    if (!sameFile) dsn_fs_delete(old, ui::len(old));
    deck_copy(current, sizeof current, name);
    scan();
    openNote(current);
  } else if (a == kKind) {
    if (isList) {
      size = notes::stripBoxes(doc, size);
      isList = false;
      keep();
    } else if (notes::addBoxes(doc, size, kCap)) {
      isList = true;
      keep();
    } else {
      kit::tell("NOTES", "This note is too long to be made a list.");
    }
    pageAt = 0;
    reading.open();
  } else if (a == kDelete) {
    if (kit::tell(current, "Delete this note from the card? It cannot be brought back.", "DELETE", "KEEP") == 0) {
      char path[240];
      pathOf(path, sizeof path, current, ".md");
      dsn_fs_delete(path, ui::len(path));
      return false;
    }
  }
  return true;
}

void note() {
  pageAt = 0;
  pageStart[0] = 0;
  reading.open();
  kit::focus = 0;
  for (;;) {
    const int a = kit::ask(drawNote, isList ? "Tick" : "Select");
    if (a == kit::kBack) return;
    if (a == kit::kPageDown || a == kit::kPageUp) {
      if (!isList) {
        reading.turn(a, size);
      } else if (a == kit::kPageUp) {
        if (pageAt > 0) --pageAt;
      } else if (pageNext < size && pageAt + 1 < 200) {
        pageStart[++pageAt] = pageNext;
      }
    } else if (a == kMenu) {
      if (!menu()) return;
      kit::focusId = kMenu;
    } else if (a == kAdd) {
      // The keyboard comes back until it is left empty, so a list goes in
      // without a screen between the lines.
      char typed[256];
      bool any = false;
      while (kit::type(isList ? "Add to the list" : "Add a line", typed, sizeof typed)) {
        if (!notes::append(doc, size, kCap, typed, isList)) {
          kit::tell("NOTES", "This note is full.");
          break;
        }
        any = true;
        if (!keep()) break;
      }
      if (any) kit::focusId = kAdd;
    } else if (a == kClear) {
      size = notes::clearChecked(doc, size);
      pageAt = 0;
      keep();
    } else if (a >= kLine) {
      const int at = lineOf(a - kLine);
      if (at >= 0 && notes::toggle(doc, size, kCap, at)) keep();
    }
  }
}

}  // namespace

int main() {
  const int n = dsn_fs_list("/notes", 6, names, sizeof names);
  if (n >= 0 || n == DSN_ERR_TOO_BIG) {
    deck_copy(folder, sizeof folder, "/notes/");
  } else if (!store::path(folder, sizeof folder, "")) {
    return 1;
  }
  scan();
  for (;;) {
    const int a = kit::ask(drawDeck);
    if (a == kit::kBack) return 0;
    if (deck.turn(a)) continue;
    if (a == kNewList || a == kNewPage) {
      if (entryCount >= kMaxNotes) {
        kit::tell("NOTES", "There are 80 notes here, the most this shows. Delete one first.");
        continue;
      }
      char name[notes::kNameMax];
      if (!askName(name, nullptr)) continue;
      size = 0;
      deck_copy(current, sizeof current, name);
      isList = a == kNewList;
      if (!keep()) continue;
      note();
    } else if (a >= kNote) {
      deck_copy(current, sizeof current, entries[a - kNote].name);
      if (!openNote(current)) continue;
      const notes::Counts c = notes::counts(doc, size);
      isList = c.list || c.total == 0;
      note();
    }
    scan();
    kit::focus = 0;
  }
}
