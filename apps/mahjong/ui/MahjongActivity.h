#pragma once

// From CrossRetro's MahjongActivity.h. GPL-3.0-or-later.
// MAHJONG on the device: you and three device players, or, over the nearby
// link, you and one other person sitting across from each other with two device
// players between you. The rules and players are MahjongCore, the match over the
// link MahjongLink, and the screens MahjongScreens, all host-tested.

#include <memory>

#include "../link/LinkActivity.h"
#include "../ui/ToyboxScreen.h"
#include "MahjongCore.h"
#include "MahjongLink.h"
#include "MahjongScreens.h"

class MahjongActivity final : public linkplay::LinkActivity {
 public:
  MahjongActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : linkplay::LinkActivity("Mahjong", renderer, mappedInput) {}
  ~MahjongActivity() override = default;

  static std::unique_ptr<Activity> create(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void onExit() override;
  void prepareForSleep() override;

 protected:
  linkplay::PlayBase& linkState() override { return play; }
  const linkplay::PlayBase& linkState() const override { return play; }
  const char* linkGameTitle() const override { return "MAHJONG"; }
  const char* linkHeadline() const override;
  void onMatchStart(bool goesFirst) override;
  bool takeOpponentState() override;
  void onRematch() override;
  void onLinkEnded() override;
  bool matchGameOver() const override;
  void onMatchEnded() override;
  void gameLoop() override;
  void gameRender() override;

 private:
  void goTo(mj4ui::View next);
  void goBack();
  void newMatch();
  void tapHand(int x, int y);
  void claimChow();
  // A person's move, solo or in a match: `m` is a MahjongLink move.
  void move(uint8_t m);
  // The device players' moves, run until it is a person's turn or the hand
  // ends, then one refresh: a refresh per discard would take minutes a hand.
  void playDevice();
  // In a match: hands the link turn over when the next decision is the other
  // person's, or the hand has ended on this device's move.
  void passIfTheirs();
  void nextHand();
  void load();
  void save();

  mj4::Game game;
  mj4ui::View view = mj4ui::View::Menu;
  int selected = -1;
  bool saveFailed = false;

  // A nearby match. `match` is what travels; `game` is replayed from it, turned
  // so this device's person is seat 0 (`turn` is 0 on the leader, 2 on the
  // other device).
  mj4link::State match;
  int turn = 0;
  bool dealt = false;
  linkplay::Play<mj4link::State> play;

  freeink::ui::DeviceContext lastDevice{};
};
