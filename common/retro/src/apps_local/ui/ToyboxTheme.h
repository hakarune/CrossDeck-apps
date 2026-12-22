#pragma once

// Binds a screen's three font slots. GPL-3.0-or-later.
#include <FreeInkUIGfxRenderer.h>
#include <Logging.h>

#include "../../components/UITheme.h"
#include "ToyboxFonts.h"
#include "ToyboxScreen.h"
#include "ToyboxTokens.h"

namespace toybox {

struct Faces {
  int small = kTileFontId;
  int body = kUiFontId;
  int title = kDisplayFontId;
};

inline Faces toyboxFaces() { return Faces{}; }
inline Faces serifBoardFaces() { return Faces{kSerifTileFontId, kUiFontId, kDisplayFontId}; }
inline Faces serifMenuFaces() { return Faces{kSerifSmallFontId, kSerifTileFontId, kDisplayFontId}; }
inline Faces readingFaces() { return Faces{kTileFontId, kReadingFontId, kDisplayFontId}; }
inline Faces readingChromeFaces() { return Faces{kButtonFontId, kReadingFontId, kDisplayFontId}; }
inline Faces readingAddressFaces() { return Faces{kReadingBoldFontId, kReadingFontId, kDisplayFontId}; }
inline Faces readerFaces() { return Faces{kReadingSmallFontId, kReadingFontId, kReadingBoldFontId}; }
inline Faces cardFaces() { return Faces{kLargeFontId, kDisplayFontId, kHugeFontId}; }
inline Faces proseMenuFaces() { return Faces{kButtonFontId, kUiFontId, kDisplayFontId}; }
inline Faces bigNumberFaces() { return Faces{kButtonFontId, kHugeFontId, kDisplayFontId}; }

inline fui::GfxRendererTarget makeTarget(const GfxRenderer& renderer, const Faces& faces = Faces{}) {
  fui::GfxRendererTarget target(renderer);
  target.setFont(fui::GfxRendererTarget::FONT_SMALL, faces.small);
  target.setFont(fui::GfxRendererTarget::FONT_BODY, faces.body);
  target.setFont(fui::GfxRendererTarget::FONT_TITLE, faces.title);
  return target;
}

inline void reportOverflow(const Interactions&, const char*) {}
inline int bandCenterY(const GfxRenderer&, const int h) { return (kHeaderHeight - h) / 2; }
inline ::Rect headerBandRect(const GfxRenderer& r) { return ::Rect{0, 0, r.getScreenWidth(), kHeaderHeight}; }

}  // namespace toybox
