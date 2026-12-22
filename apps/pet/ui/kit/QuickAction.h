#pragma once
#include <cstdint>
namespace petquick {
enum class Shortcut : uint8_t { Dark, Refresh, Rotate, Light, Wifi, Lock, Sleep, Off, Restart, Warm, Bluetooth, Count };
inline constexpr int kSlots = 4;
}  // namespace petquick
