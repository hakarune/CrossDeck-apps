#pragma once

// The names of CrossRetro's fonts; retroFont() maps each to one of the
// reader's three. GPL-3.0-or-later.
#include <GfxRenderer.h>

namespace toybox {

constexpr int kDisplayFontId = 1;
constexpr int kUiFontId = 2;
constexpr int kTileFontId = 3;
constexpr int kSerifTileFontId = 4;
constexpr int kSerifTitleFontId = 5;
constexpr int kSerifSmallFontId = 6;
constexpr int kReadingFontId = 7;
constexpr int kReadingBoldFontId = 8;
constexpr int kButtonFontId = 9;
constexpr int kReadingSmallFontId = 10;
constexpr int kReadingBoldSmallFontId = 11;
constexpr int kHugeFontId = 12;
constexpr int kLargeFontId = 13;

inline void ensureFonts(GfxRenderer&) {}
inline bool readingCutsCarry(uint32_t) { return true; }

}  // namespace toybox
