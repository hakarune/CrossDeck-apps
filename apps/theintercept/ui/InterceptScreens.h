#pragma once

// From CrossRetro's InterceptScreens.h. GPL-3.0-or-later.
// The Intercept on screen. Freestanding builders over plain models.

#include "../ui/ToyboxScreen.h"
#include "InterceptCore.h"

namespace interceptui {

namespace fui = freeink::ui;

enum : fui::ActionId {
  // The chevron in the header band: the same route out as the Back key.
  ActionBack = 1,
  ActionMenuRow = 2,
  // A choice button. The choice's index in its node rides in the value, not
  // its position on screen, so a hidden choice cannot shift the others.
  ActionChoice = 3,
  ActionConfirmRestart = 4,
  ActionMenu = 5,
};

enum class View : uint8_t { Menu, Story, Restart, About };
enum class MenuRow : int { Play = 0, Restart, About, Count };

struct Model {
  const intercept::State* state = nullptr;
  View view = View::Menu;
  bool saveFailed = false;
};

// The story page speaks in the reading cut (body slot) with Jersey buttons
// (small slot): toybox::readingChromeFaces(). Every other page uses the
// default toybox faces.
inline bool usesReadingFaces(const View view) { return view == View::Story || view == View::About; }

void build(toybox::Screen& screen, const Model& model);

}  // namespace interceptui
