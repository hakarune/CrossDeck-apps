#pragma once

// Trimmed from CrossNext src/apps_local/ui/PixelMenu.h to what PET uses: the
// geometry, the fitted label and the row and button styles. CrossNext's own
// header painter is not carried; PET draws its own header (PetSimpleScreens.h).

#include <FreeInkUI.h>

#include <algorithm>

#include "LightUi.h"
#include "PixelText.h"

namespace toybox {
class Screen;
}

namespace petpixel {
namespace fui = freeink::ui;
constexpr int kMargin = 10;
constexpr int kRowHeight = 66;
constexpr int kBorder = 2;
constexpr int kPageHeight = 44;
constexpr int kPageReserve = kPageHeight + 16;
constexpr fui::FontId kSmall = 0, kBody = 1, kTitle = 2;

struct Geometry {
  fui::Rect header{}, back{}, body{};
};
Geometry geometry(const fui::DeviceContext& device, int bottomReserve = 0);
void text(fui::DrawTarget& target, fui::Rect box, const char* label, fui::FontId font = kBody,
          fui::Color color = fui::Color::Black, fui::TextAlign align = fui::TextAlign::Left, bool emphasis = false,
          LabelCase casing = LabelCase::Sentence);
fui::StyleSet rowStyles();
fui::StyleSet buttonStyles();

template <typename Screen>
void begin(Screen& screen, int bottomReserve = 0) {
  const auto device = screen.device();
  const auto body = geometry(device, bottomReserve).body;
  screen.setContentMarginAbsolute(fui::Insets{body.y, static_cast<int16_t>(device.width - body.right()),
                                              static_cast<int16_t>(device.height - body.bottom()), body.x});
}

}  // namespace petpixel
