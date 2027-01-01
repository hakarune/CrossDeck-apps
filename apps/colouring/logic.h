#pragma once

// Colouring: an outline picture; choose a shade and tap a space to fill it.
// Freestanding.
//
// The pictures know their spaces (pictures.h): every row is a list of
// stretches, each of a line or of one space. So a tap looks its space up, and
// filling it touches the rows it is in and nothing else. The page is kept as it
// is drawn, one bit to a pixel.
//
// The level is the picture: Easy pages have few, big spaces; Hard ones many.

#include <cstdint>

#include "kids/KidsCommon.h"
#include "pictures.h"

namespace colouring {

constexpr int kStride = kSide / 8;
constexpr int kPageBytes = kStride * kSide;
constexpr int kPictureCount = static_cast<int>(sizeof kPictures / sizeof kPictures[0]);
constexpr uint8_t kLine = 0;
constexpr uint8_t kTiny = 255;  // a space too small to fill
constexpr int kShades = 16;
constexpr int kUndo = 32;

// Each shade is a tile of 8 by 8 pixels, a byte to a row. White rubs out.
constexpr uint8_t kTiles[kShades][8] = {
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},  // white
    {0x88, 0x00, 0x22, 0x00, 0x88, 0x00, 0x22, 0x00},  // pale grey
    {0xAA, 0x00, 0x55, 0x00, 0xAA, 0x00, 0x55, 0x00},  // light grey
    {0xAA, 0x55, 0xAA, 0x55, 0xAA, 0x55, 0xAA, 0x55},  // grey
    {0x55, 0xFF, 0xAA, 0xFF, 0x55, 0xFF, 0xAA, 0xFF},  // dark grey
    {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF},  // black
    {0x00, 0x18, 0x3C, 0x3C, 0x18, 0x00, 0x00, 0x00},  // spots
    {0xFF, 0xFF, 0x00, 0x00, 0x00, 0xFF, 0x00, 0x00},  // stripes
    {0xC8, 0xC8, 0xC8, 0xC8, 0xC8, 0xC8, 0xC8, 0xC8},  // bars
    {0xC0, 0x60, 0x30, 0x18, 0x0C, 0x06, 0x03, 0x81},  // slants
    {0x81, 0x42, 0x24, 0x18, 0x18, 0x24, 0x42, 0x81},  // net
    {0xF0, 0xF0, 0xF0, 0xF0, 0x0F, 0x0F, 0x0F, 0x0F},  // checks
    {0xFF, 0x80, 0x80, 0x80, 0xFF, 0x08, 0x08, 0x08},  // bricks
    {0x10, 0x28, 0x44, 0x82, 0x00, 0x00, 0x00, 0x00},  // zigzag
    {0x00, 0x6C, 0xFE, 0xFE, 0x7C, 0x38, 0x10, 0x00},  // hearts
    {0x10, 0x10, 0x7C, 0x38, 0x6C, 0x44, 0x00, 0x00},  // stars
};
constexpr const char* kShadeNames[kShades] = {"WHITE",  "PALE GREY", "LIGHT GREY", "GREY", "DARK GREY", "BLACK",
                                              "SPOTS",  "STRIPES",   "BARS",       "SLANTS", "NET",     "CHECKS",
                                              "BRICKS", "ZIGZAG",    "HEARTS",     "STARS"};

struct Change {
  uint8_t space;
  uint8_t shade;  // before it
};

struct Game {
  uint8_t picture = 0;
  uint8_t brush = 2;
  uint8_t done = 0;
  uint8_t undoCount = 0;
  uint8_t filled = 0;       // spaces that are not white
  uint8_t shades[256] = {};  // by space
  Change undo[kUndo] = {};
};

inline const Picture& pictureOf(const Game& game) { return kPictures[game.picture]; }

inline int pictureFor(const kids::Level level, const int turn) {
  const int first = kLevels[kids::levelIndex(level)];
  const int count = kLevels[kids::levelIndex(level) + 1] - first;
  return first + turn % count;
}

// Sets the pixels from x0 to before x1 of a row to a shade's.
inline void paintRun(uint8_t* row, const int x0, const int x1, const uint8_t tile) {
  int at = x0 >> 3;
  const int last = (x1 - 1) >> 3;
  const uint8_t head = static_cast<uint8_t>(0xFF >> (x0 & 7));
  const uint8_t tail = static_cast<uint8_t>(0xFF << (7 - ((x1 - 1) & 7)));
  if (at == last) {
    const uint8_t mask = head & tail;
    row[at] = static_cast<uint8_t>((row[at] & ~mask) | (tile & mask));
    return;
  }
  row[at] = static_cast<uint8_t>((row[at] & ~head) | (tile & head));
  for (++at; at < last; ++at) row[at] = tile;
  row[at] = static_cast<uint8_t>((row[at] & ~tail) | (tile & tail));
}

// Calls take(number, x0, x1) for each stretch of row y until it answers false.
template <typename Take>
inline void eachRun(const Picture& picture, const int y, Take&& take) {
  const uint8_t* at = picture.runs + picture.rows[y];
  int x = 0;
  while (x < kSide) {
    const uint8_t number = *at++;
    int length = *at++;
    if (length == 255) length += *at++;
    if (!take(number, x, x + length)) return;
    x += length;
  }
}

// The whole page, as its spaces are filled.
inline void drawPage(const Game& game, uint8_t* page) {
  const Picture& picture = pictureOf(game);
  for (int y = 0; y < kSide; ++y) {
    uint8_t* row = page + y * kStride;
    eachRun(picture, y, [&](const uint8_t number, const int x0, const int x1) {
      const uint8_t tile = number == kLine ? 0xFF : number == kTiny ? 0 : kTiles[game.shades[number]][y & 7];
      paintRun(row, x0, x1, tile);
      return true;
    });
  }
}

inline void drawSpace(const Game& game, uint8_t* page, const int space) {
  const Picture& picture = pictureOf(game);
  const uint8_t* tile = kTiles[game.shades[space]];
  for (int y = picture.tops[space - 1]; y < picture.ends[space - 1]; ++y) {
    uint8_t* row = page + y * kStride;
    eachRun(picture, y, [&](const uint8_t number, const int x0, const int x1) {
      if (number == space) paintRun(row, x0, x1, tile[y & 7]);
      return true;
    });
  }
}

inline uint8_t numberAt(const Picture& picture, const int x, const int y) {
  uint8_t found = kLine;
  if (x < 0 || y < 0 || x >= kSide || y >= kSide) return found;
  eachRun(picture, y, [&](const uint8_t number, int, const int x1) {
    found = number;
    return x >= x1;
  });
  return found;
}

// The space at (x, y), or the nearest one when a finger lands on a line; 0 for none.
inline int spaceNear(const Picture& picture, const int x, const int y) {
  for (int away = 0; away <= 12; away += 3) {
    for (int dy = -away; dy <= away; dy += 3) {
      for (int dx = -away; dx <= away; dx += 3) {
        const bool edge = dx == -away || dx == away || dy == -away || dy == away;
        if (!edge) continue;
        const uint8_t number = numberAt(picture, x + dx, y + dy);
        if (number != kLine && number != kTiny) return number;
      }
    }
  }
  return 0;
}

inline void setShade(Game& game, const int space, const uint8_t shade) {
  if (game.shades[space] == 0 && shade != 0) ++game.filled;
  if (game.shades[space] != 0 && shade == 0) --game.filled;
  game.shades[space] = shade;
}

// Fills a space with the brush. False when nothing changes.
inline bool fill(Game& game, const int space) {
  if (game.done || space < 1 || space > pictureOf(game).spaces || game.shades[space] == game.brush) return false;
  if (game.undoCount == kUndo) {
    for (int i = 1; i < kUndo; ++i) game.undo[i - 1] = game.undo[i];
    --game.undoCount;
  }
  game.undo[game.undoCount++] = Change{static_cast<uint8_t>(space), game.shades[space]};
  setShade(game, space, game.brush);
  return true;
}

// Takes the last filling back and gives its space, or 0.
inline int undo(Game& game) {
  if (game.done || game.undoCount == 0) return 0;
  const Change last = game.undo[--game.undoCount];
  setShade(game, last.space, last.shade);
  return last.space;
}

inline void start(Game& game, const int picture) {
  const uint8_t brush = game.brush;
  game = Game{};
  game.brush = brush;
  game.picture = static_cast<uint8_t>(picture);
}

}  // namespace colouring
