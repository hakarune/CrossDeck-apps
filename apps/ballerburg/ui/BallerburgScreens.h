#pragma once

// From CrossRetro's BallerburgScreens.h. GPL-3.0-or-later.
// Ballerburg-lite on screen. Freestanding builders over plain models, drawn in
// landscape (800x480 on the X4 Pro).

#include "../ui/ToyboxScreen.h"
#include "BallerburgCore.h"

namespace ballerburgui {

namespace fui = freeink::ui;

inline constexpr int16_t kHeaderBand = 56;
inline constexpr int16_t kControlPanelHeight = 131;

enum : fui::ActionId {
  ActionMenuRow = 1,
  ActionHowToNext = 2,
  ActionAgain = 3,
  ActionDone = 4,
  ActionGame = 5,
};

enum class MenuRow : int {
  PlayComputer = 0,
  Difficulty = 1,
  Castle = 2,
  TwoPlayers = 3,
  HowTo = 4,
  Count,
};

enum class GameButton : int {
  AngleDown = 0,
  AngleUp = 1,
  PowderDown = 2,
  PowderUp = 3,
  Cannon = 4,
  Fire = 5,
  Count,
};

struct MenuModel {
  int selected = 0;
  ballerburg::Difficulty difficulty = ballerburg::Difficulty::Normal;
  ballerburg::CastleLayout layout = ballerburg::CastleLayout::Keep;
};

struct HowToModel {
  int page = 0;
};

struct BoardModel {
  const ballerburg::Game* game = nullptr;
};

struct ResultModel {
  const ballerburg::Game* game = nullptr;
};

struct FieldGeometry {
  int16_t left = 0;
  int16_t top = 0;
  int16_t width = 0;
  int16_t height = 0;
};

FieldGeometry fieldGeometry(const fui::DeviceContext& device);
int16_t controlPanelTop(const fui::DeviceContext& device);
fui::Rect gameButtonRect(const fui::DeviceContext& device, int index);

const char* difficultyName(ballerburg::Difficulty difficulty);
const char* layoutName(ballerburg::CastleLayout layout);
int howToPages();

void buildMenu(toybox::Screen& screen, const MenuModel& model);
void buildHowTo(toybox::Screen& screen, const HowToModel& model);
void buildBoard(toybox::Screen& screen, const BoardModel& model);
void buildResult(toybox::Screen& screen, const ResultModel& model);

}  // namespace ballerburgui
