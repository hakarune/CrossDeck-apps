#pragma once

// Placing text by its visible height. From CrossRetro. GPL-3.0-or-later.

#include <FreeInkUI.h>
#include <Icon.h>

#include <cstdint>

#include "ToyboxTokens.h"

namespace toybox {

struct InkBand {
  int16_t lineHeight = 0;
  int16_t top = 0;     // line-box top to cap top
  int16_t height = 0;  // cap top to baseline
};

inline InkBand inkBand(const freeink::ui::DrawTarget& target, const freeink::ui::FontId font) {
  InkBand band;
  band.lineHeight = target.lineHeight(font);
  if (const CutMetrics* cut = cutForLineHeight(band.lineHeight)) {
    band.top = static_cast<int16_t>(cut->ascender - cut->inkHeight);
    band.height = cut->inkHeight;
  } else {
    band.top = static_cast<int16_t>(band.lineHeight / 5);
    band.height = static_cast<int16_t>(band.lineHeight * 3 / 5);
  }
  return band;
}

inline int16_t inkHeight(const freeink::ui::DrawTarget& target, const freeink::ui::FontId font, const int lines = 1) {
  const InkBand band = inkBand(target, font);
  return static_cast<int16_t>((lines > 1 ? (lines - 1) * band.lineHeight : 0) + band.height);
}

inline freeink::ui::Rect inkRect(const freeink::ui::DrawTarget& target, const freeink::ui::FontId font, const int16_t x,
                                 const int16_t inkTop, const int16_t width, const int lines = 1) {
  const InkBand band = inkBand(target, font);
  return freeink::ui::makeRect(x, static_cast<int16_t>(inkTop - band.top), width,
                               static_cast<int16_t>((lines > 0 ? lines : 1) * band.lineHeight));
}

inline freeink::ui::Rect iconInk(const freeink::Icon& icon) {
  const int stride = (icon.w + 7) / 8;
  int x0 = icon.w, y0 = icon.h, x1 = -1, y1 = -1;
  for (int y = 0; y < icon.h; ++y) {
    for (int x = 0; x < icon.w; ++x) {
      if ((icon.bits[y * stride + x / 8] >> (7 - x % 8)) & 1) continue;
      if (x < x0) x0 = x;
      if (x > x1) x1 = x;
      if (y < y0) y0 = y;
      if (y > y1) y1 = y;
    }
  }
  if (x1 < 0) return freeink::ui::makeRect(0, 0, 0, 0);
  return freeink::ui::makeRect(static_cast<int16_t>(x0), static_cast<int16_t>(y0), static_cast<int16_t>(x1 - x0 + 1),
                               static_cast<int16_t>(y1 - y0 + 1));
}

template <int N>
class InkColumn {
 public:
  int add(const int16_t gapBefore, const int16_t inkHeight) {
    if (count_ >= N) return -1;
    gap_[count_] = count_ == 0 ? 0 : gapBefore;
    height_[count_] = inkHeight;
    return count_++;
  }

  int16_t height() const {
    int total = 0;
    for (int i = 0; i < count_; ++i) total += gap_[i] + height_[i];
    return static_cast<int16_t>(total);
  }

  void centre(const int16_t top, const int16_t bottom, const int16_t minEdge = 0) {
    const int spare = bottom - top - height();
    int above = spare / 2;
    if (above < minEdge) above = minEdge;
    start(static_cast<int16_t>(top + above));
  }

  void start(const int16_t top) {
    int y = top;
    for (int i = 0; i < count_; ++i) {
      y += gap_[i];
      top_[i] = static_cast<int16_t>(y);
      y += height_[i];
    }
  }

  int16_t top(const int index) const { return top_[index]; }
  int16_t bottom(const int index) const { return static_cast<int16_t>(top_[index] + height_[index]); }
  int size() const { return count_; }

 private:
  int16_t gap_[N] = {};
  int16_t height_[N] = {};
  int16_t top_[N] = {};
  int count_ = 0;
};

}  // namespace toybox
