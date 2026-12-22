#pragma once

// FreeInkUI's drawing target over the runtime's drawing calls.
// GPL-3.0-or-later.
#include <FreeInkUI.h>
#include <FreeInkUIIcon.h>
#include <GfxRenderer.h>
#include <Retro.h>

// An app's app_flags file may ask for more font slots, or for clipping.
#ifndef RETRO_FONT_SLOTS
#define RETRO_FONT_SLOTS 3
#endif

namespace freeink {
namespace ui {

class GfxRendererTarget final : public DrawTarget {
 public:
  static constexpr int FONT_SMALL = 0;
  static constexpr int FONT_BODY = 1;
  static constexpr int FONT_TITLE = 2;

  explicit GfxRendererTarget(const GfxRenderer&) {}
  void setFont(const int slot, const int fontId) { fonts_[slot] = retroFont(fontId); }
  DeviceContext deviceContext() const {
    DeviceContext d;
    d.width = static_cast<int16_t>(retro::screenWidth());
    d.height = static_cast<int16_t>(retro::screenHeight());
    d.hasTouch = true;
    d.hasButtons = !retro::hasTouch();
    return d;
  }

  Size measureText(FontId font, const char* text, TextStyle style) const override;
  int16_t lineHeight(FontId font) const override;
#ifdef RETRO_CLIP
  Rect clipRect() const override { return clip_; }
  bool setClipRect(Rect rect) override;
#endif
  void fill(Rect rect, Paint paint, uint8_t radius, uint8_t corners) override;
  void stroke(Rect rect, Paint paint, uint8_t width, uint8_t radius, uint8_t corners) override;
  void line(Point from, Point to, uint8_t width, Paint paint) override;
  void triangle(Point a, Point b, Point c, Paint paint) override;
  void text(Rect rect, const char* text, TextStyle style) override;
  void bitmap(Rect rect, BitmapRef bitmap, BitmapMode mode, Paint foreground,
              Rotation rotation = Rotation::None) override;

 private:
  uint8_t slot(const FontId font) const { return fonts_[font < RETRO_FONT_SLOTS ? font : 1]; }
  uint8_t fonts_[RETRO_FONT_SLOTS] = {0, 1, 2};
#ifdef RETRO_CLIP
  Rect clip_ = {0, 0, static_cast<int16_t>(retro::screenWidth()), static_cast<int16_t>(retro::screenHeight())};
#endif
};

}  // namespace ui
}  // namespace freeink
