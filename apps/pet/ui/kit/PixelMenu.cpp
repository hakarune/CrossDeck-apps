#include "PixelMenu.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "../ui/ToyboxScreen.h"
#include "../ui/ToyboxTokens.h"
#include "FitText.h"
#include "LightUi.h"
#include "PetChrome.h"

namespace petpixel {
namespace {

bool labelFits(const fui::DrawTarget& target, const char* label, int width, fui::TextStyle style) {
  const char* next = label;
  bool complete = true;
  fui::layoutText(target, fui::makeRect(0, 0, width, 1), label, style, [&](const char* run, fui::Rect) {
    while (*next == ' ' || *next == '\n') ++next;
    const size_t length = std::strlen(run);
    if (std::strncmp(next, run, length) == 0)
      next += length;
    else
      complete = false;
  });
  while (*next == ' ' || *next == '\n') ++next;
  return complete && !*next;
}
}  // namespace

Geometry geometry(const fui::DeviceContext& device, int bottomReserve) {
  const auto safe = device.safeRect();
  Geometry out;
  out.header = fui::makeRect(0, 0, device.width, safe.y + 72 /* CrossNext toybox::kMenuHeaderVisibleHeight */);
  out.back = fui::makeRect(safe.x + 6, safe.y + 14, 44, 44);
  const int top = out.header.bottom() + 14;
  out.body = fui::makeRect(safe.x + kMargin, top, safe.width - kMargin * 2,
                           std::max(0, safe.bottom() - 8 - bottomReserve - top));
  return out;
}

void fitLabel(const fui::DrawTarget& target, char* label, const int width, fui::TextStyle& style) {
  if (!label || !*label || width <= 0 || labelFits(target, label, width, style)) return;
  const int ceiling = target.lineHeight(style.font);
  // Prose keeps its regular face; display labels descend through the shared cuts.
  if (style.font == 4) return;
  int height = ceiling;
  while (height > 0) {
    fui::FontId next = style.font;
    int nextHeight = 0;
    for (fui::FontId font = 0; font < 4; ++font) {
      const int candidate = target.lineHeight(font);
      if (candidate < height && candidate > nextHeight) {
        next = font;
        nextHeight = candidate;
      }
    }
    if (!nextHeight) return;
    style.font = next;
    if (labelFits(target, label, width, style)) return;
    height = nextHeight;
  }
}

void text(fui::DrawTarget& target, fui::Rect box, const char* label, fui::FontId font, fui::Color color,
          fui::TextAlign align, bool emphasis, LabelCase casing) {
  char copy[192];
  const char* value = label;
  if (!label || std::strlen(label) < sizeof(copy) / 2) {
    copyNatural(copy, sizeof(copy), label, casing);
    value = copy;
  }
  fui::TextStyle style;
  style.color = color;
  style.align = align;
  style.font = font;
  style.bold = emphasis || (!petchrome::lightHeader && font == kTitle);
  petfit::draw(target, box, value, style, 2);
}

fui::StyleSet rowStyles() {
  if (petchrome::lightHeader) return petlight::controlStyles(true);
  auto styles = toybox::rowStyles();
  styles.normal.borderWidth = 1;
  styles.normal.radius = 0;
  styles.selected.radius = 0;
  styles.focused = styles.active = styles.selected;
  return styles;
}

fui::StyleSet buttonStyles() { return petchrome::lightHeader ? petlight::controlStyles() : rowStyles(); }

}  // namespace petpixel
