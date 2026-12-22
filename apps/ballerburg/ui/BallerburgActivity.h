#pragma once

// From CrossRetro's BallerburgActivity.h. GPL-3.0-or-later.
// Ballerburg-lite on the device. Thin layer: landscape orientation, input,
// timing for the computer's turn, and the shelf.

#include <memory>

#include "../../activities/Activity.h"
#include "../ui/ToyboxScreen.h"
#include "BallerburgCore.h"
#include "BallerburgScreens.h"

class BallerburgActivity final : public Activity {
 public:
  BallerburgActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("Ballerburg", renderer, mappedInput) {}
  ~BallerburgActivity() override = default;

  static std::unique_ptr<Activity> create(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  enum class View : uint8_t { Menu, HowTo, Board, Result };

  void go(View next);
  void startGame(ballerburg::Mode nextMode);
  void routeMenuRow(int row);
  void routeGameButton(int button);
  void firePlayerShot();
  void takeCpuTurn();
  void addCpuDelay();
  bool handlePhysicalMenu();
  bool handlePhysicalHowTo();
  bool handlePhysicalBoard();

  View view = View::Menu;
  ballerburg::Game game{};
  ballerburg::Mode mode = ballerburg::Mode::Solo;
  ballerburg::Difficulty difficulty = ballerburg::Difficulty::Normal;
  ballerburg::CastleLayout layout = ballerburg::CastleLayout::Keep;
  int menuSelected = 0;
  int howToPage = 0;
  bool interactionsReady = false;
  uint32_t cpuReadyAt = 0;
  bool cpuDelayArmed = false;
  bool flashOnNextPaint = false;

  toybox::Interactions interactions;
  freeink::ui::ThemeTokens themeTokens_{};
};
