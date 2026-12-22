#pragma once

#include <cstdint>

namespace questinput {
// A tap counts only on the picture it was made on.
class PendingTouch {
 public:
  void capture(int x, int y) {
    pointX = x;
    pointY = y;
    pending = shown == generation;
  }
  bool hasPending() const { return pending; }
  void clear() { pending = false; }
  void invalidate() { ++generation; }
  void painted() { shown = generation; }
  bool take(int& x, int& y) {
    if (!pending) return false;
    clear();
    if (shown != generation) return false;
    x = pointX;
    y = pointY;
    return true;
  }

 private:
  uint32_t shown = 0, generation = 1;
  int pointX = 0, pointY = 0;
  bool pending = false;
};
}  // namespace questinput
