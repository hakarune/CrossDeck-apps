// Calculator for CrossDeck. The engine is CrossRetro's. GPL-3.0-or-later.
#include "CalcEngine.h"
#include "kit.h"

namespace {

using calc::Key;

struct Cap {
  Key key;
  const char* label;
};
constexpr Cap kPad[20] = {
    {Key::ClearAll, "AC"}, {Key::Backspace, "DEL"}, {Key::Percent, "%"}, {Key::Div, "\xC3\xB7"},
    {Key::D7, "7"},        {Key::D8, "8"},          {Key::D9, "9"},      {Key::Mul, "\xC3\x97"},
    {Key::D4, "4"},        {Key::D5, "5"},          {Key::D6, "6"},      {Key::Sub, "-"},
    {Key::D1, "1"},        {Key::D2, "2"},          {Key::D3, "3"},      {Key::Add, "+"},
    {Key::Negate, "+/-"},  {Key::D0, "0"},          {Key::Dot, "."},     {Key::Equals, "="},
};

calc::Engine* engine;

void draw() {
  kit::begin("CALCULATOR");
  const int w = kit::inner();
  ui::text(ui::Rect{kit::kMargin, kit::kBarH + 8, w, 40}, engine->pending(), DSN_FONT_BODY, DSN_ALIGN_RIGHT);
  ui::text(ui::Rect{kit::kMargin, kit::kBarH + 52, w, 64}, engine->display(), DSN_FONT_TITLE, DSN_ALIGN_RIGHT, 1,
           DSN_TEXT_BOLD);
  const int top = kit::kBarH + 124;
  ui::fill(ui::Rect{kit::kMargin, top, w, 3}, DSN_COLOR_BLACK);
  const int gap = 10;
  const int cw = (w - 3 * gap) / 4;
  const int ch = (kit::bottom() - 12 - top - 16 - 4 * gap) / 5;
  for (int i = 0; i < 20; ++i) {
    const ui::Rect r{kit::kMargin + i % 4 * (cw + gap), top + 16 + i / 4 * (ch + gap), cw, ch};
    kit::button(r, kPad[i].label, i, kPad[i].key == Key::Equals, DSN_FONT_TITLE);
  }
}

}  // namespace

int main() {
  calc::Engine e;
  engine = &e;
  kit::focusId = 9;  // the 5, in the middle of the digits
  for (;;) {
    const int a = kit::ask(draw, "Press");
    if (a == kit::kBack) return 0;
    if (a >= 0) e.press(kPad[a].key);
  }
}
