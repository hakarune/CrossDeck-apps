#pragma once

// CrossRetro plays some games between two readers over their radios. The
// runtime has no such call, so here a match never starts: the names the games
// use are kept, and their one-reader play is unchanged. GPL-3.0-or-later.
#include "../../activities/Activity.h"
#include "../../components/UITheme.h"
#include "../ui/ToyboxScreen.h"

namespace linkplay {

enum class GameId : uint8_t { Test, Chess, Go, Mahjong, Seashore };

struct PlayBase {
  enum class Phase : uint8_t { Off, Searching, YourTurn, TheirTurn, Ended };
  static bool goesFirst() { return true; }
};

template <typename State>
struct Play : PlayBase {
  static bool play(const State&) { return false; }
  static bool takeOpponent(State&) { return false; }
};

class LinkActivity : public Activity {
 public:
  using Activity::Activity;
  void loop() final { gameLoop(); }
  void render(RenderLock&&) final { gameRender(); }

 protected:
  using Phase = PlayBase::Phase;
  virtual void gameLoop() = 0;
  virtual void gameRender() = 0;
  virtual PlayBase& linkState() = 0;
  virtual const PlayBase& linkState() const = 0;
  virtual const char* linkGameTitle() const = 0;
  virtual const char* linkHeadline() const = 0;
  virtual void onMatchStart(bool goesFirst) = 0;
  virtual bool takeOpponentState() = 0;
  virtual void onRematch() = 0;
  virtual void onLinkEnded() = 0;
  virtual bool matchGameOver() const = 0;
  virtual void onMatchEnded() = 0;
  virtual void onLinkPhaseChanged() {}
  virtual void drawLinkArt(const Rect&) {}

  void enterLink(GameId) {}
  void leaveLink() {}
  void proposeRematch() {}
  static constexpr bool linkRequested() { return false; }
  static constexpr Phase linkPhase() { return Phase::Off; }
  static constexpr bool inMatch() { return false; }
  static constexpr bool linkYourTurn() { return false; }
  static constexpr bool linkOwnsScreen() { return false; }
  static constexpr const char* opponentName() { return ""; }

  toybox::Interactions interactions;
  bool interactionsReady = false;
};

}  // namespace linkplay
