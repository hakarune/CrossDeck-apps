#pragma once

// From CrossRetro's ArtilleryScreens.h. GPL-3.0-or-later.
// Artillery on screen. Freestanding builders over plain models, drawn in
// landscape (800x480 on the X4 and X4 Pro).

#include "../ui/ToyboxScreen.h"
#include "ArtilleryCore.h"

namespace artilleryui {

namespace fui = freeink::ui;

// The narrow landscape band, the same 56px Solitaire uses.
inline constexpr int16_t kHeaderBand = 56;

// The control panel below the battlefield: rule, readouts, five buttons and
// the bottom margin. 7 + 42 + 6 + 60 + 16 = 131.
inline constexpr int16_t kControlPanelHeight = 131;

enum : fui::ActionId {
  ActionMenuRow = 1,
  ActionHowToNext = 2,
  ActionAgain = 3,
  ActionDone = 4,
  // Value is a GameButton from the enum below.
  ActionGame = 5,
};

enum class MenuRow : int {
  PlayComputer = 0,
  Difficulty = 1,
  TwoPlayers = 2,
  HowTo = 3,
  Count,
};

enum class GameButton : int {
  AngleDown = 0,
  AngleUp = 1,
  PowderDown = 2,
  PowderUp = 3,
  Fire = 4,
  Count,
};

struct MenuModel {
  int selected = 0;
  artillery::Difficulty difficulty = artillery::Difficulty::Normal;
};

struct HowToModel {
  int page = 0;
};

struct BoardModel {
  const artillery::Game* game = nullptr;
};

struct ResultModel {
  const artillery::Game* game = nullptr;
};

// Where the 800x286 battlefield lands on this panel. Shared by the drawing
// and by nothing else that can disagree with it, because the field is not a
// tap target.
struct FieldGeometry {
  int16_t left = 0;
  int16_t top = 0;
  int16_t width = 0;
  int16_t height = 0;
};

FieldGeometry fieldGeometry(const fui::DeviceContext& device);
int16_t controlPanelTop(const fui::DeviceContext& device);
fui::Rect gameButtonRect(const fui::DeviceContext& device, int index);

const char* difficultyName(artillery::Difficulty difficulty);
int howToPages();

void buildMenu(toybox::Screen& screen, const MenuModel& model);
void buildHowTo(toybox::Screen& screen, const HowToModel& model);
void buildBoard(toybox::Screen& screen, const BoardModel& model);
void buildResult(toybox::Screen& screen, const ResultModel& model);

}  // namespace artilleryui
