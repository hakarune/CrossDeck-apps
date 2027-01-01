#pragma once

// The jigsaw: a picture cut into real jigsaw pieces, each with a tab or a
// hollow on every side it shares, and the pieces put back. Tap a piece in the
// tray, then tap where it goes on the board; a piece only goes in its own
// place. Freestanding, so host-tests/kids runs it on a PC.
//
// The level is the number of pieces: 6, 12 or 24, cut in whichever columns
// and rows keep them nearest square for the picture's shape.
//
// The picture can be any size. fit() crops it to no taller than 3 by 4 and no
// wider than the board's room, and Shrinker scales it to the board and dithers
// it to black and white, one source row at a time, so a wallpaper never has to
// be in memory whole.
//
// How a piece is cut. Every inside edge has one round tab, on the middle of
// the edge, poking into one of the two pieces it divides; the edge's sign says
// which. A tab is a circle of radius r whose centre sits 4/5 r past the edge,
// so it has a neck narrower than its head, like cardboard pieces. With r a
// sixth of the shorter side of a cell, no tab reaches another edge's tab or a
// third piece, so owner() needs to look only at the four edges of the cell a
// pixel is in.

#include <cstdint>
#include <cstring>

#include "kids/KidsArt.h"
#include "kids/KidsCommon.h"

namespace jigsaw {

constexpr int kMaxSide = 6;
constexpr int kMaxPieces = 24;
// The board's room is at most this big (the 552 wide panel less margins).
constexpr int kMaxWidth = 528;
constexpr int kMaxHeight = 480;
// Sources wider or taller than this are refused: the row buffers would be too
// much to ask of the smaller device.
constexpr int kMaxSource = 2400;

constexpr int piecesFor(const kids::Level level) {
  return level == kids::Level::Easy ? 6 : level == kids::Level::Normal ? 12 : 24;
}

// --- the picture ---------------------------------------------------------------

struct Fit {
  // The part of the source used.
  int cropX = 0;
  int cropY = 0;
  int cropW = 0;
  int cropH = 0;
  // The picture's size on the board.
  int w = 0;
  int h = 0;
};

inline Fit fit(const int sourceW, const int sourceH, const int boxW, const int boxH) {
  Fit f;
  if (sourceW < 1 || sourceH < 1 || boxW < 1 || boxH < 1) return f;
  f.cropW = sourceW;
  f.cropH = sourceH;
  // No taller than 3 by 4: a phone-shaped wallpaper loses a little off the
  // top and the bottom rather than shrinking to a strip.
  if (static_cast<int32_t>(f.cropH) * 3 > static_cast<int32_t>(f.cropW) * 4) {
    f.cropH = f.cropW * 4 / 3;
    f.cropY = (sourceH - f.cropH) / 2;
  }
  // No wider than the room.
  if (static_cast<int32_t>(f.cropW) * boxH > static_cast<int32_t>(f.cropH) * boxW) {
    f.cropW = static_cast<int>(static_cast<int32_t>(f.cropH) * boxW / boxH);
    if (f.cropW < 1) f.cropW = 1;
    f.cropX = (sourceW - f.cropW) / 2;
  }
  // Now as tall as the room, and as wide as that makes it.
  f.h = boxH;
  f.w = static_cast<int>(static_cast<int32_t>(f.cropW) * boxH / f.cropH);
  if (f.w > boxW) f.w = boxW;
  if (f.w < 1) f.w = 1;
  return f;
}

constexpr int strideFor(const int w) { return (w + 7) / 8; }

// Whether pixel (x, y) of a BW1 picture is ink.
inline bool inkAt(const uint8_t* bits, const int stride, const int x, const int y) {
  return (bits[y * stride + (x >> 3)] >> (7 - (x & 7))) & 1;
}

// Scales a source to Fit's size, averaging every source pixel a board pixel
// covers (or repeating one, for a small source), and dithers the grey to black
// and white with Floyd and Steinberg's weights. Large: make one on the heap.
struct Shrinker {
  uint32_t sum[kMaxWidth] = {};
  int16_t err[2][kMaxWidth + 2] = {};

  // `read(sy, gray)` fills gray[0, sourceW) with source row sy, 0 black to 255
  // white, and answers false if it could not. `bits` takes strideFor(f.w) *
  // f.h bytes.
  template <typename Read>
  bool run(const Fit& f, Read&& read, uint8_t* gray, uint8_t* bits) {
    if (f.w < 1 || f.h < 1 || f.w > kMaxWidth || f.h > kMaxHeight) return false;
    const int stride = strideFor(f.w);
    for (int i = 0; i < stride * f.h; ++i) bits[i] = 0;
    for (int x = 0; x < f.w + 2; ++x) err[0][x] = err[1][x] = 0;
    int held = -1;  // the source row in gray, so an enlarged row is read once
    for (int y = 0; y < f.h; ++y) {
      int sy0 = f.cropY + y * f.cropH / f.h;
      int sy1 = f.cropY + (y + 1) * f.cropH / f.h;
      if (sy1 <= sy0) sy1 = sy0 + 1;
      for (int x = 0; x < f.w; ++x) sum[x] = 0;
      for (int sy = sy0; sy < sy1; ++sy) {
        if (sy != held) {
          if (!read(sy, gray)) return false;
          held = sy;
        }
        for (int x = 0; x < f.w; ++x) {
          int sx0 = f.cropX + x * f.cropW / f.w;
          int sx1 = f.cropX + (x + 1) * f.cropW / f.w;
          if (sx1 <= sx0) sx1 = sx0 + 1;
          uint32_t run = 0;
          for (int sx = sx0; sx < sx1; ++sx) run += gray[sx];
          sum[x] += run / static_cast<uint32_t>(sx1 - sx0);
        }
      }
      int16_t* here = err[y & 1];
      int16_t* next = err[(y + 1) & 1];
      for (int x = 0; x < f.w + 2; ++x) next[x] = 0;
      for (int x = 0; x < f.w; ++x) {
        const int value = static_cast<int>(sum[x] / static_cast<uint32_t>(sy1 - sy0)) + here[x + 1];
        const bool ink = value < 128;
        const int e = value - (ink ? 0 : 255);
        if (ink) bits[y * stride + (x >> 3)] |= static_cast<uint8_t>(0x80 >> (x & 7));
        here[x + 2] = static_cast<int16_t>(here[x + 2] + e * 7 / 16);
        next[x] = static_cast<int16_t>(next[x] + e * 3 / 16);
        next[x + 1] = static_cast<int16_t>(next[x + 1] + e * 5 / 16);
        next[x + 2] = static_cast<int16_t>(next[x + 2] + e / 16);
      }
    }
    return true;
  }
};

// --- the pieces ------------------------------------------------------------------

struct Game {
  uint8_t cols = 0;
  uint8_t rows = 0;
  uint16_t w = 0;
  uint16_t h = 0;
  // across[r * kMaxSide + c]: the edge right of cell (c, r). +1, its tab pokes
  // right (the left piece owns it); -1, left.
  int8_t across[kMaxSide * kMaxSide] = {};
  // down[r * kMaxSide + c]: the edge under cell (c, r). +1, its tab pokes down.
  int8_t down[kMaxSide * kMaxSide] = {};
  bool placed[kMaxPieces] = {};
  // The pieces still to place, in the jumbled order the tray shows them.
  uint8_t tray[kMaxPieces] = {};
  uint8_t trayCount = 0;
  // The first piece the tray shows; MORE PIECES moves it on.
  uint8_t trayStart = 0;
  int8_t selected = -1;
  uint16_t wrong = 0;
};

inline int pieceCount(const Game& g) { return g.cols * g.rows; }
inline bool solved(const Game& g) { return g.cols > 0 && g.trayCount == 0; }

// Columns and rows for `pieces` on a w by h picture: the factor pair, at most
// kMaxSide each way, whose cells are nearest square.
inline void gridFor(const int pieces, const int w, const int h, int& cols, int& rows) {
  cols = 1;
  rows = pieces;
  int64_t best = -1;
  for (int c = 1; c <= kMaxSide; ++c) {
    if (pieces % c != 0) continue;
    const int r = pieces / c;
    if (r > kMaxSide) continue;
    // Cell w/c by h/r; compare the longer side over the shorter, cross-multiplied.
    const int64_t a = static_cast<int64_t>(w) * r;
    const int64_t b = static_cast<int64_t>(h) * c;
    const int64_t score = a > b ? a * 1000 / b : b * 1000 / a;
    if (best < 0 || score < best) {
      best = score;
      cols = c;
      rows = r;
    }
  }
}

inline int edgeX(const Game& g, const int c) { return c * g.w / g.cols; }
inline int edgeY(const Game& g, const int r) { return r * g.h / g.rows; }
inline int knobRadius(const Game& g) {
  const int cw = g.w / g.cols;
  const int ch = g.h / g.rows;
  const int r = (cw < ch ? cw : ch) / 6;
  return r < 2 ? 2 : r;
}
// How far a piece reaches past its cell: a tab's centre offset plus radius.
inline int reach(const Game& g) {
  const int r = knobRadius(g);
  return r + r * 4 / 5 + 1;
}

inline void start(Game& g, const kids::Level level, kids::Rng& rng, const int w, const int h) {
  g = Game{};
  g.w = static_cast<uint16_t>(w);
  g.h = static_cast<uint16_t>(h);
  int cols = 1;
  int rows = 1;
  gridFor(piecesFor(level), w, h, cols, rows);
  g.cols = static_cast<uint8_t>(cols);
  g.rows = static_cast<uint8_t>(rows);
  for (int i = 0; i < kMaxSide * kMaxSide; ++i) {
    g.across[i] = rng.below(2) == 0 ? 1 : -1;
    g.down[i] = rng.below(2) == 0 ? 1 : -1;
  }
  const int n = pieceCount(g);
  for (int i = 0; i < n; ++i) g.tray[i] = static_cast<uint8_t>(i);
  for (int i = n - 1; i > 0; --i) {
    const int j = rng.below(i + 1);
    const uint8_t t = g.tray[i];
    g.tray[i] = g.tray[j];
    g.tray[j] = t;
  }
  g.trayCount = static_cast<uint8_t>(n);
}

namespace detail {
inline int cellOf(const int v, const int n, const int size) {
  int c = v * n / size;
  if (c >= n) c = n - 1;
  while (c > 0 && v < c * size / n) --c;
  while (c + 1 < n && v >= (c + 1) * size / n) ++c;
  return c;
}
inline bool inCircle(const int x, const int y, const int cx, const int cy, const int r) {
  const int dx = x - cx;
  const int dy = y - cy;
  return dx * dx + dy * dy <= r * r;
}
}  // namespace detail

// The piece pixel (x, y) of the picture belongs to, row by row from the top
// left; -1 off the picture.
inline int owner(const Game& g, const int x, const int y) {
  if (g.cols == 0 || x < 0 || y < 0 || x >= g.w || y >= g.h) return -1;
  const int c = detail::cellOf(x, g.cols, g.w);
  const int r = detail::cellOf(y, g.rows, g.h);
  const int radius = knobRadius(g);
  const int off = radius * 4 / 5;
  const int midX = (edgeX(g, c) + edgeX(g, c + 1)) / 2;
  const int midY = (edgeY(g, r) + edgeY(g, r + 1)) / 2;
  if (c > 0 && g.across[r * kMaxSide + c - 1] > 0 && detail::inCircle(x, y, edgeX(g, c) + off, midY, radius))
    return r * g.cols + c - 1;
  if (c + 1 < g.cols && g.across[r * kMaxSide + c] < 0 && detail::inCircle(x, y, edgeX(g, c + 1) - off, midY, radius))
    return r * g.cols + c + 1;
  if (r > 0 && g.down[(r - 1) * kMaxSide + c] > 0 && detail::inCircle(x, y, midX, edgeY(g, r) + off, radius))
    return (r - 1) * g.cols + c;
  if (r + 1 < g.rows && g.down[r * kMaxSide + c] < 0 && detail::inCircle(x, y, midX, edgeY(g, r + 1) - off, radius))
    return (r + 1) * g.cols + c;
  return r * g.cols + c;
}

// Whether (x, y), owned by `piece`, is on its cut: a pixel `width` away
// belongs to another piece or is off the picture. A piece drawn shrunk asks
// for a wider cut, so the line survives the shrinking.
inline bool onCut(const Game& g, const int piece, const int x, const int y, const int width = 1) {
  return owner(g, x - width, y) != piece || owner(g, x + width, y) != piece || owner(g, x, y - width) != piece ||
         owner(g, x, y + width) != piece;
}

// owner() and onCut() worked out once per puzzle instead of once per pixel:
// the cell of every column and row and the edges, so drawing asks no
// divisions. Drawing a board asks owner() five times a pixel, which on the
// device took over a second a tap; ownerAt() gives the same answers.
struct Cuts {
  uint16_t w = 0;
  uint16_t h = 0;
  uint8_t cols = 0;
  uint8_t rows = 0;
  int16_t radius = 0;
  int16_t off = 0;
  int16_t edgeX[kMaxSide + 1] = {};
  int16_t edgeY[kMaxSide + 1] = {};
  uint8_t colOf[kMaxWidth] = {};
  uint8_t rowOf[kMaxHeight] = {};
  // Half the width of a tab, by rows from its middle.
  uint8_t tabHalf[kMaxHeight / 6 + 1] = {};
};

inline bool cutsMatch(const Cuts& k, const Game& g) {
  return k.cols == g.cols && k.rows == g.rows && k.w == g.w && k.h == g.h;
}

inline void makeCuts(Cuts& k, const Game& g) {
  k = Cuts{};
  k.w = g.w;
  k.h = g.h;
  k.cols = g.cols;
  k.rows = g.rows;
  if (g.cols == 0 || g.rows == 0 || g.w > kMaxWidth || g.h > kMaxHeight) return;
  k.radius = static_cast<int16_t>(knobRadius(g));
  k.off = static_cast<int16_t>(k.radius * 4 / 5);
  int wide = k.radius;
  for (int dy = 0; dy <= k.radius; ++dy) {
    while (wide * wide + dy * dy > k.radius * k.radius) --wide;
    k.tabHalf[dy] = static_cast<uint8_t>(wide);
  }
  for (int c = 0; c <= g.cols; ++c) k.edgeX[c] = static_cast<int16_t>(edgeX(g, c));
  for (int r = 0; r <= g.rows; ++r) k.edgeY[r] = static_cast<int16_t>(edgeY(g, r));
  for (int x = 0; x < g.w; ++x) k.colOf[x] = static_cast<uint8_t>(detail::cellOf(x, g.cols, g.w));
  for (int y = 0; y < g.h; ++y) k.rowOf[y] = static_cast<uint8_t>(detail::cellOf(y, g.rows, g.h));
}

// owner(g, x, y), for cuts made by makeCuts(k, g).
inline int ownerAt(const Game& g, const Cuts& k, const int x, const int y) {
  if (k.cols == 0 || x < 0 || y < 0 || x >= k.w || y >= k.h) return -1;
  const int c = k.colOf[x];
  const int r = k.rowOf[y];
  const int radius = k.radius;
  const int off = k.off;
  const int midX = (k.edgeX[c] + k.edgeX[c + 1]) / 2;
  const int midY = (k.edgeY[r] + k.edgeY[r + 1]) / 2;
  if (c > 0 && g.across[r * kMaxSide + c - 1] > 0 && detail::inCircle(x, y, k.edgeX[c] + off, midY, radius))
    return r * k.cols + c - 1;
  if (c + 1 < k.cols && g.across[r * kMaxSide + c] < 0 && detail::inCircle(x, y, k.edgeX[c + 1] - off, midY, radius))
    return r * k.cols + c + 1;
  if (r > 0 && g.down[(r - 1) * kMaxSide + c] > 0 && detail::inCircle(x, y, midX, k.edgeY[r] + off, radius))
    return (r - 1) * k.cols + c;
  if (r + 1 < k.rows && g.down[r * kMaxSide + c] < 0 && detail::inCircle(x, y, midX, k.edgeY[r + 1] - off, radius))
    return (r + 1) * k.cols + c;
  return r * k.cols + c;
}

// onCut(g, piece, x, y, width), for cuts made by makeCuts(k, g).
inline bool onCutAt(const Game& g, const Cuts& k, const int piece, const int x, const int y, const int width = 1) {
  return ownerAt(g, k, x - width, y) != piece || ownerAt(g, k, x + width, y) != piece ||
         ownerAt(g, k, x, y - width) != piece || ownerAt(g, k, x, y + width) != piece;
}

// The owners of row y from column x0 to before x1, into row[0...]: the same
// answers as ownerAt(), a stretch at a time. -1 off the picture.
inline void ownerRow(const Game& g, const Cuts& k, const int y, const int x0, const int x1, int8_t* row) {
  const auto set = [&](int from, int to, const int piece) {
    if (from < x0) from = x0;
    if (to > x1) to = x1;
    if (to > from) std::memset(row + (from - x0), piece, static_cast<size_t>(to - from));
  };
  if (k.cols == 0 || y < 0 || y >= k.h) {
    set(x0, x1, -1);
    return;
  }
  set(x0, 0, -1);
  set(k.w, x1, -1);
  const int r = k.rowOf[y];
  for (int c = 0; c < k.cols; ++c) set(k.edgeX[c], k.edgeX[c + 1], r * k.cols + c);
  const auto half = [&](const int dy) { return static_cast<int>(k.tabHalf[dy < 0 ? -dy : dy]); };
  const auto across = [&](const int dy) { return dy <= k.radius && dy >= -k.radius; };
  const int side = y - (k.edgeY[r] + k.edgeY[r + 1]) / 2;
  if (across(side)) {
    const int wide = half(side);
    for (int c = 1; c < k.cols; ++c) {
      const bool right = g.across[r * kMaxSide + c - 1] > 0;
      const int middle = k.edgeX[c] + (right ? k.off : -k.off);
      set(middle - wide, middle + wide + 1, r * k.cols + (right ? c - 1 : c));
    }
  }
  for (int edge = r; edge <= r + 1; ++edge) {
    if (edge == 0 || edge == k.rows) continue;
    const bool above = edge == r;  // the edge over this row's cells, whose tabs poke down into them
    const int dy = y - (k.edgeY[edge] + (above ? k.off : -k.off));
    if (!across(dy)) continue;
    const int wide = half(dy);
    for (int c = 0; c < k.cols; ++c) {
      if ((g.down[(edge - 1) * kMaxSide + c] > 0) != above) continue;
      const int middle = (k.edgeX[c] + k.edgeX[c + 1]) / 2;
      set(middle - wide, middle + wide + 1, (above ? r - 1 : r + 1) * k.cols + c);
    }
  }
}

// Rows with the same number have the same owners: most have no tab in them, and
// are like their neighbours.
inline int rowKind(const Cuts& k, const int y) {
  if (k.cols == 0 || y < 0 || y >= k.h) return -1;
  const int r = k.rowOf[y];
  const int side = y - (k.edgeY[r] + k.edgeY[r + 1]) / 2;
  const int reach = k.off + k.radius;
  const bool tab = (side <= k.radius && side >= -k.radius) || y <= k.edgeY[r] + reach || y >= k.edgeY[r + 1] - reach;
  return tab ? kMaxSide + y : r;
}

// The rectangle that holds all of a piece, tabs included: [x0, x1) by [y0, y1).
struct Box {
  int x0 = 0;
  int y0 = 0;
  int x1 = 0;
  int y1 = 0;
  int width() const { return x1 - x0; }
  int height() const { return y1 - y0; }
};

inline Box pieceBox(const Game& g, const int piece) {
  Box b;
  if (g.cols == 0 || piece < 0 || piece >= pieceCount(g)) return b;
  const int c = piece % g.cols;
  const int r = piece / g.cols;
  const int m = reach(g);
  b.x0 = edgeX(g, c) - m;
  b.x1 = edgeX(g, c + 1) + m;
  b.y0 = edgeY(g, r) - m;
  b.y1 = edgeY(g, r + 1) + m;
  if (b.x0 < 0) b.x0 = 0;
  if (b.y0 < 0) b.y0 = 0;
  if (b.x1 > g.w) b.x1 = g.w;
  if (b.y1 > g.h) b.y1 = g.h;
  return b;
}

// --- the tray ------------------------------------------------------------------

// How many pieces the tray shows at once, and in how many columns (two rows).
constexpr int trayColumns(const kids::Level level) {
  return level == kids::Level::Easy ? 3 : level == kids::Level::Normal ? 4 : 5;
}
constexpr int traySlots(const kids::Level level) { return trayColumns(level) * 2; }

// The piece in tray slot `slot`, or -1 for an empty slot.
inline int trayPiece(const Game& g, const int slots, const int slot) {
  if (slot < 0 || slot >= slots) return -1;
  const int at = g.trayStart + slot;
  return at < g.trayCount ? g.tray[at] : -1;
}

inline bool morePieces(const Game& g, const int slots) { return g.trayCount > slots; }

// MORE PIECES: the next handful, round to the start again after the last.
inline void nextPieces(Game& g, const int slots) {
  if (!morePieces(g, slots)) {
    g.trayStart = 0;
    return;
  }
  const int next = g.trayStart + slots;
  g.trayStart = static_cast<uint8_t>(next >= g.trayCount ? 0 : next);
}

// Tap a tray slot: picks its piece up, or puts it down if it was already up.
inline bool select(Game& g, const int slots, const int slot) {
  const int piece = trayPiece(g, slots, slot);
  if (piece < 0) return false;
  g.selected = static_cast<int8_t>(g.selected == piece ? -1 : piece);
  return true;
}

enum class Drop : uint8_t { Nothing, Placed, Wrong };

// Tap the board at picture pixel (x, y) with a piece picked up.
inline Drop drop(Game& g, const int x, const int y) {
  if (g.selected < 0) return Drop::Nothing;
  const int at = owner(g, x, y);
  if (at < 0 || g.placed[at]) return Drop::Nothing;
  if (at != g.selected) {
    ++g.wrong;
    return Drop::Wrong;
  }
  g.placed[at] = true;
  int i = 0;
  while (i < g.trayCount && g.tray[i] != at) ++i;
  for (; i + 1 < g.trayCount; ++i) g.tray[i] = g.tray[i + 1];
  if (g.trayCount > 0) --g.trayCount;
  if (g.trayStart >= g.trayCount) g.trayStart = 0;
  g.selected = -1;
  return Drop::Placed;
}

}  // namespace jigsaw
