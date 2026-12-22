#pragma once

// From CrossRetro's InterceptActivity.h. GPL-3.0-or-later.
// The Intercept on the device. The thin layer: renderer, input, card, shelf.
// The story is inkle's (MIT); the adaptation and the original port are
// CrossNext's (MIT).

#include <memory>

#include "../../activities/Activity.h"
#include "../ui/ToyboxScreen.h"
#include "InterceptCore.h"
#include "InterceptScreens.h"

class InterceptActivity final : public Activity {
 public:
  InterceptActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("Intercept", renderer, mappedInput) {}
  ~InterceptActivity() override = default;

  static std::unique_ptr<Activity> create(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  void goTo(interceptui::View next);
  void goBack();
  void restart();
  void load();
  // Written after every choice, so the story is never more than one choice
  // behind the panel and nothing is left to write on the way out.
  void save();

  intercept::State state;
  interceptui::View view = interceptui::View::Menu;
  bool saveFailed = false;

  toybox::Interactions interactions;
  bool interactionsReady = false;
};
