#pragma once

// The part of CrossNext's src/apps_local/ui/PixelMenu (MIT) that Reading Quest
// and its kit use: label casing, framed text and the row and button styles.
// CrossNext's pixel header, list painter and battery are not here: the Quest
// wears the shelf's black band (QuestWidgets.h navigation()).

#include <FreeInkUI.h>

#include <algorithm>

#include "LightUi.h"
#include "PixelText.h"

namespace questpixel {
namespace fui = freeink::ui;
constexpr int kMargin = 10;
constexpr int kBorder = 2;
constexpr fui::FontId kSmall = 0, kBody = 1, kTitle = 2;

void text(fui::DrawTarget& target, fui::Rect box, const char* label, fui::FontId font = kBody,
          fui::Color color = fui::Color::Black, fui::TextAlign align = fui::TextAlign::Left, bool emphasis = false,
          LabelCase casing = LabelCase::Sentence);
fui::StyleSet rowStyles();
fui::StyleSet buttonStyles();
}  // namespace questpixel
