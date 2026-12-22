#pragma once

#include <esp_random.h>

namespace toybox {
inline uint32_t seed() { return esp_random(); }
}  // namespace toybox
