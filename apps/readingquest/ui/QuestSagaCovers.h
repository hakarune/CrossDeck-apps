#pragma once
#include <FreeInkUI.h>

#include <algorithm>

#include "QuestPictures.h"
namespace questcover {
inline void draw(freeink::ui::DrawTarget& target, freeink::ui::Rect area, unsigned index) {
  namespace fui = freeink::ui;
  const uint8_t* cover = questcard::cover(index);
  if (!cover || area.empty()) return;
  const int width = std::min(int(area.width), int(area.height) * 176 / 112), height = width * 112 / 176;
  if (!width || !height) return;
  const int left = area.x + (area.width - width) / 2, top = area.y + (area.height - height) / 2;
  static constexpr fui::Paint PAINTS[] = {
      fui::Paint::solid(fui::Color::White), fui::Paint::dither(fui::Color::LightGray),
      fui::Paint::dither(fui::Color::DarkGray), fui::Paint::solid(fui::Color::Black)};
  for (int y = 0; y < height; ++y) {
    const int row = y * 112 / height * 44;
    int start = 0, previous = -1;
    for (int x = 0; x <= width; ++x) {
      const int sourceX = x < width ? x * 176 / width : 0;
      const int value = x < width ? (cover[row + sourceX / 4] >> (6 - sourceX % 4 * 2)) & 3 : -1;
      if (value != previous) {
        if (previous > 0) target.fill(fui::makeRect(left + start, top + y, x - start, 1), PAINTS[previous]);
        start = x;
        previous = value;
      }
    }
  }
}
}  // namespace questcover
