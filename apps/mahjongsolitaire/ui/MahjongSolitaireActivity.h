#pragma once

// From CrossRetro's MahjongSolitaireActivity.h. GPL-3.0-or-later.
// MAHJONG SOLITAIRE on the device: renderer, taps, card, shelf. The rules are
// MahjongSolitaireCore and the screens MahjongSolitaireScreens, both
// host-tested.

#include <memory>

#include "../../activities/Activity.h"
#include "../ui/ToyboxScreen.h"
#include "MahjongSolitaireCore.h"
#include "MahjongSolitaireScreens.h"

class MahjongSolitaireActivity final : public Activity {
 public:
  MahjongSolitaireActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("MahjongSolitaire", renderer, mappedInput) {}
  ~MahjongSolitaireActivity() override = default;

  static std::unique_ptr<Activity> create(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void onExit() override;
  void prepareForSleep() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  void goTo(mjsolui::View next);
  void goBack();
  void newGame();
  void tapBoard(int x, int y);
  void clearHint();
  void load();
  void save();

  mjsol::Board board;
  mjsolui::View view = mjsolui::View::Menu;
  int hintA = mjsol::kNone;
  int hintB = mjsol::kNone;
  const char* message = nullptr;
  bool saveFailed = false;

  freeink::ui::DeviceContext lastDevice{};
  toybox::Interactions interactions;
  bool interactionsReady = false;
};
