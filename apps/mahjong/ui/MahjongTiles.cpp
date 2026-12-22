// From CrossRetro's MahjongTiles.cpp. GPL-3.0-or-later.
#include "MahjongTiles.h"

#include <cstdio>

#include "MahjongTileArt.h"

namespace mahjong {

namespace {

namespace fui = freeink::ui;

const fui::Paint kInk = fui::Paint::solid(fui::Color::Black);
const fui::Paint kPaper = fui::Paint::solid(fui::Color::White);

struct Spot {
  uint8_t x;
  uint8_t y;
};

// Where the pips go on a dot tile, in percent of the face's inner area. These
// are the set's own arrangements: the 3 on a diagonal, the 7 as a slant of
// three over a square of four.
constexpr Spot kDots[9][9] = {
    {{50, 50}},
    {{50, 25}, {50, 75}},
    {{22, 22}, {50, 50}, {78, 78}},
    {{28, 28}, {72, 28}, {28, 72}, {72, 72}},
    {{25, 22}, {75, 22}, {50, 50}, {25, 78}, {75, 78}},
    {{28, 20}, {72, 20}, {28, 50}, {72, 50}, {28, 80}, {72, 80}},
    {{20, 14}, {50, 28}, {80, 42}, {30, 66}, {70, 66}, {30, 88}, {70, 88}},
    {{28, 14}, {72, 14}, {28, 38}, {72, 38}, {28, 62}, {72, 62}, {28, 86}, {72, 86}},
    {{20, 18}, {50, 18}, {80, 18}, {20, 50}, {50, 50}, {80, 50}, {20, 82}, {50, 82}, {80, 82}},
};

// Bamboo sticks: centres, and how many rows the tallest column has, which sets
// the stick's length. The 1 is drawn on its own (a single tall stalk).
struct Sticks {
  uint8_t rows;
  Spot at[9];
};
constexpr Sticks kBamboo[9] = {
    {1, {{50, 50}}},
    {2, {{50, 25}, {50, 75}}},
    {2, {{50, 25}, {28, 75}, {72, 75}}},
    {2, {{30, 25}, {70, 25}, {30, 75}, {70, 75}}},
    {2, {{22, 25}, {78, 25}, {50, 50}, {22, 75}, {78, 75}}},
    {2, {{20, 25}, {50, 25}, {80, 25}, {20, 75}, {50, 75}, {80, 75}}},
    {3, {{50, 17}, {20, 50}, {50, 50}, {80, 50}, {20, 83}, {50, 83}, {80, 83}}},
    {2, {{14, 25}, {38, 25}, {62, 25}, {86, 25}, {14, 75}, {38, 75}, {62, 75}, {86, 75}}},
    {3, {{20, 17}, {50, 17}, {80, 17}, {20, 50}, {50, 50}, {80, 50}, {20, 83}, {50, 83}, {80, 83}}},
};

constexpr const char* kWindLetters[4] = {"E", "S", "W", "N"};
constexpr const char* kWindNames[4] = {"EAST", "SOUTH", "WEST", "NORTH"};
constexpr const char* kDragonNames[3] = {"RED", "GREEN", "WHITE"};

int16_t px(const fui::Rect& r, const int percent, const bool vertical) {
  return static_cast<int16_t>(vertical ? r.y + r.height * percent / 100 : r.x + r.width * percent / 100);
}

// Text centred on a point, one line.
void centred(toybox::Screen& screen, const int16_t cx, const int16_t cy, const int16_t width, const char* text,
             const fui::FontId font) {
  fui::TextStyle style;
  style.font = font;
  style.align = fui::TextAlign::Center;
  style.maxLines = 1;
  const int16_t line = screen.target().lineHeight(font);
  screen.target().text(
      fui::makeRect(static_cast<int16_t>(cx - width / 2), static_cast<int16_t>(cy - line / 2), width, line), text,
      style);
}

void drawDots(toybox::Screen& screen, const fui::Rect& inner, const int rank) {
  const int16_t span = inner.width < inner.height ? inner.width : inner.height;
  int16_t r = static_cast<int16_t>(rank == 1 ? span / 3 : rank <= 4 ? span / 6 : rank <= 6 ? span / 7 : span / 9);
  if (r < 3) r = 3;
  for (int n = 0; n < rank; ++n) {
    const Spot s = kDots[rank - 1][n];
    const int16_t cx = px(inner, s.x, false);
    const int16_t cy = px(inner, s.y, true);
    const int16_t weight = static_cast<int16_t>(r / 3 < 2 ? 2 : r / 3);
    toybox::ring(screen, cx, cy, r, weight, fui::Color::Black, fui::Color::White);
    toybox::disc(screen, cx, cy, static_cast<int16_t>(r / 3 < 1 ? 1 : r / 3), fui::Color::Black);
  }
}

void stick(toybox::Screen& screen, const int16_t cx, const int16_t cy, const int16_t w, const int16_t h,
           const int nodes) {
  screen.target().fill(fui::makeRect(static_cast<int16_t>(cx - w / 2), static_cast<int16_t>(cy - h / 2), w, h), kInk,
                       static_cast<uint8_t>(w / 3));
  for (int n = 1; n <= nodes; ++n) {
    const int16_t y = static_cast<int16_t>(cy - h / 2 + h * n / (nodes + 1));
    screen.target().fill(fui::makeRect(static_cast<int16_t>(cx - w / 2), y, w, 2), kPaper);
  }
}

void drawBamboo(toybox::Screen& screen, const fui::Rect& inner, const int rank) {
  const Sticks& layout = kBamboo[rank - 1];
  int16_t w = static_cast<int16_t>(inner.width / (rank == 1 ? 4 : rank == 8 ? 9 : 7));
  if (w < 3) w = 3;
  if (rank == 1) {
    stick(screen, px(inner, 50, false), px(inner, 50, true), w, static_cast<int16_t>(inner.height * 9 / 10), 3);
    return;
  }
  const int16_t h = static_cast<int16_t>(inner.height / layout.rows * 8 / 10);
  for (int n = 0; n < rank; ++n) {
    stick(screen, px(inner, layout.at[n].x, false), px(inner, layout.at[n].y, true), w, h, 1);
  }
}

void drawHonour(toybox::Screen& screen, const fui::Rect& face, const fui::Rect& inner, const uint8_t kind,
                const bool labels) {
  const fui::FontId big = face.height >= 52 ? toybox::kDisplayFont : toybox::kUiFont;
  const int16_t cx = static_cast<int16_t>(inner.x + inner.width / 2);
  const int16_t glyphY = static_cast<int16_t>(labels ? inner.y + inner.height * 2 / 5 : inner.y + inner.height / 2);
  const int16_t labelY = static_cast<int16_t>(inner.bottom() - screen.target().lineHeight(toybox::kSmallFont) / 2);
  const Suit suit = suitOf(kind);
  const int rank = rankOf(kind);
  if (suit == Suit::Characters) {
    char digit[2] = {static_cast<char>('0' + rank), 0};
    centred(screen, cx, glyphY, inner.width, digit, big);
    if (labels) {
      centred(screen, cx, labelY, face.width, "WAN", toybox::kSmallFont);
    } else {
      // Without the label, a bar under the numeral keeps a character apart
      // from anything else with a number on it.
      screen.target().fill(
          fui::makeRect(static_cast<int16_t>(cx - inner.width / 4), static_cast<int16_t>(inner.bottom() - 3),
                        static_cast<int16_t>(inner.width / 2), 2),
          kInk);
    }
    return;
  }
  if (suit == Suit::Wind) {
    centred(screen, cx, glyphY, inner.width, kWindLetters[rank - 1], big);
    if (labels) centred(screen, cx, labelY, face.width, kWindNames[rank - 1], toybox::kSmallFont);
    return;
  }
  // Dragons. Red is the box-and-stroke of its character, white is the empty
  // double frame real sets print, and green is its initial.
  const int16_t markH = static_cast<int16_t>(labels ? inner.height * 3 / 5 : inner.height);
  const fui::Rect mark = fui::makeRect(inner.x, static_cast<int16_t>(glyphY - markH / 2), inner.width, markH);
  if (rank == 1) {
    const int16_t bw = static_cast<int16_t>(mark.width * 3 / 4);
    const int16_t bh = static_cast<int16_t>(mark.height * 2 / 5);
    screen.target().stroke(
        fui::makeRect(static_cast<int16_t>(cx - bw / 2), static_cast<int16_t>(glyphY - bh / 2), bw, bh), kInk, 3);
    screen.target().fill(fui::makeRect(static_cast<int16_t>(cx - 2), mark.y, 4, mark.height), kInk);
  } else if (rank == 2) {
    centred(screen, cx, glyphY, inner.width, "G", big);
  } else {
    const int16_t inset = static_cast<int16_t>(mark.width / 8);
    screen.target().stroke(mark, kInk, 2);
    screen.target().stroke(
        fui::makeRect(static_cast<int16_t>(mark.x + inset), static_cast<int16_t>(mark.y + inset),
                      static_cast<int16_t>(mark.width - inset * 2), static_cast<int16_t>(mark.height - inset * 2)),
        kInk, 2);
  }
  // The white dragon is the empty frame, and its name is wider than the tile.
  if (labels && rank != 3) centred(screen, cx, labelY, face.width, kDragonNames[rank - 1], toybox::kSmallFont);
}

// The index in the face's top-left corner, the way Western-printed sets carry
// one: the number on a suited tile, the compass letter on a wind. The drawings
// write numbers and winds in Chinese, and this is what lets someone who does
// not read them play. Dragons carry none: theirs are three different pictures.
// Drawn on a paper patch so it reads wherever it overlaps the drawing.
void cornerIndex(toybox::Screen& screen, const fui::Rect& face, const uint8_t kind, const bool ringed) {
  const Suit suit = suitOf(kind);
  if (suit == Suit::Dragon || face.width < 28) return;
  const int rank = rankOf(kind);
  char text[2] = {suit == Suit::Wind ? kWindLetters[rank - 1][0] : static_cast<char>('0' + rank), 0};
  fui::TextStyle style;
  style.font = toybox::kTileFont;
  style.align = fui::TextAlign::Left;
  style.maxLines = 1;
  const int16_t width = screen.target().measureText(style.font, text, style).width;
  // toybox_10: the capitals' ink starts 4px into the 21px line box and is 13px
  // tall (toybox::kTileCut), so this puts the ink 4px inside the frame -- or
  // inside the ring, which a hint or a claimed tile draws from 3px to 6px in.
  const int16_t inset = ringed ? 8 : 4;
  const int16_t left = static_cast<int16_t>(face.x + inset);
  const int16_t capTop = static_cast<int16_t>(face.y + inset);
  const int16_t inkTop = static_cast<int16_t>(toybox::kTileCut.ascender - toybox::kTileCut.inkHeight);
  screen.target().fill(
      fui::makeRect(static_cast<int16_t>(left - 1), static_cast<int16_t>(capTop - 1), static_cast<int16_t>(width + 2),
                    static_cast<int16_t>(toybox::kTileCut.inkHeight + 2)),
      kPaper);
  screen.target().text(fui::makeRect(left, static_cast<int16_t>(capTop - inkTop), static_cast<int16_t>(width + 2),
                                     toybox::kTileCut.lineHeight),
                       text, style);
}

}  // namespace

void tileName(const uint8_t kind, char* out, const int size) {
  if (size <= 0) return;
  if (kind >= kKinds) {
    std::snprintf(out, static_cast<size_t>(size), "?");
    return;
  }
  const int rank = rankOf(kind);
  switch (suitOf(kind)) {
    case Suit::Dots:
      std::snprintf(out, static_cast<size_t>(size), "%d DOTS", rank);
      return;
    case Suit::Bamboo:
      std::snprintf(out, static_cast<size_t>(size), "%d BAMBOO", rank);
      return;
    case Suit::Characters:
      std::snprintf(out, static_cast<size_t>(size), "%d CHARACTERS", rank);
      return;
    case Suit::Wind:
      std::snprintf(out, static_cast<size_t>(size), "%s WIND", kWindNames[rank - 1]);
      return;
    case Suit::Dragon:
      std::snprintf(out, static_cast<size_t>(size), "%s DRAGON", kDragonNames[rank - 1]);
      return;
  }
}

void drawTile(toybox::Screen& screen, const freeink::ui::Rect& face, const uint8_t kind, const Mark mark) {
  const uint8_t radius = static_cast<uint8_t>(face.width / 8 > 6 ? 6 : face.width / 8);
  screen.target().fill(face, mark == Mark::Selected ? fui::Paint::dither(fui::Color::LightGray) : kPaper, radius);
  screen.target().stroke(face, kInk, 2, radius);
  if (mark == Mark::Ringed) {
    screen.target().stroke(fui::makeRect(static_cast<int16_t>(face.x + 3), static_cast<int16_t>(face.y + 3),
                                         static_cast<int16_t>(face.width - 6), static_cast<int16_t>(face.height - 6)),
                           kInk, 3, radius);
  }
  if (kind >= kKinds) return;
  const int16_t padX = static_cast<int16_t>(face.width / 7 + 2);
  const int16_t padY = static_cast<int16_t>(face.height / 9 + 2);
  const fui::Rect inner =
      fui::makeRect(static_cast<int16_t>(face.x + padX), static_cast<int16_t>(face.y + padY),
                    static_cast<int16_t>(face.width - padX * 2), static_cast<int16_t>(face.height - padY * 2));
  // The drawn faces (FluffyStuff's, reduced to 1 bit): the largest that fits
  // inside the frame. Below the smallest size, and for the white dragon whose
  // face is blank, the shape-drawn faces further down are used instead.
  for (int size = 0; size < kArtSizes; ++size) {
    if (kArtW[size] > inner.width || kArtH[size] > inner.height) continue;
    const uint8_t* art = tileArt(size, kind);
    if (art == nullptr) break;
    fui::BitmapRef ref;
    ref.data = art;
    ref.width = kArtW[size];
    ref.height = kArtH[size];
    screen.target().bitmap(inner, ref, fui::BitmapMode::Center, kInk);
    cornerIndex(screen, face, kind, mark == Mark::Ringed);
    return;
  }
  switch (suitOf(kind)) {
    case Suit::Dots:
      drawDots(screen, inner, rankOf(kind));
      return;
    case Suit::Bamboo:
      drawBamboo(screen, inner, rankOf(kind));
      return;
    default:
      drawHonour(screen, face, inner, kind, face.height >= 58 && face.width >= 44);
      return;
  }
}

void drawBack(toybox::Screen& screen, const freeink::ui::Rect& face) {
  const uint8_t radius = static_cast<uint8_t>(face.width / 8 > 6 ? 6 : face.width / 8);
  screen.target().fill(face, fui::Paint::dither(fui::Color::DarkGray), radius);
  screen.target().stroke(face, kInk, 2, radius);
}

}  // namespace mahjong
