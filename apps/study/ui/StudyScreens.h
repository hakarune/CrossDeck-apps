#pragma once

// Study's screens, as functions over plain models: they draw, and list what can
// be tapped. The card itself is drawn by StudyActivity. From CrossRetro.
// GPL-3.0-or-later.

#include "../ui/ToyboxScreen.h"

namespace fui = freeink::ui;

namespace studyui {

// Actions the deck screen can produce.
inline constexpr fui::ActionId ActionStudy = 1;
inline constexpr fui::ActionId ActionForecast = 2;

// How many days either side of today the ornament shows. Two weeks back is far
// enough to see a habit, two weeks forward far enough to see a backlog coming,
// and twenty-seven bars is as many as read as separate at this width.
inline constexpr int kForecastDays = 14;
inline constexpr int kHistoryDays = 14;

struct DeckModel {
  const char* name = "";
  int due = 0;       // cards waiting today
  int fresh = 0;     // new cards available today
  int reviewed = 0;  // answered in this session
  int recalled = 0;  // of those, not Again
  int total = 0;     // cards in the deck
  // Cards falling due on each of the next kForecastDays days, today first.
  // This is the ornament's data: it comes from the same pass over cards.dat
  // that builds the queue, so it costs nothing extra.
  const int* forecast = nullptr;
  // What actually happened, from revlog.dat: index 0 is today, and there are
  // kHistoryDays of it. Drawn beside the forecast as one timeline, because
  // "what I have been doing" and "what is coming" are the same question asked
  // in two directions.
  //
  const int* history = nullptr;
  int streak = 0;
  int retention = -1;  // percent, or -1 when there is nothing to average
  int lifetimeReviews = 0;
  bool sessionOver = false;  // nothing left to answer right now
  bool writeFailed = false;
  // No clock yet, or one the deck proves wrong: reviews would be stamped with a
  // wrong date and carried into Anki, so none are taken.
  bool clockUnset = false;
  // Deck folders past the number this reader can open.
  int decksOverCap = 0;
  // Which of the card's decks this is. With one deck the row is a label; with
  // more it is the switcher, and tapping it cycles. Cycling rather than a list
  // because a card realistically holds two or three decks, and a dedicated
  // screen for choosing among three things is a screen too many.
  int deckIndex = 0;
  int deckCount = 1;
  // Cards waiting in the reader's other decks, so the headline cannot say
  // ALL CLEAR while work sits one tap away.
  int otherWaiting = 0;
};

void buildDeck(toybox::Screen& screen, const DeckModel& model);

// The page before the first deck: where a deck comes from.
void buildNoDeck(toybox::Screen& screen);

void chrome(toybox::Screen& screen, const char* title);

// ---- The pager under a card that runs longer than one screen: "< 2 / 3 >".
//
// The card face itself is the activity's, drawn by hand; the pager is a
// control on it, so it is drawn here. It takes the foot of the card body, and only
// on a face with more than one page -- a card that fits draws exactly what it
// always drew.
inline constexpr int16_t kCardPagerBand = 52;

struct CardPagerLayout {
  fui::Rect band;      // the foot of the body; the card's text stops above it
  fui::Rect pill;      // the drawn control
  fui::Rect previous;  // tap target for the page before: the band's left end, through the left arrow
  fui::Rect next;      // tap target for the page after: the right arrow, through the band's right end
};
CardPagerLayout cardPagerLayout(fui::Rect body);

// `page` counts from 0. An arrow with no page to go to is dimmed, never
// removed.
void drawCardPager(fui::DrawTarget& target, const CardPagerLayout& layout, int page, int pages);

enum class CardPagerHit : uint8_t { Outside, Previous, Next, Between };
CardPagerHit cardPagerHit(const CardPagerLayout& layout, int x, int y);

}  // namespace studyui
