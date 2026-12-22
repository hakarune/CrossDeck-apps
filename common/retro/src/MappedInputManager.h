#pragma once

// The input of this turn of the main loop. GPL-3.0-or-later.
#include <stdint.h>

class MappedInputManager {
 public:
  enum class Button {
    Back, Confirm, Left, Right, Up, Down, Power, PageBack, PageForward, NavNext, NavPrevious,
    ScreenLeft, ScreenRight, ScreenUp, ScreenDown
  };
  enum class SwipeDir { None, Left, Right, Up, Down };
  struct Labels {
    const char* btn1;
    const char* btn2;
    const char* btn3;
    const char* btn4;
  };

  void update(bool = false) const {}
  bool hasTouch() const;
  bool wasReleased(Button button) const;
  bool wasPressed(Button button) const { return wasReleased(button); }
  bool isPressed(Button) const { return false; }
  bool wasScreenTapped(int& x, int& y) const;
  bool wasScreenTouchPressed(int& x, int& y) const { return wasScreenTapped(x, y); }
  bool wasScreenTouchReleased() const { return tapped_; }
  bool isScreenTouchHeld(int&, int&) const { return false; }
  bool wasLongPressed() const { return longPress_; }
  SwipeDir wasSwipe(int* x = nullptr, int* y = nullptr) const;
  bool wasHomeGesture() const { return false; }
  void swallowCurrentTouch() const {}
  Labels mapLabels(const char* a, const char* b, const char* c, const char* d) const { return Labels{a, b, c, d}; }

  // The main loop fills these.
  void clear();
  void tap(int x, int y, bool held);
  void key(uint32_t event);

 private:
  bool tapped_ = false;
  bool longPress_ = false;
  int x_ = 0;
  int y_ = 0;
  uint32_t event_ = 0;
};
