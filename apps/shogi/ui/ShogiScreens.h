#pragma once

// From CrossRetro's ShogiScreens.h. GPL-3.0-or-later.
// Shogi's screens. Freestanding Toybox builders: the
// activity hands over a Model and routes what comes back.
//
// The board is drawn from the seat of `viewer`: that side's pieces start at the
// bottom and point up the screen. Pieces are the traditional pentagons,
// pointing at the side they attack, with a Latin letter (K R B G S N L P) where
// a set has its kanji. A promoted piece is drawn solid black.

#include "../ui/ToyboxScreen.h"
#include "ShogiCore.h"

namespace shogiui {

namespace fui = freeink::ui;

enum : fui::ActionId {
  ActionBack = 1,
  ActionMenuRow = 2,
  ActionBoard = 3,
  ActionHand = 4,     // value: the kind in the hand
  ActionPromote = 5,  // value: 1 promote, 0 keep
  ActionAgain = 6,
  ActionDone = 7,
  ActionHowToNext = 8,
};

enum class View : uint8_t { Menu, Board, HowTo, Result };
enum class MenuRow : int { Play = 0, NewGame, TwoPlayers, Colour, Level, HowTo, Count };

constexpr int kHowToPages = 3;

struct Model {
  const shogi::State* state = nullptr;
  View view = View::Menu;
  int howToPage = 0;
  // The side at the bottom of the board.
  uint8_t viewer = shogi::kBlack;
  bool awaitingTap = false;
  bool saveFailed = false;
  // The square picked up, or kNoSquare; the kind picked from the hand, or 0.
  int picked = shogi::kNoSquare;
  uint8_t pickedHand = 0;
  // Where the picked piece may go, by model square: 1 a move, 2 a capture.
  uint8_t marks[shogi::kSquares] = {};
  // A move into the zone waiting for PROMOTE or KEEP.
  bool askPromote = false;
  // Why the game ended, for the result screen.
  bool byRepetition = false;
};

// Where the board screen's parts go: portrait stacks them, landscape puts the
// hands and the pill in a column beside the board.
struct Layout {
  fui::Rect board;
  fui::Rect theirHand;
  fui::Rect yourHand;
  fui::Rect bar;  // the status pill, or PROMOTE and KEEP
};
Layout layoutFor(const fui::DeviceContext& device);

fui::Rect boardRect(const fui::DeviceContext& device);
// The model square under (x, y) from `viewer`'s seat, or kNoSquare.
int squareAt(const fui::DeviceContext& device, int x, int y, uint8_t viewer);
fui::Rect squareRect(const fui::DeviceContext& device, int square, uint8_t viewer);

const char* levelLabel(shogi::Level level);
const char* colourLabel(uint8_t side);
const char* headline(const shogi::State& state, bool byRepetition);

void build(toybox::Screen& screen, const Model& model);

}  // namespace shogiui
