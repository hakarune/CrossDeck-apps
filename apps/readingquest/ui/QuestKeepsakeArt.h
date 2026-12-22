#pragma once
#include <FreeInkUIIcon.h>

#include "QuestPictures.h"
namespace questkeepsake {
inline void draw(freeink::ui::DrawTarget& target, freeink::ui::Rect r, int id) {
  if (id < 0 || unsigned(id) >= sizeof(questcard::kRequestKeepsake)) return;
  const freeink::Icon& icon = questcard::keepsake(questcard::kRequestKeepsake[id]);
  if (!icon.bits) return;
  target.bitmap(r, freeink::ui::bitmapFromIcon(icon), freeink::ui::BitmapMode::Contain,
                freeink::ui::Paint::solid(freeink::ui::Color::Black));
}
}  // namespace questkeepsake
