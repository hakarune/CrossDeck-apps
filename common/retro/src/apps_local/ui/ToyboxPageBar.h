#pragma once

// Previous and next page buttons. From CrossRetro. GPL-3.0-or-later.

#include <cstdio>

#include "ToyboxScreen.h"
#include "ToyboxTokens.h"

namespace toybox {

constexpr int16_t kPageButtonHeight = 48;
constexpr int16_t kPageButtonWidth = 132;
constexpr int16_t kPageBarHeight = kPageButtonHeight + kGutter;

constexpr int16_t kPagePrev = -1;
constexpr int16_t kPageNext = 1;

inline void pageBar(Screen& screen, const int page, const int pages, const freeink::ui::ActionId action) {
  namespace fui = freeink::ui;
  if (pages <= 1) return;
  const fui::Rect body = screen.body();
  const int16_t y = static_cast<int16_t>(body.bottom() - kPageButtonHeight);
  for (int i = 0; i < 2; ++i) {
    const bool prev = i == 0;
    const bool live = prev ? page > 0 : page + 1 < pages;
    fui::ButtonProps step;
    step.label = prev ? "< PREV" : "NEXT >";
    step.action = live ? action : fui::NO_ACTION;
    step.value = prev ? kPagePrev : kPageNext;
    step.text.font = kUiFont;
    step.text.align = fui::TextAlign::Center;
    step.styles = live ? rowStyles() : disabledStepperStyles();
    step.radius = 8;
    const int16_t x = prev ? body.x : static_cast<int16_t>(body.right() - kPageButtonWidth);
    screen.button(step, fui::makeRect(x, y, kPageButtonWidth, kPageButtonHeight));
  }
  char label[40];  // room for two full ints, so no compiler sees a truncation
  std::snprintf(label, sizeof(label), "PAGE %d OF %d", page + 1, pages);
  fui::TextStyle middle;
  middle.font = kTileFont;
  middle.align = fui::TextAlign::Center;
  const int16_t middleX = static_cast<int16_t>(body.x + kPageButtonWidth);
  const int16_t middleW = static_cast<int16_t>(body.width - 2 * kPageButtonWidth);
  screen.target().text(fui::makeRect(middleX, static_cast<int16_t>(y + (kPageButtonHeight - 22) / 2), middleW, 22),
                       label, middle);
  screen.insetContent(fui::Insets{0, 0, kPageBarHeight, 0});
}

inline int steppedTopRow(const int topRow, const int rows, const int perPage, const int step) {
  if (rows <= perPage || perPage <= 0) return 0;
  const int last = ((rows - 1) / perPage) * perPage;
  const int next = topRow + step * perPage;
  return next < 0 ? 0 : (next > last ? last : next);
}

}  // namespace toybox
