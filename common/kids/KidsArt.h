#pragma once

// The kids games' pictures. Freestanding: the arrays live in
// KidsArtData.h; this header includes them
// and the small accessors are inline, so an app pays only for the pictures it
// uses under --gc-sections.
//
// Every bitmap here is BW1: rows top to bottom, MSB first, a set bit is ink.
// That is FreeInkUI's BitmapFormat::BW1, so a picture is drawn with
// target().bitmap(rect, kidsart::cardBitmap(i), BitmapMode::Contain), which
// scales it to whatever card size a level deals.

#include <cstddef>
#include <cstdint>
#include <cstring>

#include "KidsArtData.h"

namespace kidsart {

// The card pictures: 40 animals and things, 80 pixels square.
constexpr int kCardSide = 80;
inline int cardCount();
inline const char* cardLabel(int index);
inline const uint8_t* cardBits(int index);

// The Old Maid card's face.
inline const uint8_t* oldMaidBits();

// Card backs, 64 by 92: the fish scales, the circuit board and the Old Maid
// pattern from Card Corner.
enum class Back : uint8_t { Fish = 0, Circuit, Maid };
constexpr int kBackWidth = 64;
constexpr int kBackHeight = 92;
inline const uint8_t* backBits(Back back);

// The big pictures, 200 pixels square, outline style: Colouring, Dot to Dot and
// the jigsaw use these. Stored run-length coded; decode one into a
// caller's buffer of kBigBytes.
constexpr int kBigSide = 200;
constexpr int kBigBytes = kBigSide * kBigSide / 8;
inline int bigCount();
inline const char* bigLabel(int index);
// False if the stored runs do not add up to exactly one picture.
inline bool decodeBig(int index, uint8_t* out);
// kDots points round the outside of the picture, clockwise from the top, as
// x,y byte pairs in picture pixels.
constexpr int kDots = 40;
inline const uint8_t* bigDots(int index);

// Whether pixel (x, y) of a decoded big picture is ink.
inline bool inkAt(const uint8_t* bits, const int x, const int y) {
  if (x < 0 || y < 0 || x >= kBigSide || y >= kBigSide) return true;
  return (bits[y * (kBigSide / 8) + (x >> 3)] >> (7 - (x & 7))) & 1;
}


// Implementation (originally KidsArt.cpp), header-only so each app compiles only what it uses.
static_assert(data::kCardSide == kCardSide, "regenerate KidsArtData.h or fix kCardSide");
static_assert(data::kBigSide == kBigSide, "regenerate KidsArtData.h or fix kBigSide");
static_assert(data::kBackWidth == kBackWidth && data::kBackHeight == kBackHeight, "card back size changed");
static_assert(data::kDots == kDots, "dot count changed");

namespace {
constexpr int kCards = static_cast<int>(sizeof(data::kCards) / sizeof(data::kCards[0]));
constexpr int kBigs = static_cast<int>(sizeof(data::kBigs) / sizeof(data::kBigs[0]));
}  // namespace

inline int cardCount() { return kCards; }

inline const char* cardLabel(const int index) {
  if (index < 0 || index >= kCards) return "";
  return data::kCards[index].label;
}

inline const uint8_t* cardBits(const int index) {
  if (index < 0 || index >= kCards) return nullptr;
  return data::kCards[index].bits;
}

inline const uint8_t* oldMaidBits() { return data::kOldMaid.bits; }

inline const uint8_t* backBits(const Back back) { return data::kBacks[static_cast<int>(back)]; }

inline int bigCount() { return kBigs; }

inline const char* bigLabel(const int index) {
  if (index < 0 || index >= kBigs) return "";
  return data::kBigs[index].label;
}

inline const uint8_t* bigDots(const int index) {
  if (index < 0 || index >= kBigs) return nullptr;
  return data::kBigs[index].dots;
}

inline bool decodeBig(const int index, uint8_t* out) {
  if (index < 0 || index >= kBigs || out == nullptr) return false;
  std::memset(out, 0, kBigBytes);
  const uint8_t* runs = data::kBigs[index].rle;
  const size_t length = data::kBigs[index].rleBytes;
  constexpr int kPixels = kBigSide * kBigSide;
  int at = 0;
  bool ink = false;
  for (size_t i = 0; i < length;) {
    int run = runs[i++];
    if (run & 0x80) {
      if (i >= length) return false;
      run = ((run & 0x7F) << 7) | runs[i++];
    }
    if (at + run > kPixels) return false;
    if (ink) {
      int p = at;
      for (; p < at + run && (p & 7) != 0; ++p) out[p >> 3] |= static_cast<uint8_t>(0x80 >> (p & 7));
      for (; p + 8 <= at + run; p += 8) out[p >> 3] = 0xFF;
      for (; p < at + run; ++p) out[p >> 3] |= static_cast<uint8_t>(0x80 >> (p & 7));
    }
    at += run;
    ink = !ink;
  }
  return at == kPixels;
}

}  // namespace kidsart
