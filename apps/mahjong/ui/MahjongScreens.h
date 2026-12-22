#pragma once

// From CrossRetro's MahjongScreens.h. GPL-3.0-or-later.
// MAHJONG on screen. Freestanding builders over plain models.

#include "../ui/ToyboxScreen.h"
#include "MahjongCore.h"

namespace mj4ui {

namespace fui = freeink::ui;

enum : fui::ActionId {
  ActionBack = 1,
  ActionMenuRow = 2,
  // The player's hand, as ONE rect: the activity finds the tile with slotAt().
  ActionHand = 3,
  ActionWin = 4,
  ActionKong = 5,
  ActionPung = 6,
  ActionChow = 7,
  ActionPass = 8,
  ActionDiscard = 9,
  ActionNextHand = 10,
  ActionDone = 11,
};

enum class View : uint8_t { Menu, Table, HowTo };
enum class MenuRow : int { Play = 0, NewMatch, Level, HowTo, Count };

struct Model {
  const mj4::Game* game = nullptr;
  View view = View::Menu;
  // The tile the player has picked in their hand, as a slot, or -1.
  int selected = -1;
  bool saveFailed = false;
  // A nearby match: the person across the table is `across`, and this device
  // may act only on its turn (yourTurn). Null across means a solo game.
  const char* across = nullptr;
  bool yourTurn = true;
  // The other device has not dealt the first hand yet.
  bool waitingDeal = false;
};

// The player's hand as shown: concealed tiles in suit order, with the tile just
// drawn kept apart at the end. Returns how many, and whether the last is the
// fresh draw.
int handTiles(const mj4::Game& game, uint8_t* out, bool& drawnLast);

struct TableGeometry {
  fui::Rect opponent[3];  // seats 1, 2, 3: label and sets
  fui::Rect river[4];     // each seat's discards, the player's at [0]
  fui::Rect you;          // the player's label and sets
  fui::Rect status;
  fui::Rect hand;
  fui::Rect buttons;  // a row in portrait, a column in landscape
  int16_t tileW = 0;  // the player's hand tiles
  int16_t tileH = 0;
  int16_t perRow = 0;
  int16_t smallW = 0;  // rivers and sets
  int16_t smallH = 0;
  int16_t riverTiles = 0;  // how many of the newest discards a river shows
  bool column = false;
};

TableGeometry tableGeometry(const fui::DeviceContext& device);
// The hand slot under a point, or -1.
int slotAt(const TableGeometry& g, int count, bool drawnLast, int x, int y);
fui::Rect slotRect(const TableGeometry& g, int slot, int count, bool drawnLast);

const char* levelLabel(mj4::Level level);
const char* seatName(int seat);
// Whether the table is waiting on this device's person: their own turn, or a
// claim they are being asked about.
bool yourDecision(const mj4::Game& game);

void build(toybox::Screen& screen, const Model& model);

}  // namespace mj4ui
