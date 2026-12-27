// The app's own picture (app_icon.h, drawn by tools/make_icons.py) on its
// opening screen: between the title and the menu, as large as there is room.
#pragma once

#include "app_icon.h"
#include "deck.h"

#define EMBLEM_GAP 8
#ifndef EMBLEM_LARGEST
#define EMBLEM_LARGEST 160
#endif

// The largest size that fits in a height with a gap above and below; 0 for none.
static inline int emblem_size(int height) {
  static const int sizes[3] = {160, 96, 48};
  for (int i = 0; i < 3; ++i) {
    if (sizes[i] <= EMBLEM_LARGEST && sizes[i] + 2 * EMBLEM_GAP <= height) return sizes[i];
  }
  return 0;
}

static inline const unsigned char* emblem_bits(int size) {
#if EMBLEM_LARGEST >= 160
  if (size == 160) return kAppIcon160;
#endif
  return size == 96 ? kAppIcon96 : kAppIcon48;
}

static inline void emblem_draw(int x, int y, int size) {
  const unsigned char* bits = emblem_bits(size);
  if (size == 0) return;
  dsn_bitmap((int16_t)x, (int16_t)y, (int16_t)size, (int16_t)size, bits, (uint32_t)(size / 8 * size), (uint16_t)size,
             (uint16_t)size, 1, 0, DSN_COLOR_BLACK, 0);
}

// For a block of a given height, such as a menu, between top and bottom: draws
// the picture above it and returns where the block starts. What is left over is
// shared out above, between and below; without room for a picture the block is
// centred.
static inline int emblem_above(int top, int bottom, int block) {
  const int room = bottom - top - block;
  const int size = emblem_size(room);
  const int gap = (room - size) / (size ? 3 : 2);
  if (gap < 0) return top;
  if (size == 0) return top + gap;
  emblem_draw((dsn_screen_width() - size) / 2, top + gap, size);
  return top + gap + size + gap;
}

// Draws the picture at y when that much height is to spare, and returns how far
// down it pushes the rest.
static inline int emblem_row(int y, int spare) {
  const int size = emblem_size(spare);
  if (size == 0) return 0;
  emblem_draw((dsn_screen_width() - size) / 2, y + EMBLEM_GAP, size);
  return size + 2 * EMBLEM_GAP;
}
