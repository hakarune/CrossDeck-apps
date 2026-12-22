#pragma once

// CrossRetro's renderer calls over the runtime's drawing calls. Its many fonts
// become the reader's three, by size. GPL-3.0-or-later.
#include <stdint.h>

#include <string>
#include <vector>

enum Color : uint8_t { Clear = 0, White = 1, LightGray = 5, DarkGray = 10, Black = 16 };

struct HalDisplay {
  enum RefreshMode { FULL_REFRESH, HALF_REFRESH, FAST_REFRESH };
};

struct EpdFontFamily {
  enum Style : uint8_t { REGULAR = 0, BOLD = 1, ITALIC = 2, BOLD_ITALIC = 3 };
};

// Which of the reader's fonts stands in for a font of CrossRetro's.
uint8_t retroFont(int fontId);

class GfxRenderer {
 public:
  enum Orientation { Portrait, LandscapeClockwise, PortraitInverted, LandscapeCounterClockwise };
  int getScreenWidth() const;
  int getScreenHeight() const;
  void setOrientation(Orientation) const {}
  Orientation getOrientation() const { return Portrait; }
  void clearScreen(uint8_t = 0xFF) const;
  void displayBuffer(int = 0) const;
  void drawPixel(int x, int y, bool ink = true) const;
  void drawLine(int x1, int y1, int x2, int y2, bool ink = true) const { drawLine(x1, y1, x2, y2, 1, ink); }
  void drawLine(int x1, int y1, int x2, int y2, int width, bool ink) const;
  void drawRect(int x, int y, int w, int h, bool ink = true) const { drawRect(x, y, w, h, 1, ink); }
  void drawRect(int x, int y, int w, int h, int width, bool ink) const;
  void drawRoundedRect(int x, int y, int w, int h, int width, int radius, bool ink) const;
  void fillRect(int x, int y, int w, int h, bool ink = true) const;
  void fillRectDither(int x, int y, int w, int h, Color c) const;
  void fillRoundedRect(int x, int y, int w, int h, int radius, Color c) const;
  int getTextWidth(int font, const char* text, EpdFontFamily::Style style = EpdFontFamily::REGULAR) const;
  int getLineHeight(int font) const;
  int getTextHeight(int font) const { return getLineHeight(font); }
  void drawText(int font, int x, int y, const char* text, bool ink = true,
                EpdFontFamily::Style style = EpdFontFamily::REGULAR) const;
  void drawCenteredText(int font, int y, const char* text, bool ink = true,
                        EpdFontFamily::Style style = EpdFontFamily::REGULAR) const;
  std::string truncatedText(int font, const char* text, int width,
                            EpdFontFamily::Style style = EpdFontFamily::REGULAR) const;
  std::vector<std::string> wrappedText(int font, const char* text, int width, int lines,
                                       EpdFontFamily::Style style = EpdFontFamily::REGULAR) const;
  void getOrientedViewableTRBL(int* t, int* r, int* b, int* l) const { *t = *r = *b = *l = 0; }
};
