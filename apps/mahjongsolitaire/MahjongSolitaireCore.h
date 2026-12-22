#pragma once

// From CrossRetro's MahjongSolitaireCore.h. GPL-3.0-or-later.
// MAHJONG SOLITAIRE's rules, freestanding: no Arduino, no renderer, no storage,
// so host-tests/mahjong can deal and clear thousands of boards on a laptop.
//
// Tiles stand in layers. A tile is FREE when nothing lies on it and it can
// slide out left or right. Two free tiles of the same face are a pair and
// leave together; the board is cleared when every tile has gone.
//
// Every deal is solvable. It is built backwards: tiles are taken off the full
// layout two free positions at a time, and each pair taken is given one face.
// Playing that removal order forwards clears the board, so a winning line
// always exists from the deal (a player can still play themselves into a
// corner, which is what SHUFFLE is for).
//
// Positions are in half-tile units, so a layer can sit offset by half a tile.

#include <cstddef>
#include <cstdint>

#include "MahjongKinds.h"

namespace mjsol {

constexpr int kMaxTiles = 144;
constexpr int kNone = -1;

struct Spot {
  uint8_t x;  // half-tile units
  uint8_t y;
  uint8_t z;
};

struct Layout {
  const char* name;
  int count;
  int width;   // half-tile units, across every layer
  int height;  // half-tile units
  Spot spots[kMaxTiles];
};

int layoutCount();
// The layout's tiles. Built on demand into one shared table (about 440 bytes
// of RAM rather than one per layout), so a reference is good until layout() is
// next called with a different index.
const Layout& layout(int index);
const char* layoutName(int index);

struct Board {
  uint8_t layoutIndex = 0;
  uint8_t kinds[kMaxTiles]{};
  // Bit n set while tile n is still on the board.
  uint8_t present[kMaxTiles / 8]{};
  // Tiles taken, two at a time, newest last: UNDO walks it back. Cleared by a
  // shuffle, which changes the faces an undo would restore.
  uint8_t history[kMaxTiles]{};
  uint8_t historyCount = 0;
  uint16_t shuffles = 0;
  // The tile the player has picked, or kNone.
  int16_t selected = kNone;
  // The layout NEW GAME deals: the menu's choice, kept apart from the board in
  // play so changing it never rearranges a game in progress.
  uint8_t nextLayout = 0;
};

// Whether a game has been dealt and not finished: the menu's CONTINUE.
bool inProgress(const Board& board);

inline bool isPresent(const Board& board, const int n) { return (board.present[n / 8] >> (n % 8)) & 1u; }
int remaining(const Board& board);
bool cleared(const Board& board);
bool isFree(const Board& board, int n);

// A fresh, solvable deal of the layout. `seed` makes it reproducible. When
// `order` is given it receives the clearing line the deal was built from: tile
// indices, two per pair, in playing order. The tests replay it; the game does
// not need it.
void deal(Board& board, int layoutIndex, uint32_t seed, uint8_t* order = nullptr);

// A free matching pair, as two indices, or false when there is none.
bool findPair(const Board& board, int& a, int& b);
bool stuck(const Board& board);

enum class Tap : uint8_t {
  Ignored,   // not a tile, or the board is cleared
  Blocked,   // a tile that cannot move yet
  Picked,    // now selected
  Dropped,   // the selected tile was tapped again
  Mismatch,  // a different face: the new tile is selected instead
  Matched,   // the pair left the board
};
Tap tap(Board& board, int n);

bool undo(Board& board);
// Re-deals the faces still on the board, solvably, keeping where tiles stand.
// The pairs left are the same pairs; only which spot holds which face moves.
void shuffle(Board& board, uint32_t seed, uint8_t* order = nullptr);

constexpr size_t kSaveBytes = 4 + kMaxTiles + kMaxTiles / 8 + kMaxTiles + 4;
void encode(const Board& board, uint8_t* out);
bool decode(const uint8_t* in, Board& board);

}  // namespace mjsol
