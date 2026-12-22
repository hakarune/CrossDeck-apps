// Focus Timer for CrossDeck: a countdown with a ring that empties. Ported from
// CrossRetro. GPL-3.0-or-later.
#include "deckpp.h"
#include "logic.h"

namespace {

using focustimer::Field;

enum class Page : uint8_t { Setup, Custom, Running, Paused, Alarm };
enum class Act : uint8_t {
  Preset15, Preset25, Preset60, OpenCustom, Start,
  FieldHours, FieldMinutes, FieldSeconds, Clear, Delete, UseCustom,
  Pause, Resume, End, Dismiss, Digit0,  // Digit0 + d
};

struct Button {
  ui::Rect r;
  const char* label = "";
  Act act = Act::Start;
  bool filled = false;
};

constexpr int kMargin = 24;
constexpr int kGap = 12;
constexpr int kTitleH = 72;
constexpr int kBarH = 84;
constexpr int kMaxButtons = 17;
constexpr uint32_t kWaitMs = 1000;
// One slow, clean refresh every five minutes wipes the ghosts a repaint every
// five seconds leaves.
constexpr uint32_t kCleanEveryTicks = 60;
constexpr const char* kSave = "focustimer.sav";

Page page = Page::Setup;
uint32_t selected = focustimer::DEFAULT_SECONDS;
focustimer::Timer timer;
focustimer::Entry entry;
Button buttons[kMaxButtons];
int buttonCount = 0;
int focus = 0;
uint32_t shown = 0;
uint32_t ticks = 0;
bool cleanNext = false;
char fieldText[3][4];

// The app's millisecond counter: the clock where there is one, else the waits
// added up.
uint32_t clockBase = 0;
uint32_t waitedMs = 0;

uint32_t clockNow() {
  const int32_t t = dsn_time();
  return t > 0 ? static_cast<uint32_t>(t) : 0U;
}

uint32_t nowMs() {
  if (clockBase != 0U) {
    const uint32_t t = clockNow();
    return t > clockBase ? (t - clockBase) * 1000U : 0U;
  }
  return waitedMs;
}

int bottom() { return ui::height() - ui::hintBand(); }

void save() {
  focustimer::Saved s;
  s.magic = focustimer::SAVED_MAGIC;
  s.selected = selected;
  if (page == Page::Running || page == Page::Paused) {
    s.total = timer.totalMs / 1000U;
    s.left = (timer.remainingMs(nowMs()) + 999U) / 1000U;
    if (page == Page::Running && clockBase != 0U) s.endsAt = clockNow() + s.left;
  }
  store::save(kSave, &s, sizeof s);
}

void add(const ui::Rect& r, const char* label, const Act act, const bool filled = false) {
  if (buttonCount < kMaxButtons) buttons[buttonCount++] = Button{r, label, act, filled};
}

// ---- Layout: drawing and taps both read `buttons`, so they cannot disagree ----

constexpr int kSetupRows = kTitleH + 178;
constexpr int kFieldH = 76;

void layout() {
  buttonCount = 0;
  const int full = ui::width() - 2 * kMargin;
  const int barY = bottom() - kMargin / 2 - kBarH;
  const ui::Rect bar{kMargin, barY, full, kBarH};
  switch (page) {
    case Page::Setup: {
      const int rowH = (barY - kGap - kSetupRows - 3 * kGap) / 4;
      const auto row = [&](const int i) { return ui::Rect{kMargin, kSetupRows + i * (rowH + kGap), full, rowH}; };
      add(row(0), "15 MIN", Act::Preset15, selected == 900U);
      add(row(1), "25 MIN", Act::Preset25, selected == 1500U);
      add(row(2), "60 MIN", Act::Preset60, selected == 3600U);
      add(row(3), "CUSTOM", Act::OpenCustom, selected != 900U && selected != 1500U && selected != 3600U);
      add(bar, "START", Act::Start, true);
      break;
    }
    case Page::Custom: {
      const int third = (full - 2 * kGap) / 3;
      for (int i = 0; i < 3; ++i) {
        fieldText[i][0] = static_cast<char>('0' + entry.value[i] / 10);
        fieldText[i][1] = static_cast<char>('0' + entry.value[i] % 10);
        fieldText[i][2] = '\0';
        add(ui::Rect{kMargin + i * (third + kGap), kTitleH + 8, third, kFieldH}, fieldText[i],
            static_cast<Act>(static_cast<int>(Act::FieldHours) + i), static_cast<int>(entry.active) == i);
      }
      static const char* const kKeys[12] = {"1", "2", "3", "4", "5", "6", "7", "8", "9", "CLR", "0", "DEL"};
      const int keyTop = kTitleH + 8 + kFieldH + 34;
      const int keyH = (barY - kGap - keyTop - 3 * kGap) / 4;
      for (int i = 0; i < 12; ++i) {
        const Act act = i == 9    ? Act::Clear
                        : i == 11 ? Act::Delete
                                  : static_cast<Act>(static_cast<int>(Act::Digit0) + (i == 10 ? 0 : i + 1));
        add(ui::Rect{kMargin + (i % 3) * (third + kGap), keyTop + (i / 3) * (keyH + kGap), third, keyH}, kKeys[i],
            act);
      }
      add(bar, "USE THIS TIME", Act::UseCustom, true);
      break;
    }
    case Page::Running:
      add(bar, "PAUSE", Act::Pause, true);
      break;
    case Page::Paused: {
      const int half = (full - kGap) / 2;
      add(ui::Rect{kMargin, barY, half, kBarH}, "END", Act::End);
      add(ui::Rect{kMargin + half + kGap, barY, half, kBarH}, "RESUME", Act::Resume, true);
      break;
    }
    case Page::Alarm:
      add(bar, "DONE", Act::Dismiss, true);
      break;
  }
  if (focus >= buttonCount) focus = buttonCount - 1;
}

void show(const Page next) {
  page = next;
  layout();
  focus = 0;
  // The cursor starts on what is most likely wanted.
  if (next == Page::Setup) focus = buttonCount - 1;
  if (next == Page::Custom) focus = 3;
  if (next == Page::Paused) focus = 1;
}

// ---- Behaviour ----------------------------------------------------------------

void enterAlarm() {
  timer = focustimer::Timer();
  show(Page::Alarm);
  save();
}

void beginRun(const uint32_t total, const uint32_t left) {
  clockBase = clockNow();
  waitedMs = 0;
  timer.start(total, nowMs());
  timer.leftAtStartMs = left * 1000U;
  shown = timer.shownSeconds(nowMs());
  ticks = 0;
  show(Page::Running);
}

void press(const Act act) {
  switch (act) {
    case Act::Preset15:
      selected = 900;
      save();
      break;
    case Act::Preset25:
      selected = 1500;
      save();
      break;
    case Act::Preset60:
      selected = 3600;
      save();
      break;
    case Act::OpenCustom:
      entry.setSeconds(selected);
      entry.select(Field::Minutes);
      show(Page::Custom);
      break;
    case Act::Start:
      beginRun(selected, selected);
      save();
      break;
    case Act::FieldHours:
      entry.select(Field::Hours);
      break;
    case Act::FieldMinutes:
      entry.select(Field::Minutes);
      break;
    case Act::FieldSeconds:
      entry.select(Field::Seconds);
      break;
    case Act::Clear:
      entry.clear();
      break;
    case Act::Delete:
      entry.backspace();
      break;
    case Act::UseCustom:
      if (entry.seconds() == 0U) return;  // nothing to count down
      selected = entry.seconds();
      show(Page::Setup);
      save();
      break;
    case Act::Pause:
      timer.pause(nowMs());
      shown = timer.shownSeconds(nowMs());
      show(Page::Paused);
      save();
      break;
    case Act::Resume:
      beginRun(timer.totalMs / 1000U, (timer.leftAtStartMs + 999U) / 1000U);
      save();
      break;
    case Act::End:
    case Act::Dismiss:
      timer = focustimer::Timer();
      show(Page::Setup);
      save();
      break;
    default:
      entry.digit(static_cast<uint8_t>(static_cast<int>(act) - static_cast<int>(Act::Digit0)));
      break;
  }
}

// ---- Drawing ------------------------------------------------------------------

// The time in seven-segment figures, as large as the box takes: the reader's
// own fonts stop well short of what can be read across a desk.
void drawDigit(const ui::Rect& r, const int digit, const int t) {
  static constexpr uint8_t kSegments[10] = {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F};
  const uint8_t on = kSegments[digit];
  const int half = (r.h - 3 * t) / 2;
  const ui::Rect parts[7] = {
      {r.x, r.y, r.w, t},
      {r.x + r.w - t, r.y, t, half + 2 * t},
      {r.x + r.w - t, r.y + t + half, t, half + 2 * t},
      {r.x, r.y + r.h - t, r.w, t},
      {r.x, r.y + t + half, t, half + 2 * t},
      {r.x, r.y, t, half + 2 * t},
      {r.x, r.y + t + half, r.w, t},
  };
  for (int i = 0; i < 7; ++i) {
    if (on & (1u << i)) ui::fill(parts[i], DSN_COLOR_BLACK);
  }
}

void drawTime(const ui::Rect& box, const uint32_t seconds) {
  char text[16];
  focustimer::formatClock(text, sizeof text, seconds);
  int digits = 0;
  int colons = 0;
  for (const char* c = text; *c != '\0'; ++c) (*c == ':' ? colons : digits) += 1;
  // In eighths of a digit's width: a gap after each glyph is 2, a colon is 2.
  const int units = digits * 8 + colons * 2 + (digits + colons - 1) * 2;
  int w = box.w * 8 / units;
  if (w > box.h / 2) w = box.h / 2;
  const int h = w * 2 < box.h ? w * 2 : box.h;
  const int gap = w * 2 / 8;
  const int t = w / 6 < 4 ? 4 : w / 6;
  int x = box.x + (box.w - (digits * w + colons * gap + (digits + colons - 1) * gap)) / 2;
  const int y = box.y + (box.h - h) / 2;
  for (const char* c = text; *c != '\0'; ++c) {
    if (*c == ':') {
      ui::fill(ui::Rect{x + (gap - t) / 2, y + h / 3 - t / 2, t, t}, DSN_COLOR_BLACK);
      ui::fill(ui::Rect{x + (gap - t) / 2, y + h * 2 / 3 - t / 2, t, t}, DSN_COLOR_BLACK);
      x += 2 * gap;
    } else {
      drawDigit(ui::Rect{x, y, w, h}, *c - '0', t);
      x += w + gap;
    }
  }
  dsn_describe(text, ui::len(text));
}

// Twelve segments, each 26 degrees with 4 clear between neighbours, drawn as
// three chords. kSine holds the sine of every chord's end times 1024,
// clockwise from 12 o'clock; a quarter turn on is the cosine.
constexpr int kRing = 12;
constexpr int kSteps = 4;
constexpr int16_t kSine[kRing * kSteps] = {
    36,   190,  339,  481,  543,  667,  777,  868,  904,  966,  1006,  1023,  1023,  1006,  966,  904,
    868,  777,  667,  543,  481,  339,  190,  36,   -36,  -190, -339,  -481,  -543,  -667,  -777, -868,
    -904, -966, -1006, -1023, -1023, -1006, -966, -904, -868, -777, -667, -543, -481, -339, -190, -36};

struct Point {
  int16_t x, y;
};

Point onRing(const int cx, const int cy, const int radius, const int i) {
  const int sine = kSine[i];
  const int cosine = kSine[(i + kRing) % (kRing * kSteps)];
  return Point{static_cast<int16_t>(cx + radius * sine / 1024), static_cast<int16_t>(cy - radius * cosine / 1024)};
}

void drawSegment(const int cx, const int cy, const int outer, const int inner, const int segment, const bool lit) {
  Point out[kSteps];
  Point in[kSteps];
  for (int k = 0; k < kSteps; ++k) {
    out[k] = onRing(cx, cy, outer, segment * kSteps + k);
    in[k] = onRing(cx, cy, inner, segment * kSteps + k);
  }
  const auto line = [](const Point a, const Point b) { dsn_line(a.x, a.y, b.x, b.y, 2, DSN_COLOR_BLACK); };
  for (int k = 0; k + 1 < kSteps; ++k) {
    if (lit) {
      dsn_triangle(out[k].x, out[k].y, out[k + 1].x, out[k + 1].y, in[k].x, in[k].y, DSN_COLOR_BLACK);
      dsn_triangle(in[k].x, in[k].y, out[k + 1].x, out[k + 1].y, in[k + 1].x, in[k + 1].y, DSN_COLOR_BLACK);
    } else {
      line(out[k], out[k + 1]);
      line(in[k], in[k + 1]);
    }
  }
  if (!lit) {
    line(out[0], in[0]);
    line(out[kSteps - 1], in[kSteps - 1]);
  }
}

void drawButtons() {
  const bool cursor = !ui::hasTouch();
  for (int i = 0; i < buttonCount; ++i) {
    const Button& b = buttons[i];
    if (b.filled) {
      dsn_fill_round(static_cast<int16_t>(b.r.x), static_cast<int16_t>(b.r.y), static_cast<int16_t>(b.r.w),
                     static_cast<int16_t>(b.r.h), DSN_COLOR_BLACK, 8, 15);
    } else {
      ui::frame(b.r, DSN_COLOR_BLACK, 2, 8);
    }
    if (cursor && i == focus && buttonCount > 1) {
      ui::frame(ui::Rect{b.r.x - 5, b.r.y - 5, b.r.w + 10, b.r.h + 10}, DSN_COLOR_BLACK, 3, 11);
    }
    ui::text(b.r, b.label, DSN_FONT_TITLE, DSN_ALIGN_CENTER, 1,
             static_cast<uint8_t>(DSN_TEXT_BOLD | (b.filled ? DSN_TEXT_INVERTED : 0u)));
  }
}

void draw() {
  layout();
  dsn_clear();
  ui::text(ui::Rect{0, 10, ui::width(), 52}, "FOCUS TIMER", DSN_FONT_TITLE);
  const int full = ui::width() - 2 * kMargin;
  const int barY = bottom() - kMargin / 2 - kBarH;
  switch (page) {
    case Page::Setup:
      ui::text(ui::Rect{kMargin, kTitleH, full, 40}, "FOCUS FOR");
      drawTime(ui::Rect{kMargin + 40, kTitleH + 48, full - 80, 96}, selected);
      ui::fill(ui::Rect{kMargin, kSetupRows - 18, full, 3}, DSN_COLOR_BLACK);
      break;
    case Page::Custom: {
      static const char* const kNames[3] = {"HRS", "MIN", "SEC"};
      for (int i = 0; i < 3; ++i) {
        const ui::Rect& f = buttons[i].r;
        ui::text(ui::Rect{f.x, f.y + f.h + 5, f.w, 25}, kNames[i], DSN_FONT_SMALL);
      }
      break;
    }
    case Page::Running:
    case Page::Paused: {
      const int areaH = barY - kGap - kTitleH;
      int outer = (areaH < full ? areaH : full) / 2 - 4;
      if (outer > 200) outer = 200;
      const int inner = outer - 36;
      const int cx = ui::width() / 2;
      const int cy = kTitleH + areaH / 2;
      const int lit = static_cast<int>(focustimer::ringSegmentsLeft(shown, timer.totalMs / 1000U, kRing));
      for (int i = 0; i < kRing; ++i) drawSegment(cx, cy, outer, inner, i, i >= kRing - lit);
      ui::text(ui::Rect{cx - inner / 2, cy - 98, inner, 40}, page == Page::Paused ? "PAUSED" : "FOCUS");
      drawTime(ui::Rect{cx - inner + 26, cy - 48, 2 * inner - 52, 96}, shown);
      if (page == Page::Running && clockBase == 0U) {
        ui::text(ui::Rect{cx - inner * 3 / 4, cy + 58, inner * 3 / 2, 50}, "NO CLOCK SET: THE TIME IS ROUGH",
                 DSN_FONT_SMALL, DSN_ALIGN_CENTER, 2);
      }
      break;
    }
    case Page::Alarm: {
      const ui::Rect panel{kMargin, kTitleH + 60, full, barY - kTitleH - 60 - 60};
      dsn_fill_round(static_cast<int16_t>(panel.x), static_cast<int16_t>(panel.y), static_cast<int16_t>(panel.w),
                     static_cast<int16_t>(panel.h), DSN_COLOR_BLACK, 12, 15);
      const ui::Rect card{panel.x + 24, panel.y + 24, panel.w - 48, panel.h - 48};
      dsn_fill_round(static_cast<int16_t>(card.x), static_cast<int16_t>(card.y), static_cast<int16_t>(card.w),
                     static_cast<int16_t>(card.h), DSN_COLOR_WHITE, 8, 15);
      const int mid = card.y + card.h / 2;
      ui::text(ui::Rect{card.x, mid - 100, card.w, 60}, "TIME'S UP", DSN_FONT_TITLE, DSN_ALIGN_CENTER, 1,
               DSN_TEXT_BOLD);
      drawTime(ui::Rect{card.x + 40, mid - 20, card.w - 80, 96}, selected);
      break;
    }
  }
  drawButtons();
  if (page == Page::Setup) {
    ui::hints("Exit\nSelect\nPrev\nNext");
  } else if (page == Page::Running) {
    ui::hints("End\nPause\n\n");
  } else if (page == Page::Alarm) {
    ui::hints("Back\nDone\n\n");
  } else {
    ui::hints(page == Page::Custom ? "Back\nSelect\nPrev\nNext" : "End\nSelect\nPrev\nNext");
  }
  if (cleanNext) {
    cleanNext = false;
    dsn_refresh_full();
    return;
  }
  dsn_refresh();
}

// Handles one event; false when the app should close.
bool handle(const uint32_t ev) {
  const uint32_t type = DSN_EV_TYPE(ev);
  if (type == DSN_EV_BACK) {
    if (page == Page::Setup) return false;
    if (page == Page::Custom) {
      show(Page::Setup);  // discards the typing
    } else {
      press(Act::End);
    }
  } else if (type == DSN_EV_TAP) {
    const int x = static_cast<int>(DSN_EV_X(ev));
    const int y = static_cast<int>(DSN_EV_Y(ev));
    for (int i = 0; i < buttonCount; ++i) {
      if (!buttons[i].r.contains(x, y)) continue;
      focus = i;
      press(buttons[i].act);
      break;
    }
  } else if (type == DSN_EV_CONFIRM) {
    press(buttons[focus].act);
  } else if (type == DSN_EV_NEXT) {
    focus = (focus + 1) % buttonCount;
  } else if (type == DSN_EV_PREV) {
    focus = (focus + buttonCount - 1) % buttonCount;
  }
  return true;
}

// A minute of buzzes and tones, on readers that have either, until a key.
// Returns the event that ended it, or 0.
uint32_t ring() {
  for (uint32_t elapsed = 0; elapsed < focustimer::ALARM_MAX_MS; elapsed += focustimer::ALARM_CYCLE_MS) {
    const int32_t buzz = dsn_haptic(300, 100);
    const int32_t tone = dsn_sound(1319, 300);
    if (buzz < 0 && tone < 0) return 0;
    const uint32_t ev = dsn_wait_event_timeout(focustimer::ALARM_CYCLE_MS);
    if (ev != 0U) return ev;
  }
  return 0;
}

void load() {
  focustimer::Saved s;
  if (store::load(kSave, &s, sizeof s) != static_cast<int>(sizeof s) || !focustimer::plausible(s)) s = focustimer::Saved();
  selected = s.selected;
  uint32_t left = 0;
  switch (focustimer::resumeSession(s, clockNow(), left)) {
    case focustimer::Resume::Running:
      beginRun(s.total, left);
      break;
    case focustimer::Resume::Paused:
      timer.totalMs = s.total * 1000U;
      timer.leftAtStartMs = left * 1000U;
      shown = timer.shownSeconds(0);
      show(Page::Paused);
      break;
    case focustimer::Resume::Over:
      enterAlarm();
      break;
    default:
      show(Page::Setup);
      break;
  }
}

}  // namespace

int main() {
  load();
  draw();
  for (;;) {
    uint32_t ev = 0;
    if (page == Page::Running) {
      ev = dsn_wait_event_timeout(kWaitMs);
      if (ev == 0U) waitedMs += kWaitMs;
      if (timer.finished(nowMs())) {
        enterAlarm();
        draw();
        ev = ring();
        if (ev == 0U) continue;
      } else if (ev == 0U) {
        const uint32_t now = timer.shownSeconds(nowMs());
        if (now == shown) continue;
        shown = now;
        if (++ticks % kCleanEveryTicks == 0U) cleanNext = true;
        draw();
        continue;
      }
    } else {
      ev = dsn_wait_event();
    }
    if (!handle(ev)) return 0;
    draw();
  }
}
