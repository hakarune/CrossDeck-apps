// From CrossRetro's ArtilleryActivity.cpp. GPL-3.0-or-later.
#include "ArtilleryActivity.h"

#include <Memory.h>

#include "../../components/UITheme.h"
#include "../Shelf.h"
#include "../ui/ToyboxFonts.h"
#include "../ui/ToyboxSeed.h"
#include "../ui/ToyboxTheme.h"

namespace {

namespace art = artillery;
namespace ui = artilleryui;

// Long enough for the panel to show the computer's turn before its shot lands.
constexpr uint32_t kCpuDelayMs = 950;

}  // namespace

std::unique_ptr<Activity> ArtilleryActivity::create(GfxRenderer& renderer, MappedInputManager& mappedInput) {
  return makeUniqueNoThrow<ArtilleryActivity>(renderer, mappedInput);
}

void ArtilleryActivity::onEnter() {
  Activity::onEnter();
  retro::ownKeys(true);
  renderer.setOrientation(GfxRenderer::Orientation::LandscapeCounterClockwise);
  toybox::ensureFonts(renderer);
  themeTokens_ = toybox::themeTokens();
  themeTokens_.headerHeight = ui::kHeaderBand;
  view = View::Menu;
  menuSelected = 0;
  howToPage = 0;
  interactionsReady = false;
  requestUpdate();
}

void ArtilleryActivity::onExit() {
  // The orientation is global, so leaving it turned would rotate the shelf.
  renderer.setOrientation(GfxRenderer::Orientation::Portrait);
}

void ArtilleryActivity::go(const View next) {
  view = next;
  cpuDelayArmed = false;
  requestUpdate();
}

void ArtilleryActivity::startGame(const art::Mode nextMode) {
  mode = nextMode;
  art::start(game, mode, difficulty, toybox::seed());
  cpuReadyAt = 0;
  cpuDelayArmed = false;
  flashOnNextPaint = false;
  view = View::Board;
  requestUpdate();
}

void ArtilleryActivity::routeMenuRow(const int row) {
  switch (static_cast<ui::MenuRow>(row)) {
    case ui::MenuRow::PlayComputer:
      startGame(art::Mode::Solo);
      return;
    case ui::MenuRow::Difficulty:
      if (difficulty == art::Difficulty::Easy)
        difficulty = art::Difficulty::Normal;
      else if (difficulty == art::Difficulty::Normal)
        difficulty = art::Difficulty::Hard;
      else
        difficulty = art::Difficulty::Easy;
      requestUpdate();
      return;
    case ui::MenuRow::TwoPlayers:
      startGame(art::Mode::TwoPlayer);
      return;
    case ui::MenuRow::HowTo:
      howToPage = 0;
      go(View::HowTo);
      return;
    case ui::MenuRow::Count:
      return;
  }
}

void ArtilleryActivity::addCpuDelay() {
  cpuReadyAt = static_cast<uint32_t>(millis()) + kCpuDelayMs;
  cpuDelayArmed = true;
}

void ArtilleryActivity::firePlayerShot() {
  if (!art::canAct(game)) return;
  if (!art::fire(game)) return;
  if (game.over) {
    flashOnNextPaint = true;
    go(View::Result);
    return;
  }
  if (art::isCpuTurn(game)) addCpuDelay();
  requestUpdate();
}

void ArtilleryActivity::takeCpuTurn() {
  if (!cpuDelayArmed) return;
  const uint32_t now = static_cast<uint32_t>(millis());
  if (static_cast<int32_t>(now - cpuReadyAt) < 0) return;
  cpuDelayArmed = false;
  const bool fired = art::takeCpuShot(game);
  if (!fired) return;
  if (game.over) {
    flashOnNextPaint = true;
    go(View::Result);
    return;
  }
  requestUpdate();
}

void ArtilleryActivity::routeGameButton(const int button) {
  switch (static_cast<ui::GameButton>(button)) {
    case ui::GameButton::AngleDown:
      if (art::adjustAngle(game, -1)) requestUpdate();
      return;
    case ui::GameButton::AngleUp:
      if (art::adjustAngle(game, 1)) requestUpdate();
      return;
    case ui::GameButton::PowderDown:
      if (art::adjustPowder(game, -1)) requestUpdate();
      return;
    case ui::GameButton::PowderUp:
      if (art::adjustPowder(game, 1)) requestUpdate();
      return;
    case ui::GameButton::Fire:
      firePlayerShot();
      return;
    case ui::GameButton::Count:
      return;
  }
}

bool ArtilleryActivity::handlePhysicalMenu() {
  using Button = MappedInputManager::Button;
  const Button up = Button::Up;
  const Button down = Button::Down;
  const Button confirm = Button::Confirm;
  if (mappedInput.wasReleased(up)) {
    const int count = static_cast<int>(ui::MenuRow::Count);
    menuSelected = (menuSelected + count - 1) % count;
    requestUpdate();
    return true;
  }
  if (mappedInput.wasReleased(down)) {
    const int count = static_cast<int>(ui::MenuRow::Count);
    menuSelected = (menuSelected + 1) % count;
    requestUpdate();
    return true;
  }
  if (mappedInput.wasReleased(confirm)) {
    routeMenuRow(menuSelected);
    return true;
  }
  return false;
}

bool ArtilleryActivity::handlePhysicalHowTo() {
  const bool forward = mappedInput.wasReleased(MappedInputManager::Button::Down) ||
                       mappedInput.wasReleased(MappedInputManager::Button::Confirm);
  const bool backward = mappedInput.wasReleased(MappedInputManager::Button::Up);
  if (!forward && !backward) return false;
  const int pages = ui::howToPages();
  if (backward) {
    howToPage = (howToPage + pages - 1) % pages;
    requestUpdate();
    return true;
  }
  if (howToPage + 1 < pages) {
    ++howToPage;
    requestUpdate();
  } else {
    go(View::Menu);
  }
  return true;
}

bool ArtilleryActivity::handlePhysicalBoard() {
  if (art::isCpuTurn(game)) {
    takeCpuTurn();
    return true;
  }
  if (!art::canAct(game)) return false;
  bool changed = false;
  if (mappedInput.wasReleased(MappedInputManager::Button::Up)) changed = art::adjustAngle(game, 1) || changed;
  if (mappedInput.wasReleased(MappedInputManager::Button::Down)) changed = art::adjustAngle(game, -1) || changed;
  if (mappedInput.wasReleased(MappedInputManager::Button::Left)) changed = art::adjustPowder(game, -1) || changed;
  if (mappedInput.wasReleased(MappedInputManager::Button::Right)) changed = art::adjustPowder(game, 1) || changed;
  if (changed) requestUpdate();
  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    firePlayerShot();
    return true;
  }
  return changed;
}

void ArtilleryActivity::loop() {
  namespace fui = freeink::ui;

  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    if (view == View::Menu) {
      shelf::leave(renderer, mappedInput);
      return;
    }
    go(View::Menu);
    return;
  }

  if (view == View::HowTo && handlePhysicalHowTo()) return;
  if (view == View::Menu && handlePhysicalMenu()) return;
  if (view == View::Result) {
    if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
      startGame(mode);
      return;
    }
  }
  if (view == View::Board && handlePhysicalBoard()) return;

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
    case ui::ActionMenuRow:
      menuSelected = event.value;
      routeMenuRow(event.value);
      return;
    case ui::ActionHowToNext:
      if (howToPage + 1 < ui::howToPages()) {
        ++howToPage;
        requestUpdate();
        return;
      }
      go(View::Menu);
      return;
    case ui::ActionGame:
      routeGameButton(event.value);
      return;
    case ui::ActionAgain:
      startGame(mode);
      return;
    case ui::ActionDone:
      go(View::Menu);
      return;
    default:
      return;
  }
}

void ArtilleryActivity::render(RenderLock&&) {
  namespace fui = freeink::ui;

  renderer.clearScreen();
  fui::GfxRendererTarget target = toybox::makeTarget(renderer);
  const fui::InputSnapshot noInput{};
  interactionsReady = false;
  toybox::Frame frame(target, target.deviceContext(), noInput, interactions);
  toybox::Screen surface(frame, themeTokens_);

  switch (view) {
    case View::Menu: {
      ui::MenuModel model;
      model.selected = menuSelected;
      model.difficulty = difficulty;
      ui::buildMenu(surface, model);
      break;
    }
    case View::HowTo: {
      ui::HowToModel model;
      model.page = howToPage;
      ui::buildHowTo(surface, model);
      break;
    }
    case View::Board: {
      ui::BoardModel model;
      model.game = &game;
      ui::buildBoard(surface, model);
      break;
    }
    case View::Result: {
      ui::ResultModel model;
      model.game = &game;
      ui::buildResult(surface, model);
      break;
    }
  }

  interactionsReady = true;
  toybox::reportOverflow(interactions, "Artillery");

  const auto labels = mappedInput.mapLabels("Back", "", "", "");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  retro::hints(view == View::Board ? "Menu\nFire\nUp\nDown" : "Back\nSelect\nUp\nDown");
  renderer.displayBuffer(flashOnNextPaint ? HalDisplay::FULL_REFRESH : HalDisplay::FAST_REFRESH);
  flashOnNextPaint = false;
}
