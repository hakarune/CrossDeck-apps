#pragma once

// What the ported activities and the main loop share. GPL-3.0-or-later.
#include <FreeInkUI.h>
#include <stdint.h>

namespace retro {

using TargetData = const freeink::ui::Interaction* (*)(const void*);
using TargetCount = int (*)(const void*);
void setTargets(const void* table, TargetData data, TargetCount count);

// A place the button frame can stop inside a larger tap area, such as one
// square of a board. Call while building the screen.
void spot(const freeink::ui::Rect& r);
void grid(const freeink::ui::Rect& r, int columns, int rows);
// Puts the frame on the spot nearest (x, y) at the next paint.
void focusAt(int x, int y);

// The activity handles the keys itself: no frame is drawn on this screen.
void ownKeys(bool own);
// The four button labels of this screen, joined by newlines.
void hints(const char* labels);

void requestUpdate();
void leave();
bool leaving();
void present();

// The bottom band the firmware uses for its button labels, kept out of the
// screen height the activities see.
int screenWidth();
int screenHeight();
bool hasTouch();

}  // namespace retro
