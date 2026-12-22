#pragma once

// Styles and theme. From CrossRetro. GPL-3.0-or-later.

#include <FreeInkUI.h>

#include <cstdint>

#include "ToyboxMetrics.h"

namespace toybox {

namespace fui = freeink::ui;

inline fui::StyleSet invertedStyles() {
  fui::StyleSet styles;
  styles.explicitlySet = true;
  styles.normal.background = fui::Paint::solid(fui::Color::Black);
  styles.normal.foreground = fui::Paint::solid(fui::Color::White);
  styles.selected = styles.normal;
  styles.focused = styles.normal;
  styles.active = styles.normal;
  styles.disabled = styles.normal;
  return styles;
}

inline fui::StyleSet bandFilledStyles() {
  fui::StyleSet styles;
  styles.explicitlySet = true;
  styles.normal.background = fui::Paint::solid(fui::Color::White);
  styles.normal.foreground = fui::Paint::solid(fui::Color::Black);
  styles.selected = styles.normal;
  styles.focused = styles.normal;
  styles.active = styles.normal;
  styles.disabled = styles.normal;
  return styles;
}

inline fui::StyleSet bandOutlineStyles() {
  fui::StyleSet styles;
  styles.explicitlySet = true;
  styles.normal.background = fui::Paint::solid(fui::Color::Black);
  styles.normal.foreground = fui::Paint::solid(fui::Color::White);
  styles.normal.border = fui::Paint::solid(fui::Color::White);
  styles.normal.borderWidth = kHairline;
  styles.selected = styles.normal;
  styles.focused = styles.normal;
  styles.active = styles.normal;
  styles.disabled = styles.normal;
  return styles;
}

inline fui::StyleSet rowStyles() {
  fui::StyleSet styles;
  styles.explicitlySet = true;
  styles.normal.background = fui::Paint::solid(fui::Color::White);
  styles.normal.foreground = fui::Paint::solid(fui::Color::Black);
  styles.normal.border = fui::Paint::solid(fui::Color::Black);
  styles.normal.borderWidth = kHairline;
  styles.selected.background = fui::Paint::solid(fui::Color::Black);
  styles.selected.foreground = fui::Paint::solid(fui::Color::White);
  styles.focused = styles.selected;
  styles.active = styles.selected;
  styles.disabled = styles.normal;
  styles.disabled.foreground = fui::Paint::dither(fui::Color::DarkGray);
  return styles;
}

struct CutMetrics {
  int16_t lineHeight;  // EpdFontData::advanceY
  int16_t ascender;    // EpdFontData::ascender
  int16_t inkHeight;   // the 'H' glyph's height, which is also its `top` here
};

constexpr CutMetrics kTileCut{21, 17, 13};     // toybox_10
constexpr CutMetrics kButtonCut{29, 24, 18};   // toybox_14
constexpr CutMetrics kUiCut{42, 34, 25};       // toybox_20
constexpr CutMetrics kDisplayCut{63, 51, 38};  // toybox_30
constexpr CutMetrics kLargeCut{92, 74, 57};    // toybox_44
constexpr CutMetrics kHugeCut{133, 108, 82};   // toybox_64

constexpr CutMetrics kSerifSmallCut{27, 21, 15};  // instrument_10
constexpr CutMetrics kSerifTileCut{35, 27, 20};   // instrument_13
constexpr CutMetrics kSerifTitleCut{65, 50, 36};  // instrument_24

constexpr CutMetrics kReadingSmallCut{31, 25, 17};      // reading_serif_11
constexpr CutMetrics kReadingCut{40, 32, 21};           // reading_serif_14
constexpr CutMetrics kReadingBoldSmallCut{34, 27, 18};  // reading_serif_bold_12
constexpr CutMetrics kReadingBoldCut{45, 36, 23};       // reading_serif_bold_16

constexpr fui::Rect inkCentred(const fui::Rect& box, const CutMetrics& cut) {
  return fui::Rect{box.x, static_cast<int16_t>(box.y + (box.height + cut.inkHeight) / 2 - cut.ascender), box.width,
                   cut.lineHeight};
}

constexpr const CutMetrics* cutForLineHeight(const int16_t lineHeight) {
  const CutMetrics* all[] = {&kTileCut,    &kButtonCut,           &kUiCut,         &kDisplayCut,    &kLargeCut,
                             &kHugeCut,    &kSerifSmallCut,       &kSerifTileCut,  &kSerifTitleCut, &kReadingSmallCut,
                             &kReadingCut, &kReadingBoldSmallCut, &kReadingBoldCut};
  for (const CutMetrics* cut : all) {
    if (cut->lineHeight == lineHeight) return cut;
  }
  return nullptr;
}

constexpr fui::FontId kSmallFont = fui::FONT_SLOT_SMALL;
constexpr fui::FontId kUiFont = fui::FONT_SLOT_BODY;
constexpr fui::FontId kBodyFont = fui::FONT_SLOT_BODY;
constexpr fui::FontId kDisplayFont = fui::FONT_SLOT_TITLE;
constexpr fui::FontId kTileFont = fui::FONT_SLOT_SMALL;

inline fui::TextStyle buttonText(const fui::ThemeTokens& tokens) {
  fui::TextStyle text = tokens.bodyText;
  text.font = fui::FONT_SLOT_SMALL;
  text.align = fui::TextAlign::Center;
  return text;
}

constexpr int spaceBetween = kGutter / 2;

inline fui::StyleSet disabledButtonStyles() {
  fui::StyleSet styles = invertedStyles();
  styles.normal.background = fui::Paint::dither(fui::Color::LightGray);
  styles.normal.foreground = fui::Paint::solid(fui::Color::Black);
  styles.selected = styles.normal;
  styles.focused = styles.normal;
  styles.active = styles.normal;
  styles.disabled = styles.normal;
  return styles;
}

inline fui::StyleSet disabledStepperStyles() {
  fui::StyleSet styles;
  styles.explicitlySet = true;
  styles.normal.background = fui::Paint::dither(fui::Color::LightGray);
  styles.normal.foreground = fui::Paint::solid(fui::Color::Black);
  styles.normal.border = fui::Paint::dither(fui::Color::DarkGray);
  styles.normal.borderWidth = kHairline;
  styles.selected = styles.normal;
  styles.focused = styles.normal;
  styles.active = styles.normal;
  styles.disabled = styles.normal;
  return styles;
}

inline const fui::ThemeTokens& themeTokens() {
  static const fui::ThemeTokens instance = [] {
    fui::ThemeTokens tokens = fui::defaultThemeTokens(fui::FONT_SLOT_SMALL, fui::FONT_SLOT_BODY, fui::FONT_SLOT_TITLE);

    tokens.spaceXs = 4;
    tokens.spaceSm = 4;
    tokens.spaceMd = kGutter;
    tokens.spaceLg = kMargin;
    tokens.rowHeight = kRowHeight;
    tokens.headerHeight = kHeaderHeight;
    tokens.footerHeight = kPillHeight;
    tokens.minTouchSize = 44;

    tokens.listRowGap = 4;
    tokens.listMinRowHeight = kRowHeight;
    tokens.listTouchRowGap = tokens.listRowGap;
    // The reader's fonts are a little taller than CrossRetro's: no padding, so a
    // row with a second line keeps the height the menus reckon with.
    tokens.listRowPaddingY = 0;
    tokens.listTouchRowPaddingY = 0;
    tokens.listSidePadding = kGutter;
    tokens.listScrollGap = spaceBetween;
    tokens.listInset = 0;
    tokens.listSelectionStyle = fui::SelectionStyle::InvertFill;

    tokens.headerSidePadding = kMargin;
    tokens.headerUnderline = 0;
    tokens.headerTitleAlign = fui::TextAlign::Left;

    tokens.titleText.font = fui::FONT_SLOT_TITLE;
    tokens.titleText.color = fui::Color::White;
    tokens.bodyText.font = fui::FONT_SLOT_BODY;
    tokens.smallText.font = fui::FONT_SLOT_SMALL;

    tokens.listRow = rowStyles();
    tokens.button = invertedStyles();
    tokens.popup = invertedStyles();
    return tokens;
  }();
  return instance;
}

}  // namespace toybox
