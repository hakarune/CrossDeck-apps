#pragma once

// Shapes drawn straight to the renderer. From CrossRetro. GPL-3.0-or-later.

#include <FreeInkUIGfxRenderer.h>

#include <algorithm>
#include <cstdint>

#include "../../components/UITheme.h"
#include "ToyboxFonts.h"
#include "ToyboxMetrics.h"

namespace toybox {

inline void rule(const GfxRenderer& renderer, const int y, const int weight = kRule) {
  renderer.fillRect(kMargin, y, renderer.getScreenWidth() - 2 * kMargin, weight, true);
}

inline void gear(const GfxRenderer& renderer, const Rect& box, const bool ink) {
  const int cx = box.x + box.width / 2;
  const int cy = box.y + box.height / 2;
  const int outer = box.width / 2;
  const int tooth = std::max(3, outer / 3);
  const int body = outer - tooth / 2;

  for (int i = 0; i < 8; ++i) {
    static constexpr int kDx[8] = {0, 1, 1, 1, 0, -1, -1, -1};
    static constexpr int kDy[8] = {-1, -1, 0, 1, 1, 1, 0, -1};
    const int reach = (kDx[i] != 0 && kDy[i] != 0) ? (body * 7) / 10 : body;
    const int tx = cx + kDx[i] * reach - tooth / 2;
    const int ty = cy + kDy[i] * reach - tooth / 2;
    renderer.fillRoundedRect(tx, ty, tooth, tooth, 1, ink ? Black : White);
  }
  renderer.fillRoundedRect(cx - body, cy - body, body * 2, body * 2, body, ink ? Black : White);
  const int hole = std::max(2, body / 2);
  renderer.fillRoundedRect(cx - hole, cy - hole, hole * 2, hole * 2, hole, ink ? White : Black);
}

inline void cornerMarks(const GfxRenderer& renderer, const Rect& box, const int arm, const int weight) {
  const int x = box.x;
  const int y = box.y;
  const int w = box.width;
  const int h = box.height;
  renderer.fillRect(x, y, arm, weight, true);
  renderer.fillRect(x, y, weight, arm, true);
  renderer.fillRect(x + w - arm, y, arm, weight, true);
  renderer.fillRect(x + w - weight, y, weight, arm, true);
  renderer.fillRect(x, y + h - weight, arm, weight, true);
  renderer.fillRect(x, y + h - arm, weight, arm, true);
  renderer.fillRect(x + w - arm, y + h - weight, arm, weight, true);
  renderer.fillRect(x + w - weight, y + h - arm, weight, arm, true);
}

inline void blit1bpp(const GfxRenderer& renderer, const uint8_t* bitmap, const int size, const int x, const int y,
                     const bool ink = true, const bool turned = false) {
  namespace fui = freeink::ui;
  const uint16_t side = static_cast<uint16_t>(size);
  fui::GfxRendererTarget(renderer).bitmap(
      fui::makeRect(static_cast<int16_t>(x), static_cast<int16_t>(y), static_cast<int16_t>(size),
                    static_cast<int16_t>(size)),
      fui::BitmapRef{bitmap, side, side, fui::BitmapFormat::Mask1}, fui::BitmapMode::Contain,
      fui::Paint::solid(ink ? fui::Color::Black : fui::Color::White),
      turned ? fui::Rotation::R180 : fui::Rotation::None);
}

}  // namespace toybox
