// From CrossRetro. GPL-3.0-or-later.
#include "StudyScreens.h"

#include <algorithm>
#include <cstdio>

#include "../ui/ToyboxBackChrome.h"
#include "../ui/ToyboxFormat.h"
#include "StudyIcons.h"

namespace studyui {

void chrome(toybox::Screen& screen, const char* title) {
  fui::HeaderProps header;
  header.title = title;
  header.subtitleText = fui::TextStyle{};
  header.subtitleText.font = toybox::kUiFont;
  header.subtitleText.color = fui::Color::White;
  header.subtitleText.align = fui::TextAlign::Right;
  header.borderEdges = fui::EdgesNone;
  toybox::absoluteChrome(screen);
  toybox::addHeaderBack(header);
  toybox::headerBand(screen, header);
}

namespace {

// The same corner brackets the chess board and the Connections grid wear. Two
// screens that share a bracket read as one device.
void brackets(toybox::Screen& screen, const fui::Rect& box, const int arm) {
  const fui::Paint ink = fui::Paint::solid(fui::Color::Black);
  const int w = toybox::kFrame;
  for (int cx = 0; cx < 2; ++cx) {
    for (int cy = 0; cy < 2; ++cy) {
      const int x = cx == 0 ? box.x : box.right() - arm;
      const int y = cy == 0 ? box.y : box.bottom() - w;
      screen.target().fill(fui::makeRect(x, y, arm, w), ink);
      const int vx = cx == 0 ? box.x : box.right() - w;
      const int vy = cy == 0 ? box.y : box.bottom() - arm;
      screen.target().fill(fui::makeRect(vx, vy, w, arm), ink);
    }
  }
}

// The ornament: one timeline, the fortnight behind and the fortnight ahead.
//
// The ornament is made of the reader's own data. This is nothing but the
// user's own history and their own backlog, it is different every morning, and
// both halves come from files that are already being read.
//
// The two halves are drawn differently because they mean different things:
// history is filled, because it happened; the forecast is outlined, because it
// has not. Today sits between them and is the only solid bar in the middle,
// which is what makes the timeline readable without a legend.
//
// They share one vertical scale on purpose. Both are counts of cards, so a
// shared scale is what makes "I did forty a day last week and have five a day
// coming" legible at a glance -- which is the only question this panel exists
// to answer.
void timeline(toybox::Screen& screen, const fui::Rect& box, const DeckModel& model) {
  const fui::Paint ink = fui::Paint::solid(fui::Color::Black);
  const int history = model.history != nullptr ? kHistoryDays : 0;
  const int ahead = model.forecast != nullptr ? kForecastDays - 1 : 0;
  const int columns = history + ahead;
  if (columns <= 0) return;

  // Scale to the tallest column that is not today. Everything overdue piles
  // onto day zero, so scaling to it flattens every other bar into nothing --
  // which is exactly the panel that taught us this. Today clips instead: it is
  // solid and unmissable either way, and "today is the big one" survives.
  int peak = 1;
  for (int i = 1; i < kHistoryDays && model.history != nullptr; ++i) {
    if (model.history[i] > peak) peak = model.history[i];
  }
  for (int i = 1; i < kForecastDays && model.forecast != nullptr; ++i) {
    if (model.forecast[i] > peak) peak = model.forecast[i];
  }

  // Nothing recorded and nothing scheduled: say so inside the panel. A fresh
  // install with a backlog has an empty history *and* an empty forecast, and a
  // bracketed empty box reads as a panel that failed to draw rather than as one
  // with nothing yet to show. This is the first thing a new deck displays, so
  // it is the state most worth getting right.
  bool anyData = false;
  for (int i = 0; i < kHistoryDays && model.history != nullptr && !anyData; ++i) {
    if (model.history[i] > 0) anyData = true;
  }
  for (int i = 1; i < kForecastDays && model.forecast != nullptr && !anyData; ++i) {
    if (model.forecast[i] > 0) anyData = true;
  }
  if (!anyData) {
    fui::TextStyle empty;
    empty.font = toybox::kTileFont;
    empty.align = fui::TextAlign::Center;
    screen.target().text(fui::makeRect(box.x, box.y + box.height / 2 - 12, box.width, 24), "NOTHING RECORDED YET",
                         empty);
    return;
  }

  const int gap = 2;
  const int barWidth = (box.width - gap * (columns - 1)) / columns;
  if (barWidth <= 0) return;
  const int baseline = box.bottom();
  // Leave headroom so a clipped bar reads as clipped rather than as one that
  // happens to reach the bracket. Today is routinely an order of magnitude
  // above the scale, so this is the common case, not the edge case.
  const int ceiling = (box.height * 9) / 10;

  for (int column = 0; column < columns; ++column) {
    // Oldest history first, then today, then the forecast reading forward.
    const bool isHistory = column < history;
    const bool isToday = column == history - 1;
    int count = 0;
    if (isHistory && model.history != nullptr) {
      count = model.history[history - 1 - column];
    } else if (model.forecast != nullptr) {
      count = model.forecast[column - history + 1];
    }
    if (count <= 0) continue;

    const int x = box.x + column * (barWidth + gap);
    int height = (count * ceiling) / peak;
    if (height < 3) height = 3;
    if (height > ceiling) height = ceiling;
    const fui::Rect bar = fui::makeRect(x, baseline - height, barWidth, height);

    if (isHistory || isToday) {
      screen.target().fill(bar, ink);
    } else {
      // Outlined: this has not happened yet.
      screen.target().fill(fui::makeRect(bar.x, bar.y, bar.width, toybox::kHairline), ink);
      screen.target().fill(fui::makeRect(bar.x, bar.y, toybox::kHairline, bar.height), ink);
      screen.target().fill(fui::makeRect(bar.right() - toybox::kHairline, bar.y, toybox::kHairline, bar.height), ink);
    }
  }

  // The ground the bars stand on, and a tick under today so the two halves can
  // be told apart even on a day with nothing either side of it.
  screen.target().fill(fui::makeRect(box.x, baseline, box.width, toybox::kHairline), ink);
  if (history > 0) {
    const int todayX = box.x + (history - 1) * (barWidth + gap);
    screen.target().fill(fui::makeRect(todayX, baseline, barWidth, toybox::kRule), ink);
  }
}

}  // namespace

void buildDeck(toybox::Screen& screen, const DeckModel& model) {
  chrome(screen, "STUDY");
  screen.insetContent(fui::Insets{toybox::kGutter * 3, toybox::kMargin, toybox::kMargin, toybox::kMargin});
  const fui::Rect body = screen.body();

  // The headline is the count, and the whole block is the hit target: the most
  // common action is a tap on the largest thing on the screen and needs no
  // button of its own.
  char headline[32];
  const int waiting = model.due + model.fresh;
  if (model.clockUnset) {
    // Counted by a wrong date, so neither the count nor ALL CLEAR is true.
    std::snprintf(headline, sizeof(headline), "WRONG DATE");
  } else if (waiting > 0) {
    std::snprintf(headline, sizeof(headline), "%d TO GO", waiting);
  } else {
    if (model.otherWaiting > 0) {
      std::snprintf(headline, sizeof(headline), model.reviewed > 0 ? "DECK DONE" : "DECK CLEAR");
    } else {
      std::snprintf(headline, sizeof(headline), model.reviewed > 0 ? "DONE" : "ALL CLEAR");
    }
  }

  fui::TextStyle hero;
  hero.font = toybox::kDisplayFont;
  hero.align = fui::TextAlign::Left;
  screen.target().text(fui::makeRect(body.x, body.y, body.width, 60), headline, hero);

  char state[64];
  if (model.clockUnset) {
    std::snprintf(state, sizeof(state), "SET THE CLOCK IN SETTINGS");
  } else if (waiting > 0) {
    std::snprintf(state, sizeof(state), "%d DUE   %d NEW", model.due, model.fresh);
  } else if (model.reviewed > 0) {
    std::snprintf(state, sizeof(state), "%d REVIEWED   %d%% RIGHT", model.reviewed,
                  model.reviewed > 0 ? model.recalled * 100 / model.reviewed : 0);
  } else {
    std::snprintf(state, sizeof(state), model.otherWaiting > 0 ? "NOTHING DUE IN THIS DECK" : "NOTHING DUE TODAY");
  }
  fui::TextStyle sub;
  sub.font = toybox::kUiFont;
  sub.align = fui::TextAlign::Left;
  screen.target().text(toybox::inkCentred(fui::makeRect(body.x, body.y + 62, body.width, 26), toybox::kUiCut), state,
                       sub);
  if (waiting > 0 && !model.clockUnset) {
    screen.frame().hit(fui::makeRect(body.x, body.y, body.width, 96), ActionStudy, 1);
  }

  screen.target().fill(fui::makeRect(body.x, body.y + 108, body.width, toybox::kRule),
                       fui::Paint::solid(fui::Color::Black));

  // The Record band, what you have done, small, on one line.
  char record[80];
  if (model.retention >= 0) {
    std::snprintf(record, sizeof(record), "STREAK %d   %d%% RECALL   %d REVIEW%s", model.streak, model.retention,
                  model.lifetimeReviews, model.lifetimeReviews == 1 ? "" : "S");
  } else if (model.lifetimeReviews > 0) {
    std::snprintf(record, sizeof(record), "%d REVIEW%s   NONE THIS FORTNIGHT", model.lifetimeReviews,
                  model.lifetimeReviews == 1 ? "" : "S");
  } else {
    // No history at all: name the deck rather than print a row of zeroes,
    // which reads as a broken counter rather than as a fresh start.
    std::snprintf(record, sizeof(record), "%s   %d CARDS", model.name, model.total);
  }
  fui::TextStyle small;
  small.font = toybox::kTileFont;
  small.align = fui::TextAlign::Left;
  screen.target().text(fui::makeRect(body.x, body.y + 122, body.width, 24), record, small);

  // Which deck this is. The record line only names it while the deck has no
  // history, so the decks you actually study were the ones the screen stopped
  // naming -- and with several on the card nothing else says which is open.
  int nextLine = 146;
  // Also at one deck: the name was dropped entirely there, so a single-deck
  // reader never saw which deck they were in.
  if (model.lifetimeReviews > 0) {
    fui::TextStyle deckName = small;
    screen.target().text(fui::makeRect(body.x, body.y + nextLine, body.width, 22), model.name, deckName);
    nextLine += 24;
  }
  // A warning rides the scope line rather than getting one of its own. At four
  // doors this screen has no spare row: the ornament gives up height to keep
  // its brackets clear of the line above, and below the caption is the top
  // door. The nudge it displaces is routine; a warning is neither routine nor
  // silent.
  char warning[48] = "";
  // A wrong clock is not here: the headline says it.
  if (model.writeFailed) {
    std::snprintf(warning, sizeof(warning), "SOME REVIEWS DID NOT SAVE");
  } else if (model.decksOverCap > 0) {
    std::snprintf(warning, sizeof(warning), "%d DECK%s MORE THAN CAN BE OPENED", model.decksOverCap,
                  model.decksOverCap == 1 ? "" : "S");
  }
  // Scope, on its own line so it cannot push the headline out of its box: the
  // counts above are this deck's, and with more than one on the card they read
  // as the whole account's.
  // The bottom of the last line drawn above the ornament.
  int wordsBottom = body.y + nextLine;
  if (warning[0] != '\0') {
    fui::TextStyle warn = small;
    screen.target().text(fui::makeRect(body.x, body.y + nextLine, body.width, 22), warning, warn);
    wordsBottom = body.y + nextLine + 22;
  } else if (model.deckCount > 1 && !model.clockUnset) {
    // Not under a wrong clock: what waits in the other decks was counted from
    // that same wrong date.
    fui::TextStyle scope = small;
    scope.color = fui::Color::DarkGray;
    char elsewhere[64];
    // Name the work waiting one tap away. Without this the headline could say
    // ALL CLEAR truthfully about the open deck while another deck held every
    // card the user meant to study, and they would put the reader down.
    if (model.otherWaiting > 0) {
      std::snprintf(elsewhere, sizeof(elsewhere), "%d WAITING IN YOUR OTHER DECK%s", model.otherWaiting,
                    model.deckCount > 2 ? "S" : "");
    } else {
      std::snprintf(elsewhere, sizeof(elsewhere), "TODAY'S COUNTS ARE FOR THIS DECK");
    }
    screen.target().text(fui::makeRect(body.x, body.y + nextLine, body.width, 22), elsewhere, scope);
    wordsBottom = body.y + nextLine + 22;
  }

  // The ornament, bracketed the way the board is. With three doors below
  // (multi-deck cards) it gives up some height so nothing overlaps.
  // Doors are bottom-anchored, so the ornament gets what they leave. Sized
  // from the real door count rather than a guess: at four doors the caption
  // was drawn straight through the top one.
  const int doorsHere = model.deckCount > 1 ? 2 : 1;
  const int doorBand = doorsHere * toybox::kRowHeight + (doorsHere - 1) * toybox::kMargin;
  // The top arm stands 18 above the panel and at least as far below the words
  // above it as the caption stands below the bottom arm.
  const int panelTop = std::max(body.y + 210, wordsBottom + 16 + 18);
  // The brackets hang 36px below the panel, so the caption clears them by
  // 44 -- less and a bottom arm is drawn through the text (the ui suite
  // checks exactly this).
  const int captionH = 30;
  const int captionDrop = 44;
  int panelHeight = body.bottom() - doorBand - toybox::kMargin - captionDrop - captionH - panelTop;
  if (panelHeight > 190) panelHeight = 190;
  if (panelHeight < 84) panelHeight = 84;
  // The brackets stand 18 outside the panel, on the page's margin, as every
  // other bracketed front door's do.
  const fui::Rect panel = fui::makeRect(body.x + 18, panelTop, body.width - 36, panelHeight);
  brackets(screen, fui::makeRect(panel.x - 18, panel.y - 18, panel.width + 36, panel.height + 54), 32);
  timeline(screen, fui::makeRect(panel.x + 12, panel.y + 8, panel.width - 24, panelHeight - 16), model);

  // The caption names both halves and carries the number scheduled ahead, so
  // an empty right-hand side reads as "nothing scheduled yet" rather than as a
  // panel that failed to draw. On an all-backlog deck that number is zero.
  int ahead = 0;
  if (model.forecast != nullptr) {
    for (int i = 1; i < kForecastDays; ++i) ahead += model.forecast[i];
  }
  char caption_text[64];
  std::snprintf(caption_text, sizeof(caption_text), "2 WEEKS BACK   TODAY   %d DUE AHEAD", ahead);
  fui::TextStyle caption;
  caption.font = toybox::kTileFont;
  caption.align = fui::TextAlign::Center;
  screen.target().text(fui::makeRect(body.x, panel.bottom() + captionDrop, body.width, captionH), caption_text,
                       caption);

  // The doors, bottom-anchored where thumbs live.
  fui::ListItem rows[2];
  int doorCount = 0;
  rows[doorCount] = fui::ListItem{};
  // With nothing due here but work waiting elsewhere, the top door used to
  // read NOTHING TO REVIEW and sit there looking live: same box, same glyph,
  // no response. It becomes the way to that work instead.
  const bool elsewhereOnly = waiting == 0 && model.otherWaiting > 0;
  // Shut under a wrong clock, saying when it opens.
  rows[doorCount].label = model.clockUnset ? "SET THE CLOCK FIRST"
                          : waiting > 0    ? "START REVIEWING"
                          : elsewhereOnly  ? "REVIEW ANOTHER DECK"
                                           : "NOTHING TO REVIEW";
  rows[doorCount].enabled = !model.clockUnset && (waiting > 0 || elsewhereOnly);
  rows[doorCount].actionValue = elsewhereOnly ? 3 : 1;
  rows[doorCount].icon = fui::bitmapFromIcon(icon_play_32);
  ++doorCount;
  // The deck switcher, only when there is somewhere to go. The value names
  // the position; the deck's NAME is already the row above the ornament, and
  // repeating it here clipped the label.
  char deckValue[48] = "";
  if (model.deckCount > 1) {
    rows[doorCount] = fui::ListItem{};
    rows[doorCount].label = "CHANGE DECK";
    std::snprintf(deckValue, sizeof(deckValue), "%d OF %d", model.deckIndex + 1, model.deckCount);
    rows[doorCount].value = deckValue;
    rows[doorCount].actionValue = 3;
    rows[doorCount].icon = fui::bitmapFromIcon(icon_library_32);
    ++doorCount;
  }

  fui::ListProps list;
  list.items = rows;
  list.count = static_cast<uint16_t>(doorCount);
  list.selectedIndex = -1;
  list.action = ActionStudy;
  // The state whispers next to the label: the tile cut, not the theme's
  // smallText, which deliberately stays at UI size for list values in
  // general. The named alignment is load-bearing: FONT_SLOT_SMALL is 0 and
  // a style holding only it reads as unset to Screen::list(), which would
  // swap the theme back in. The list right-aligns values regardless.
  // valueInset keeps the same air from the right border that the icon box
  // gets from the left.
  fui::TextStyle doorValue;
  doorValue.font = toybox::kTileFont;
  doorValue.align = fui::TextAlign::Right;
  list.valueText = doorValue;
  // One unit inside and out. The block's frame is kMargin on every side,
  // and every interior distance takes the same unit: door to door, border
  // to icon, icon to label, value to border. The theme's tighter list
  // defaults (12/10) inside a 16px frame is what read as cramped. The
  // band is exactly two rows plus the gap, so no slack floats the bottom
  // door off the content margin.
  list.sidePadding = toybox::kMargin;
  list.textGap = toybox::kMargin;
  list.rowGap = toybox::kMargin;
  list.valueInset = 0;
  screen.list(list, doorBand, fui::LayoutAnchor::Bottom);
}

// ---- The card pager.

namespace {
constexpr int16_t kPagerWidth = 176;
// The pill the header's PHOTO control is drawn as, so the two read as one
// family on the same screen.
constexpr int16_t kPagerHeight = 34;
constexpr int16_t kPagerArrowCell = 44;
// Past the pill's own ends, how far an arrow's target reaches: the whole band
// out to the body's edge, so a thumb that lands beside the arrow still pages.
}  // namespace

CardPagerLayout cardPagerLayout(const fui::Rect body) {
  CardPagerLayout layout;
  layout.band = fui::makeRect(body.x, static_cast<int16_t>(body.bottom() - kCardPagerBand), body.width, kCardPagerBand);
  const int16_t width = body.width < kPagerWidth ? body.width : kPagerWidth;
  layout.pill =
      fui::makeRect(static_cast<int16_t>(body.x + (body.width - width) / 2),
                    static_cast<int16_t>(layout.band.y + (kCardPagerBand - kPagerHeight) / 2), width, kPagerHeight);
  const int16_t previousEnd = static_cast<int16_t>(layout.pill.x + kPagerArrowCell);
  const int16_t nextStart = static_cast<int16_t>(layout.pill.right() - kPagerArrowCell);
  layout.previous = fui::makeRect(layout.band.x, layout.band.y, static_cast<int16_t>(previousEnd - layout.band.x),
                                  layout.band.height);
  layout.next = fui::makeRect(nextStart, layout.band.y, static_cast<int16_t>(layout.band.right() - nextStart),
                              layout.band.height);
  return layout;
}

void drawCardPager(fui::DrawTarget& target, const CardPagerLayout& layout, const int page, const int pages) {
  if (pages <= 1) return;
  const fui::Paint ink = fui::Paint::solid(fui::Color::Black);
  const fui::Rect& pill = layout.pill;
  const uint8_t radius = static_cast<uint8_t>(pill.height / 2);
  const bool canBack = page > 0;
  const bool canOn = page < pages - 1;

  // Knocked out to white first, as the PHOTO pill is, so the outline does not
  // let anything behind it show through.
  target.fill(pill, fui::Paint::solid(fui::Color::White), radius);
  const fui::Rect left = fui::makeRect(pill.x, pill.y, kPagerArrowCell, pill.height);
  const fui::Rect right =
      fui::makeRect(static_cast<int16_t>(pill.right() - kPagerArrowCell), pill.y, kPagerArrowCell, pill.height);
  // A spent arrow keeps its place and dims: its cell takes the dithered ground
  // a disabled stepper wears (toybox::disabledStepperStyles), since there is
  // no grey ink on this panel to dim the chevron itself with.
  if (!canBack) {
    target.fill(left, fui::Paint::dither(fui::Color::LightGray), radius, fui::CornerTopLeft | fui::CornerBottomLeft);
  }
  if (!canOn) {
    target.fill(right, fui::Paint::dither(fui::Color::LightGray), radius, fui::CornerTopRight | fui::CornerBottomRight);
  }
  target.stroke(pill, ink, toybox::kHairline, radius);
  target.line(fui::Point{left.right(), static_cast<int16_t>(pill.y + 1)},
              fui::Point{left.right(), static_cast<int16_t>(pill.bottom() - 2)}, toybox::kHairline, ink);
  target.line(fui::Point{static_cast<int16_t>(right.x - 1), static_cast<int16_t>(pill.y + 1)},
              fui::Point{static_cast<int16_t>(right.x - 1), static_cast<int16_t>(pill.bottom() - 2)}, toybox::kHairline,
              ink);

  // The chevrons: two strokes each, pointing out of the pill.
  const int16_t cy = static_cast<int16_t>(pill.y + pill.height / 2);
  constexpr int16_t kReach = 7;
  constexpr int16_t kDepth = 4;
  for (int side = 0; side < 2; ++side) {
    const fui::Rect& cell = side == 0 ? left : right;
    const int16_t cx = static_cast<int16_t>(cell.x + cell.width / 2);
    const int16_t tip = static_cast<int16_t>(side == 0 ? cx - kDepth : cx + kDepth);
    const int16_t tail = static_cast<int16_t>(side == 0 ? cx + kDepth : cx - kDepth);
    target.line(fui::Point{tail, static_cast<int16_t>(cy - kReach)}, fui::Point{tip, cy}, 2, ink);
    target.line(fui::Point{tip, cy}, fui::Point{tail, static_cast<int16_t>(cy + kReach)}, 2, ink);
  }

  // "%d / %d"
  constexpr int kLabelChars = 2 * toybox::kIntChars + toybox::literalChars(" / ") + 1;
  char label[kLabelChars];
  std::snprintf(label, sizeof(label), "%d / %d", page + 1, pages);
  // The small cut, the one Sea Salt's pager and the shelf's counters use: a
  // page count is a caption, and at the UI cut it filled the pill.
  fui::TextStyle style;
  style.font = toybox::kTileFont;
  style.align = fui::TextAlign::Center;
  style.color = fui::Color::Black;
  style.maxLines = 1;
  const fui::Rect middle =
      fui::makeRect(left.right(), pill.y, static_cast<int16_t>(right.x - left.right()), pill.height);
  target.text(toybox::inkCentred(middle, toybox::kTileCut), label, style);
}

CardPagerHit cardPagerHit(const CardPagerLayout& layout, const int x, const int y) {
  const auto inside = [x, y](const fui::Rect& r) { return x >= r.x && x < r.right() && y >= r.y && y < r.bottom(); };
  if (!inside(layout.band)) return CardPagerHit::Outside;
  if (inside(layout.previous)) return CardPagerHit::Previous;
  if (inside(layout.next)) return CardPagerHit::Next;
  return CardPagerHit::Between;
}

void buildNoDeck(toybox::Screen& screen) {
  screen.insetContent(fui::Insets{toybox::kGutter * 3, toybox::kMargin, toybox::kMargin, toybox::kMargin});
  const fui::Rect body = screen.body();
  fui::TextStyle big;
  big.font = toybox::kDisplayFont;
  big.align = fui::TextAlign::Left;
  screen.target().text(fui::makeRect(body.x, body.y, body.width, 60), "No deck yet", big);
  fui::TextStyle words;
  words.font = toybox::kUiFont;
  words.align = fui::TextAlign::Left;
  words.maxLines = 12;
  screen.target().text(fui::makeRect(body.x, body.y + 84, body.width, 400),
                       "Study shows decks made in Anki. On a computer, export a deck from Anki as an .apkg file and "
                       "open this page, which turns it into files for this card:\n\n"
                       "hakarune.github.io/CrossRetro/study\n\n"
                       "Each deck goes in its own folder in /study on the card.",
                       words);
}

}  // namespace studyui
