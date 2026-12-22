#include "PixelMenu.h"

#include <cstring>

#include "../ui/ToyboxTokens.h"
#include "FitText.h"
#include "QuestChrome.h"

// Ported from CrossNext src/apps_local/ui/PixelMenu.cpp (MIT).
namespace questpixel {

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
  style.bold = emphasis || (!questchrome::lightHeader && font == kTitle);
  questfit::draw(target, box, value, style, 2);
}

fui::StyleSet rowStyles() {
  auto styles = toybox::rowStyles();
  styles.normal.borderWidth = 1;
  styles.normal.radius = 0;
  styles.selected.radius = 0;
  styles.focused = styles.active = styles.selected;
  return styles;
}

// CrossNext's toybox::buttonStyles(): the row style with a framed border.
fui::StyleSet buttonStyles() {
  auto styles = toybox::rowStyles();
  styles.normal.borderWidth = kBorder;
  styles.disabled.borderWidth = kBorder;
  return styles;
}

}  // namespace questpixel
