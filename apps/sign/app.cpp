// Sign for CrossDeck: one short text across the whole screen, for a desk or a
// door. After CrossRetro's Sign. GPL-3.0-or-later.
#include "kit.h"
#include "logic.h"

namespace {

enum : int { kCustom = 1, kBackAt, kTurn, kEarlier, kLater, kShow, kTwelve, kPreset = 100, kRecent = 200 };
constexpr uint32_t kMagic = 0x314E4753u;

struct Saved {
  uint32_t magic;
  uint8_t turn;  // quarter turns clockwise
  bool twelve;
  char recent[sign::kRecents][sign::kMaxText + 1];
};

Saved saved;
char text[sign::kMaxText + 1];
bool dark = false;
int minutes = 12 * 60;

void save() { store::save("sign.sav", &saved, sizeof saved); }

const char* turnName() {
  static const char* const kNames[4] = {"UPRIGHT", "TURNED RIGHT", "UPSIDE DOWN", "TURNED LEFT"};
  return kNames[saved.turn & 3];
}

void drawMenu() {
  kit::begin("SIGN");
  const int gap = 10;
  const int w = (kit::inner() - gap) / 2;
  int recents = 0;
  while (recents < sign::kRecents && saved.recent[recents][0] != '\0') ++recents;
  const int rows = 4 + recents;
  int h = (kit::bottom() - kit::kBarH - 24 - rows * gap) / rows;
  if (h > 100) h = 100;
  int y = kit::kBarH + 14;
  for (int i = 0; i < sign::kPresetCount; ++i) {
    kit::button(ui::Rect{kit::kMargin + i % 2 * (w + gap), y, w, h}, sign::kPresets[i].text, kPreset + i,
                sign::kPresets[i].dark);
    if (i % 2 == 1) y += h + gap;
  }
  kit::button(ui::Rect{kit::kMargin + w + gap, y, w, h}, "BACK AT...", kBackAt);
  y += h + gap;
  for (int i = 0; i < recents; ++i, y += h + gap) {
    kit::button(ui::Rect{kit::kMargin, y, kit::inner(), h}, saved.recent[i], kRecent + i);
  }
  kit::button(ui::Rect{kit::kMargin, y, w, h}, "WRITE ONE", kCustom);
  kit::button(ui::Rect{kit::kMargin + w + gap, y, w, h}, turnName(), kTurn);
}

void drawBackAt() {
  kit::begin("BACK AT", saved.twelve ? "24 HOURS" : "12 HOURS", kTwelve);
  sign::backAt(minutes, saved.twelve, text);
  ui::text(ui::Rect{kit::kMargin, 200, kit::inner(), 90}, text + 8, DSN_FONT_TITLE, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
  const int w = (kit::inner() - kit::kGap) / 2;
  kit::button(ui::Rect{kit::kMargin, 320, w, 90}, "EARLIER", kEarlier);
  kit::button(ui::Rect{kit::kMargin + w + kit::kGap, 320, w, 90}, "LATER", kLater);
  const kit::Choice c[] = {{"SHOW", kShow, true}};
  kit::footer(c, 1);
}

// A filled box given in the sign's own directions, turned onto the screen.
void box(const int x, const int y, const int w, const int h, const uint8_t color) {
  const int sw = ui::width();
  const int sh = ui::height();
  ui::Rect r{x, y, w, h};
  if (saved.turn == 1) r = ui::Rect{sw - y - h, x, h, w};
  if (saved.turn == 2) r = ui::Rect{sw - x - w, sh - y - h, w, h};
  if (saved.turn == 3) r = ui::Rect{y, sh - x - w, h, w};
  ui::fill(r, color);
}

void drawSign() {
  dsn_clear();
  const bool side = (saved.turn & 1) != 0;
  const int w = side ? ui::height() : ui::width();
  const int h = side ? ui::width() : ui::height();
  const uint8_t ink = dark ? DSN_COLOR_WHITE : DSN_COLOR_BLACK;
  if (dark) {
    ui::fill(ui::Rect{0, 0, ui::width(), ui::height()}, DSN_COLOR_BLACK);
  } else {
    ui::frame(ui::Rect{8, 8, ui::width() - 16, ui::height() - 16}, DSN_COLOR_BLACK, 6, 24);
  }
  sign::Line line[sign::kMaxLines];
  int lines = 0;
  const int size = sign::fit(text, w - 60, h - 60, line, lines);
  int y = (h - (lines * 10 - 3) * size) / 2;
  for (int i = 0; i < lines; ++i, y += 10 * size) {
    int x = (w - (line[i].length * 6 - 1) * size) / 2;
    for (int k = 0; k < line[i].length; ++k, x += 6 * size) {
      const uint8_t* glyph = sign::kFont[text[line[i].start + k] - ' '];
      for (int c = 0; c < 5; ++c) {
        for (int r = 0; r < 7;) {
          if ((glyph[c] >> r & 1) == 0) {
            ++r;
            continue;
          }
          int end = r;
          while (end < 7 && (glyph[c] >> end & 1) != 0) ++end;
          box(x + c * size, y + r * size, size, (end - r) * size, ink);
          r = end;
        }
      }
    }
  }
}

void show() {
  drawSign();
  dsn_back_button(0, 0, static_cast<int16_t>(ui::width()), static_cast<int16_t>(ui::height()));
  ui::hints("\n\n\n");  // no labels over the sign
  dsn_refresh_full();
  // Any key or touch puts the sign away.
  dsn_wait_event();
}

void setBackAt() {
  DsnClock now;
  minutes = 12 * 60;
  if (dsn_clock(&now, sizeof now) >= 0) minutes = (now.hour * 60 + now.minute + 29) / 15 * 15;
  kit::focusId = kLater;
  for (;;) {
    const int a = kit::ask(drawBackAt);
    if (a == kit::kBack) return;
    if (a == kEarlier) minutes -= kit::held ? 60 : 15;
    if (a == kLater) minutes += kit::held ? 60 : 15;
    minutes = (minutes + 1440) % 1440;
    if (a == kTwelve) {
      saved.twelve = !saved.twelve;
      save();
    }
    if (a == kShow) {
      dark = false;
      show();
      return;
    }
  }
}

}  // namespace

int main() {
  if (store::load("sign.sav", &saved, sizeof saved) != static_cast<int>(sizeof saved) || saved.magic != kMagic) {
    saved = Saved{};
    saved.magic = kMagic;
  }
  for (;;) {
    const int a = kit::ask(drawMenu);
    if (a == kit::kBack) return 0;
    if (a == kTurn) {
      saved.turn = static_cast<uint8_t>((saved.turn + 1) & 3);
      save();
    } else if (a == kBackAt) {
      setBackAt();
    } else if (a == kCustom) {
      char typed[96];
      if (!kit::type("What should it say?", typed, sizeof typed)) continue;
      if (sign::normalise(typed, text) == 0) {
        kit::tell("SIGN", "A sign takes plain letters, figures and signs.");
        continue;
      }
      sign::remember(saved.recent, text);
      save();
      dark = false;
      show();
    } else if (a >= kRecent) {
      deck_copy(text, sizeof text, saved.recent[a - kRecent]);
      dark = false;
      show();
    } else if (a >= kPreset) {
      deck_copy(text, sizeof text, sign::kPresets[a - kPreset].text);
      dark = sign::kPresets[a - kPreset].dark;
      show();
    }
  }
}
