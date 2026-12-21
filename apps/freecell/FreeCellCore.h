#pragma once

// FREECELL's rules, freestanding: no Arduino, no renderer, no storage.
//
// The deals are the numbered deals of the FreeCell that came with Windows,
// from the same generator, so deal 1 here is deal 1 there and a player can
// look a deal up by its number.
//
// Places are numbered: 0-7 the cascades, 8-11 the free cells, 12-15 the
// foundations (one per suit, in cards::Suit order).

#include <cstddef>
#include <cstdint>

#include "cards/Cards.h"

namespace freecell {

constexpr int kCascades = 8;
constexpr int kCells = 4;
constexpr int kFirstCell = 8;
constexpr int kFirstFoundation = 12;
constexpr int kPlaces = 16;
constexpr int kMaxColumn = 52;
constexpr int kHistory = 160;
constexpr uint32_t kMaxDeal = 1000000;

struct Move {
  uint8_t from = 0;
  uint8_t to = 0;
  uint8_t count = 0;
  // An automatic move to a foundation that rode along with the move before it:
  // undo takes them back together.
  bool chained = false;
};

struct Board {
  uint8_t columns[kCascades][kMaxColumn]{};
  uint8_t heights[kCascades]{};
  uint8_t cells[kCells] = {cards::kNoCard, cards::kNoCard, cards::kNoCard, cards::kNoCard};
  // How many cards each suit's foundation holds: 13 is complete.
  uint8_t foundations[cards::kSuits]{};
  uint32_t deal = 0;  // 0 = no game yet
  Move history[kHistory];
  uint8_t historyCount = 0;
  uint16_t moves = 0;
};

// Deals the Windows deal `number` (1 to kMaxDeal).
void deal(Board& board, uint32_t number);

bool won(const Board& board);
bool inProgress(const Board& board);

// The card on top of a place, or kNoCard.
uint8_t topOf(const Board& board, int place);
// How many cards from the bottom of `cascade` up are one run: each a rank
// lower and the other colour than the one under it. At least 1 when the
// cascade holds anything.
int runLength(const Board& board, int cascade);
// The most cards one move may carry to `to`, given the free cells and empty
// cascades it can pass them through.
int maxCarry(const Board& board, int to);

// Whether `count` cards off the top of `from` may go to `to`.
bool canMove(const Board& board, int from, int to, int count);
// Moves them, then sends every safe card up to the foundations. False when
// the move is not allowed.
bool move(Board& board, int from, int to, int count);
// The best place for the top `count` cards of `from` with no target named: a
// foundation, then a cascade that takes them, then an empty cell. -1 if none.
int bestTarget(const Board& board, int from, int count);
// Plays every safe card to the foundations; returns how many went.
int autoPlay(Board& board);
bool undo(Board& board);
// Whether any move at all is left (other than shuffling through cells).
bool anyMove(const Board& board);

constexpr size_t kSaveBytes = 4 + 4 + 52 + kCascades + kCells + cards::kSuits + 2 + 1 + kHistory * 3;
void encode(const Board& board, uint8_t* out);
bool decode(const uint8_t* in, Board& board);

}  // namespace freecell
