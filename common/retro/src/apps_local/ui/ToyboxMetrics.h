#pragma once

// Sizes shared by every screen. From CrossRetro. GPL-3.0-or-later.

#include <cstdint>

namespace toybox {

#if FREEINK_DEVICE_EEGO_A4
constexpr int kPanelLong = 768;
constexpr int kPanelShort = 552;
#else
constexpr int kPanelLong = 800;
constexpr int kPanelShort = 480;
#endif

constexpr int kHeaderHeight = 76;
constexpr int kMargin = 16;
constexpr int kGutter = 12;

constexpr int kHairline = 1;
constexpr int kRule = 3;
constexpr int kBandRuleGap = 4;
constexpr int chromeBelow(const int bandHeight) { return bandHeight + kBandRuleGap + kRule; }
constexpr int kChromeHeight = chromeBelow(kHeaderHeight);

constexpr int kBodyGutter = kGutter * 3;

constexpr int bodyTopBelow(const int bandHeight) { return chromeBelow(bandHeight) + kBodyGutter; }
constexpr int kBodyTop = bodyTopBelow(kHeaderHeight);
constexpr int kFrame = 4;
constexpr int kBoardFrame = 9;

constexpr int kRowHeight = 62;
constexpr int kPillRadius = 20;
constexpr int kPillHeight = 52;

}  // namespace toybox
