#pragma once

// The header band with a back arrow. From CrossRetro. GPL-3.0-or-later.

#include "ToyboxIcons.h"
#include "ToyboxScreen.h"

namespace toybox {

inline void addHeaderBack(freeink::ui::HeaderProps& header) { setHeaderBack(header); }

inline void backChrome(Screen& screen, const char* title, const freeink::ui::ActionId backAction,
                       const char* rightLabel = nullptr) {
  namespace fui = freeink::ui;
  fui::HeaderProps header;
  header.title = title;
  header.rightLabel = rightLabel;
  header.subtitleText = fui::TextStyle{};
  header.subtitleText.font = kUiFont;
  header.subtitleText.color = fui::Color::White;
  header.subtitleText.align = fui::TextAlign::Right;
  header.borderEdges = fui::EdgesNone;
  fui::StyleSet back;
  back.explicitlySet = true;
  back.normal.background = fui::Paint::solid(fui::Color::Black);
  back.normal.foreground = fui::Paint::solid(fui::Color::White);
  back.normal.border = fui::Paint::solid(fui::Color::White);
  back.normal.borderWidth = kHairline;
  back.selected = back.normal;
  back.focused = back.normal;
  back.active = back.normal;
  header.leadingIcon = fui::bitmapFromIcon(icon_wiki_back_32);
  header.leadingAction = backAction;
  header.leadingStyles = back;
  header.leadingRadius = kPillRadius / 2;
  absoluteChrome(screen);
  headerBand(screen, header);
  screen.insetContent(fui::Insets{kGutter * 3, kMargin, kMargin, kMargin});
}

}  // namespace toybox
