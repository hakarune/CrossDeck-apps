#pragma once

#include "PetDashboard.h"
#include "PetStrings.h"
#include "kit/FitText.h"

// Shown instead of PET when a picture file is missing from the app's folder,
// unreadable or the wrong version. Nothing is loaded or saved while it is up,
// so a card without the art never touches the pet's state.
namespace petres {
inline void build(toybox::Screen& screen, freeink::ui::ActionId back, freeink::ui::ButtonProps& button) {
  namespace fui = freeink::ui;
  const auto body = screen.body();
  petfit::draw(screen.target(), fui::makeRect(body.x + 16, body.y + 20, body.width - 32, 60), "PICTURES MISSING",
               petpixel::kBody, 2, fui::TextAlign::Center);
  petfit::draw(screen.target(),
               fui::makeRect(body.x + 20, body.y + 96, body.width - 40, std::min(180, int(body.height) - 230)),
               "The files your companion is drawn from are missing from this app's folder or damaged. "
               "Install the app again from the App Store. Your pet and its saves are kept.",
               petpixel::kSmall, 12, fui::TextAlign::Center);
  button = {};
  button.label = "BACK";
  button.text.font = petpixel::kBody;
  button.text.align = fui::TextAlign::Center;
  button.styles = petpixel::buttonStyles();
  button.action = back;
  screen.button(button, fui::makeRect(body.x + 20, body.bottom() - 64, body.width - 40, 52));
}
}  // namespace petres
