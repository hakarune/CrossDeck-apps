// From CrossRetro's ShogiActivity.cpp. GPL-3.0-or-later.
// Shogi's device layer. See ShogiActivity.h.

#include "ShogiActivity.h"

#include <Arduino.h>
#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>
#include <Retro.h>
#include <esp_random.h>

#include "../Shelf.h"
#include "../ui/Toybox.h"
#include "../ui/ToyboxFonts.h"
#include "../ui/ToyboxTheme.h"

namespace s = shogi;

namespace {
constexpr char kSavePath[] = "/.crosspoint/shogi.sav";
// Long enough for the panel to show THINKING before the device's move lands.
constexpr unsigned long kDeviceDelayMs = 700;
}  // namespace

std::unique_ptr<Activity> ShogiActivity::create(GfxRenderer& renderer, MappedInputManager& mappedInput) {
  return makeUniqueNoThrow<ShogiActivity>(renderer, mappedInput);
}

void ShogiActivity::load() {
  s::start(state.game);
  state.history = s::History{};
  s::remember(state.history, state.game);
  if (!Storage.exists(kSavePath)) return;
  HalFile file;
  uint8_t bytes[s::kSaveBytes];
  if (!Storage.openFileForRead("SHOGI", kSavePath, file) ||
      file.read(bytes, s::kSaveBytes) != static_cast<int>(s::kSaveBytes) || !s::decode(bytes, state)) {
    LOG_ERR("SHOGI", "Save unreadable; starting fresh");
    state = s::State{};
    s::start(state.game);
    s::remember(state.history, state.game);
  }
}

void ShogiActivity::save() {
  if (!Storage.ensureDirectoryExists("/.crosspoint")) {
    saveFailed = true;
    return;
  }
  uint8_t bytes[s::kSaveBytes];
  s::encode(state, bytes);
  HalFile file;
  saveFailed = !Storage.openFileForWrite("SHOGI", kSavePath, file) || file.write(bytes, s::kSaveBytes) != s::kSaveBytes;
  if (saveFailed) LOG_ERR("SHOGI", "Could not write %s", kSavePath);
}

void ShogiActivity::onEnter() {
  Activity::onEnter();
  toybox::ensureFonts(renderer);
  dice = esp_random();
  load();
  refreshLegal();
  view = shogiui::View::Menu;
  requestUpdate();
}

void ShogiActivity::prepareForSleep() { save(); }

void ShogiActivity::onExit() {
  save();
  Activity::onExit();
}

uint8_t ShogiActivity::viewer() const {
  // Two players: the board turns to whoever moves, so their pieces are
  // nearest them. Against the device: the player's side is at the bottom.
  return state.twoPlayers ? state.game.turn : state.human;
}

bool ShogiActivity::awaitingTap() const {
  return view == shogiui::View::Board && !s::over(state.game) && (state.twoPlayers || state.game.turn == state.human) &&
         !askPromote;
}

void ShogiActivity::goTo(const shogiui::View next) {
  view = next;
  requestUpdate();
}

void ShogiActivity::goBack() {
  if (view == shogiui::View::Menu) {
    save();
    shelf::leave(renderer, mappedInput);
    return;
  }
  clearPick();
  askPromote = false;
  goTo(shogiui::View::Menu);
}

void ShogiActivity::refreshLegal() {
  RenderLock lock;
  legalCount = s::legalMoves(state.game, legal, s::kMaxMoves);
}

void ShogiActivity::clearPick() {
  picked = s::kNoSquare;
  pickedHand = 0;
}

void ShogiActivity::newGame(const bool twoPlayers) {
  {
    RenderLock lock;
    s::start(state.game);
    state.history = s::History{};
    s::remember(state.history, state.game);
    state.twoPlayers = twoPlayers;
    state.human = state.nextHuman;
    byRepetition = false;
    askPromote = false;
    clearPick();
  }
  refreshLegal();
  save();
  retro::focusAt(renderer.getScreenWidth() / 2, renderer.getScreenHeight() * 3 / 4);
  turnStartedAt = millis();
  goTo(shogiui::View::Board);
}

void ShogiActivity::playMove(const s::Move& move) {
  bool played = false;
  {
    RenderLock lock;
    played = s::play(state.game, state.history, move);
    if (played && state.game.outcome == s::Outcome::Draw && s::timesSeen(state.history, state.game) >= 4) {
      byRepetition = true;
    }
    clearPick();
    askPromote = false;
  }
  if (played) afterMove();
}

void ShogiActivity::afterMove() {
  refreshLegal();
  if (s::over(state.game)) {
    save();
    goTo(shogiui::View::Result);
    return;
  }
  turnStartedAt = millis();
  requestUpdate();
}

void ShogiActivity::takeDeviceTurn() {
  // A copy: the search reads its own position while the render task may be
  // drawing state.game.
  const s::Game position = state.game;
  const s::Choice choice = s::chooseMove(position, state.level, dice, search);
  LOG_DBG("SHOGI", "device: depth %d, %u nodes", choice.depth, static_cast<unsigned>(choice.nodes));
  if (choice.found) playMove(choice.move);
}

void ShogiActivity::tapHand(const uint8_t kind) {
  if (!awaitingTap()) return;
  {
    RenderLock lock;
    const bool same = pickedHand == kind;
    clearPick();
    if (!same) pickedHand = kind;
  }
  requestUpdate();
}

void ShogiActivity::tapSquare(const int square) {
  if (!awaitingTap() || square < 0 || square >= s::kSquares) return;
  const uint8_t mover = state.game.turn;

  // A drop from the hand, onto a square it may go.
  if (pickedHand != 0) {
    for (int i = 0; i < legalCount; ++i) {
      const s::Move& m = legal[i];
      if (s::isDrop(m) && m.kind == pickedHand && m.to == square) {
        playMove(m);
        return;
      }
    }
  }

  // A move of the picked piece. Two moves between the same squares are the
  // promote and keep choices; one is the only way it can go.
  if (picked != s::kNoSquare) {
    int found = 0;
    s::Move first;
    for (int i = 0; i < legalCount; ++i) {
      const s::Move& m = legal[i];
      if (s::isDrop(m) || m.from != picked || m.to != square) continue;
      if (found == 0) first = m;
      ++found;
    }
    if (found == 1) {
      playMove(first);
      return;
    }
    if (found > 1) {
      {
        RenderLock lock;
        pendingPromotion = first;
        askPromote = true;
      }
      requestUpdate();
      return;
    }
  }

  // Otherwise: pick up one of yours that can move, or put down what was picked.
  {
    RenderLock lock;
    const uint8_t cell = state.game.board[square];
    const bool mine = cell != 0 && s::ownerOf(cell) == mover;
    const bool samePiece = picked == square;
    clearPick();
    if (mine && !samePiece) {
      for (int i = 0; i < legalCount; ++i) {
        if (!s::isDrop(legal[i]) && legal[i].from == square) {
          picked = square;
          break;
        }
      }
    }
  }
  requestUpdate();
}

void ShogiActivity::loop() {
  namespace fui = freeink::ui;

  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    if (view == shogiui::View::Board && askPromote) {
      // Back from the promotion question takes the move back, not the game.
      {
        RenderLock lock;
        askPromote = false;
        clearPick();
      }
      requestUpdate();
      return;
    }
    goBack();
    return;
  }

  if (view == shogiui::View::Board && !s::over(state.game) && !state.twoPlayers && state.game.turn != state.human &&
      interactionsReady && millis() - turnStartedAt >= kDeviceDelayMs) {
    takeDeviceTurn();
    return;
  }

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
    case shogiui::ActionBack:
      goBack();
      return;
    case shogiui::ActionBoard:
      tapSquare(shogiui::squareAt(lastDevice, tapX, tapY, viewer()));
      return;
    case shogiui::ActionHand:
      tapHand(static_cast<uint8_t>(event.value));
      return;
    case shogiui::ActionPromote: {
      if (!askPromote) return;
      s::Move move = pendingPromotion;
      move.promote = event.value != 0 ? 1 : 0;
      playMove(move);
      return;
    }
    case shogiui::ActionMenuRow:
      switch (static_cast<shogiui::MenuRow>(event.value)) {
        case shogiui::MenuRow::Play:
          if (s::inProgress(state)) {
            turnStartedAt = millis();
            goTo(shogiui::View::Board);
          } else {
            newGame(false);
          }
          return;
        case shogiui::MenuRow::NewGame:
          newGame(false);
          return;
        case shogiui::MenuRow::TwoPlayers:
          newGame(true);
          return;
        case shogiui::MenuRow::Colour:
          state.nextHuman = s::other(state.nextHuman);
          save();
          requestUpdate();
          return;
        case shogiui::MenuRow::Level:
          state.level = static_cast<s::Level>((static_cast<int>(state.level) + 1) % 3);
          save();
          requestUpdate();
          return;
        case shogiui::MenuRow::HowTo:
          howToPage = 0;
          goTo(shogiui::View::HowTo);
          return;
        case shogiui::MenuRow::Count:
          return;
      }
      return;
    case shogiui::ActionHowToNext:
      if (howToPage + 1 < shogiui::kHowToPages) {
        ++howToPage;
        requestUpdate();
      } else {
        goTo(shogiui::View::Menu);
      }
      return;
    case shogiui::ActionAgain:
      newGame(state.twoPlayers);
      return;
    case shogiui::ActionDone:
      goTo(shogiui::View::Menu);
      return;
    default:
      return;
  }
}

void ShogiActivity::render(RenderLock&&) {
  namespace fui = freeink::ui;

  renderer.clearScreen();
  fui::GfxRendererTarget target = toybox::makeTarget(renderer);
  const fui::DeviceContext device = target.deviceContext();
  lastDevice = device;
  const fui::InputSnapshot noInput{};
  interactionsReady = false;
  toybox::Frame frame(target, device, noInput, interactions);
  toybox::Screen surface(frame);

  shogiui::Model model;
  model.state = &state;
  model.view = view;
  model.howToPage = howToPage;
  model.viewer = viewer();
  model.awaitingTap = awaitingTap();
  model.saveFailed = saveFailed;
  model.picked = picked;
  model.pickedHand = pickedHand;
  model.askPromote = askPromote;
  model.byRepetition = byRepetition;
  if (view == shogiui::View::Board && (picked != s::kNoSquare || pickedHand != 0)) {
    for (int i = 0; i < legalCount; ++i) {
      const s::Move& m = legal[i];
      const bool fromHere =
          pickedHand != 0 ? (s::isDrop(m) && m.kind == pickedHand) : (!s::isDrop(m) && m.from == picked);
      if (!fromHere) continue;
      model.marks[m.to] = state.game.board[m.to] != 0 ? 2 : 1;
    }
  }
  shogiui::build(surface, model);

  interactionsReady = true;
  toybox::reportOverflow(interactions, "Shogi");
  renderer.displayBuffer();
}
