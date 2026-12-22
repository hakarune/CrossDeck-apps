#pragma once

// The names of CrossRetro's theme an activity may use. The main loop asks the
// firmware for the button labels, so drawButtonHints has nothing to do.
// GPL-3.0-or-later.
#include <GfxRenderer.h>

struct Rect {
  int x = 0;
  int y = 0;
  int width = 0;
  int height = 0;
};

struct RetroGui {
  void drawButtonHints(GfxRenderer&, const char*, const char*, const char*, const char*) const {}
};
inline constexpr RetroGui GUI;
