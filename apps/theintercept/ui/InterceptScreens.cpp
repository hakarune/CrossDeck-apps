// From CrossRetro's InterceptScreens.cpp. GPL-3.0-or-later.
#include "InterceptScreens.h"

#include "retro_emblem.h"

#include "../ui/ToyboxBackChrome.h"

namespace interceptui {

namespace {

namespace ic = intercept;

constexpr int16_t kChoiceHeight = 64;

// A button in the small slot's face, which is Jersey on the reading pages and
// on the menu pages alike. Two lines, because a choice is a sentence.
void choiceButton(toybox::Screen& screen, const fui::Rect& rect, const char* label, const fui::ActionId action,
                  const int16_t value) {
  fui::ButtonProps button;
  button.label = label;
  button.action = action;
  button.value = value;
  button.text.font = toybox::kTileFont;
  button.text.align = fui::TextAlign::Center;
  button.text.maxLines = 2;
  screen.button(button, rect);
}

void pill(toybox::Screen& screen, const fui::Rect& rect, const char* label, const fui::ActionId action) {
  fui::ButtonProps button;
  button.label = label;
  button.action = action;
  screen.button(button, rect);
}

void prose(toybox::Screen& screen, const fui::Rect& area, const char* text, const fui::FontId font) {
  fui::TextStyle style;
  style.font = font;
  style.align = fui::TextAlign::Left;
  style.maxLines = static_cast<uint8_t>(
      area.height / screen.target().lineHeight(font) < 1 ? 1 : area.height / screen.target().lineHeight(font));
  screen.target().text(area, text, style);
}

void buildMenu(toybox::Screen& screen, const Model& model) {
  toybox::backChrome(screen, "THE INTERCEPT", ActionBack);
  const ic::State& state = *model.state;
  const bool resume = ic::started(state) && !ic::ended(state);
  fui::ListItem rows[static_cast<int>(MenuRow::Count)] = {};
  rows[0].label = resume ? "CONTINUE" : (ic::ended(state) ? "READ THE ENDING" : "BEGIN");
  rows[0].subtitle = ic::started(state) ? ic::node(state).title : nullptr;
  rows[1].label = "START OVER";
  rows[2].label = "ABOUT";
  for (int i = 0; i < static_cast<int>(MenuRow::Count); ++i) rows[i].actionValue = static_cast<int16_t>(i);
  fui::ListProps list;
  list.items = rows;
  list.count = static_cast<uint16_t>(MenuRow::Count);
  list.selectedIndex = 0;
  list.action = ActionMenuRow;
  const int count = static_cast<int>(MenuRow::Count);
  const int16_t listHeight =
      static_cast<int16_t>(count * toybox::kRowHeight + (count - 1) * toybox::kGutter / 2 + toybox::kGutter);
  screen.list(list, listHeight, fui::LayoutAnchor::Bottom);

  fui::TextStyle lead;
  lead.font = toybox::kBodyFont;
  lead.align = fui::TextAlign::Center;
  lead.maxLines = 6;
  emblem::row(screen, screen.contentRect().height - 250);
  const fui::Rect area = screen.body();
  screen.target().text(fui::makeRect(area.x, static_cast<int16_t>(area.y + toybox::kGutter), area.width, 200),
                       "BLETCHLEY PARK, 1942. A PART IS MISSING FROM THE BOMBE, AND YOU ARE THE ONE THEY ARE "
                       "WAITING TO QUESTION. AN INTERACTIVE STORY BY INKLE.",
                       lead);
  if (model.saveFailed) {
    fui::TextStyle small;
    small.font = toybox::kTileFont;
    small.align = fui::TextAlign::Center;
    screen.target().text(fui::makeRect(area.x, static_cast<int16_t>(area.y + 220), area.width, 24),
                         "COULD NOT SAVE TO THE CARD", small);
  }
}

void buildStory(toybox::Screen& screen, const Model& model) {
  const ic::State& state = *model.state;
  const ic::Node& node = ic::node(state);
  toybox::backChrome(screen, node.title, ActionBack);

  if (ic::ended(state)) {
    choiceButton(screen, screen.takeBottom(toybox::kPillHeight, toybox::kGutter), "BACK TO THE MENU", ActionMenu, 0);
    choiceButton(screen, screen.takeBottom(toybox::kPillHeight, toybox::kGutter), "START OVER", ActionConfirmRestart,
                 0);
  } else {
    // Bottom-up, so the first choice ends up on top, nearest the prose.
    uint8_t visible[ic::kMaxChoices];
    const int count = ic::visibleChoices(state, visible);
    for (int i = count - 1; i >= 0; --i) {
      choiceButton(screen, screen.takeBottom(kChoiceHeight, toybox::kGutter), node.choices[visible[i]].label,
                   ActionChoice, visible[i]);
    }
  }

  fui::Rect area = screen.body();
  if (ic::ended(state)) {
    fui::TextStyle banner;
    banner.font = toybox::kTileFont;
    banner.align = fui::TextAlign::Left;
    screen.target().text(fui::makeRect(area.x, area.y, area.width, 28), ic::endingLabel(node.ending), banner);
    area = fui::makeRect(area.x, static_cast<int16_t>(area.y + 40), area.width, static_cast<int16_t>(area.height - 40));
  }
  if (model.saveFailed) {
    fui::TextStyle small;
    small.font = toybox::kTileFont;
    small.align = fui::TextAlign::Left;
    screen.target().text(fui::makeRect(area.x, static_cast<int16_t>(area.bottom() - 24), area.width, 24),
                         "COULD NOT SAVE TO THE CARD", small);
    area = fui::makeRect(area.x, area.y, area.width, static_cast<int16_t>(area.height - 30));
  }
  prose(screen, area, node.text, toybox::kBodyFont);
}

void buildRestart(toybox::Screen& screen) {
  toybox::backChrome(screen, "START OVER", ActionBack);
  pill(screen, screen.takeBottom(toybox::kPillHeight, toybox::kGutter), "KEEP READING", ActionMenu);
  pill(screen, screen.takeBottom(toybox::kPillHeight, toybox::kGutter), "START OVER", ActionConfirmRestart);
  fui::TextStyle body;
  body.font = toybox::kBodyFont;
  body.align = fui::TextAlign::Center;
  body.maxLines = 4;
  const fui::Rect area = screen.body();
  screen.target().text(fui::makeRect(area.x, static_cast<int16_t>(area.y + 40), area.width, 140),
                       "GO BACK TO HUT 14 AND BEGIN AGAIN? YOUR PLACE IN THE STORY IS LOST.", body);
}

void buildAbout(toybox::Screen& screen) {
  toybox::backChrome(screen, "ABOUT", ActionBack);
  choiceButton(screen, screen.takeBottom(toybox::kPillHeight, toybox::kGutter), "BACK TO THE MENU", ActionMenu, 0);
  prose(screen, screen.body(),
        "The Intercept is a short interactive story by inkle, written in their ink language and released in "
        "2016 under the MIT licence.\n\nYou are a cryptographer at Bletchley Park, held for questioning after a "
        "component goes missing from the code-breaking machine. Every choice changes what you know and what "
        "they believe. There are five endings.\n\nThis 46-scene adaptation comes from CrossNext. Your place is "
        "saved after every choice.",
        toybox::kBodyFont);
}

}  // namespace

void build(toybox::Screen& screen, const Model& model) {
  if (model.state == nullptr) return;
  switch (model.view) {
    case View::Menu:
      buildMenu(screen, model);
      return;
    case View::Story:
      buildStory(screen, model);
      return;
    case View::Restart:
      buildRestart(screen);
      return;
    case View::About:
      buildAbout(screen);
      return;
  }
}

}  // namespace interceptui
