#pragma once

// Made-up review histories with the memory state FSRS-5 gives for them under
// its published defaults, worked out from the published formulas by a separate
// program. Each step is the days since the last review and the button.

#include <cstdint>

namespace study::vectors {

struct Step {
  int16_t elapsedDays;
  uint8_t rating;
};

struct Card {
  const Step* steps;
  int stepCount;
  float expectedStability;
  float expectedDifficulty;
};

inline constexpr Step kSteps0[] = {{0, 4}, {25, 4}, {346, 1}};
inline constexpr Step kSteps1[] = {{0, 3}, {0, 1}};
inline constexpr Step kSteps2[] = {{0, 3}, {3, 3}, {0, 1}, {5, 3}, {14, 2}};
inline constexpr Step kSteps3[] = {{0, 1}, {1, 2}, {0, 2}};
inline constexpr Step kSteps4[] = {{0, 2}, {1, 3}, {7, 3}};
inline constexpr Step kSteps5[] = {{0, 2}, {2, 2}, {2, 3}};
inline constexpr Step kSteps6[] = {{0, 1}, {0, 3}, {1, 4}, {0, 3}};
inline constexpr Step kSteps7[] = {{0, 3}, {3, 3}};
inline constexpr Step kSteps8[] = {{0, 3}, {4, 2}, {0, 3}};
inline constexpr Step kSteps9[] = {{0, 3}, {4, 4}, {32, 3}, {102, 1}, {9, 2}, {0, 4}, {23, 3}, {62, 3}};
inline constexpr Step kSteps10[] = {{0, 3}, {3, 4}, {26, 1}};
inline constexpr Step kSteps11[] = {{0, 2}, {1, 2}, {2, 3}, {3, 3}, {0, 3}, {11, 3}, {0, 3}};
inline constexpr Step kSteps12[] = {{0, 1}, {1, 3}, {1, 3}};
inline constexpr Step kSteps13[] = {{0, 3}, {3, 2}, {3, 1}, {1, 4}, {6, 3}, {33, 4}};
inline constexpr Step kSteps14[] = {{0, 3}, {3, 2}, {5, 3}};
inline constexpr Step kSteps15[] = {{0, 2}, {2, 4}, {10, 3}, {64, 3}, {132, 3}, {0, 1}, {172, 2}, {203, 4}, {0, 3}};
inline constexpr Step kSteps16[] = {{0, 3}, {5, 3}, {15, 3}, {0, 4}, {105, 3}, {307, 3}, {1350, 3}, {2687, 3}, {0, 3}, {8633, 3}};
inline constexpr Step kSteps17[] = {{0, 3}, {3, 3}, {11, 3}, {35, 3}, {101, 3}, {0, 4}, {635, 3}, {3101, 2}, {0, 2}};
inline constexpr Step kSteps18[] = {{0, 3}, {0, 3}, {4, 2}, {10, 3}, {26, 3}, {101, 3}, {0, 2}, {182, 3}, {0, 4}};
inline constexpr Step kSteps19[] = {{0, 2}, {1, 2}, {0, 1}, {0, 3}, {0, 3}, {2, 3}, {6, 2}, {6, 1}, {2, 4}, {0, 3}, {11, 1}, {2, 1}};
inline constexpr Step kSteps20[] = {{0, 3}, {4, 3}, {0, 3}, {20, 3}, {59, 2}, {83, 3}, {0, 2}, {173, 4}, {0, 3}, {735, 3}};
inline constexpr Step kSteps21[] = {{0, 4}, {16, 3}, {0, 3}, {80, 3}};
inline constexpr Step kSteps22[] = {{0, 3}, {6, 3}, {17, 3}, {0, 3}, {73, 3}, {0, 3}, {151, 3}, {0, 3}, {0, 4}, {1714, 3}, {0, 3}, {0, 3}, {0, 3}, {11287, 3}, {23592, 3}};
inline constexpr Step kSteps23[] = {{0, 4}, {0, 4}, {37, 3}, {226, 3}, {0, 3}, {970, 3}, {0, 1}, {721, 3}, {0, 3}, {0, 3}, {4842, 3}, {14252, 3}, {25007, 3}};

inline constexpr Card kCards[] = {
    {kSteps0, 3, 9.7626f, 4.6774f},
    {kSteps1, 2, 1.5898f, 6.7969f},
    {kSteps2, 5, 19.1451f, 7.2789f},
    {kSteps3, 3, 0.7002f, 7.9923f},
    {kSteps4, 3, 15.9319f, 6.4583f},
    {kSteps5, 3, 5.8128f, 7.0229f},
    {kSteps6, 4, 8.8530f, 6.6864f},
    {kSteps7, 2, 10.7389f, 5.2730f},
    {kSteps8, 3, 7.6532f, 6.0220f},
    {kSteps9, 8, 149.7141f, 6.3099f},
    {kSteps10, 3, 3.4016f, 6.2782f},
    {kSteps11, 7, 44.1530f, 6.9535f},
    {kSteps12, 3, 4.1160f, 7.1585f},
    {kSteps13, 6, 151.9224f, 6.3035f},
    {kSteps14, 3, 15.2428f, 6.0220f},
    {kSteps15, 9, 1055.6147f, 7.2049f},
    {kSteps16, 10, 18280.6416f, 4.4546f},
    {kSteps17, 9, 2099.7041f, 6.0918f},
    {kSteps18, 9, 938.2134f, 6.0447f},
    {kSteps19, 12, 0.7497f, 9.2837f},
    {kSteps20, 10, 1930.4037f, 6.0463f},
    {kSteps21, 4, 270.9315f, 3.2245f},
    {kSteps22, 15, 36500.0000f, 4.4023f},
    {kSteps23, 13, 36500.0000f, 4.6509f},
};
inline constexpr int kCardCount = 24;

}  // namespace study::vectors
