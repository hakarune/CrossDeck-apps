#pragma once

// From CrossRetro's ShogiActivity.h. GPL-3.0-or-later.
// Shogi, against the device at three levels or two
// players passing it. The rules are ShogiCore, the computer is ShogiBrain and
// the screens are ShogiScreens; this is the device layer: input, the
// computer's turn, and the save in /.crosspoint/shogi.sav.

#include <memory>

#include "../../activities/Activity.h"
#include "../ui/ToyboxScreen.h"
#include "ShogiBrain.h"
#include "ShogiCore.h"
#include "ShogiScreens.h"

class ShogiActivity final : public Activity {
 public:
  ShogiActivity(GfxRenderer& renderer, MappedInputManager& mappedInput) : Activity("Shogi", renderer, mappedInput) {}
  ~ShogiActivity() override = default;

  static std::unique_ptr<Activity> create(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void onExit() override;
  void prepareForSleep() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  void goTo(shogiui::View next);
  void goBack();
  void newGame(bool twoPlayers);
  void playMove(const shogi::Move& move);
  void afterMove();
  void refreshLegal();
  void clearPick();
  void tapSquare(int square);
  void tapHand(uint8_t kind);
  void takeDeviceTurn();
  bool awaitingTap() const;
  uint8_t viewer() const;
  void load();
  void save();

  shogi::State state;
  shogiui::View view = shogiui::View::Menu;
  int howToPage = 0;
  unsigned long turnStartedAt = 0;
  bool saveFailed = false;
  bool byRepetition = false;

  // The position's legal moves, refreshed after every move. The render task
  // reads them for the destination dots, so the search never writes here.
  shogi::Move legal[shogi::kMaxMoves];
  int legalCount = 0;
  int picked = shogi::kNoSquare;
  uint8_t pickedHand = 0;
  // A move into the zone waiting for PROMOTE or KEEP.
  shogi::Move pendingPromotion;
  bool askPromote = false;

  uint32_t dice = 0;
  // About 14KB: the search's move lists, here rather than on a stack.
  shogi::SearchBuffers search;

  freeink::ui::DeviceContext lastDevice{};
  toybox::Interactions interactions;
  bool interactionsReady = false;
};
