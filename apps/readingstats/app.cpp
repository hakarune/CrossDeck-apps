// Reading Stats for CrossDeck: this week, the streak, two weeks of minutes and
// the year's finished books, from the log the reader keeps. The screens are
// CrossRetro's Reading Stats. GPL-3.0-or-later.
#include "deckpp.h"
#include "logic.h"

namespace {

constexpr const char* kLog = "/.crosspoint/reading_sessions.jsonl";
constexpr int kMargin = 16;
constexpr int kBodyTop = 72;
constexpr int kRowH = 64;
constexpr int kDateW = 78;
constexpr int kDoorH = 56;

stats::Tally tally;
stats::Lines lines;
char buffer[4096];

bool dated = false;
bool books = false;  // the list of books, else the front page
int page = 0;
ui::Rect door;

int bottom() { return ui::height() - ui::hintBand() - 8; }
int listTop() { return kBodyTop + 34; }
int perPage() { return (bottom() - listTop()) / kRowH; }
int pageCount() { return tally.bookCount == 0 ? 1 : (tally.bookCount + perPage() - 1) / perPage(); }

void load() {
  DsnClock clock;
  dated = dsn_clock(&clock, static_cast<uint32_t>(sizeof clock)) >= 0 && clock.year >= 2020;
  // With no date nothing can be placed on a day, but the totals still stand.
  if (dated) tally.today = stats::daysFromCivil(clock.year, clock.month, clock.day);
  uint32_t offset = 0;
  for (;;) {
    const int32_t got = dsn_fs_read_at(kLog, ui::len(kLog), offset, buffer, static_cast<uint32_t>(sizeof buffer));
    if (got <= 0) return;  // the end, or no log yet
    lines.add(buffer, static_cast<size_t>(got), tally);
    offset += static_cast<uint32_t>(got);
  }
}

template <unsigned N>
void addDuration(ui::Str<N>& out, const uint32_t seconds) {
  const uint32_t minutes = seconds / 60;
  if (minutes >= 60) out.add(static_cast<int>(minutes / 60)).add(" HR");
  if (minutes >= 60 && minutes % 60 != 0) out.add(" ");
  if (minutes < 60 || minutes % 60 != 0) out.add(static_cast<int>(minutes % 60)).add(" MIN");
}

void small(const ui::Rect& r, const char* s, const uint8_t align, const uint8_t flags = 0) {
  ui::text(r, s, DSN_FONT_SMALL, align, 1, flags);
}

// Two weeks of minutes, one column a day, today on the right. This week's
// columns are solid, so the headline points at the bars it adds up.
void drawChart(const ui::Rect& box) {
  constexpr int kGap = 6;
  constexpr int kColumns = stats::kChartDays;
  const int barW = (box.w - kGap * (kColumns - 1)) / kColumns;
  const int left = box.x + (box.w - barW * kColumns - kGap * (kColumns - 1)) / 2;
  const int baseline = box.y + box.h - 30;
  const int ceiling = baseline - box.y - 27;
  const int32_t first = tally.today - (kColumns - 1);
  uint32_t peak = 60;
  for (int i = 0; i < kColumns; ++i) {
    if (tally.secondsOn(first + i) > peak) peak = tally.secondsOn(first + i);
  }
  for (int i = 0; i < kColumns; ++i) {
    const int32_t day = first + i;
    const uint32_t seconds = tally.secondsOn(day);
    const int x = left + i * (barW + kGap);
    if (seconds >= 60) {
      int h = static_cast<int>(seconds / 60 * static_cast<uint32_t>(ceiling) / (peak / 60));
      if (h > ceiling) h = ceiling;
      if (h < 3) h = 3;
      const ui::Rect bar{x, baseline - h, barW, h};
      const bool thisWeek = day >= tally.today - stats::weekday(tally.today);
      ui::fill(bar, thisWeek ? DSN_COLOR_BLACK : DSN_COLOR_LIGHT_GRAY);
      if (!thisWeek) ui::frame(bar, DSN_COLOR_BLACK);
      // Minutes, or whole hours where they are too wide for the column.
      ui::Str<8> label;
      label.add(static_cast<int>(seconds / 60));
      if (seconds >= 3600 && ui::textWidth(label.c_str(), ui::len(label.c_str()), DSN_FONT_SMALL, 0) > barW + kGap) {
        label.clear().add(static_cast<int>(seconds / 3600)).add("H");
      }
      small(ui::Rect{x - kGap / 2, bar.y - 26, barW + kGap, 25}, label.c_str(), DSN_ALIGN_CENTER);
    }
    const char letter[2] = {"SMTWTFS"[stats::weekday(day)], '\0'};
    const ui::Rect foot{x, baseline + 4, barW, 26};
    if (day == tally.today) ui::fill(foot, DSN_COLOR_BLACK);
    small(foot, letter, DSN_ALIGN_CENTER, day == tally.today ? DSN_TEXT_INVERTED : 0);
  }
  ui::fill(ui::Rect{left, baseline, box.w - 2 * (left - box.x), 1}, DSN_COLOR_BLACK);
}

void drawBook(const ui::Rect& row, const stats::Book& book, const bool rule) {
  static const char* const kMonths[] = {"JAN", "FEB", "MAR", "APR", "MAY", "JUN",
                                        "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"};
  int y = 0, m = 1, d = 1;
  stats::civilFromDays(book.day, y, m, d);
  ui::Str<12> date;
  date.add(d).add(" ").add(kMonths[m - 1]);
  small(ui::Rect{row.x, row.y, kDateW, row.h}, date.c_str(), DSN_ALIGN_LEFT);
  ui::text(ui::Rect{row.x + kDateW, row.y + 4, row.w - kDateW, row.h - 8}, book.title, DSN_FONT_BODY, DSN_ALIGN_LEFT,
           2);
  if (rule) ui::fill(ui::Rect{row.x, row.y + row.h - 1, row.w, 1}, DSN_COLOR_BLACK);
}

void drawBooksHead(const int y, const char* before) {
  const int w = ui::width() - 2 * kMargin;
  ui::Str<32> label;
  label.add(before).add(stats::yearOf(tally.today));
  small(ui::Rect{kMargin, y, w, 28}, label.c_str(), DSN_ALIGN_LEFT, DSN_TEXT_BOLD);
  if (tally.bookCount > 0) {
    ui::Str<24> count;
    count.add(tally.bookCount).add(tally.bookCount == 1 ? " BOOK" : " BOOKS");
    small(ui::Rect{kMargin, y, w, 28}, count.c_str(), DSN_ALIGN_RIGHT);
  }
  ui::fill(ui::Rect{kMargin, y + 30, w, 1}, DSN_COLOR_BLACK);
}

void drawFront() {
  const int w = ui::width() - 2 * kMargin;
  ui::Str<48> head;
  if (dated) {
    addDuration(head, tally.weekSeconds());
  } else {
    head.add("NO DATE YET");
  }
  ui::text(ui::Rect{kMargin, kBodyTop, w, 52}, head.c_str(), DSN_FONT_TITLE, DSN_ALIGN_LEFT, 1, DSN_TEXT_BOLD);
  ui::Str<48> state;
  if (dated) {
    const int run = tally.streak();
    if (run == 0) {
      state.add("NO STREAK");
    } else {
      state.add(run).add(run >= stats::kStreakWindow ? "+ DAY STREAK" : " DAY STREAK");
    }
  }
  small(ui::Rect{kMargin, kBodyTop + 54, w, 26}, dated ? "THIS WEEK" : "JOIN WI-FI TO SET THE CLOCK", DSN_ALIGN_LEFT);
  small(ui::Rect{kMargin, kBodyTop + 54, w, 26}, state.c_str(), DSN_ALIGN_RIGHT, DSN_TEXT_BOLD);
  ui::fill(ui::Rect{kMargin, kBodyTop + 86, w, 3}, DSN_COLOR_BLACK);

  ui::Str<64> total;
  total.add("ALL TIME: ");
  addDuration(total, tally.totalSeconds);
  total.add(" IN ").add(static_cast<int>(tally.sessions)).add(tally.sessions == 1 ? " SESSION" : " SESSIONS");
  const ui::Rect chart{kMargin, kBodyTop + 98, w, 200};
  if (tally.sessions == 0) {
    ui::text(ui::Rect{kMargin, chart.y + 50, w, 90}, "MINUTES READ SHOW UP HERE", DSN_FONT_BODY, DSN_ALIGN_CENTER, 2);
    return;
  }
  if (!dated) {
    small(ui::Rect{kMargin, chart.y + 6, w, 28}, total.c_str(), DSN_ALIGN_LEFT);
    return;
  }
  drawChart(chart);
  small(ui::Rect{kMargin, chart.y + chart.h + 6, w, 26}, total.c_str(), DSN_ALIGN_LEFT);

  int y = chart.y + chart.h + 40;
  drawBooksHead(y, "FINISHED IN ");
  y += 32;
  if (tally.bookCount == 0) {
    ui::text(ui::Rect{kMargin, y, w, 44}, "NONE YET", DSN_FONT_BODY, DSN_ALIGN_LEFT);
    return;
  }
  int rows = (bottom() - y) / kRowH;
  const bool more = tally.bookCount > rows;
  if (more) rows = (bottom() - y - kDoorH - 8) / kRowH;
  for (int i = 0; i < rows && i < tally.bookCount; ++i, y += kRowH) {
    drawBook(ui::Rect{kMargin, y, w, kRowH}, tally.newest(i), more || i + 1 < tally.bookCount);
  }
  if (more) {
    door = ui::Rect{kMargin, bottom() - kDoorH, w, kDoorH};
    ui::frame(door, DSN_COLOR_BLACK, 2, 8);
    ui::Str<32> label;
    label.add("ALL ").add(tally.bookCount).add(" BOOKS");
    ui::text(door, label.c_str(), DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
  }
}

void drawBooks() {
  drawBooksHead(kBodyTop, "FINISHED IN ");
  const int each = perPage();
  for (int i = 0; i < each && page * each + i < tally.bookCount; ++i) {
    const int at = page * each + i;
    drawBook(ui::Rect{kMargin, listTop() + i * kRowH, ui::width() - 2 * kMargin, kRowH}, tally.newest(at),
             i + 1 < each && at + 1 < tally.bookCount);
  }
}

void draw() {
  dsn_clear();
  door = ui::Rect();
  ui::Str<32> title;
  title.add("READING STATS");
  if (books && pageCount() > 1) title.clear().add("PAGE ").add(page + 1).add(" OF ").add(pageCount());
  ui::text(ui::Rect{0, 10, ui::width(), 52}, title.c_str(), DSN_FONT_TITLE);
  if (books) {
    drawBooks();
    ui::hints("Back\n\nPrev\nNext");
  } else {
    drawFront();
    ui::hints(door.w > 0 ? "Exit\nBooks\n\n" : "Exit\n\n\n");
  }
  dsn_refresh();
}

}  // namespace

int main() {
  load();
  draw();
  for (;;) {
    const uint32_t ev = dsn_wait_event();
    const uint32_t type = DSN_EV_TYPE(ev);
    if (!books) {
      if (type == DSN_EV_BACK) return 0;
      const bool open = type == DSN_EV_CONFIRM ||
                        (type == DSN_EV_TAP && door.contains(static_cast<int>(DSN_EV_X(ev)), static_cast<int>(DSN_EV_Y(ev))));
      if (!open || door.w == 0) continue;
      books = true;
      page = 0;
      draw();
      continue;
    }
    if (type == DSN_EV_BACK) {
      books = false;
      draw();
      continue;
    }
    const bool next = type == DSN_EV_NEXT || type == DSN_EV_SWIPE_UP;
    const bool prev = type == DSN_EV_PREV || type == DSN_EV_SWIPE_DOWN;
    const int to = page + (next ? 1 : prev ? -1 : 0);
    if (to == page || to < 0 || to >= pageCount()) continue;
    page = to;
    draw();
  }
}
