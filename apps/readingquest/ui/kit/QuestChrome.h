#pragma once
// CrossNext tracks a light or dark header here. This one is always the black
// band, so the Quest's kit reads a constant and records the band's height.
namespace questchrome {
inline constexpr bool lightHeader = false;
inline int headerHeight = 0;
inline void recordPaintedHeader(int height, bool) { headerHeight = height; }
}  // namespace questchrome
