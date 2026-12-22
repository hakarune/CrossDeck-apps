#pragma once

#include <FreeInkUIIcon.h>

#include <algorithm>
#include <cstdio>

#include "../ui/ToyboxScreen.h"
#include "PetStrings.h"
#include "kit/ExtraIcons.h"
#include "kit/PetSdkCompat.h"
#include "kit/PixelMenu.h"

namespace petdash {
namespace fui = freeink::ui;
inline constexpr auto ink = fui::Paint::solid(fui::Color::Black);
inline constexpr auto paper = fui::Paint::solid(fui::Color::White);
inline void chevron(fui::DrawTarget& target, fui::Rect rect, bool inverse = false, bool previous = false) {
  const auto paint = inverse ? paper : ink;
  const int cx = rect.x + rect.width / 2, cy = rect.y + rect.height / 2, direction = previous ? -1 : 1;
  target.line({int16_t(cx - direction * 4), int16_t(cy - 9)}, {int16_t(cx + direction * 5), int16_t(cy)}, 3, paint);
  target.line({int16_t(cx + direction * 5), int16_t(cy)}, {int16_t(cx - direction * 4), int16_t(cy + 9)}, 3, paint);
}
inline void action(fui::DrawTarget& target, fui::Rect rect, const char* label, const freeink::Icon* mark = nullptr,
                   bool primary = false, int font = petpixel::kBody) {
  petlight::surface(target, rect, primary ? ink : paper);
  petlight::outline(target, rect, ink, 2);
  const int side = std::min(48, int(rect.height) - 24);
  if (mark)
    target.bitmap(fui::makeRect(rect.x + 18, rect.y + (rect.height - side) / 2, side, side), fui::bitmapFromIcon(*mark),
                  fui::BitmapMode::Contain, primary ? paper : ink);
  const int left = mark ? side + 36 : 18;
  petpixel::text(target, fui::makeRect(rect.x + left, rect.y + 8, rect.width - left - 46, rect.height - 16), label,
                 font, primary ? fui::Color::White : fui::Color::Black);
  chevron(target, fui::makeRect(rect.right() - 40, rect.y, 28, rect.height), primary);
}
inline void action(toybox::Screen& screen, fui::Rect rect, const char* label, fui::ActionId id,
                   const freeink::Icon* mark = nullptr, bool primary = false, int value = 0) {
  primary = petsdk::buttonSelected(screen.frame(), id, value, primary);
  action(screen.target(), rect, label, mark, primary);
  screen.frame().hit(rect, id, value, fui::InputTouch);
}
inline void text(toybox::Screen& s, fui::Rect r, const char* value, int font = petpixel::kSmall,
                 fui::TextAlign align = fui::TextAlign::Center, bool inverse = false) {
  petpixel::text(s.target(), r, value, font, inverse ? fui::Color::White : fui::Color::Black, align);
}
inline void prose(toybox::Screen& screen, fui::Rect rect, const char* value,
                  fui::TextAlign align = fui::TextAlign::Center, int lines = 1) {
  fui::TextStyle style;
  style.font = 4;
  style.align = align;
  style.maxLines = lines;
  rect.height = std::max(int(rect.height), int(screen.target().lineHeight(4)) * lines);
  screen.target().text(rect, value, style);
}
inline void frame(toybox::Screen& s, fui::Rect r, int weight = petpixel::kBorder) {
  s.target().stroke(r, ink, petchrome::lightHeader ? std::max(1, weight - 1) : weight, petlight::radius());
}
inline void icon(toybox::Screen& s, fui::Rect r, const freeink::Icon& value, bool inverse = false) {
  s.target().bitmap(r, fui::bitmapFromIcon(value), fui::BitmapMode::Contain, inverse ? paper : ink);
}
inline void hit(toybox::Screen& s, fui::Rect r, fui::ActionId action, int value = 0) {
  s.frame().hit(r, action, value, fui::InputTouch);
}
inline void button(toybox::Screen& s, fui::Rect r, const char* label, fui::ActionId action, int value = 0,
                   bool filled = false, const freeink::Icon* mark = nullptr, int font = petpixel::kSmall) {
  filled = petsdk::buttonSelected(s.frame(), action, value, filled);
  const int radius = petchrome::lightHeader ? petlight::kControlRadius : 0;
  if (filled)
    s.target().fill(r, petchrome::lightHeader ? petlight::selected : ink, radius);
  else
    s.target().stroke(r, ink, petchrome::lightHeader ? 1 : petpixel::kBorder, radius);
  hit(s, r, action, value);
  if (mark) {
    const int side = std::min(36, int(r.height) - 12);
    icon(s, fui::makeRect(r.x + 12, r.y + (r.height - side) / 2, side, side), *mark, filled);
    r.x += side + 24;
    r.width -= side + 36;
  }
  text(s, r.inset(fui::Insets{0, 8, 0, 8}), label, font, fui::TextAlign::Center, filled);
}
inline fui::Rect segment(toybox::Screen& s, fui::Rect band, int index, int count, const char* label,
                         fui::ActionId action, int value, bool selected, int font = petpixel::kSmall) {
  const auto r = petlight::segmentRect(band, index, count);
  if (!petchrome::lightHeader) {
    button(s, r, label, action, value, selected, nullptr, font);
    return r;
  }
  selected = petsdk::buttonSelected(s.frame(), action, value, selected);
  petlight::segment(s.target(), band, index, count, selected);
  hit(s, r, action, value);
  text(s, r.inset({0, 8, 0, 8}), label, font, fui::TextAlign::Center, selected);
  return r;
}
inline void bar(toybox::Screen& s, fui::Rect r, uint64_t value, uint64_t total) {
  frame(s, r, 2);
  const int width = total ? int(uint64_t(std::max(0, r.width - 6)) * std::min(value, total) / total) : 0;
  if (width)
    s.target().fill(fui::makeRect(r.x + 3, r.y + 3, width, r.height - 6),
                    petchrome::lightHeader ? petlight::selected : ink);
}
inline void check(toybox::Screen& s, fui::Rect r, bool checked) {
  if (checked) {
    petlight::surface(s.target(), r, ink);
    icon(s, r.inset(fui::Insets{5, 5, 5, 5}), pet_extra_check_32, true);
  } else
    frame(s, r, petpixel::kBorder);
}
}  // namespace petdash
