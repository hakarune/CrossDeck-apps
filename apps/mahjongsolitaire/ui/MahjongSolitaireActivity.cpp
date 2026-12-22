// From CrossRetro's MahjongSolitaireActivity.cpp. GPL-3.0-or-later.
#include "MahjongSolitaireActivity.h"

#include <Arduino.h>
#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>
#include <esp_random.h>

#include "../Shelf.h"
#include "../ui/Toybox.h"
#include "../ui/ToyboxFonts.h"
#include "../ui/ToyboxTheme.h"

namespace {
constexpr char kSavePath[] = "/.crosspoint/mahjong-solitaire.sav";
}  // namespace

std::unique_ptr<Activity> MahjongSolitaireActivity::create(GfxRenderer& renderer, MappedInputManager& mappedInput) {
  return makeUniqueNoThrow<MahjongSolitaireActivity>(renderer, mappedInput);
}

void MahjongSolitaireActivity::load() {
  board = mjsol::Board{};
  if (!Storage.exists(kSavePath)) return;
  HalFile file;
  uint8_t bytes[mjsol::kSaveBytes];
  if (!Storage.openFileForRead("MAHJONG", kSavePath, file) ||
      file.read(bytes, mjsol::kSaveBytes) != static_cast<int>(mjsol::kSaveBytes) || !mjsol::decode(bytes, board)) {
    LOG_ERR("MAHJONG", "Save unreadable; starting fresh");
    board = mjsol::Board{};
  }
}

void MahjongSolitaireActivity::save() {
  if (!Storage.ensureDirectoryExists("/.crosspoint")) {
    saveFailed = true;
    return;
  }
  uint8_t bytes[mjsol::kSaveBytes];
  mjsol::encode(board, bytes);
  HalFile file;
  saveFailed = !Storage.openFileForWrite("MAHJONG", kSavePath, file) ||
               file.write(bytes, mjsol::kSaveBytes) != mjsol::kSaveBytes;
  if (saveFailed) LOG_ERR("MAHJONG", "Could not write %s", kSavePath);
}

void MahjongSolitaireActivity::onEnter() {
  Activity::onEnter();
  toybox::ensureFonts(renderer);
  load();
  view = mjsolui::View::Menu;
  requestUpdate();
}

void MahjongSolitaireActivity::prepareForSleep() { save(); }

void MahjongSolitaireActivity::onExit() {
  save();
  Activity::onExit();
}

void MahjongSolitaireActivity::goTo(const mjsolui::View next) {
  view = next;
  message = nullptr;
  clearHint();
  requestUpdate();
}

void MahjongSolitaireActivity::goBack() {
  if (view == mjsolui::View::Menu) {
    save();
    shelf::leave(renderer, mappedInput);
    return;
  }
  goTo(mjsolui::View::Menu);
}

void MahjongSolitaireActivity::clearHint() {
  hintA = mjsol::kNone;
  hintB = mjsol::kNone;
}

void MahjongSolitaireActivity::newGame() {
  mjsol::deal(board, board.nextLayout, esp_random());
  save();
  goTo(mjsolui::View::Board);
}

void MahjongSolitaireActivity::tapBoard(const int x, const int y) {
  const int tile = mjsolui::tileAt(lastDevice, board, x, y);
  if (tile == mjsol::kNone) return;
  clearHint();
  message = nullptr;
  switch (mjsol::tap(board, tile)) {
    case mjsol::Tap::Ignored:
      return;
    case mjsol::Tap::Blocked:
      message = "THAT TILE IS NOT FREE YET";
      break;
    case mjsol::Tap::Matched:
      if (mjsol::cleared(board)) {
        save();
        goTo(mjsolui::View::Result);
        return;
      }
      if (mjsol::stuck(board)) message = "NO PAIRS LEFT. TRY SHUFFLE";
      break;
    case mjsol::Tap::Picked:
    case mjsol::Tap::Dropped:
    case mjsol::Tap::Mismatch:
      break;
  }
  requestUpdate();
}

void MahjongSolitaireActivity::loop() {
  namespace fui = freeink::ui;

  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    goBack();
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
    case mjsolui::ActionBack:
      goBack();
      return;
    case mjsolui::ActionBoard:
      tapBoard(tapX, tapY);
      return;
    case mjsolui::ActionUndo:
      clearHint();
      message = mjsol::undo(board) ? nullptr : "NOTHING TO UNDO";
      requestUpdate();
      return;
    case mjsolui::ActionHint: {
      int a = mjsol::kNone;
      int b = mjsol::kNone;
      board.selected = mjsol::kNone;
      if (mjsol::findPair(board, a, b)) {
        hintA = a;
        hintB = b;
        message = nullptr;
      } else {
        clearHint();
        message = "NO PAIRS LEFT. TRY SHUFFLE";
      }
      requestUpdate();
      return;
    }
    case mjsolui::ActionShuffle:
      clearHint();
      mjsol::shuffle(board, esp_random());
      message = "SHUFFLED";
      save();
      requestUpdate();
      return;
    case mjsolui::ActionMenuRow:
      switch (static_cast<mjsolui::MenuRow>(event.value)) {
        case mjsolui::MenuRow::Play:
          if (mjsol::inProgress(board)) {
            goTo(mjsolui::View::Board);
          } else {
            newGame();
          }
          return;
        case mjsolui::MenuRow::NewGame:
          newGame();
          return;
        case mjsolui::MenuRow::Layout:
          board.nextLayout = static_cast<uint8_t>((board.nextLayout + 1) % mjsol::layoutCount());
          requestUpdate();
          return;
        case mjsolui::MenuRow::HowTo:
          goTo(mjsolui::View::HowTo);
          return;
        case mjsolui::MenuRow::Count:
          return;
      }
      return;
    case mjsolui::ActionAgain:
      newGame();
      return;
    case mjsolui::ActionDone:
      goTo(mjsolui::View::Menu);
      return;
    default:
      return;
  }
}

void MahjongSolitaireActivity::render(RenderLock&&) {
  namespace fui = freeink::ui;

  renderer.clearScreen();
  fui::GfxRendererTarget target = toybox::makeTarget(renderer);
  const fui::DeviceContext device = target.deviceContext();
  lastDevice = device;
  const fui::InputSnapshot noInput{};
  interactionsReady = false;
  toybox::Frame frame(target, device, noInput, interactions);
  toybox::Screen surface(frame);

  mjsolui::Model model;
  model.board = &board;
  model.view = view;
  model.hintA = hintA;
  model.hintB = hintB;
  model.message = message;
  model.saveFailed = saveFailed;
  mjsolui::build(surface, model);

  interactionsReady = true;
  toybox::reportOverflow(interactions, "MahjongSolitaire");
  renderer.displayBuffer();
}
