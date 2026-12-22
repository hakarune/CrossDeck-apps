#pragma once

// The deck's own typefaces: .cpfont files under /study/<deck>/fonts, or
// /study/fonts for every deck, as CrossRetro's converter writes them. A deck
// may bring several families, and each card is drawn in one of them at random,
// so that the character is learned and not one drawing of it.
//
// A Chinese face is far bigger than the app's memory, so its glyphs stay on
// the card and the ones a card uses are kept while it is up.
//
// This is also the target the card's text is measured and drawn through: the
// ids below are the deck's faces, any other id is one of the reader's fonts.
// GPL-3.0-or-later.
#include <GfxRenderer.h>

#include <cstdint>
#include <memory>
#include <vector>

#include "CardFile.h"

namespace study {

class CardFont {
 public:
  bool open(const std::string& path);
  void close();
  bool ready() const { return file_.isOpen(); }
  int height() const { return ascender_ - descender_; }
  int width(const char* text);
  // Whether every character but a space is in the face.
  bool covers(const char* text);
  void draw(int x, int y, const char* text, bool ink);

 private:
  // As the file stores it.
  struct Glyph {
    uint8_t width;
    uint8_t height;
    uint16_t advance;  // in sixteenths of a pixel
    int16_t left;
    int16_t top;
    uint16_t length;
    uint16_t unused;
    uint32_t offset;
  };
  static_assert(sizeof(Glyph) == 16);
  struct Known {
    uint32_t codepoint;
    bool present;
    Glyph glyph;
  };
  // One interval of the file's index in every kStride is kept in memory; the
  // rest are read when a character is looked up.
  static constexpr uint32_t kStride = 16;
  static constexpr size_t kMostKnown = 192;

  const Glyph* find(uint32_t codepoint);

  CardFile file_;
  int ascender_ = 0;
  int descender_ = 0;
  uint32_t intervals_ = 0;
  uint32_t intervalsAt_ = 0;
  uint32_t glyphs_ = 0;
  uint32_t glyphsAt_ = 0;
  uint32_t bitmapsAt_ = 0;
  std::vector<uint32_t> index_;
  std::vector<Known> known_;
};

class StudyFonts {
 public:
  static constexpr int kFamilyCount = 6;
  static constexpr int kHeadwordFont = 100;
  static constexpr int kSentenceFont = 101;
  static constexpr int kRubyFont = 102;

  explicit StudyFonts(const GfxRenderer& renderer) : renderer_(renderer) {}

  void setRoot(const char* deckDir);
  // Which families the card has.
  void probe();
  int presentCount() const { return presentCount_; }
  int presentFamily(int i) const { return (i >= 0 && i < presentCount_) ? present_[i] : -1; }
  bool load(int familyIndex);
  // `preferred`, or the next family after it that opens; -1 for none.
  int loadPreferred(int preferred);
  void unload();

  int headwordFontId() const { return kHeadwordFont; }
  int sentenceFontId() const { return kSentenceFont; }
  // 0 for a deck without readings set above its words.
  int rubyFontId() const { return faces_[2].ready() ? kRubyFont : 0; }

  bool covers(int fontId, const char* text) const { return !deckFace(fontId) || faces_[fontId - kHeadwordFont].covers(text); }

  int getScreenWidth() const { return renderer_.getScreenWidth(); }
  int getTextWidth(int fontId, const char* text) const;
  int getTextHeight(int fontId) const;
  void drawText(int fontId, int x, int y, const char* text, bool ink) const;
  void fillRect(int x, int y, int w, int h, bool ink) const { renderer_.fillRect(x, y, w, h, ink); }

 private:
  bool deckFace(int fontId) const { return fontId >= kHeadwordFont && fontId <= kRubyFont; }

  const GfxRenderer& renderer_;
  mutable CardFont faces_[3];
  int familyIndex_ = -1;
  int present_[kFamilyCount] = {};
  int presentCount_ = 0;
  char root_[80] = "";
};

}  // namespace study
