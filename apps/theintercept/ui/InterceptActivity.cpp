// From CrossRetro's InterceptActivity.cpp. GPL-3.0-or-later.
#include "InterceptActivity.h"

#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>

#include "../Shelf.h"
#include "../ui/Toybox.h"
#include "../ui/ToyboxFonts.h"
#include "../ui/ToyboxTheme.h"

namespace ic = intercept;

namespace {
constexpr char kSavePath[] = "/.crosspoint/intercept.sav";
}  // namespace

std::unique_ptr<Activity> InterceptActivity::create(GfxRenderer& renderer, MappedInputManager& mappedInput) {
  return makeUniqueNoThrow<InterceptActivity>(renderer, mappedInput);
}

void InterceptActivity::load() {
  state = ic::State{};
  if (!Storage.exists(kSavePath)) return;
  HalFile file;
  uint8_t bytes[ic::kSaveBytes];
  if (!Storage.openFileForRead("INTERCEPT", kSavePath, file) ||
      file.read(bytes, ic::kSaveBytes) != static_cast<int>(ic::kSaveBytes) || !ic::decode(bytes, state)) {
    LOG_ERR("INTERCEPT", "Save unreadable; starting at the beginning");
    state = ic::State{};
  }
}

void InterceptActivity::save() {
  if (!Storage.ensureDirectoryExists("/.crosspoint")) {
    saveFailed = true;
    return;
  }
  uint8_t bytes[ic::kSaveBytes];
  ic::encode(state, bytes);
  HalFile file;
  saveFailed =
      !Storage.openFileForWrite("INTERCEPT", kSavePath, file) || file.write(bytes, ic::kSaveBytes) != ic::kSaveBytes;
  if (saveFailed) LOG_ERR("INTERCEPT", "Could not write %s", kSavePath);
}

void InterceptActivity::onEnter() {
  Activity::onEnter();
  toybox::ensureFonts(renderer);
  load();
  view = interceptui::View::Menu;
  requestUpdate();
}

void InterceptActivity::goTo(const interceptui::View next) {
  view = next;
  requestUpdate();
}

void InterceptActivity::goBack() {
  if (view == interceptui::View::Menu) {
    shelf::leave(renderer, mappedInput);
    return;
  }
  goTo(interceptui::View::Menu);
}

void InterceptActivity::restart() {
  state = ic::State{};
  save();
  goTo(interceptui::View::Story);
}

void InterceptActivity::loop() {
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
    case interceptui::ActionBack:
      goBack();
      return;
    case interceptui::ActionMenuRow:
      switch (static_cast<interceptui::MenuRow>(event.value)) {
        case interceptui::MenuRow::Play:
          goTo(interceptui::View::Story);
          return;
        case interceptui::MenuRow::Restart:
          // Only ask when there is a place in the story to lose.
          if (ic::started(state) && !ic::ended(state)) {
            goTo(interceptui::View::Restart);
          } else {
            restart();
          }
          return;
        case interceptui::MenuRow::About:
          goTo(interceptui::View::About);
          return;
        case interceptui::MenuRow::Count:
          return;
      }
      return;
    case interceptui::ActionChoice:
      if (view != interceptui::View::Story || event.value < 0 || !ic::choose(state, static_cast<unsigned>(event.value)))
        return;
      save();
      requestUpdate();
      return;
    case interceptui::ActionConfirmRestart:
      restart();
      return;
    case interceptui::ActionMenu:
      goTo(interceptui::View::Menu);
      return;
    default:
      return;
  }
}

void InterceptActivity::render(RenderLock&&) {
  namespace fui = freeink::ui;

  renderer.clearScreen();
  fui::GfxRendererTarget target = toybox::makeTarget(
      renderer, interceptui::usesReadingFaces(view) ? toybox::readingChromeFaces() : toybox::toyboxFaces());
  const fui::DeviceContext device = target.deviceContext();
  const fui::InputSnapshot noInput{};
  interactionsReady = false;
  toybox::Frame frame(target, device, noInput, interactions);
  toybox::Screen surface(frame);

  interceptui::Model model;
  model.state = &state;
  model.view = view;
  model.saveFailed = saveFailed;
  interceptui::build(surface, model);

  interactionsReady = true;
  toybox::reportOverflow(interactions, "Intercept");
  renderer.displayBuffer();
}
