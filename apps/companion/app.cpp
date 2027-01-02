// Companion for CrossDeck: a small character whose mood follows how much you
// read. The characters are from CrossPoint Reader Companion, by Joshua Miller
// (MIT, see THIRD-PARTY-NOTICES.md). GPL-3.0-or-later.
#include "app_icon.h"
#include "deckpp.h"
#include "kit.h"
#include "logic.h"
#include "sprites.h"

namespace {

using companion::kCharacter;
using companion::kCharacters;
using companion::kGoals;
using companion::kSpriteH;
using companion::kSpriteW;

constexpr const char* kLog = "/.crosspoint/reading_sessions.jsonl";
constexpr const char* kSettings = "companion.set";
constexpr int kMaxScale = 11;
constexpr uint8_t kVersion = 1;

enum { kTalk = 1, kWho, kGoal, kChoose = 100, kPickGoal = 200 };

struct Settings {
  uint8_t version = kVersion;
  uint8_t who = 0;
  uint8_t goal = companion::kDefaultGoal;
  uint8_t talk = 0;       // which line comes next
  uint16_t bestSeen = 0;  // the longest streak it has spoken of
};

Settings set;
companion::Days days;
bool clockSet = false;
companion::Mood mood = companion::Content;
bool milestone = false;
uint8_t picture[(kSpriteW * kMaxScale + 7) / 8 * kSpriteH * kMaxScale];

const char* const kMoodNames[] = {"thriving", "content", "peckish", "feeling forgotten"};

void save() { store::save(kSettings, &set, sizeof set); }

void readLog() {
  static char buffer[4096];
  uint32_t offset = 0;
  uint32_t kept = 0;
  bool skipping = false;  // a line longer than the buffer
  for (;;) {
    const int32_t got = dsn_fs_read_at(kLog, ui::len(kLog), offset, buffer + kept, static_cast<uint32_t>(sizeof buffer) - kept);
    if (got <= 0) break;
    offset += static_cast<uint32_t>(got);
    const uint32_t end = kept + static_cast<uint32_t>(got);
    uint32_t from = 0;
    for (uint32_t i = kept; i < end; ++i) {
      if (buffer[i] != '\n') continue;
      stats::Session session;
      if (!skipping && stats::parseLine(buffer + from, i - from, session)) days.add(session.day, session.seconds);
      skipping = false;
      from = i + 1;
    }
    kept = end - from;
    if (kept == sizeof buffer) {
      skipping = true;
      kept = 0;
    }
    for (uint32_t i = 0; i < kept; ++i) buffer[i] = buffer[from + i];
  }
  stats::Session session;
  if (!skipping && kept > 0 && stats::parseLine(buffer, kept, session)) days.add(session.day, session.seconds);
}

void drawSprite(const int who, const int m, const int cx, const int top, const int scale) {
  const int w = kSpriteW * scale;
  const int h = kSpriteH * scale;
  companion::enlarge(kCharacter[who].picture[m], kSpriteW, kSpriteH, scale, picture);
  ui::picture(ui::Rect{cx - w / 2, top, w, h}, picture, w, h);
}

const char* line() {
  const companion::Lines& says = kCharacter[set.who].says[milestone ? companion::Milestone : mood];
  return says.line[set.talk % says.count];
}

void stat(const int i, const int top, const int value, const char* label) {
  const int w = kit::inner() / 3;
  const int x = kit::kMargin + i * w;
  ui::Str<16> n;
  n.add(value);
  ui::text(ui::Rect{x, top, w, 44}, n.c_str(), DSN_FONT_TITLE);
  ui::text(ui::Rect{x, top + 46, w, 30}, label, DSN_FONT_SMALL);
}

void drawHome() {
  kit::begin("Companion");
  const kit::Choice choices[] = {{"Talk", kTalk, false}, {"Character", kWho, false}, {"Goal", kGoal, false}};
  const int foot = kit::footer(choices, 3);

  const int statsTop = foot - 96;
  const int barTop = statsTop - 58;
  const int bubbleTop = kit::kBarH + 18;
  const int bubbleH = 104;
  const int nameTop = barTop - 46;
  const ui::Rect bubble{kit::kMargin, bubbleTop, kit::inner(), bubbleH};
  ui::frame(bubble, DSN_COLOR_BLACK, 3, 20);
  ui::text(ui::Rect{bubble.x + 18, bubble.y + 10, bubble.w - 36, bubble.h - 20}, line(), DSN_FONT_BODY, DSN_ALIGN_CENTER, 3);
  // The bubble opens into its tail.
  const int tail = ui::width() / 2 - 70;
  const int under = bubbleTop + bubbleH;
  ui::fill(ui::Rect{tail + 2, under - 3, 26, 3}, DSN_COLOR_WHITE);
  dsn_line(static_cast<int16_t>(tail), static_cast<int16_t>(under - 2), static_cast<int16_t>(tail + 24),
           static_cast<int16_t>(under + 22), 3, DSN_COLOR_BLACK);
  dsn_line(static_cast<int16_t>(tail + 24), static_cast<int16_t>(under + 22), static_cast<int16_t>(tail + 29),
           static_cast<int16_t>(under - 2), 3, DSN_COLOR_BLACK);

  const int room = nameTop - under - 30;
  int scale = room / kSpriteH;
  if (scale > kMaxScale) scale = kMaxScale;
  if (scale < 1) scale = 1;
  const int top = under + 26 + (room - scale * kSpriteH) / 2;
  drawSprite(set.who, mood, ui::width() / 2, top, scale);
  if (ui::hasTouch()) kit::pick(ui::Rect{kit::kMargin, bubbleTop, kit::inner(), nameTop - bubbleTop}, kTalk);

  ui::Str<64> name;
  name.add(kCharacter[set.who].name).add(" is ").add(kMoodNames[mood]);
  ui::text(ui::Rect{kit::kMargin, nameTop, kit::inner(), 40}, name.c_str(), DSN_FONT_BODY);

  if (!clockSet) {
    ui::text(ui::Rect{kit::kMargin, barTop, kit::inner(), foot - barTop - 12},
             "Set the reader's clock to see your minutes and your streak: without it the days cannot be told apart.",
             DSN_FONT_SMALL, DSN_ALIGN_CENTER, 4);
    return;
  }
  const int goal = kGoals[set.goal];
  const int minutes = days.minutes();
  const ui::Rect bar{kit::kMargin, barTop, kit::inner(), 18};
  ui::frame(bar, DSN_COLOR_BLACK, 2, 0);
  ui::fill(ui::Rect{bar.x + 4, bar.y + 4, (bar.w - 8) * (minutes < goal ? minutes : goal) / goal, bar.h - 8}, DSN_COLOR_BLACK);
  ui::Str<48> of;
  if (minutes >= goal) {
    of.add("Goal of ").add(goal).add(" minutes reached");
  } else {
    of.add(goal - minutes).add(goal - minutes == 1 ? " minute" : " minutes").add(" to today's goal");
  }
  ui::text(ui::Rect{kit::kMargin, barTop + 22, kit::inner(), 30}, of.c_str(), DSN_FONT_SMALL);
  const int streak = days.streak();
  const int best = days.best();
  stat(0, statsTop + 6, minutes, "min today");
  stat(1, statsTop + 6, streak, streak == 1 ? "day in a row" : "days in a row");
  stat(2, statsTop + 6, best, "longest");
}

void drawCharacters() {
  kit::begin("Who keeps you company?");
  const int top = kit::kBarH + 10;
  const int h = (kit::bottom() - top - 10) / kCharacters;
  for (int i = 0; i < kCharacters; ++i) {
    const ui::Rect r{kit::kMargin, top + i * h, kit::inner(), h - 10};
    ui::frame(r, DSN_COLOR_BLACK, static_cast<uint8_t>(i == set.who ? 5 : 2), 14);
    int scale = (r.h - 16) / kSpriteH;
    if (scale < 1) scale = 1;
    if (scale > 4) scale = 4;
    const int w = kSpriteW * scale;
    drawSprite(i, companion::Thriving, r.x + 20 + w / 2, r.y + (r.h - kSpriteH * scale) / 2, scale);
    const int x = r.x + w + 44;
    ui::text(ui::Rect{x, r.y + r.h / 2 - 42, r.x + r.w - x - 16, 44}, kCharacter[i].name, DSN_FONT_TITLE, DSN_ALIGN_LEFT);
    ui::Str<40> kind;
    kind.add("the ").add(kCharacter[i].kind);
    if (i == set.who) kind.add(", with you now");
    ui::text(ui::Rect{x, r.y + r.h / 2 + 4, r.x + r.w - x - 16, 32}, kind.c_str(), DSN_FONT_SMALL, DSN_ALIGN_LEFT);
    kit::pick(r, kChoose + i);
  }
}

void drawGoals() {
  kit::begin("Goal for a day");
  int y = kit::kBarH + 8;
  for (int i = 0; i < companion::kGoalCount; ++i, y += kit::kRowH) {
    ui::Str<24> name;
    name.add(kGoals[i]).add(" minutes");
    kit::row(ui::Rect{kit::kMargin, y, kit::inner(), kit::kRowH}, name.c_str(), i == set.goal ? "Now" : "", kPickGoal + i,
             i == set.goal);
  }
  ui::text(ui::Rect{kit::kMargin, y + 16, kit::inner(), 130},
           "With this much reading in a day your companion thrives. Two minutes are enough to keep the streak.",
           DSN_FONT_SMALL, DSN_ALIGN_LEFT, 4);
}

void feel() { mood = companion::moodOf(days, clockSet, kGoals[set.goal]); }

}  // namespace

extern "C" int main() {
  Settings read;
  if (store::load(kSettings, &read, sizeof read) == static_cast<int>(sizeof read) && read.version == kVersion &&
      read.who < kCharacters && read.goal < companion::kGoalCount) {
    set = read;
  }
  DsnClock clock;
  clockSet = dsn_clock(&clock, static_cast<uint32_t>(sizeof clock)) >= 0 && clock.year >= 2020;
  days.start(clockSet ? stats::daysFromCivil(clock.year, clock.month, clock.day) : 0);
  if (clockSet) readLog();
  feel();
  milestone = clockSet && companion::isMilestone(days, set.bestSeen);
  if (clockSet) set.bestSeen = static_cast<uint16_t>(days.best());
  ++set.talk;
  save();

  kit::finish = true;
  for (;;) {
    switch (kit::ask(drawHome)) {
      case kit::kBack:
        save();
        return 0;
      case kTalk:
        milestone = false;
        ++set.talk;
        break;
      case kWho: {
        kit::focusId = kChoose + set.who;
        const int id = kit::ask(drawCharacters);
        if (id >= kChoose && id < kChoose + kCharacters) {
          set.who = static_cast<uint8_t>(id - kChoose);
          save();
        }
        kit::finish = true;
        kit::focusId = kWho;
        break;
      }
      case kGoal: {
        kit::focusId = kPickGoal + set.goal;
        const int id = kit::ask(drawGoals);
        if (id >= kPickGoal && id < kPickGoal + companion::kGoalCount) {
          set.goal = static_cast<uint8_t>(id - kPickGoal);
          feel();
          save();
        }
        kit::focusId = kGoal;
        break;
      }
      default:
        break;
    }
  }
}
