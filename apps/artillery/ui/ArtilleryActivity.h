#pragma once

// From CrossRetro's ArtilleryActivity.h. GPL-3.0-or-later.
// Artillery on the device. The thin layer: landscape orientation, input,
// timing for the computer's turn, and the shelf.

#include <memory>

#include "../../activities/Activity.h"
#include "../ui/ToyboxScreen.h"
#include "ArtilleryCore.h"
#include "ArtilleryScreens.h"

class ArtilleryActivity final : public Activity {
 public:
  ArtilleryActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("Artillery", renderer, mappedInput) {}
  ~ArtilleryActivity() override = default;

  static std::unique_ptr<Activity> create(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  enum class View : uint8_t { Menu, HowTo, Board, Result };

  void go(View next);
  void startGame(artillery::Mode nextMode);
  void routeMenuRow(int row);
  void routeGameButton(int button);
  void firePlayerShot();
  void takeCpuTurn();
  void addCpuDelay();
  bool handlePhysicalMenu();
  bool handlePhysicalHowTo();
  bool handlePhysicalBoard();

  View view = View::Menu;
  artillery::Game game{};
  artillery::Mode mode = artillery::Mode::Solo;
  artillery::Difficulty difficulty = artillery::Difficulty::Normal;
  int menuSelected = 0;
  int howToPage = 0;
  bool interactionsReady = false;
  uint32_t cpuReadyAt = 0;
  bool cpuDelayArmed = false;
  bool flashOnNextPaint = false;

  toybox::Interactions interactions;
  freeink::ui::ThemeTokens themeTokens_{};
};
