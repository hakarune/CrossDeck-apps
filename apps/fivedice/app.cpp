// Five Dice for CrossDeck. The rules, the turn state machine and the device
// opponent are CrossRetro's, renamed; this file draws the cards and dice and
// reads taps and buttons. GPL-3.0-or-later.
#include "deckpp.h"
#include "emblem.h"
#include "logic.h"

namespace yz = fivedice;

namespace {

constexpr int kMenuRows = 2;
constexpr int kHowToCount = 4;

constexpr int kFocusAction = 0;
constexpr int kFocusDieFirst = 1;
constexpr int kFocusCatFirst = kFocusDieFirst + yz::kDice;
constexpr int kFocusCount = kFocusCatFirst + yz::kCategories;

const char* const kHowTo[kHowToCount] = {
    "ROLL FIVE DICE. TAP THE ONES YOU WANT TO KEEP AND ROLL AGAIN, UP TO THREE ROLLS.",
    "THEN PUT THE HAND IN ONE BOX ON YOUR CARD. EVERY BOX IS USED EXACTLY ONCE.",
    "SIXTY-THREE IN THE TOP HALF EARNS THIRTY-FIVE MORE. THIRTEEN TURNS EACH.",
    "A SECOND FIVE OF A KIND SCORES 100 MORE, AND MAY FORCE THE ONE MARKED BOX. WITH THE BUTTONS, PREV AND NEXT MOVE "
    "THE CURSOR THROUGH THE ROLL BUTTON, THE DICE AND THE BOXES; SELECT ACTS ON IT.",
};

const char* const kCategoryNames[yz::kCategories] = {
    "ONES",           "TWOS",       "THREES",         "FOURS",          "FIVES",   "SIXES",  "THREE OF A KIND",
    "FOUR OF A KIND", "FULL HOUSE", "SMALL STRAIGHT", "LARGE STRAIGHT", "FIVE OF A KIND", "CHANCE",
};

// The pip layout of a die face, as a 3x3 lattice. Value 0 is an empty cell.
constexpr int8_t kPips[7][9] = {
    {0, 0, 0, 0, 0, 0, 0, 0, 0}, {0, 0, 0, 0, 1, 0, 0, 0, 0}, {1, 0, 0, 0, 0, 0, 0, 0, 1},
    {1, 0, 0, 0, 1, 0, 0, 0, 1}, {1, 0, 1, 0, 0, 0, 1, 0, 1}, {1, 0, 1, 0, 1, 0, 1, 0, 1},
    {1, 0, 1, 1, 0, 1, 1, 0, 1},
};

constexpr uint8_t kHowToFaces[3][yz::kDice] = {{5, 5, 2, 5, 3}, {5, 5, 5, 5, 1}, {4, 4, 4, 4, 4}};
constexpr uint8_t kHowToHeld[3] = {0x0B, 0x0F, 0x1F};

const char* const kPayNames[7] = {"THREE OF A KIND", "FOUR OF A KIND", "FULL HOUSE", "SMALL STRAIGHT",
                                  "LARGE STRAIGHT",  "FIVE OF A KIND", "CHANCE"};
const char* const kPayValues[7] = {"ALL FIVE DICE", "ALL FIVE DICE", "25", "30", "40", "50", "ALL FIVE DICE"};

// Everything mutable lives here, on the stack in main: no global constructors.
struct App {
  yz::Game game;
  yz::Screen screen;
  int menuSelected;
  int howToPage;
  int cursor;

  // Running record, kept in the app folder.
  int played;
  int won;
  int best;
  int fiveKinds;
  int fiveKindFace;
  bool resultRecorded;

  // What the last box taken was, for the status line.
  int lastMover;
  int lastCategory;
  int lastScore;

  // Geometry cached by the last draw for hit testing.
  ui::Rect menuRows[kMenuRows];
  ui::Rect actionRect;
  ui::Rect dieRects[yz::kDice];
  ui::Rect rowRects[yz::kCategories];
  ui::Rect againRect;
  ui::Rect doneRect;

  int margin;
  int statusY;
  int diceLeft;
  int diceTop;
  int dieSize;
  int diceGap;
  int headerY;
  int headerH;
  int tableTop;
  int rowH;
  uint8_t rowFont;
  int rowLineH;
  int boxW;
  int boxH;
  int youRight;
  int themRight;
};

int cardMargin(const int w) { return w < 400 ? 12 : 20; }
int lineOfCategory(const int category) { return category < yz::kUpperEnd ? category : category + 1; }

const char* categoryName(const int index) {
  if (index < 0 || index >= yz::kCategories) return "A BOX";
  return kCategoryNames[index];
}

void drawDie(const ui::Rect& r, const int face, const bool held, const bool focused) {
  ui::fill(r, DSN_COLOR_WHITE);
  ui::frame(r, DSN_COLOR_BLACK, 2, 0);

  const int side = r.w < r.h ? r.w : r.h;
  const int originX = r.x + (r.w - side) / 2;
  const int originY = r.y + (r.h - side) / 2;
  const int step = side / 4;
  int pip = side / 8;
  if (pip < 3) pip = 3;
  const int shown = face >= 1 && face <= yz::kFaces ? face : 1;
  for (int index = 0; index < 9; ++index) {
    if (kPips[shown][index] == 0) continue;
    const int cx = originX + step * (index % 3 + 1);
    const int cy = originY + step * (index / 3 + 1);
    dsn_fill_round(static_cast<int16_t>(cx - pip / 2), static_cast<int16_t>(cy - pip / 2), static_cast<int16_t>(pip),
                   static_cast<int16_t>(pip), DSN_COLOR_BLACK, static_cast<uint8_t>(pip / 2), 15);
  }

  // A held die is framed outside its own edge, so it grows rather than shrinks.
  if (held) {
    constexpr int kInset = 4;
    ui::frame(ui::Rect{r.x - kInset, r.y - kInset, r.w + 2 * kInset, r.h + 2 * kInset}, DSN_COLOR_BLACK, 2, 0);
  }
  // The cursor sits inside the die, clear of both the pips and the held frame.
  if (focused) {
    const int inset = side >= 44 ? 4 : 3;
    ui::frame(ui::Rect{r.x + inset, r.y + inset, r.w - 2 * inset, r.h - 2 * inset}, DSN_COLOR_BLACK, 2, 0);
  }
}

void titleLine(const char* text) {
  ui::text(ui::Rect{0, 12, ui::width(), ui::lineHeight(DSN_FONT_TITLE)}, text, DSN_FONT_TITLE, DSN_ALIGN_CENTER, 1, 0);
}

// ---- Saved record -----------------------------------------------------------

bool nextHistoryInt(const char*& p, int& out) {
  while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') ++p;
  bool negative = false;
  if (*p == '-') {
    negative = true;
    ++p;
  }
  if (*p < '0' || *p > '9') return false;
  int value = 0;
  int digits = 0;
  while (*p >= '0' && *p <= '9') {
    if (digits < 9) value = value * 10 + (*p - '0');
    ++digits;
    ++p;
  }
  out = negative ? -value : value;
  return true;
}

void loadHistory(App& a) {
  char buffer[64];
  const int read = store::load("fivedice.sav", buffer, static_cast<unsigned>(sizeof buffer - 1));
  if (read <= 0) return;
  int len = read;
  if (len > static_cast<int>(sizeof buffer - 1)) len = static_cast<int>(sizeof buffer - 1);
  buffer[len] = '\0';

  int values[5] = {};
  const char* cursor = buffer;
  for (int i = 0; i < 5; ++i) {
    if (!nextHistoryInt(cursor, values[i])) return;
  }
  if (values[0] < 0 || values[1] < 0 || values[2] < 0 || values[3] < 0 || values[4] < 0) return;
  if (values[1] > values[0] || values[4] > yz::kFaces) return;
  a.played = values[0];
  a.won = values[1];
  a.best = values[2];
  a.fiveKinds = values[3];
  a.fiveKindFace = values[4];
}

void saveHistory(const App& a) {
  ui::Str<64> line;
  line.add(a.played).add(" ").add(a.won).add(" ").add(a.best).add(" ").add(a.fiveKinds).add(" ").add(a.fiveKindFace);
  line.add("\n");
  store::save("fivedice.sav", line.c_str(), static_cast<unsigned>(line.n));
}

// ---- Rules glue and focus ---------------------------------------------------

bool focusEnabled(const App& a, const int index) {
  if (yz::over(a.game) || a.game.turn != 0) return false;
  if (index == kFocusAction) return yz::canRoll(a.game);
  if (index >= kFocusDieFirst && index < kFocusCatFirst) return yz::canHold(a.game);
  if (index >= kFocusCatFirst && index < kFocusCount) {
    const int category = index - kFocusCatFirst;
    return (yz::takeableBoxes(a.game, 0) & static_cast<uint16_t>(1u << category)) != 0;
  }
  return false;
}

void fixCursor(App& a) {
  if (focusEnabled(a, a.cursor)) return;
  int start = a.cursor;
  if (start < 0 || start >= kFocusCount) start = 0;
  for (int step = 0; step < kFocusCount; ++step) {
    const int index = (start + step) % kFocusCount;
    if (focusEnabled(a, index)) {
      a.cursor = index;
      return;
    }
  }
}

// Prev and Next walk one linear list: the roll action, the five dice, then the
// thirteen boxes. Disabled entries are skipped, and the list wraps.
bool stepFocus(App& a, const int dir) {
  int current = a.cursor;
  if (current < 0 || current >= kFocusCount) current = dir > 0 ? -1 : kFocusCount;
  for (int step = 0; step < kFocusCount; ++step) {
    const int index = ((current + dir * (step + 1)) % kFocusCount + kFocusCount) % kFocusCount;
    if (!focusEnabled(a, index)) continue;
    if (index == a.cursor) return false;
    a.cursor = index;
    return true;
  }
  return false;
}

void recordResult(App& a) {
  if (a.resultRecorded) return;
  a.resultRecorded = true;
  const yz::Card& yours = a.game.card[0];
  const yz::Card& theirs = a.game.card[1];
  const int mine = yz::total(yours);
  ++a.played;
  if (mine > yz::total(theirs)) ++a.won;
  if (mine > a.best) a.best = mine;
  if (yours.box[static_cast<int>(yz::Category::FiveKind)] == yz::kFiveKindScore) ++a.fiveKinds;
  a.fiveKinds += yours.fiveKindBonuses;
  saveHistory(a);
}

void finishGame(App& a) {
  recordResult(a);
  a.screen = yz::Screen::Result;
}

void takeDeviceTurn(App& a) {
  int guard = 0;
  while (!yz::over(a.game) && a.game.turn == 1 && guard++ < 32) {
    const yz::Card& card = a.game.card[1];
    if (yz::canRoll(a.game)) {
      if (a.game.rollsUsed > 0) a.game.held = yz::chooseHold(card, a.game.die);
      if (!yz::roll(a.game)) break;
    } else {
      const yz::Category box = yz::chooseBox(card, a.game.die);
      if (box == yz::Category::Count) break;
      if (!yz::take(a.game, box)) break;
      a.lastMover = 1;
      a.lastCategory = static_cast<int>(box);
      a.lastScore = a.game.card[1].box[static_cast<int>(box)];
    }
  }
}

bool playTake(App& a, const int category) {
  if (category < 0 || category >= yz::kCategories) return false;
  if (yz::over(a.game) || a.game.turn != 0) return false;
  const bool fiveEqual = a.game.die[0] == a.game.die[1] && a.game.die[1] == a.game.die[2] &&
                         a.game.die[2] == a.game.die[3] && a.game.die[3] == a.game.die[4];
  const uint8_t face = a.game.die[0];
  if (!yz::take(a.game, static_cast<yz::Category>(category))) return false;
  if (fiveEqual) a.fiveKindFace = face;
  a.lastMover = 0;
  a.lastCategory = category;
  a.lastScore = a.game.card[0].box[category];
  if (yz::over(a.game)) {
    finishGame(a);
    return true;
  }
  if (a.game.turn != 0) {
    takeDeviceTurn(a);
    if (yz::over(a.game)) finishGame(a);
  }
  fixCursor(a);
  return true;
}

bool confirmFocus(App& a) {
  if (!focusEnabled(a, a.cursor)) return false;
  if (a.cursor == kFocusAction) {
    if (!yz::roll(a.game)) return false;
    fixCursor(a);
    return true;
  }
  if (a.cursor >= kFocusDieFirst && a.cursor < kFocusCatFirst) {
    return yz::toggleHold(a.game, a.cursor - kFocusDieFirst);
  }
  return playTake(a, a.cursor - kFocusCatFirst);
}

bool playTap(App& a, const int x, const int y) {
  if (yz::over(a.game) || a.game.turn != 0) return false;
  if (a.actionRect.contains(x, y)) {
    if (!yz::canRoll(a.game)) return false;
    if (!yz::roll(a.game)) return false;
    fixCursor(a);
    return true;
  }
  const int reach = a.diceGap >= 10 ? 4 : 2;
  for (int i = 0; i < yz::kDice; ++i) {
    const ui::Rect r = a.dieRects[i];
    const ui::Rect hit{r.x - reach, r.y - reach, r.w + 2 * reach, r.h + 2 * reach};
    if (!hit.contains(x, y)) continue;
    if (!yz::toggleHold(a.game, i)) return false;
    fixCursor(a);
    return true;
  }
  for (int category = 0; category < yz::kCategories; ++category) {
    if (!a.rowRects[category].contains(x, y)) continue;
    return playTake(a, category);
  }
  return false;
}

void startGame(App& a) {
  uint32_t seed = 0;
  if (dsn_random_bytes(&seed, sizeof seed) <= 0 || seed == 0) seed = 0x9E3779B9u;
  yz::start(a.game, seed);
  a.resultRecorded = false;
  a.lastMover = -1;
  a.lastCategory = -1;
  a.lastScore = 0;
  a.cursor = kFocusAction;
  a.screen = yz::Screen::Card;
  fixCursor(a);
}

void menuChoose(App& a, const int row) {
  a.menuSelected = row;
  if (row == 0) {
    startGame(a);
    return;
  }
  a.howToPage = 0;
  a.screen = yz::Screen::HowTo;
}

// ---- Drawing: menu, how-to, result -----------------------------------------

void drawRowButton(const ui::Rect& r, const char* label, const bool selected) {
  if (selected) {
    dsn_fill_round(static_cast<int16_t>(r.x), static_cast<int16_t>(r.y), static_cast<int16_t>(r.w),
                   static_cast<int16_t>(r.h), DSN_COLOR_LIGHT_GRAY, 12, 15);
  }
  ui::frame(r, DSN_COLOR_BLACK, selected ? 3 : 2, 12);
  ui::text(r, label, DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
}

void drawPill(const ui::Rect& r, const char* label, const bool primary) {
  const uint8_t radius = static_cast<uint8_t>(r.h / 2);
  if (primary) {
    dsn_fill_round(static_cast<int16_t>(r.x), static_cast<int16_t>(r.y), static_cast<int16_t>(r.w),
                   static_cast<int16_t>(r.h), DSN_COLOR_BLACK, radius, 15);
    ui::text(r, label, DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, DSN_TEXT_INVERTED | DSN_TEXT_BOLD);
  } else {
    ui::frame(r, DSN_COLOR_BLACK, 2, radius);
    ui::text(r, label, DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
  }
}

int diceGapFor(const int w) { return w < 400 ? 6 : 12; }

int diceSizeFor(const int w) {
  const int m = cardMargin(w);
  const int gap = diceGapFor(w);
  int size = (w - 2 * m - (yz::kDice - 1) * gap) / yz::kDice;
  if (size > 58) size = 58;
  if (size < 24) size = 24;
  return size;
}

void drawMenu(App& a) {
  const int w = ui::width();
  const int h = ui::height();
  const int m = w < 400 ? 12 : 24;
  const int lhT = ui::lineHeight(DSN_FONT_TITLE);
  const int lhB = ui::lineHeight(DSN_FONT_BODY);
  const int lhS = ui::lineHeight(DSN_FONT_SMALL);
  dsn_clear();
  titleLine("FIVE DICE");

  ui::Str<64> record;
  record.add(a.played).add(" PLAYED   ").add(a.won).add(" WON");
  const int recordY = 12 + lhT + 4;
  ui::text(ui::Rect{m, recordY, w - 2 * m, lhS}, record.c_str(), DSN_FONT_SMALL, DSN_ALIGN_LEFT, 1, 0);
  const int ruleY = recordY + lhS + 6;
  ui::fill(ui::Rect{m, ruleY, w - 2 * m, 1}, DSN_COLOR_BLACK);

  const int rowH = lhB + 28;
  const int gap = 14;
  const int listH = kMenuRows * rowH + (kMenuRows - 1) * gap;
  int listTop = h - ui::hintBand() - 16 - listH;
  if (listTop < ruleY + 12) listTop = ruleY + 12;
  for (int i = 0; i < kMenuRows; ++i) {
    const ui::Rect r{m, listTop + i * (rowH + gap), w - 2 * m, rowH};
    a.menuRows[i] = r;
    drawRowButton(r, i == 0 ? "PLAY" : "HOW TO PLAY", i == a.menuSelected);
  }

  if (a.played == 0) emblem_above(ruleY, listTop, 0);
  if (a.played > 0) {
    int areaTop = ruleY + 8;
    const int areaBottom = listTop - 8;
    const bool hasHand = a.fiveKinds > 0 && a.fiveKindFace >= 1 && a.fiveKindFace <= yz::kFaces;
    int dieSize = diceSizeFor(w);
    if (dieSize > 44) dieSize = 44;
    const int blockH = lhS + 2 + lhT + (hasHand ? 8 + dieSize + 4 + lhS : 0);
    areaTop += emblem_row(areaTop, areaBottom - areaTop - blockH);
    int top = areaTop;
    if (areaBottom > areaTop + blockH) top = areaTop + (areaBottom - areaTop - blockH) / 2;

    ui::text(ui::Rect{m, top, w - 2 * m, lhS}, "PERSONAL BEST", DSN_FONT_SMALL, DSN_ALIGN_CENTER, 1, 0);
    const int bestY = top + lhS + 2;
    ui::Str<16> bestText;
    bestText.add(a.best);
    ui::text(ui::Rect{m, bestY, w - 2 * m, lhT}, bestText.c_str(), DSN_FONT_TITLE, DSN_ALIGN_CENTER, 1, 0);
    if (hasHand) {
      const int diceTop = bestY + lhT + 8;
      const int diceGap = diceGapFor(w);
      const int total = yz::kDice * dieSize + (yz::kDice - 1) * diceGap;
      const int left = (w - total) / 2;
      for (int i = 0; i < yz::kDice; ++i) {
        const ui::Rect r{left + i * (dieSize + diceGap), diceTop, dieSize, dieSize};
        drawDie(r, a.fiveKindFace, false, false);
      }
      ui::Str<32> caption;
      caption.add("FIVE OF A KIND: ").add(a.fiveKinds);
      ui::text(ui::Rect{m, diceTop + dieSize + 4, w - 2 * m, lhS}, caption.c_str(), DSN_FONT_SMALL, DSN_ALIGN_CENTER,
               1, 0);
    }
  }

  ui::hints("Exit\nSelect\nUp\nDown");
  dsn_refresh();
}

void drawHowToDiagram(const ui::Rect& area, const int page) {
  if (page < 3) {
    const int size = diceSizeFor(ui::width());
    const int gap = diceGapFor(ui::width());
    const int total = yz::kDice * size + (yz::kDice - 1) * gap;
    const int left = area.x + (area.w - total) / 2;
    const int top = area.y + (area.h - size) / 2;
    for (int i = 0; i < yz::kDice; ++i) {
      const ui::Rect r{left + i * (size + gap), top, size, size};
      drawDie(r, kHowToFaces[page][i], (kHowToHeld[page] & (1 << i)) != 0, false);
    }
    return;
  }
  const int lhB = ui::lineHeight(DSN_FONT_BODY);
  const int lhS = ui::lineHeight(DSN_FONT_SMALL);
  int rowH = 32;
  if (rowH > area.h / 7) rowH = area.h / 7;
  if (rowH < 14) rowH = 14;
  const uint8_t font = rowH >= lhB + 4 ? DSN_FONT_BODY : DSN_FONT_SMALL;
  const int lineH = font == DSN_FONT_BODY ? lhB : lhS;
  const int tableH = rowH * 7;
  int top = area.y + (area.h - tableH) / 2;
  if (top < area.y) top = area.y;
  for (int i = 0; i < 7; ++i) {
    const int rowY = top + i * rowH;
    if (i > 0) ui::fill(ui::Rect{area.x, rowY, area.w, 1}, DSN_COLOR_LIGHT_GRAY);
    const int textY = rowY + (rowH - lineH) / 2;
    ui::text(ui::Rect{area.x, textY, area.w / 2, lineH}, kPayNames[i], font, DSN_ALIGN_LEFT, 1, 0);
    ui::text(ui::Rect{area.x, textY, area.w, lineH}, kPayValues[i], font, DSN_ALIGN_RIGHT, 1, 0);
  }
}

void drawHowTo(App& a) {
  const int w = ui::width();
  const int h = ui::height();
  const int m = w < 400 ? 12 : 24;
  const int lhT = ui::lineHeight(DSN_FONT_TITLE);
  const int lhB = ui::lineHeight(DSN_FONT_BODY);
  const int lhS = ui::lineHeight(DSN_FONT_SMALL);
  dsn_clear();
  titleLine("HOW TO PLAY");

  const int textTop = 12 + lhT + 8;
  const int textH = lhB * 8 + 4;
  ui::text(ui::Rect{m, textTop, w - 2 * m, textH}, kHowTo[a.howToPage], DSN_FONT_BODY, DSN_ALIGN_CENTER, 8, 0);

  const int pageY = h - ui::hintBand() - 8 - lhS - 8;
  ui::Str<16> page;
  page.add(a.howToPage + 1).add(" / ").add(kHowToCount);
  ui::text(ui::Rect{0, pageY, w, lhS}, page.c_str(), DSN_FONT_SMALL, DSN_ALIGN_CENTER, 1, 0);

  const int diagramTop = textTop + textH + 8;
  int diagramBottom = pageY - 8;
  if (diagramBottom < diagramTop + 40) diagramBottom = diagramTop + 40;
  const ui::Rect diagram{m, diagramTop, w - 2 * m, diagramBottom - diagramTop};
  drawHowToDiagram(diagram, a.howToPage);

  ui::hints("Menu\nNext\nBack\nNext");
  dsn_refresh();
}

void layoutResult(App& a) {
  const int w = ui::width();
  const int h = ui::height();
  const int lhB = ui::lineHeight(DSN_FONT_BODY);
  const int pillH = lhB + 16;
  int pillW = w - 2 * cardMargin(w);
  if (pillW > 320) pillW = 320;
  if (pillW < 160) pillW = w - 16;
  const int left = (w - pillW) / 2;
  const int bottom = h - ui::hintBand() - 12;
  const int gap = 8;
  a.doneRect = ui::Rect{left, bottom - pillH, pillW, pillH};
  a.againRect = ui::Rect{left, bottom - pillH - gap - pillH, pillW, pillH};
}

void drawResult(App& a) {
  layoutResult(a);
  const int w = ui::width();
  const int m = cardMargin(w);
  const int lhT = ui::lineHeight(DSN_FONT_TITLE);
  const int lhB = ui::lineHeight(DSN_FONT_BODY);
  const int lhS = ui::lineHeight(DSN_FONT_SMALL);

  const yz::Card& yours = a.game.card[0];
  const yz::Card& theirs = a.game.card[1];
  const int yourTotal = yz::total(yours);
  const int theirTotal = yz::total(theirs);

  dsn_clear();
  titleLine("FIVE DICE");

  const char* headline = "A TIE";
  if (yourTotal > theirTotal) headline = "YOU WIN";
  if (yourTotal < theirTotal) headline = "THEY WIN";
  int y = 12 + lhT + 4;
  ui::text(ui::Rect{m, y, w - 2 * m, lhT}, headline, DSN_FONT_TITLE, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
  y += lhT + 2;
  ui::Str<24> score;
  score.add(yourTotal).add(" - ").add(theirTotal);
  ui::text(ui::Rect{m, y, w - 2 * m, lhT}, score.c_str(), DSN_FONT_TITLE, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
  y += lhT + 4;

  ui::text(ui::Rect{m, y, w - 2 * m, lhS}, "BIGGEST SWINGS", DSN_FONT_SMALL, DSN_ALIGN_LEFT, 1, 0);
  y += lhS + 4;
  const int rowH = lhB + 6;
  bool used[yz::kCategories] = {};
  for (int shown = 0; shown < 3; ++shown) {
    int bestIndex = -1;
    int bestGap = 0;
    for (int i = 0; i < yz::kCategories; ++i) {
      if (used[i]) continue;
      const int gap = static_cast<int>(yours.box[i]) - static_cast<int>(theirs.box[i]);
      const int size = gap < 0 ? -gap : gap;
      if (bestIndex < 0 || size > bestGap) {
        bestIndex = i;
        bestGap = size;
      }
    }
    if (bestIndex < 0 || bestGap == 0) break;
    if (y + rowH > a.againRect.y - 8) break;
    used[bestIndex] = true;
    const int textY = y + (rowH - lhB) / 2;
    ui::text(ui::Rect{m, textY, w / 2, lhB}, categoryName(bestIndex), DSN_FONT_BODY, DSN_ALIGN_LEFT, 1, 0);
    ui::Str<24> box;
    box.add(static_cast<int>(yours.box[bestIndex])).add(" - ").add(static_cast<int>(theirs.box[bestIndex]));
    ui::text(ui::Rect{w - m - 140, textY, 140, lhB}, box.c_str(), DSN_FONT_BODY, DSN_ALIGN_RIGHT, 1, 0);
    y += rowH;
  }

  const int yourBonus = yz::bonusEarned(yours);
  const int theirBonus = yz::bonusEarned(theirs);
  if (yourBonus != theirBonus && y + rowH <= a.againRect.y - 8) {
    ui::Str<48> bonus;
    bonus.add("TOP HALF BONUS  ").add(yourBonus).add(" - ").add(theirBonus);
    ui::text(ui::Rect{m, y + (rowH - lhB) / 2, w - 2 * m, lhB}, bonus.c_str(), DSN_FONT_BODY, DSN_ALIGN_LEFT, 1, 0);
  }

  drawPill(a.againRect, "PLAY AGAIN", true);
  drawPill(a.doneRect, "DONE", false);
  ui::hints("Menu\nAgain\n\n");
  dsn_refresh();
}

// ---- Drawing: card ----------------------------------------------------------

void layoutCard(App& a) {
  const int w = ui::width();
  const int h = ui::height();
  const int m = cardMargin(w);
  const int lhT = ui::lineHeight(DSN_FONT_TITLE);
  const int lhB = ui::lineHeight(DSN_FONT_BODY);
  const int lhS = ui::lineHeight(DSN_FONT_SMALL);

  a.margin = m;
  a.statusY = 8 + lhT + 2;
  const int gap = diceGapFor(w);
  const int size = diceSizeFor(w);
  a.diceGap = gap;
  a.dieSize = size;
  a.diceTop = a.statusY + lhB + 4;
  const int totalW = yz::kDice * size + (yz::kDice - 1) * gap;
  a.diceLeft = (w - totalW) / 2;
  a.headerH = lhS + 2;
  a.headerY = a.diceTop + size + 4;
  a.tableTop = a.headerY + a.headerH;

  const int pillH = lhB + 16;
  int pillW = w - 2 * m;
  if (pillW > 360) pillW = 360;
  const int bottom = h - ui::hintBand() - 8;
  a.actionRect = ui::Rect{(w - pillW) / 2, bottom - pillH, pillW, pillH};

  const int available = a.actionRect.y - 6 - a.tableTop;
  int rowH = available / (yz::kCategories + 2);
  if (rowH > 36) rowH = 36;
  if (rowH < 16) rowH = 16;
  a.rowH = rowH;
  a.rowFont = rowH >= lhB + 4 ? DSN_FONT_BODY : DSN_FONT_SMALL;
  a.rowLineH = ui::lineHeight(a.rowFont);
  a.boxW = w < 400 ? 46 : 56;
  const int colGap = w < 400 ? 6 : 10;
  a.themRight = w - m;
  a.youRight = a.themRight - a.boxW - colGap;
  a.boxH = rowH - 8;
  if (a.boxH < a.rowLineH + 2) a.boxH = rowH - 2;
  if (a.boxH > 28) a.boxH = 28;
  if (a.boxH < 8) a.boxH = 8;

  for (int i = 0; i < yz::kDice; ++i) {
    a.dieRects[i] = ui::Rect{a.diceLeft + i * (size + gap), a.diceTop, size, size};
  }
  for (int category = 0; category < yz::kCategories; ++category) {
    const int line = lineOfCategory(category);
    a.rowRects[category] = ui::Rect{m, a.tableTop + line * rowH, w - 2 * m, rowH};
  }
}

void statusText(const App& a, ui::Str<96>& out) {
  if (yz::over(a.game)) {
    out.add("GAME OVER.");
    return;
  }
  const yz::Card& mine = a.game.card[0];
  if (a.game.rollsUsed == 0) {
    if (a.lastMover == 1) {
      out.add("THEIR ").add(categoryName(a.lastCategory)).add(": ").add(a.lastScore).add(". YOUR TURN.");
    } else {
      out.add("YOUR TURN. ROLL THE DICE.");
    }
    return;
  }
  if (yz::jokerForcing(a.game, 0)) {
    out.add("FIVE OF A KIND! ONE BOX ONLY.");
  } else if (yz::jokerLive(mine, a.game.die)) {
    if (yz::anyLowerBoxFree(mine)) {
      out.add("FIVE OF A KIND! LOWER BOXES PAY IN FULL.");
    } else {
      out.add("FIVE OF A KIND! TAKE A TOP BOX.");
    }
  } else if (yz::stageOf(a.game) == yz::Stage::Spent) {
    out.add("TAKE A BOX.");
  } else {
    out.add("HOLD DICE, OR ROLL AGAIN.");
  }
}

void actionLabel(const App& a, ui::Str<40>& out) {
  const yz::Stage stage = yz::stageOf(a.game);
  if (stage == yz::Stage::Spent) {
    if (yz::jokerForcing(a.game, 0)) {
      out.add("FIVE OF A KIND! TAKE THE MARKED BOX");
    } else {
      out.add("TAKE A BOX");
    }
  } else if (yz::jokerForcing(a.game, 0)) {
    out.add("FIVE OF A KIND! ONE BOX ONLY");
  } else if (stage == yz::Stage::Fresh) {
    out.add("ROLL");
  } else {
    const int left = yz::kRollsPerTurn - a.game.rollsUsed;
    out.add("ROLL AGAIN (").add(left).add(" LEFT)");
  }
}

void drawCellNumber(const App& a, const int colRight, const ui::Rect& row, const int value) {
  ui::Str<16> text;
  text.add(value);
  const ui::Rect box{colRight - a.boxW, row.y + (a.rowH - a.rowLineH) / 2, a.boxW - 4, a.rowLineH};
  ui::text(box, text.c_str(), a.rowFont, DSN_ALIGN_RIGHT, 1, 0);
}

void drawCard(App& a) {
  layoutCard(a);
  fixCursor(a);

  const int w = ui::width();
  const int lhB = ui::lineHeight(DSN_FONT_BODY);
  const int lhS = ui::lineHeight(DSN_FONT_SMALL);
  const yz::Game& game = a.game;
  const yz::Card& yours = game.card[0];
  const yz::Card& theirs = game.card[1];
  const yz::Stage stage = yz::stageOf(game);

  dsn_clear();
  titleLine("FIVE DICE");

  ui::Str<96> status;
  statusText(a, status);
  ui::text(ui::Rect{a.margin, a.statusY, w - 2 * a.margin, lhB}, status.c_str(), DSN_FONT_BODY, DSN_ALIGN_CENTER, 1,
           0);

  if (stage == yz::Stage::Fresh) {
    ui::text(ui::Rect{a.margin, a.diceTop + (a.dieSize - lhB) / 2, w - 2 * a.margin, lhB}, "ROLL TO START YOUR TURN",
             DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, 0);
  } else {
    for (int i = 0; i < yz::kDice; ++i) {
      const int focus = kFocusDieFirst + i;
      drawDie(a.dieRects[i], game.die[i], (game.held & (1u << i)) != 0,
              a.cursor == focus && focusEnabled(a, focus));
    }
  }

  const int headerTextY = a.headerY + (a.headerH - lhS) / 2;
  ui::text(ui::Rect{a.youRight - 80, headerTextY, 80, lhS}, "YOU", DSN_FONT_SMALL, DSN_ALIGN_RIGHT, 1, 0);
  ui::text(ui::Rect{a.themRight - 80, headerTextY, 80, lhS}, "THEM", DSN_FONT_SMALL, DSN_ALIGN_RIGHT, 1, 0);

  const uint16_t takeable = yz::takeableBoxes(game, 0);
  const int nameW = a.youRight - a.boxW - 8 - a.margin;
  for (int category = 0; category < yz::kCategories; ++category) {
    const ui::Rect row = a.rowRects[category];
    const int textY = row.y + (a.rowH - a.rowLineH) / 2;
    ui::text(ui::Rect{a.margin, textY, nameW, a.rowLineH}, categoryName(category), a.rowFont, DSN_ALIGN_LEFT, 1, 0);

    const int boxY = row.y + (a.rowH - a.boxH) / 2;
    const ui::Rect yourBox{a.youRight - a.boxW, boxY, a.boxW, a.boxH};
    if (yours.box[category] != yz::kUnscored) {
      drawCellNumber(a, a.youRight, row, yours.box[category]);
    } else if ((takeable & static_cast<uint16_t>(1u << category)) != 0) {
      ui::frame(yourBox, DSN_COLOR_BLACK, 1, 0);
      drawCellNumber(a, a.youRight, row, yz::scoreFor(yours, game.die, static_cast<yz::Category>(category)));
    } else {
      ui::frame(yourBox, DSN_COLOR_BLACK, 1, 0);
    }

    const ui::Rect theirBox{a.themRight - a.boxW, boxY, a.boxW, a.boxH};
    if (theirs.box[category] != yz::kUnscored) {
      drawCellNumber(a, a.themRight, row, theirs.box[category]);
    } else {
      ui::frame(theirBox, DSN_COLOR_BLACK, 1, 0);
    }
  }

  if (yours.fiveKindBonuses > 0 || theirs.fiveKindBonuses > 0) {
    const int line = lineOfCategory(static_cast<int>(yz::Category::FiveKind));
    const int textY = a.tableTop + line * a.rowH + (a.rowH - lhS) / 2;
    ui::Str<16> extra;
    extra.add("+").add((yours.fiveKindBonuses + theirs.fiveKindBonuses) * yz::kFiveKindBonus);
    ui::text(ui::Rect{a.margin + 150, textY, 100, lhS}, extra.c_str(), DSN_FONT_SMALL, DSN_ALIGN_LEFT, 1, 0);
  }

  const int bonusY = a.tableTop + yz::kUpperEnd * a.rowH;
  ui::fill(ui::Rect{a.margin, bonusY, w - 2 * a.margin, 1}, DSN_COLOR_BLACK);
  const int bonusTextY = bonusY + (a.rowH - lhS) / 2;
  ui::text(ui::Rect{a.margin, bonusTextY, 160, lhS}, "BONUS NEEDS", DSN_FONT_SMALL, DSN_ALIGN_LEFT, 1, 0);
  for (int column = 0; column < 2; ++column) {
    const yz::Card& card = column == 0 ? yours : theirs;
    const int colRight = column == 0 ? a.youRight : a.themRight;
    ui::Str<16> cell;
    if (yz::bonusEarned(card) > 0) {
      cell.add("+").add(yz::kUpperBonus);
    } else if (yz::upperBonusStillPossible(card)) {
      cell.add(yz::upperShortfall(card));
    } else {
      cell.add("-");
    }
    ui::text(ui::Rect{colRight - 90, bonusTextY, 90, lhS}, cell.c_str(), DSN_FONT_SMALL, DSN_ALIGN_RIGHT, 1, 0);
  }

  const int totalLine = yz::kCategories + 1;
  const int totalY = a.tableTop + totalLine * a.rowH;
  ui::fill(ui::Rect{a.margin, totalY, w - 2 * a.margin, 2}, DSN_COLOR_BLACK);
  const int totalTextY = totalY + (a.rowH - a.rowLineH) / 2;
  ui::text(ui::Rect{a.margin, totalTextY, nameW, a.rowLineH}, "TOTAL", a.rowFont, DSN_ALIGN_LEFT, 1,
           DSN_TEXT_BOLD);
  ui::Str<16> yourTotalText;
  yourTotalText.add(yz::total(yours));
  ui::Str<16> theirTotalText;
  theirTotalText.add(yz::total(theirs));
  ui::text(ui::Rect{a.youRight - a.boxW, totalTextY, a.boxW - 4, a.rowLineH}, yourTotalText.c_str(), a.rowFont,
           DSN_ALIGN_RIGHT, 1, DSN_TEXT_BOLD);
  ui::text(ui::Rect{a.themRight - a.boxW, totalTextY, a.boxW - 4, a.rowLineH}, theirTotalText.c_str(), a.rowFont,
           DSN_ALIGN_RIGHT, 1, DSN_TEXT_BOLD);

  if (a.cursor >= kFocusCatFirst && a.cursor < kFocusCount && focusEnabled(a, a.cursor)) {
    const ui::Rect row = a.rowRects[a.cursor - kFocusCatFirst];
    ui::frame(ui::Rect{row.x - 2, row.y + 1, row.w + 4, row.h - 2}, DSN_COLOR_BLACK, 2, 0);
  }

  const bool actionActive = focusEnabled(a, kFocusAction);
  ui::Str<40> action;
  actionLabel(a, action);
  if (actionActive) {
    dsn_fill_round(static_cast<int16_t>(a.actionRect.x), static_cast<int16_t>(a.actionRect.y),
                   static_cast<int16_t>(a.actionRect.w), static_cast<int16_t>(a.actionRect.h), DSN_COLOR_BLACK,
                   static_cast<uint8_t>(a.actionRect.h / 2), 15);
    ui::text(a.actionRect, action.c_str(), DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, DSN_TEXT_INVERTED | DSN_TEXT_BOLD);
  } else {
    dsn_fill_round(static_cast<int16_t>(a.actionRect.x), static_cast<int16_t>(a.actionRect.y),
                   static_cast<int16_t>(a.actionRect.w), static_cast<int16_t>(a.actionRect.h),
                   DSN_COLOR_LIGHT_GRAY, static_cast<uint8_t>(a.actionRect.h / 2), 15);
    ui::frame(a.actionRect, DSN_COLOR_BLACK, 1, static_cast<uint8_t>(a.actionRect.h / 2));
    ui::text(a.actionRect, action.c_str(), DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, 0);
  }
  if (a.cursor == kFocusAction && actionActive) {
    const ui::Rect ring{a.actionRect.x - 3, a.actionRect.y - 3, a.actionRect.w + 6, a.actionRect.h + 6};
    ui::frame(ring, DSN_COLOR_BLACK, 2, static_cast<uint8_t>(a.actionRect.h / 2 + 3));
  }

  ui::hints("Menu\nSelect\nPrev\nNext");
  dsn_refresh();
}

}  // namespace

int main() {
  App app{};
  app.screen = yz::Screen::Menu;
  app.menuSelected = 0;
  app.howToPage = 0;
  app.cursor = kFocusAction;
  app.lastMover = -1;
  app.lastCategory = -1;
  loadHistory(app);

  bool redraw = true;
  for (;;) {
    if (redraw) {
      switch (app.screen) {
        case yz::Screen::Menu:
          drawMenu(app);
          break;
        case yz::Screen::HowTo:
          drawHowTo(app);
          break;
        case yz::Screen::Card:
          drawCard(app);
          break;
        case yz::Screen::Result:
          drawResult(app);
          break;
      }
    }

    redraw = true;
    const uint32_t ev = dsn_wait_event();
    const uint32_t type = DSN_EV_TYPE(ev);
    const int x = static_cast<int>(DSN_EV_X(ev));
    const int y = static_cast<int>(DSN_EV_Y(ev));

    switch (app.screen) {
      case yz::Screen::Menu: {
        if (type == DSN_EV_BACK) return 0;
        if (type == DSN_EV_PREV) {
          app.menuSelected = (app.menuSelected + kMenuRows - 1) % kMenuRows;
        } else if (type == DSN_EV_NEXT) {
          app.menuSelected = (app.menuSelected + 1) % kMenuRows;
        } else if (type == DSN_EV_CONFIRM) {
          menuChoose(app, app.menuSelected);
        } else if (type == DSN_EV_TAP) {
          redraw = false;
          for (int i = 0; i < kMenuRows; ++i) {
            if (app.menuRows[i].contains(x, y)) {
              menuChoose(app, i);
              redraw = true;
              break;
            }
          }
        } else {
          redraw = false;
        }
        break;
      }
      case yz::Screen::HowTo: {
        if (type == DSN_EV_BACK) {
          app.screen = yz::back(app.screen);
        } else if (type == DSN_EV_PREV) {
          if (app.howToPage > 0) {
            --app.howToPage;
          } else {
            redraw = false;
          }
        } else if (type == DSN_EV_CONFIRM || type == DSN_EV_NEXT || type == DSN_EV_TAP) {
          if (++app.howToPage >= kHowToCount) app.screen = yz::Screen::Menu;
        } else {
          redraw = false;
        }
        break;
      }
      case yz::Screen::Card: {
        if (type == DSN_EV_BACK) {
          app.screen = yz::back(app.screen);
        } else if (type == DSN_EV_TAP) {
          redraw = playTap(app, x, y);
        } else if (type == DSN_EV_CONFIRM) {
          redraw = confirmFocus(app);
        } else if (type == DSN_EV_PREV) {
          redraw = stepFocus(app, -1);
        } else if (type == DSN_EV_NEXT) {
          redraw = stepFocus(app, 1);
        } else {
          redraw = false;
        }
        break;
      }
      case yz::Screen::Result: {
        if (type == DSN_EV_BACK) {
          app.screen = yz::back(app.screen);
        } else if (type == DSN_EV_CONFIRM) {
          startGame(app);
        } else if (type == DSN_EV_TAP) {
          if (app.againRect.contains(x, y)) {
            startGame(app);
          } else if (app.doneRect.contains(x, y)) {
            app.screen = yz::Screen::Menu;
          } else {
            redraw = false;
          }
        } else {
          redraw = false;
        }
        break;
      }
    }
  }
}
