// From CrossRetro's MahjongActivity.cpp. GPL-3.0-or-later.
#include "MahjongActivity.h"

#include <Arduino.h>
#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>
#include <esp_random.h>

#include "../Shelf.h"
#include "../ui/Toybox.h"
#include "../ui/ToyboxFonts.h"
#include "../ui/ToyboxSeed.h"
#include "../ui/ToyboxTheme.h"

namespace {
constexpr char kSavePath[] = "/.crosspoint/mahjong.sav";
}  // namespace

std::unique_ptr<Activity> MahjongActivity::create(GfxRenderer& renderer, MappedInputManager& mappedInput) {
  return makeUniqueNoThrow<MahjongActivity>(renderer, mappedInput);
}

void MahjongActivity::load() {
  game = mj4::Game{};
  if (!Storage.exists(kSavePath)) return;
  HalFile file;
  uint8_t bytes[mj4::kSaveBytes];
  if (!Storage.openFileForRead("MAHJONG", kSavePath, file) ||
      file.read(bytes, mj4::kSaveBytes) != static_cast<int>(mj4::kSaveBytes) || !mj4::decode(bytes, game)) {
    LOG_ERR("MAHJONG", "Save unreadable; starting fresh");
    game = mj4::Game{};
  }
}

void MahjongActivity::save() {
  // A match lives in the link's state, not the save: the save is the solo game,
  // and it is put back when the match ends.
  if (!game.started || inMatch()) return;
  if (!Storage.ensureDirectoryExists("/.crosspoint")) {
    saveFailed = true;
    return;
  }
  uint8_t bytes[mj4::kSaveBytes];
  mj4::encode(game, bytes);
  HalFile file;
  saveFailed =
      !Storage.openFileForWrite("MAHJONG", kSavePath, file) || file.write(bytes, mj4::kSaveBytes) != mj4::kSaveBytes;
  if (saveFailed) LOG_ERR("MAHJONG", "Could not write %s", kSavePath);
}

void MahjongActivity::onEnter() {
  Activity::onEnter();
  toybox::ensureFonts(renderer);
  load();
  view = mj4ui::View::Menu;
  requestUpdate();
}

void MahjongActivity::prepareForSleep() { save(); }

void MahjongActivity::onExit() {
  save();
  Activity::onExit();
}

void MahjongActivity::goTo(const mj4ui::View next) {
  view = next;
  selected = -1;
  if (next == mj4ui::View::Table) playDevice();
  requestUpdate();
}

void MahjongActivity::goBack() {
  if (inMatch()) {
    leaveLink();
    return;
  }
  if (view == mj4ui::View::Menu) {
    save();
    shelf::leave(renderer, mappedInput);
    return;
  }
  save();
  goTo(mj4ui::View::Menu);
}

void MahjongActivity::newMatch() {
  mj4::newMatch(game, esp_random());
  save();
  goTo(mj4ui::View::Table);
}

void MahjongActivity::playDevice() {
  // A hand is at most a few hundred steps; the cap is only a guard.
  for (int i = 0; i < 1000 && mj4::step(game); ++i) {
  }
  selected = -1;
  save();
}

void MahjongActivity::move(const uint8_t m) {
  if (!mj4ui::yourDecision(game)) return;
  if (inMatch() && !linkYourTurn()) return;
  if (!mj4link::apply(game, m)) return;
  if (inMatch()) mj4link::append(match, m);
  playDevice();
  if (inMatch()) passIfTheirs();
  requestUpdate();
}

void MahjongActivity::passIfTheirs() {
  // Still this device's decision (a claim, then the turn it gives): keep the
  // link's turn. Otherwise the other device needs the log, either to decide or
  // to see how the hand ended -- and then it deals the next one.
  if (mj4ui::yourDecision(game)) return;
  play.play(match);
}

void MahjongActivity::nextHand() {
  if (game.phase != mj4::Phase::Over) return;
  if (!inMatch()) {
    mj4::startHand(game);
    playDevice();
    requestUpdate();
    return;
  }
  if (!linkYourTurn() || mj4link::matchOver(match)) return;
  mj4link::nextHand(match, game, turn);
  mj4link::replay(match, turn, game);
  selected = -1;
  passIfTheirs();
  requestUpdate();
}

const char* MahjongActivity::linkHeadline() const {
  if (linkPhase() == linkplay::PlayBase::Phase::Searching) return "LOOKING FOR A PLAYER";
  if (!matchGameOver()) return "MAHJONG";
  const int mine = game.players[0].score;
  const int theirs = game.players[2].score;
  if (mine == theirs) return "LEVEL SCORES";
  return mine > theirs ? "YOU WIN" : "THEY WIN";
}

void MahjongActivity::onMatchStart(const bool goesFirst) {
  // Only the leader deals: the wall is random, so the two devices cannot both
  // start and agree. The other device waits for the first packet, which holds
  // the seed, and replays the hand from it.
  turn = goesFirst ? 0 : mj4link::kGuestTurn;
  game = mj4::Game{};
  selected = -1;
  dealt = goesFirst;
  if (goesFirst) {
    mj4link::beginMatch(match, toybox::seed(), mj4::Level::Normal);
    mj4link::replay(match, turn, game);
    passIfTheirs();
  }
  goTo(mj4ui::View::Table);
}

bool MahjongActivity::takeOpponentState() {
  // Replayed into a scratch table first: a log that does not fit the hand is a
  // packet from another build, and it is refused rather than half-applied.
  mj4link::State arriving;
  if (!play.takeOpponent(arriving)) return false;
  mj4::Game table;
  if (!mj4link::replay(arriving, turn, table)) {
    LOG_ERR("MAHJONG", "rejected a hand that does not replay");
    return false;
  }
  match = arriving;
  game = table;
  dealt = true;
  selected = -1;
  return true;
}

void MahjongActivity::onRematch() { onMatchStart(play.goesFirst()); }

void MahjongActivity::onLinkEnded() {
  load();
  view = mj4ui::View::Menu;
  selected = -1;
  requestUpdate();
}

bool MahjongActivity::matchGameOver() const {
  return dealt && game.phase == mj4::Phase::Over && game.hands >= mj4link::kMatchHands;
}

void MahjongActivity::onMatchEnded() { goTo(mj4ui::View::Table); }

void MahjongActivity::tapHand(const int x, const int y) {
  uint8_t tiles[18];
  bool drawnLast = false;
  const int count = mj4ui::handTiles(game, tiles, drawnLast);
  const int slot = mj4ui::slotAt(mj4ui::tableGeometry(lastDevice), count, drawnLast, x, y);
  if (slot < 0) return;
  if (game.phase == mj4::Phase::Act && game.turn == 0 && slot == selected) {
    // A second tap on the picked tile discards it.
    move(tiles[slot]);
    return;
  }
  selected = slot == selected ? -1 : slot;
  requestUpdate();
}

void MahjongActivity::claimChow() {
  const mj4::Options o = mj4::claimOptions(game);
  if (o.chowCount == 0) return;
  uint8_t base = o.chows[0];
  if (o.chowCount > 1 && selected >= 0) {
    // The picked tile chooses between chows: the first that uses it.
    uint8_t tiles[18];
    bool drawnLast = false;
    mj4ui::handTiles(game, tiles, drawnLast);
    const int kind = tiles[selected];
    for (int n = 0; n < o.chowCount; ++n) {
      if (kind >= o.chows[n] && kind < o.chows[n] + 3) {
        base = o.chows[n];
        break;
      }
    }
  }
  move(static_cast<uint8_t>(mj4link::move::kChow + base));
}

void MahjongActivity::gameLoop() {
  namespace fui = freeink::ui;

  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    goBack();
    return;
  }
  if (inMatch() && !linkYourTurn() && takeOpponentState()) requestUpdate();

  fui::InputSnapshot input;
  int tapX = 0;
  int tapY = 0;
  if (mappedInput.wasScreenTapped(tapX, tapY)) {
    input.touchReleased = true;
    input.touchX = static_cast<int16_t>(tapX);
    input.touchY = static_cast<int16_t>(tapY);
  }
  if (!input.touchReleased || !interactionsReady) return;

  const fui::ActionEvent event = interactions.route(input);
  switch (event.action) {
    case mj4ui::ActionBack:
      goBack();
      return;
    case mj4ui::ActionHand:
      tapHand(tapX, tapY);
      return;
    case mj4ui::ActionDiscard: {
      uint8_t tiles[18];
      bool drawnLast = false;
      const int count = mj4ui::handTiles(game, tiles, drawnLast);
      if (selected >= 0 && selected < count) move(tiles[selected]);
      return;
    }
    case mj4ui::ActionWin:
      move(game.phase == mj4::Phase::PlayerClaim ? mj4link::move::kWin : mj4link::move::kSelfDraw);
      return;
    case mj4ui::ActionKong:
      move(game.phase == mj4::Phase::PlayerClaim ? mj4link::move::kClaimKong
                                                 : static_cast<uint8_t>(mj4link::move::kKong + event.value));
      return;
    case mj4ui::ActionPung:
      move(mj4link::move::kPung);
      return;
    case mj4ui::ActionChow:
      claimChow();
      requestUpdate();
      return;
    case mj4ui::ActionPass:
      move(mj4link::move::kPass);
      return;
    case mj4ui::ActionNextHand:
      nextHand();
      return;
    case mj4ui::ActionMenuRow:
      switch (static_cast<mj4ui::MenuRow>(event.value)) {
        case mj4ui::MenuRow::Play:
          if (game.started) {
            goTo(mj4ui::View::Table);
          } else {
            newMatch();
          }
          return;
        case mj4ui::MenuRow::NewMatch:
          newMatch();
          return;
        case mj4ui::MenuRow::Level:
          game.level = game.level == mj4::Level::Easy ? mj4::Level::Normal : mj4::Level::Easy;
          save();
          requestUpdate();
          return;
        case mj4ui::MenuRow::HowTo:
          goTo(mj4ui::View::HowTo);
          return;
        case mj4ui::MenuRow::Count:
          return;
      }
      return;
    case mj4ui::ActionDone:
      if (inMatch()) {
        leaveLink();
        return;
      }
      goTo(mj4ui::View::Menu);
      return;
    default:
      return;
  }
}

void MahjongActivity::gameRender() {
  namespace fui = freeink::ui;

  renderer.clearScreen();
  fui::GfxRendererTarget target = toybox::makeTarget(renderer);
  const fui::DeviceContext device = target.deviceContext();
  lastDevice = device;
  const fui::InputSnapshot noInput{};
  interactionsReady = false;
  toybox::Frame frame(target, device, noInput, interactions);
  toybox::Screen surface(frame);

  mj4ui::Model model;
  model.game = &game;
  model.view = view;
  model.selected = selected;
  model.saveFailed = saveFailed;
  if (inMatch()) {
    model.across = opponentName();
    model.yourTurn = linkYourTurn() && !matchGameOver();
    model.waitingDeal = !dealt;
  }
  mj4ui::build(surface, model);

  interactionsReady = true;
  toybox::reportOverflow(interactions, "Mahjong");
  renderer.displayBuffer();
}
