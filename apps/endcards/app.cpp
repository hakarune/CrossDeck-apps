// End Cards for CrossDeck: what comes after a book's last page, as a
// certificate, a highlight, a library card or a newspaper. GPL-3.0-or-later.
#include "app_icon.h"
#include "art.h"
#include "deckpp.h"
#include "logic.h"

namespace {

using cards::Certificate;
using cards::Highlight;
using cards::Library;
using cards::Newspaper;
using cards::Surprise;

constexpr const char* kLog = "/.crosspoint/reading_sessions.jsonl";
constexpr const char* kClippings = "/My Clippings.txt";
constexpr const char* kEvents = "app-events.jsonl";
constexpr const char* kChoice = "card";
constexpr int kCoverH = 300;
constexpr int kBarH = 76;
constexpr uint32_t kJustNow = 120;  // seconds since the last page was turned

const char* const kMonths[] = {"January", "February", "March",     "April",   "May",      "June",
                               "July",    "August",   "September", "October", "November", "December"};
const char* const kNames[] = {"Certificate", "Highlight", "Library Card", "Newspaper", "Surprise Me"};

char buffer[4096];
char bookPath[512];
char title[256];
char author[128];
cards::Record record;
cards::Lines<1200> lines;
cards::Quotes quotes;
uint8_t cover[50 * kCoverH];
int coverW = 0;
bool coverTried = false;
bool example = false;  // no book yet

bool picking = true;  // opened from the apps, not by a book's end
int chosen = Surprise;
int shown = Surprise;
int card = Certificate;  // the one Surprise Me came up with

template <typename Each>
void eachLine(const char* path, Each&& each) {
  lines.n = 0;
  lines.cut = false;
  for (uint32_t offset = 0;;) {
    const int32_t got = dsn_fs_read_at(path, ui::len(path), offset, buffer, static_cast<uint32_t>(sizeof buffer));
    if (got <= 0) return;
    lines.add(buffer, static_cast<size_t>(got), each);
    offset += static_cast<uint32_t>(got);
  }
}

// --- The book ------------------------------------------------------------------------

// The book whose end was just reached, from the line the reader left. A line
// stays too when another card is set in Settings, so an old one does not count.
void readEvent(stats::detail::Text& raw, char* room, const size_t size) {
  char path[160];
  if (!store::path(path, sizeof path, kEvents)) return;
  uint32_t when = 0;
  eachLine(path, [&](const char* line, const size_t n, const bool cut) {
    stats::detail::Text t;
    if (cut || !cards::member(line, n, "book", t) || t.n >= size) return;
    for (size_t i = 0; i < t.n; ++i) room[i] = t.at[i];
    raw.at = room;
    raw.n = t.n;
    when = cards::number(line, n, "ts");
  });
  if (raw.n == 0) return;
  store::remove(kEvents);
  const uint32_t now = static_cast<uint32_t>(dsn_time());
  if (when != 0 && (now < when || now - when > kJustNow)) raw.n = 0;
}

void findBook() {
  static char room[sizeof bookPath * 2];
  stats::detail::Text raw;
  readEvent(raw, room, sizeof room);
  picking = raw.n == 0;
  if (picking) {  // the book read last
    eachLine(kLog, [&](const char* line, const size_t n, const bool cut) {
      stats::detail::Text t;
      if (cut || !cards::member(line, n, "path", t) || t.n >= sizeof room) return;
      for (size_t i = 0; i < t.n; ++i) room[i] = t.at[i];
      raw.at = room;
      raw.n = t.n;
    });
  }
  example = raw.n == 0;
  if (example) return;
  record.book = stats::detail::hash(raw);
  // Only quotes and backslashes are escaped in a path, and neither can be in one.
  size_t n = 0;
  for (; n < raw.n && n + 1 < sizeof bookPath; ++n) bookPath[n] = raw.at[n];
  bookPath[n] = '\0';
}

// The title and author as the shelf has them: whole, and not cut as in the log.
bool fromShelf() {
  for (uint32_t first = 0; first < 24; first += 8) {
    static_assert(sizeof cover >= 8 * 1027);
    char* const rows = reinterpret_cast<char*>(cover);  // not read in yet
    const int32_t n = dsn_recent_shelf(first, 8, rows, 8 * 1027);
    if (n <= 0) return false;
    for (int32_t i = 0; i < n;) {
      const int32_t from = i;
      while (i < n && rows[i] != '\n') ++i;
      const int32_t end = i++;
      const size_t k = cards::length(bookPath);
      if (end - from <= static_cast<int32_t>(k) || rows[from + static_cast<int32_t>(k)] != '\t') continue;
      rows[end] = '\0';
      if (!cards::starts(rows + from, bookPath)) continue;
      const char* p = rows + from + k + 1;
      unsigned t = 0;
      for (; *p != '\0' && *p != '\t'; ++p) {
        if (t + 1 < sizeof title) title[t++] = *p;
      }
      title[t] = '\0';
      if (*p == '\t') ++p;
      t = 0;
      for (; *p != '\0' && *p != '\t'; ++p) {
        if (t + 1 < sizeof author) author[t++] = *p;
      }
      author[t] = '\0';
      return title[0] != '\0';
    }
  }
  return false;
}

void readQuotes(const int want) {
  quotes = cards::Quotes();
  quotes.title = record.title[0] != '\0' ? record.title : title;
  quotes.want = want;
  eachLine(kClippings, [](const char* line, const size_t n, const bool cut) { quotes.add(line, n, cut); });
}

void load() {
  findBook();
  DsnClock clock;
  if (dsn_clock(&clock, static_cast<uint32_t>(sizeof clock)) >= 0 && clock.year >= 2020) {
    record.today = stats::daysFromCivil(clock.year, clock.month, clock.day);
  }
  eachLine(kLog, [](const char* line, const size_t n, const bool cut) {
    if (!cut) record.add(line, n);
  });
  if (example) {
    deck_append(title, 0, sizeof title, "The Title of Your Book");
    deck_append(author, 0, sizeof author, "Its Author");
  } else {
    const bool shelf = fromShelf();
    if (!shelf) {
      if (record.title[0] == '\0') {
        stats::detail::Text whole;
        whole.at = bookPath;
        whole.n = cards::length(bookPath);
        stats::detail::copyTitle(title, stats::detail::fileName(whole));
      } else {
        deck_append(title, 0, sizeof title, record.title);
      }
    }
    readQuotes(-1);
    if (author[0] == '\0') deck_append(author, 0, sizeof author, quotes.author);
  }
  record.finishNow(title);
  uint8_t saved = Surprise;
  if (store::load(kChoice, &saved, 1) == 1 && saved <= Surprise) chosen = saved;
  shown = chosen;
}

// --- Drawing -------------------------------------------------------------------------

void art(const Art& a, const int x, const int y, const uint8_t turn = 0) {
  dsn_bitmap(static_cast<int16_t>(x), static_cast<int16_t>(y), static_cast<int16_t>(a.w), static_cast<int16_t>(a.h),
             a.bits, static_cast<uint32_t>((a.w + 7) / 8 * a.h), static_cast<uint16_t>(a.w),
             static_cast<uint16_t>(a.h), 1, 0, DSN_COLOR_BLACK, turn);
}

void artCentred(const Art& a, const int y) { art(a, (ui::width() - a.w) / 2, y); }

template <unsigned N>
void addDay(ui::Str<N>& out, const int32_t day) {
  int y = 0, m = 1, d = 1;
  stats::civilFromDays(day, y, m, d);
  out.add(kMonths[m - 1]).add(" ").add(d).add(", ").add(y);
}

template <unsigned N>
void addCount(ui::Str<N>& out, const int n, const char* what) {
  out.add(n).add(" ").add(what);
  if (n != 1) out.add("s");
}

// "6 hours and 20 minutes"; nothing for a book that was not read from its start.
template <unsigned N>
bool addTime(ui::Str<N>& out) {
  const int minutes = static_cast<int>(record.seconds / 60);
  if (!record.fromStart || minutes == 0) return false;
  if (minutes >= 60) addCount(out, minutes / 60, "hour");
  if (minutes >= 60 && minutes % 60 != 0) out.add(" and ");
  if (minutes % 60 != 0) addCount(out, minutes % 60, "minute");
  return true;
}

int32_t endDay() { return !picking || !record.seen ? record.today : record.lastDay; }

void drawCertificate(const ui::Rect& area) {
  const ui::Rect frame{area.x + 10, area.y + 10, area.w - 20, area.h - 20};
  ui::frame(frame, DSN_COLOR_BLACK, 4);
  ui::frame(ui::Rect{frame.x + 9, frame.y + 9, frame.w - 18, frame.h - 18}, DSN_COLOR_BLACK, 1);
  const int in = 14;
  const int right = frame.x + frame.w - in - kCorner.w;
  const int low = frame.y + frame.h - in - kCorner.h;
  art(kCorner, frame.x + in, frame.y + in, 0);
  art(kCorner, right, frame.y + in, 1);
  art(kCorner, right, low, 2);
  art(kCorner, frame.x + in, low, 3);

  const int spare = area.h - 660;
  const int gap = spare > 0 ? spare / 6 : 0;
  const int w = area.w - 100;
  int y = area.y + 78 + gap;
  artCentred(kCertificate, y);
  y += kCertificate.h + 10;
  artCentred(kOfReading, y);
  y += kOfReading.h + 16 + gap;
  ui::text(ui::Rect{50, y, w, 30}, "This certifies that the last page of", DSN_FONT_SMALL);
  y += 32;
  ui::text(ui::Rect{50, y, w, 118}, title, DSN_FONT_TITLE, DSN_ALIGN_CENTER, 3, DSN_TEXT_BOLD);
  y += 120;
  if (author[0] != '\0') {
    ui::Str<140> by;
    by.add("by ").add(author);
    ui::text(ui::Rect{50, y, w, 34}, by.c_str(), DSN_FONT_BODY);
  }
  y += 42;
  ui::Str<64> was;
  was.add("was reached");
  if (endDay() > 0) {
    was.add(" on ");
    addDay(was, endDay());
  }
  ui::text(ui::Rect{50, y, w, 30}, was.c_str(), DSN_FONT_SMALL);
  y += 30;
  ui::Str<96> time;
  if (addTime(time)) {
    time.add(" of reading");
    ui::text(ui::Rect{50, y, w, 30}, time.c_str(), DSN_FONT_SMALL);
  }
  y += 36 + gap;
  artCentred(kSeal, y);
  if (record.number > 0) {
    ui::Str<48> n;
    n.add("Book ").add(record.number).add(" of ").add(stats::yearOf(record.today));
    ui::text(ui::Rect{50, y + kSeal.h + 4, w, 28}, n.c_str(), DSN_FONT_SMALL, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
  }
}

void drawHighlight(const ui::Rect& area) {
  const int x = 36;
  const int w = area.w - 2 * x;
  art(kQuote, x, area.y + 44);
  const int top = area.y + 44 + kQuote.h + 20;
  const int foot = area.y + area.h - 148;
  const bool none = quotes.text[0] == '\0';
  ui::text(ui::Rect{x, top, w, foot - top - 16}, none ? "Nothing is highlighted in this book yet." : quotes.text,
           DSN_FONT_TITLE, DSN_ALIGN_LEFT, 14);
  ui::fill(ui::Rect{x, foot, 72, 4}, DSN_COLOR_BLACK);
  ui::text(ui::Rect{x, foot + 14, w, 64}, title, DSN_FONT_BODY, DSN_ALIGN_LEFT, 2, DSN_TEXT_BOLD);
  ui::text(ui::Rect{x, foot + 80, w, 30}, author, DSN_FONT_SMALL, DSN_ALIGN_LEFT);
}

void drawLibrary(const ui::Rect& area) {
  const ui::Rect box{area.x + 14, area.y + 14, area.w - 28, area.h - 28};
  ui::frame(box, DSN_COLOR_BLACK, 2, 14);
  dsn_fill_round(static_cast<int16_t>(area.w / 2 - 12), static_cast<int16_t>(box.y + 14), 24, 24, DSN_COLOR_BLACK, 12, 15);
  int y = box.y + 52;
  artCentred(kLibraryCard, y);
  y += kLibraryCard.h + 16;
  const int x = box.x + 18;
  const int w = box.w - 36;
  ui::text(ui::Rect{x, y, w, 62}, title, DSN_FONT_BODY, DSN_ALIGN_LEFT, 2, DSN_TEXT_BOLD);
  y += 64;
  ui::text(ui::Rect{x, y, w, 28}, author, DSN_FONT_SMALL, DSN_ALIGN_LEFT);
  y += 36;
  const int dateW = 104;
  ui::fill(ui::Rect{box.x, y, box.w, 2}, DSN_COLOR_BLACK);
  ui::text(ui::Rect{x, y + 4, dateW - 10, 28}, "DATE", DSN_FONT_SMALL, DSN_ALIGN_LEFT);
  ui::text(ui::Rect{x + dateW + 10, y + 4, w - dateW - 10, 28}, "BOOK", DSN_FONT_SMALL, DSN_ALIGN_LEFT);
  y += 34;
  ui::fill(ui::Rect{box.x, y, box.w, 2}, DSN_COLOR_BLACK);
  constexpr int kRowH = 42;
  const int bottom = box.y + box.h - 12;
  const int fits = (bottom - y) / kRowH;
  ui::fill(ui::Rect{x + dateW, y - 34, 1, fits * kRowH + 34}, DSN_COLOR_BLACK);
  // The last ones finished this year, and room for the next below the stamp.
  const int most = fits - 2 < 1 ? 1 : fits - 2;
  const int have = record.rowCount < most ? record.rowCount : most;
  int stampY = y + 4;
  for (int i = 0; i < fits; ++i, y += kRowH) {
    ui::fill(ui::Rect{box.x + 1, y + kRowH - 1, box.w - 2, 1}, DSN_COLOR_BLACK);
    if (i >= have) continue;
    const cards::Row& row = record.rows[record.rowCount - have + i];
    int year = 0, m = 1, d = 1;
    stats::civilFromDays(row.day, year, m, d);
    ui::Str<8> month;
    for (int k = 0; k < 3; ++k) {
      const char c = kMonths[m - 1][k];
      const char upper[2] = {static_cast<char>(c >= 'a' ? c - 32 : c), '\0'};
      month.add(upper);
    }
    ui::Str<16> date;
    date.add(month.c_str()).add(d < 10 ? " 0" : " ").add(d);
    const uint8_t bold = row.book == record.book ? DSN_TEXT_BOLD : 0;
    ui::text(ui::Rect{x, y, dateW - 8, kRowH}, date.c_str(), DSN_FONT_BODY, DSN_ALIGN_LEFT, 1, bold);
    ui::text(ui::Rect{x + dateW + 10, y, w - dateW - 10, kRowH}, row.title, DSN_FONT_SMALL, DSN_ALIGN_LEFT, 1, bold);
    stampY = y + kRowH + 2;
  }
  if (stampY + kStamp.h > bottom) stampY = bottom - kStamp.h;
  art(kStamp, box.x + box.w - kStamp.w - 20, stampY);
}

void drawNewspaper(const ui::Rect& area) {
  const int x = 18;
  const int w = area.w - 2 * x;
  int y = area.y + 20;
  artCentred(kMasthead, y);
  y += kMasthead.h + 10;
  ui::fill(ui::Rect{x, y, w, 3}, DSN_COLOR_BLACK);
  ui::Str<48> day;
  if (endDay() > 0) addDay(day, endDay());
  ui::Str<32> issue;
  if (record.number > 0) issue.add("No. ").add(record.number);
  ui::text(ui::Rect{x, y + 4, w, 26}, day.c_str(), DSN_FONT_SMALL, DSN_ALIGN_LEFT);
  ui::text(ui::Rect{x, y + 4, w, 26}, issue.c_str(), DSN_FONT_SMALL, DSN_ALIGN_RIGHT);
  y += 32;
  ui::fill(ui::Rect{x, y, w, 1}, DSN_COLOR_BLACK);
  static const char* const kHeads[] = {"LAST PAGE TURNED", "READER REACHES THE END", "BOOK FINISHED"};
  ui::text(ui::Rect{x, y + 8, w, 30}, kHeads[record.book % 3], DSN_FONT_BODY);
  ui::text(ui::Rect{x, y + 40, w, 118}, title, DSN_FONT_TITLE, DSN_ALIGN_CENTER, 3, DSN_TEXT_BOLD);
  y += 166;
  ui::fill(ui::Rect{x, y, w, 1}, DSN_COLOR_BLACK);
  y += 14;

  if (!coverTried) {
    coverTried = true;
    if (!example) {
      const int32_t got = dsn_book_cover(bookPath, ui::len(bookPath), kCoverH, cover, static_cast<uint32_t>(sizeof cover));
      coverW = got > 0 && (got + 7) / 8 * kCoverH <= static_cast<int32_t>(sizeof cover) ? static_cast<int>(got) : 0;
    }
  }
  // The cover at most half the page wide, and the story beside it.
  const int half = (w - 18) / 2;
  const int foot = area.y + area.h - 84;
  int pictureH = foot - y - 10 < kCoverH ? foot - y - 10 : kCoverH;
  int pictureW = coverW > 0 ? coverW * pictureH / kCoverH : half;
  if (pictureW > half) {
    pictureH = pictureH * half / pictureW;
    pictureW = half;
  }
  const ui::Rect picture{x, y, pictureW, pictureH};
  if (coverW > 0) {
    ui::picture(picture, cover, coverW, kCoverH, true);
  } else {
    dsn_bitmap(static_cast<int16_t>(picture.x + (picture.w - 160) / 2), static_cast<int16_t>(picture.y + (picture.h - 160) / 2),
               160, 160, kAppIcon160, 3200, 160, 160, 1, 0, DSN_COLOR_BLACK, 0);
  }
  ui::frame(picture, DSN_COLOR_BLACK, 2);

  ui::Str<420> story;
  ui::Str<96> time;
  if (addTime(time)) {
    story.add("After ").add(time.c_str());
    if (record.days() > 1) {
      story.add(" over ");
      addCount(story, record.days(), "day");
    }
    story.add(", a reader closed this book");
  } else {
    story.add("A reader closed this book");
  }
  if (author[0] != '\0') story.add(" by ").add(author);
  story.add(" for the last time. ");
  static const char* const kAfter[] = {"The sofa is said to be unharmed.", "The tea had long gone cold.",
                                       "Nobody heard the doorbell."};
  story.add(kAfter[(record.book / 3) % 3]);
  const int column = x + pictureW + 18;
  ui::fill(ui::Rect{column - 9, y, 1, foot - y - 10}, DSN_COLOR_BLACK);
  // From the top, as a column of print is set.
  const int columnW = x + w - column;
  int storyH = foot - y - 10;
  const int line = ui::lineHeight(DSN_FONT_BODY);
  const uint8_t font = ui::textFits(story.c_str(), columnW, storyH / line, DSN_FONT_BODY, 0) ? DSN_FONT_BODY : DSN_FONT_SMALL;
  for (int n = 1; n * ui::lineHeight(font) <= storyH; ++n) {
    if (ui::textFits(story.c_str(), columnW, n, font, 0)) {
      storyH = n * ui::lineHeight(font);
      break;
    }
  }
  ui::text(ui::Rect{column, y - 4, columnW, storyH}, story.c_str(), font, DSN_ALIGN_LEFT, 20);

  ui::fill(ui::Rect{x, foot, w, 3}, DSN_COLOR_BLACK);
  ui::Str<96> year;
  if (record.count > 0) {
    addCount(year, record.count, "book");
    year.add(" finished in ").add(stats::yearOf(record.today));
  } else {
    year.add("Another book finished");
  }
  ui::text(ui::Rect{x, foot + 8, w, 30}, year.c_str(), DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
  ui::text(ui::Rect{x, foot + 38, w, 28}, "Tomorrow: good weather for reading", DSN_FONT_SMALL);
}

// The bar under a card while one is picked.
ui::Rect barArrow(const bool right) {
  const int y = ui::height() - ui::hintBand() - kBarH;
  return ui::Rect{right ? ui::width() - 90 : 0, y, 90, kBarH};
}

void drawBar() {
  const ui::Rect left = barArrow(false);
  const ui::Rect right = barArrow(true);
  const int w = ui::width();
  ui::fill(ui::Rect{0, left.y, w, 2}, DSN_COLOR_BLACK);
  const int mid = left.y + kBarH / 2;
  for (int side = -1; side <= 1; side += 2) {
    const int x = side < 0 ? 34 : w - 34;
    dsn_triangle(static_cast<int16_t>(x + side * 9), static_cast<int16_t>(mid), static_cast<int16_t>(x - side * 7),
                 static_cast<int16_t>(mid - 12), static_cast<int16_t>(x - side * 7), static_cast<int16_t>(mid + 12),
                 DSN_COLOR_BLACK);
  }
  ui::text(ui::Rect{90, left.y + 8, right.x - 90, 34}, kNames[shown], DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
  ui::text(ui::Rect{90, left.y + 42, right.x - 90, 26},
           shown == chosen ? "In use" : ui::say("Tap to use this one", "Select to use this one"),
           DSN_FONT_SMALL);
}

// Which card is drawn, and the highlight on it: another each time.
void pick() {
  card = shown;
  if (shown == Surprise) card = cards::surprise(dsn_random() >> 8, quotes.count > 0);
  if (card == Highlight && quotes.count == 0 && !picking) card = Certificate;
  if (card == Highlight && quotes.count > 0) readQuotes(static_cast<int>((dsn_random() >> 8) % static_cast<uint32_t>(quotes.count)));
}

void draw() {
  dsn_clear();
  const ui::Rect area{0, 0, ui::width(), ui::height() - ui::hintBand() - (picking ? kBarH : 0)};
  if (card == Certificate) drawCertificate(area);
  if (card == Highlight) drawHighlight(area);
  if (card == Library) drawLibrary(area);
  if (card == Newspaper) drawNewspaper(area);
  if (picking) {
    drawBar();
    ui::hints(shown == chosen ? "Exit\n\nPrev\nNext" : "Exit\nUse\nPrev\nNext");
  } else {
    ui::hints("Done\nCards\nPrev\nNext");
  }
  dsn_refresh_full();
}

void step(const int by) {
  if (picking) {
    shown = (shown + by + Surprise + 1) % (Surprise + 1);
  } else {  // from the card that came up, past a highlight there is not
    do {
      card = (card + by + cards::Kinds) % cards::Kinds;
    } while (card == Highlight && quotes.count == 0);
    shown = card;
  }
  pick();
  draw();
}

}  // namespace

int main() {
  load();
  pick();
  draw();
  for (;;) {
    const uint32_t ev = dsn_wait_event();
    const uint32_t type = DSN_EV_TYPE(ev);
    if (type == DSN_EV_BACK) return 0;
    const int x = static_cast<int>(DSN_EV_X(ev));
    const int y = static_cast<int>(DSN_EV_Y(ev));
    if (type == DSN_EV_PREV || type == DSN_EV_SWIPE_RIGHT || (picking && type == DSN_EV_TAP && barArrow(false).contains(x, y))) {
      step(-1);
    } else if (type == DSN_EV_NEXT || type == DSN_EV_SWIPE_LEFT ||
               (picking && type == DSN_EV_TAP && barArrow(true).contains(x, y))) {
      step(1);
    } else if (type == DSN_EV_CONFIRM || type == DSN_EV_TAP) {
      if (!picking) {  // the bar comes up under the card
        picking = true;
      } else if (shown == chosen || (type == DSN_EV_TAP && y < barArrow(false).y)) {
        continue;
      } else {
        chosen = shown;
        const uint8_t saved = static_cast<uint8_t>(chosen);
        store::save(kChoice, &saved, 1);
      }
      draw();
    }
  }
}
