// Drawing a playing card: the face with its corner and centre pip, the back,
// and an empty place. Black suits solid, red suits outlined: on a one-bit
// panel that is the colour. GPL-3.0-or-later.
#pragma once

#include "cards/CardSuits.h"
#include "cards/Cards.h"
#include "deckpp.h"

namespace cardface {

inline const freeink::Icon& suitIcon(const uint8_t card, const bool big) {
  switch (cards::suitOf(card)) {
    case cards::Suit::Clubs: return big ? icon_clubSolid_46 : icon_clubSolid_18;
    case cards::Suit::Spades: return big ? icon_spadeSolid_46 : icon_spadeSolid_18;
    case cards::Suit::Hearts: return big ? icon_heartOutline_46 : icon_heartOutline_18;
    default: return big ? icon_diamondOutline_46 : icon_diamondOutline_18;
  }
}

inline void icon(const freeink::Icon& i, const int x, const int y) {
  dsn_bitmap(static_cast<int16_t>(x), static_cast<int16_t>(y), static_cast<int16_t>(i.w), static_cast<int16_t>(i.h),
             i.bits, static_cast<uint32_t>((i.w + 7) / 8 * i.h), i.w, i.h, 0, 0, DSN_COLOR_BLACK, 0);
}

inline void round(const ui::Rect& r, const uint8_t color, const uint8_t radius) {
  dsn_fill_round(static_cast<int16_t>(r.x), static_cast<int16_t>(r.y), static_cast<int16_t>(r.w),
                 static_cast<int16_t>(r.h), color, radius, 15);
}

// A card `w` wide whose visible part is `h` tall (less than the full height
// when another card covers it). `fullH` is the card's whole height.
inline void face(const uint8_t card, const int x, const int y, const int w, const int h, const int fullH) {
  const ui::Rect r{x, y, w, h};
  round(r, DSN_COLOR_WHITE, 5);
  ui::frame(r, DSN_COLOR_BLACK, 1, 5);
  ui::text(ui::Rect{x + 3, y + 2, w / 2, ui::lineHeight(DSN_FONT_SMALL)}, cards::rankLabel(cards::rankOf(card)),
           DSN_FONT_SMALL, DSN_ALIGN_LEFT, 1, DSN_TEXT_BOLD);
  icon(suitIcon(card, false), x + w - 21, y + 3);
  if (h >= fullH && fullH >= 70 && w >= 50) icon(suitIcon(card, true), x + (w - 46) / 2, y + fullH / 2 - 14);
}

inline void back(const int x, const int y, const int w, const int h) {
  const ui::Rect r{x, y, w, h};
  round(r, DSN_COLOR_DARK_GRAY, 5);
  ui::frame(r, DSN_COLOR_BLACK, 1, 5);
}

inline void empty(const int x, const int y, const int w, const int h, const char* label) {
  const ui::Rect r{x, y, w, h};
  ui::frame(r, DSN_COLOR_DARK_GRAY, 1, 5);
  if (label[0] != '\0') ui::text(r, label, DSN_FONT_SMALL, DSN_ALIGN_CENTER, 2, 0);
}

}  // namespace cardface
