#pragma once

// From CrossRetro's MahjongSolitaireScreens.h. GPL-3.0-or-later.
// MAHJONG SOLITAIRE on screen. Freestanding builders over plain models.

#include "../ui/ToyboxScreen.h"
#include "MahjongSolitaireCore.h"

namespace mjsolui {

namespace fui = freeink::ui;

enum : fui::ActionId {
  // The chevron in the header band: the same route out as the Back key.
  ActionBack = 1,
  ActionMenuRow = 2,
  // The whole board, registered as ONE rect: a hundred tiles do not fit a
  // twenty-four slot table, so the activity finds the tile with tileAt(), the
  // same arithmetic tileRect() draws with.
  ActionBoard = 3,
  ActionUndo = 4,
  ActionHint = 5,
  ActionShuffle = 6,
  ActionAgain = 7,
  ActionDone = 8,
};

enum class View : uint8_t { Menu, Board, HowTo, Result };
enum class MenuRow : int { Play = 0, NewGame, Layout, HowTo, Count };

struct Model {
  const mjsol::Board* board = nullptr;
  View view = View::Menu;
  // A hinted pair, ringed on the board, or kNone.
  int hintA = mjsol::kNone;
  int hintB = mjsol::kNone;
  // One line under the board: what the last tap did, when it needs saying.
  const char* message = nullptr;
  bool saveFailed = false;
};

struct Geometry {
  fui::Rect area;  // where the board may draw
  int16_t tileW = 0;
  int16_t tileH = 0;
  int16_t depth = 0;    // how far each layer steps up and left
  int16_t originX = 0;  // the bottom layer's top-left
  int16_t originY = 0;
};

Geometry geometry(const fui::DeviceContext& device, int layoutIndex);
// A tile's face on the panel.
fui::Rect tileRect(const Geometry& g, const mjsol::Spot& spot);
// The topmost standing tile under a point, or mjsol::kNone.
int tileAt(const fui::DeviceContext& device, const mjsol::Board& board, int x, int y);

void build(toybox::Screen& screen, const Model& model);

}  // namespace mjsolui
