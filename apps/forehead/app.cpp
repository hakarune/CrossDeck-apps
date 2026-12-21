// Forehead for CrossDeck. The rules, deck and word lists are CrossRetro's
// ForeheadCore and ForeheadWords, unchanged; this file draws the screens and
// reads taps and buttons. GPL-3.0-or-later.
#include "deckpp.h"
#include "logic.h"

namespace fh = forehead;

namespace {

enum class Screen : uint8_t { Menu, Picker, HowTo, Ready, Play, Result };

constexpr int kBandH = 76;
constexpr int kPickerPerPage = 9;
constexpr int kHowToPages = 3;
constexpr int kResultRows = 8;

const char* const kHowToTitles[kHowToPages] = {"THE GAME", "THE CONTROLS", "THE SCOREBOARD"};
const char* const kHowToBodies[kHowToPages] = {
    "ONE PLAYER HOLDS THE DEVICE FLAT AGAINST THEIR FOREHEAD, SCREEN FACING OUT. THEY CANNOT SEE IT. "
    "EVERYBODY ELSE CAN, AND SHOUTS CLUES UNTIL THEY GET IT. ONE POINT FOR EVERY WORD.",
    "TAP THE TOP BAND TO PASS OR THE BOTTOM BAND WHEN YOU GET IT. WITH THE BUTTONS: SELECT OR NEXT IS GOT IT, "
    "AND PREV IS PASS. BACK LEAVES THE ROUND.",
    "GIVING UP COSTS NOTHING BUT THE SECONDS IT TOOK. THE WORD IN YOUR HAND WHEN THE CLOCK RUNS OUT IS NEITHER, "
    "AND THE RESULTS SAY SO. FILLED DISC: GOT IT. HOLLOW RING: PASSED. BAR: TIME RAN OUT.",
};

constexpr uint8_t kSaveVersion = 1;

struct SaveState {
  uint8_t version;
  uint8_t category;
  uint8_t roundSeconds10;
  uint8_t recentCount;
  uint16_t rounds;
  uint16_t words;
  uint8_t best;
  uint8_t bestIn[fh::kCategoryCount];
  uint8_t recent[fh::Record::kRecentCount];
  uint32_t played;
  uint8_t deck[fh::Deck::kMaskBytes];
};

fh::Deck deck;
fh::Record record;
fh::Round round;
Screen screen = Screen::Menu;
int category = 0;
int roundSeconds = fh::kDefaultRoundSeconds;
int menuSelected = 0;
int pickerSelected = 0;
int pickerPageShown = 0;
int pickerRowCount = 0;
int howToPage = 0;
int resultPage = 0;
uint32_t rngState = 0x9E3779B9u;
int32_t startSec = 0;
uint32_t elapsedFallbackMs = 0;
int lastBar = -1;

ui::Rect playCard;
ui::Rect menuRows[3];
ui::Rect pickerRows[kPickerPerPage];
ui::Rect pickerPips;
ui::Rect resultAgain;
ui::Rect resultDone;
ui::Rect resultPips;
ui::Rect passBand;
ui::Rect gotBand;

int top() { return 12 + ui::lineHeight(DSN_FONT_TITLE) + 8; }
int bottom() { return ui::height() - ui::hintBand() - 8; }
int playBottom() { return ui::height() - ui::hintBand(); }

void title(const char* text) {
  ui::text(ui::Rect{0, 12, ui::width(), ui::lineHeight(DSN_FONT_TITLE)}, text, DSN_FONT_TITLE);
}

void roundFill(const ui::Rect& r, const uint8_t color, const uint8_t radius) {
  dsn_fill_round(static_cast<int16_t>(r.x), static_cast<int16_t>(r.y), static_cast<int16_t>(r.w),
                 static_cast<int16_t>(r.h), color, radius, 15);
}

// ---- Saves -------------------------------------------------------------------

void saveState() {
  SaveState st{};
  st.version = kSaveVersion;
  st.category = static_cast<uint8_t>(category);
  st.roundSeconds10 = static_cast<uint8_t>(roundSeconds / 10);
  st.recentCount = record.recentCount;
  st.rounds = record.rounds;
  st.words = record.words;
  st.best = record.best;
  for (int i = 0; i < fh::kCategoryCount; ++i) st.bestIn[i] = record.bestIn[i];
  for (int i = 0; i < fh::Record::kRecentCount; ++i) st.recent[i] = record.recent[i];
  st.played = record.played;
  const uint8_t* mask = deck.mask();
  for (int i = 0; i < fh::Deck::kMaskBytes; ++i) st.deck[i] = mask[i];
  store::save("save.bin", &st, sizeof st);
}

void loadAll() {
  deck.reset();
  record = fh::Record{};
  category = 0;
  roundSeconds = fh::kDefaultRoundSeconds;
  SaveState st{};
  if (store::load("save.bin", &st, sizeof st) != static_cast<int>(sizeof st) || st.version != kSaveVersion) return;

  category = st.category < fh::kCategoryCount ? st.category : 0;
  roundSeconds = fh::kDefaultRoundSeconds;
  for (int i = 0; i < fh::kRoundLengthCount; ++i) {
    if (fh::kRoundLengths[i] == st.roundSeconds10 * 10) roundSeconds = fh::kRoundLengths[i];
  }
  record.rounds = st.rounds;
  record.words = st.words;
  record.best = st.best;
  record.recentCount = st.recentCount > fh::Record::kRecentCount ? fh::Record::kRecentCount : st.recentCount;
  for (int i = 0; i < fh::kCategoryCount; ++i) record.bestIn[i] = st.bestIn[i];
  for (int i = 0; i < fh::Record::kRecentCount; ++i) record.recent[i] = st.recent[i];
  record.played = st.played & ((1u << fh::kCategoryCount) - 1u);
  deck.setMask(st.deck);
}

// ---- The clock ---------------------------------------------------------------

int secondsLeft() {
  int left;
  if (startSec > 0) {
    const int32_t now = dsn_time();
    const int32_t elapsed = now >= startSec ? now - startSec : 0;
    left = roundSeconds - static_cast<int>(elapsed);
  } else {
    left = roundSeconds - static_cast<int>(elapsedFallbackMs / 1000u);
  }
  if (left < 0) left = 0;
  if (left > roundSeconds) left = roundSeconds;
  return left;
}

// ---- The round ---------------------------------------------------------------

void endRound() {
  round.expire();
  record.push(round.category(), round.score());
  saveState();
  resultPage = 0;
  screen = Screen::Result;
}

void startRound() {
  fh::Rng rng(rngState);
  round.begin(category, roundSeconds, deck, rng);
  rngState = rng.state();
  startSec = dsn_time();
  if (startSec < 0) startSec = 0;
  elapsedFallbackMs = 0;
  resultPage = 0;
  lastBar = -1;
  screen = Screen::Play;
}

void answerRound(const bool got) {
  fh::Rng rng(rngState);
  if (got) {
    round.got(deck, rng);
  } else {
    round.missed(deck, rng);
  }
  rngState = rng.state();
  if (!round.live()) endRound();
}

// ---- Drawing -----------------------------------------------------------------

int resultPages(const int cards) {
  const int pages = (cards + kResultRows - 1) / kResultRows;
  return pages < 1 ? 1 : pages;
}

int pageAfter(const int page, const int step, const int pages) {
  if (pages <= 0) return 0;
  return ((page + step) % pages + pages) % pages;
}

uint8_t wordFont(const char* word, const int boxW) {
  const uint32_t n = ui::len(word);
  if (n == 0) return DSN_FONT_BODY;
  const uint8_t fonts[3] = {DSN_FONT_TITLE, DSN_FONT_BODY, DSN_FONT_SMALL};
  for (int i = 0; i < 3; ++i) {
    const uint32_t m = dsn_measure_text(word, n, fonts[i], 0);
    const int w = static_cast<int>(m >> 16);
    if (w > 0 && w <= boxW) return fonts[i];
  }
  return DSN_FONT_SMALL;
}

void drawKeyBands() {
  const int w = ui::width();
  const int h = playBottom();
  passBand = ui::Rect{0, 0, w, kBandH};
  gotBand = ui::Rect{0, h - kBandH, w, kBandH};
  ui::fill(passBand, DSN_COLOR_BLACK);
  ui::fill(gotBand, DSN_COLOR_BLACK);
  ui::text(passBand, "PASS", DSN_FONT_TITLE, DSN_ALIGN_CENTER, 1, DSN_TEXT_INVERTED);
  ui::text(gotBand, "GOT IT", DSN_FONT_TITLE, DSN_ALIGN_CENTER, 1, DSN_TEXT_INVERTED);
}

void drawMenu() {
  dsn_clear();
  title("FOREHEAD");
  const int w = ui::width();
  const int m = 24;
  const int lhTitle = ui::lineHeight(DSN_FONT_TITLE);
  const int lhSmall = ui::lineHeight(DSN_FONT_SMALL);
  const int cardH = 150;
  const int chartH = 120;
  const int rowH = 56;
  const int rowGap = 12;
  const int totalH = lhSmall + 4;
  const int rowsH = 3 * rowH + 2 * rowGap;
  const int blockH = cardH + 12 + chartH + 8 + totalH + 18 + rowsH;
  int yStart = top() + (bottom() - top() - blockH) / 2;
  if (yStart < top()) yStart = top();

  const fh::CategoryInfo& info = fh::kCategories[category];
  playCard = ui::Rect{m, yStart, w - 2 * m, cardH};
  if (menuSelected == 0) roundFill(playCard, DSN_COLOR_LIGHT_GRAY, 12);
  ui::frame(playCard, DSN_COLOR_BLACK, menuSelected == 0 ? 3 : 2, 12);

  const int textW = playCard.w - 84;
  ui::text(ui::Rect{playCard.x + 14, playCard.y + 10, textW, lhTitle + 4}, info.title, DSN_FONT_TITLE,
           DSN_ALIGN_LEFT, 1, DSN_TEXT_BOLD);
  ui::text(ui::Rect{playCard.x + 14, playCard.y + 10 + lhTitle + 8, textW, lhSmall + 4}, info.hint,
           DSN_FONT_SMALL, DSN_ALIGN_LEFT, 1, 0);
  ui::Str<32> state;
  if (record.everPlayed(category)) {
    state.add("BEST ").add(record.bestIn[category]);
  } else {
    state.add("NEW");
  }
  ui::text(ui::Rect{playCard.x + 14, playCard.y + cardH - lhSmall - 14, textW, lhSmall + 4}, state.c_str(),
           DSN_FONT_SMALL, DSN_ALIGN_LEFT, 1, 0);

  const int markW = 36;
  const int markX = playCard.x + playCard.w - 22 - markW;
  const int markY = playCard.y + playCard.h / 2;
  dsn_triangle(static_cast<int16_t>(markX), static_cast<int16_t>(markY - 18), static_cast<int16_t>(markX),
               static_cast<int16_t>(markY + 18), static_cast<int16_t>(markX + markW), static_cast<int16_t>(markY),
               DSN_COLOR_BLACK);

  const int chartY = playCard.y + cardH + 12;
  const ui::Rect chart{m, chartY, w - 2 * m, chartH};
  ui::frame(chart, DSN_COLOR_BLACK, 2, 12);
  if (record.recentCount > 0) {
    const int inset = 14;
    const int plotW = chart.w - inset * 2;
    const int plotH = chart.h - inset * 2 - 6;
    const int step = plotW / fh::Record::kRecentCount;
    const int slack = plotW - step * fh::Record::kRecentCount;
    const int left = chart.x + inset + slack / 2;
    const int base = chart.y + inset + plotH;
    ui::fill(ui::Rect{left, base, step * fh::Record::kRecentCount, 1}, DSN_COLOR_BLACK);
    const int peak = record.recentPeak();
    for (int i = 0; i < fh::Record::kRecentCount; ++i) {
      const int score = record.recentAt(i);
      if (score < 0) continue;
      const int barH = score <= 0 ? 4 : 4 + score * (plotH - 4) / peak;
      const ui::Rect bar{left + i * step + 2, base - barH, step - 4, barH};
      ui::fill(bar, i == fh::Record::kRecentCount - 1 ? DSN_COLOR_BLACK : DSN_COLOR_WHITE);
      ui::frame(bar, DSN_COLOR_BLACK, 1, 0);
    }
  } else {
    ui::text(chart, "YOUR SCORES SHOW UP HERE", DSN_FONT_SMALL, DSN_ALIGN_CENTER, 1, 0);
  }

  const int totalY = chartY + chartH + 8;
  ui::Str<96> total;
  if (record.rounds > 0) {
    total.add("TOTAL  ").add(record.rounds).add(record.rounds == 1 ? " ROUND  " : " ROUNDS  ").add(record.words)
        .add(record.words == 1 ? " WORD" : " WORDS");
  } else {
    total.add("NO ROUNDS PLAYED YET");
  }
  ui::text(ui::Rect{m, totalY, w - 2 * m, totalH}, total.c_str(), DSN_FONT_SMALL, DSN_ALIGN_LEFT, 1, 0);

  int y = totalY + totalH + 18;
  for (int i = 0; i < 3; ++i) {
    const ui::Rect r{m, y, w - 2 * m, rowH};
    menuRows[i] = r;
    const bool sel = menuSelected == i + 1;
    if (sel) roundFill(r, DSN_COLOR_LIGHT_GRAY, 12);
    ui::frame(r, DSN_COLOR_BLACK, sel ? 3 : 2, 12);
    ui::Str<64> label;
    if (i == 0) {
      label.add("CATEGORY: ").add(info.title);
    } else if (i == 1) {
      label.add("ROUND: ").add(roundSeconds).add(" SECONDS");
    } else {
      label.add("HOW TO PLAY");
    }
    ui::text(r, label.c_str(), DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
    y += rowH + rowGap;
  }
  ui::hints("Exit\nSelect\nUp\nDown");
  dsn_refresh();
}

void drawPicker() {
  dsn_clear();
  title("CATEGORY");
  const int w = ui::width();
  const int m = 24;
  if (pickerSelected < 0) pickerSelected = 0;
  if (pickerSelected >= fh::kCategoryCount) pickerSelected = fh::kCategoryCount - 1;
  const int pages = (fh::kCategoryCount + kPickerPerPage - 1) / kPickerPerPage;
  const int page = pickerSelected / kPickerPerPage;
  pickerPageShown = page;
  const int first = page * kPickerPerPage;
  int count = fh::kCategoryCount - first;
  if (count > kPickerPerPage) count = kPickerPerPage;
  pickerRowCount = count;

  const int pipsH = 32;
  const int pipsY = bottom() - pipsH;
  pickerPips = ui::Rect{m, pipsY, w - 2 * m, pipsH};
  const int listTop = top() + 4;
  const int listBottom = pipsY - 8;
  const int rowGap = 8;
  int rowH = (listBottom - listTop - rowGap * (kPickerPerPage - 1)) / kPickerPerPage;
  if (rowH > 58) rowH = 58;
  const int blockH = kPickerPerPage * rowH + (kPickerPerPage - 1) * rowGap;
  int y = listTop + (listBottom - listTop - blockH) / 2;
  if (y < listTop) y = listTop;

  for (int i = 0; i < count; ++i) {
    const int index = first + i;
    const ui::Rect r{m, y + i * (rowH + rowGap), w - 2 * m, rowH};
    pickerRows[i] = r;
    const bool sel = index == pickerSelected;
    if (sel) roundFill(r, DSN_COLOR_LIGHT_GRAY, 10);
    ui::frame(r, DSN_COLOR_BLACK, sel ? 3 : 2, 10);
    ui::text(ui::Rect{r.x + 12, r.y, r.w - 124, r.h}, fh::kCategories[index].title, DSN_FONT_BODY,
             DSN_ALIGN_LEFT, 1, DSN_TEXT_BOLD);
    ui::Str<24> value;
    if (record.everPlayed(index)) {
      value.add("BEST ").add(record.bestIn[index]);
    } else {
      value.add("NEW");
    }
    ui::text(ui::Rect{r.x + r.w - 108, r.y, 96, r.h}, value.c_str(), DSN_FONT_SMALL, DSN_ALIGN_RIGHT, 1, 0);
  }

  const int step = 28;
  const int left = w / 2 - (pages * step) / 2;
  const int cy = pickerPips.y + pickerPips.h / 2;
  for (int p = 0; p < pages; ++p) {
    const int cx = left + p * step + step / 2;
    if (p == page) {
      dsn_fill_round(static_cast<int16_t>(cx - 5), static_cast<int16_t>(cy - 5), 10, 10, DSN_COLOR_BLACK, 5, 15);
    } else {
      ui::frame(ui::Rect{cx - 5, cy - 5, 10, 10}, DSN_COLOR_BLACK, 2, 5);
    }
  }
  ui::hints("Menu\nSelect\nPrev\nNext");
  dsn_refresh();
}

void drawHowTo() {
  dsn_clear();
  title("HOW TO PLAY");
  const int w = ui::width();
  const int m = 24;
  const int lhTitle = ui::lineHeight(DSN_FONT_TITLE);
  const int lhBody = ui::lineHeight(DSN_FONT_BODY);
  const int lhSmall = ui::lineHeight(DSN_FONT_SMALL);
  if (howToPage < 0) howToPage = 0;
  if (howToPage >= kHowToPages) howToPage = kHowToPages - 1;

  ui::Str<16> counter;
  counter.add(howToPage + 1).add("/").add(kHowToPages);
  ui::text(ui::Rect{w - 100, 16, 76, lhSmall + 4}, counter.c_str(), DSN_FONT_SMALL, DSN_ALIGN_RIGHT, 1, 0);

  int y = top() + 6;
  ui::text(ui::Rect{m, y, w - 2 * m, lhTitle + 4}, kHowToTitles[howToPage], DSN_FONT_TITLE, DSN_ALIGN_LEFT, 1,
           DSN_TEXT_BOLD);
  y += lhTitle + 14;
  ui::text(ui::Rect{m, y, w - 2 * m, lhBody * 8}, kHowToBodies[howToPage], DSN_FONT_BODY, DSN_ALIGN_LEFT, 8, 0);
  y += lhBody * 8 + 18;

  const int pipsY = bottom() - 30;
  const int pipsH = 24;
  const int figTop = y;
  const int figBottom = pipsY - 12;
  const int figW = w - 2 * m;
  if (figBottom > figTop + 40) {
    const int figH = figBottom - figTop;
    if (howToPage == 2) {
      const int rowH = figH / 3;
      const int cx = w / 2 - 90;
      const char* const labels[3] = {"YOU GOT IT", "YOU PASSED", "TIME RAN OUT"};
      for (int i = 0; i < 3; ++i) {
        const int cy = figTop + i * rowH + rowH / 2;
        if (i == 0) {
          dsn_fill_round(static_cast<int16_t>(cx - 9), static_cast<int16_t>(cy - 9), 18, 18, DSN_COLOR_BLACK, 9, 15);
        } else if (i == 1) {
          ui::frame(ui::Rect{cx - 9, cy - 9, 18, 18}, DSN_COLOR_BLACK, 2, 9);
        } else {
          ui::fill(ui::Rect{cx - 12, cy - 3, 24, 6}, DSN_COLOR_BLACK);
        }
        ui::text(ui::Rect{cx + 24, figTop + i * rowH, 280, rowH}, labels[i], DSN_FONT_BODY, DSN_ALIGN_LEFT, 1, 0);
      }
    } else {
      int devH = figH;
      if (devH > 360) devH = 360;
      int devW = devH * 3 / 4;
      if (devW > figW - 20) {
        devW = figW - 20;
        devH = devW * 4 / 3;
      }
      const ui::Rect dev{(w - devW) / 2, figTop + (figH - devH) / 2, devW, devH};
      ui::frame(dev, DSN_COLOR_BLACK, 3, 8);
      const int inset = 5;
      const int band = devH / 7;
      const ui::Rect topB{dev.x + inset, dev.y + inset, dev.w - inset * 2, band};
      const ui::Rect botB{dev.x + inset, dev.y + dev.h - inset - band, dev.w - inset * 2, band};
      ui::fill(topB, DSN_COLOR_BLACK);
      ui::fill(botB, DSN_COLOR_BLACK);
      if (howToPage == 1) {
        ui::text(topB, "PASS", DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, DSN_TEXT_INVERTED);
        ui::text(botB, "GOT IT", DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, DSN_TEXT_INVERTED);
      }
      ui::text(ui::Rect{dev.x + inset, dev.y + dev.h / 2 - lhTitle, dev.w - inset * 2, lhTitle + 4}, "PENGUIN",
               DSN_FONT_TITLE, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
    }
  }

  const int step = 24;
  const int left = w / 2 - (kHowToPages * step) / 2;
  const int cy = pipsY + pipsH / 2;
  for (int p = 0; p < kHowToPages; ++p) {
    const int cx = left + p * step + step / 2;
    if (p == howToPage) {
      dsn_fill_round(static_cast<int16_t>(cx - 4), static_cast<int16_t>(cy - 4), 8, 8, DSN_COLOR_BLACK, 4, 15);
    } else {
      ui::frame(ui::Rect{cx - 4, cy - 4, 8, 8}, DSN_COLOR_BLACK, 2, 4);
    }
  }
  ui::hints("Menu\nNext\nPrev\nNext");
  dsn_refresh();
}

void drawReady() {
  dsn_clear();
  drawKeyBands();
  const int w = ui::width();
  const int lhTitle = ui::lineHeight(DSN_FONT_TITLE);
  const int lhBody = ui::lineHeight(DSN_FONT_BODY);
  const int midTop = kBandH;
  const int midBottom = playBottom() - kBandH;
  const int midH = midBottom - midTop;
  const fh::CategoryInfo& info = fh::kCategories[category];

  int y = midTop + 40;
  ui::text(ui::Rect{24, y, w - 48, lhTitle + 4}, info.title, DSN_FONT_TITLE, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
  y += lhTitle + 14;
  ui::text(ui::Rect{24, y, w - 48, lhBody * 2}, info.hint, DSN_FONT_BODY, DSN_ALIGN_CENTER, 2, 0);

  int footer = midBottom - lhBody * 2 - 40;
  if (footer < y + lhBody * 2 + 20) footer = y + lhBody * 2 + 20;
  ui::text(ui::Rect{24, footer, w - 48, lhBody + 4}, "HOLD IT ON YOUR FOREHEAD", DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, 0);
  ui::text(ui::Rect{24, footer + lhBody + 8, w - 48, lhBody + 4}, "PRESS SELECT OR TAP TO START", DSN_FONT_BODY,
           DSN_ALIGN_CENTER, 1, 0);

  ui::Str<24> length;
  length.add(roundSeconds).add(" SECONDS");
  ui::text(ui::Rect{24, midTop + midH / 2 - lhBody / 2, w - 48, lhBody + 4}, length.c_str(), DSN_FONT_BODY,
           DSN_ALIGN_CENTER, 1, 0);
  ui::hints("Menu\nStart\n\n");
  dsn_refresh();
}

void drawPlay() {
  dsn_clear();
  drawKeyBands();
  const int w = ui::width();
  const int lhBody = ui::lineHeight(DSN_FONT_BODY);
  const int midTop = kBandH;
  const int midBottom = playBottom() - kBandH;

  const int barLeft = 24;
  const int barW = w - 48;
  const int segGap = 4;
  const int segW = (barW - segGap * (fh::kBarSegments - 1)) / fh::kBarSegments;
  const int barY = midTop + 16;
  const int segments = fh::barSegments(secondsLeft(), roundSeconds);
  lastBar = segments;
  for (int i = 0; i < fh::kBarSegments; ++i) {
    const ui::Rect cell{barLeft + i * (segW + segGap), barY, segW, 14};
    if (i < segments) {
      ui::fill(cell, DSN_COLOR_BLACK);
    } else {
      ui::frame(cell, DSN_COLOR_BLACK, 1, 0);
    }
  }

  const int infoY = barY + 14 + 12;
  ui::text(ui::Rect{barLeft, infoY, barW / 2, lhBody + 4}, fh::kCategories[round.category()].title, DSN_FONT_SMALL,
           DSN_ALIGN_LEFT, 1, 0);
  ui::Str<24> score;
  score.add("GOT ").add(round.score());
  ui::text(ui::Rect{barLeft + barW / 2, infoY, barW / 2, lhBody + 4}, score.c_str(), DSN_FONT_BODY,
           DSN_ALIGN_RIGHT, 1, DSN_TEXT_BOLD);

  const int wordTop = infoY + lhBody + 4 + 10;
  const int wordH = midBottom - wordTop - 10;
  const ui::Rect wordBox{24, wordTop, w - 48, wordH};
  const char* word = round.cardText();
  ui::text(wordBox, word, wordFont(word, wordBox.w), DSN_ALIGN_CENTER, 1, 0);
  ui::hints("Menu\nGot it\nPass\nGot it");
  dsn_refresh();
}

void drawResult() {
  dsn_clear();
  title(fh::kCategories[round.category()].title);
  const int w = ui::width();
  const int m = 24;
  const int lhTitle = ui::lineHeight(DSN_FONT_TITLE);
  const int lhSmall = ui::lineHeight(DSN_FONT_SMALL);
  const int cards = round.cards();
  const int pages = resultPages(cards);
  if (resultPage < 0) resultPage = 0;
  if (resultPage >= pages) resultPage = pages - 1;

  int y = top();
  ui::Str<32> scoreLine;
  scoreLine.add(round.score()).add(round.score() == 1 ? " WORD" : " WORDS");
  ui::text(ui::Rect{m, y, w - 2 * m, lhTitle + 4}, scoreLine.c_str(), DSN_FONT_TITLE, DSN_ALIGN_CENTER, 1,
           DSN_TEXT_BOLD);
  y += lhTitle + 8;
  ui::Str<32> outOf;
  outOf.add("OUT OF ").add(cards);
  ui::text(ui::Rect{m, y, w - 2 * m, lhSmall + 4}, outOf.c_str(), DSN_FONT_SMALL, DSN_ALIGN_CENTER, 1, 0);
  y += lhSmall + 10;
  ui::fill(ui::Rect{m, y, w - 2 * m, 2}, DSN_COLOR_BLACK);
  y += 12;

  const int btnH = 52;
  const int btnGap = 12;
  const int btnY = bottom() - btnH;
  const int halfW = (w - 2 * m - btnGap) / 2;
  resultAgain = ui::Rect{m, btnY, halfW, btnH};
  resultDone = ui::Rect{m + halfW + btnGap, btnY, w - 2 * m - btnGap - halfW, btnH};
  const int pipsH = 26;
  const int pipsY = btnY - pipsH - 6;
  resultPips = ui::Rect{m, pipsY, w - 2 * m, pipsH};

  const int listTop = y;
  const int listBottom = pipsY - 6;
  const int first = resultPage * kResultRows;
  int onPage = cards - first;
  if (onPage > kResultRows) onPage = kResultRows;
  if (onPage < 0) onPage = 0;
  const int rowH = (listBottom - listTop) / kResultRows;
  const int blockH = onPage * rowH;
  const int rowStart = listTop + (listBottom - listTop - blockH) / 2;
  for (int slot = 0; slot < onPage; ++slot) {
    const int index = first + slot;
    const int rowY = rowStart + slot * rowH;
    const int cy = rowY + rowH / 2;
    const int cx = m + 16;
    const fh::Mark mark = round.markAt(index);
    if (mark == fh::Mark::Got) {
      roundFill(ui::Rect{cx - 8, cy - 8, 16, 16}, DSN_COLOR_BLACK, 8);
    } else if (mark == fh::Mark::Missed) {
      ui::frame(ui::Rect{cx - 8, cy - 8, 16, 16}, DSN_COLOR_BLACK, 2, 8);
    } else {
      ui::fill(ui::Rect{cx - 10, cy - 2, 20, 4}, DSN_COLOR_BLACK);
    }
    const char* word = round.textAt(index);
    const int textX = cx + 20;
    const int textW = w - m - textX;
    ui::text(ui::Rect{textX, rowY, textW, rowH}, word, wordFont(word, textW), DSN_ALIGN_LEFT, 1, 0);
  }

  const int step = 26;
  const int left = w / 2 - (pages * step) / 2;
  const int cy = resultPips.y + resultPips.h / 2;
  for (int p = 0; p < pages; ++p) {
    const int cx = left + p * step + step / 2;
    if (p == resultPage) {
      dsn_fill_round(static_cast<int16_t>(cx - 5), static_cast<int16_t>(cy - 5), 10, 10, DSN_COLOR_BLACK, 5, 15);
    } else {
      ui::frame(ui::Rect{cx - 5, cy - 5, 10, 10}, DSN_COLOR_BLACK, 2, 5);
    }
  }
  roundFill(resultAgain, DSN_COLOR_LIGHT_GRAY, 12);
  ui::frame(resultAgain, DSN_COLOR_BLACK, 2, 12);
  ui::text(resultAgain, "PLAY AGAIN", DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
  roundFill(resultDone, DSN_COLOR_WHITE, 12);
  ui::frame(resultDone, DSN_COLOR_BLACK, 2, 12);
  ui::text(resultDone, "DONE", DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
  ui::hints("Menu\nAgain\nPrev\nNext");
  dsn_refresh();
}

// ---- Input -------------------------------------------------------------------

void saveAndMenu() {
  saveState();
  screen = Screen::Menu;
}

void chooseCategory(const int index) {
  if (index < 0 || index >= fh::kCategoryCount) return;
  category = index;
  saveState();
  screen = Screen::Menu;
}

void cycleRoundLength() {
  int index = 0;
  for (int i = 0; i < fh::kRoundLengthCount; ++i) {
    if (fh::kRoundLengths[i] == roundSeconds) index = i;
  }
  roundSeconds = fh::kRoundLengths[(index + 1) % fh::kRoundLengthCount];
  saveState();
}

void menuChoose(const int selected) {
  switch (selected) {
    case 0:
      screen = Screen::Ready;
      break;
    case 1:
      pickerSelected = category;
      screen = Screen::Picker;
      break;
    case 2:
      cycleRoundLength();
      break;
    case 3:
      howToPage = 0;
      screen = Screen::HowTo;
      break;
    default:
      break;
  }
}

bool handleMenu(const uint32_t type, const int x, const int y) {
  if (type == DSN_EV_PREV) {
    menuSelected = (menuSelected + 3) % 4;
    return true;
  }
  if (type == DSN_EV_NEXT) {
    menuSelected = (menuSelected + 1) % 4;
    return true;
  }
  if (type == DSN_EV_CONFIRM) {
    menuChoose(menuSelected);
    return true;
  }
  if (type == DSN_EV_TAP) {
    if (playCard.contains(x, y)) {
      menuSelected = 0;
      menuChoose(0);
      return true;
    }
    for (int i = 0; i < 3; ++i) {
      if (menuRows[i].contains(x, y)) {
        menuSelected = i + 1;
        menuChoose(i + 1);
        return true;
      }
    }
  }
  return false;
}

bool handlePicker(const uint32_t type, const int x, const int y) {
  if (type == DSN_EV_BACK) {
    screen = Screen::Menu;
    return true;
  }
  if (type == DSN_EV_PREV) {
    pickerSelected = (pickerSelected + fh::kCategoryCount - 1) % fh::kCategoryCount;
    return true;
  }
  if (type == DSN_EV_NEXT) {
    pickerSelected = (pickerSelected + 1) % fh::kCategoryCount;
    return true;
  }
  if (type == DSN_EV_CONFIRM) {
    chooseCategory(pickerSelected);
    return true;
  }
  if (type == DSN_EV_TAP) {
    const int pages = (fh::kCategoryCount + kPickerPerPage - 1) / kPickerPerPage;
    if (pickerPips.contains(x, y) && pages > 1) {
      const int page = pickerSelected / kPickerPerPage;
      const int dir = x < ui::width() / 2 ? -1 : 1;
      int next = pageAfter(page, dir, pages) * kPickerPerPage;
      if (next >= fh::kCategoryCount) next = fh::kCategoryCount - 1;
      pickerSelected = next;
      return true;
    }
    for (int i = 0; i < pickerRowCount; ++i) {
      if (pickerRows[i].contains(x, y)) {
        chooseCategory(pickerPageShown * kPickerPerPage + i);
        return true;
      }
    }
  }
  return false;
}

bool handleHowTo(const uint32_t type) {
  if (type == DSN_EV_BACK) {
    screen = Screen::Menu;
    return true;
  }
  if (type == DSN_EV_PREV) {
    if (howToPage > 0) {
      --howToPage;
      return true;
    }
    return false;
  }
  if (type == DSN_EV_CONFIRM || type == DSN_EV_NEXT || type == DSN_EV_TAP) {
    if (howToPage + 1 < kHowToPages) {
      ++howToPage;
    } else {
      screen = Screen::Menu;
    }
    return true;
  }
  return false;
}

bool handleReady(const uint32_t type, const int x, const int y) {
  (void)x;
  (void)y;
  if (type == DSN_EV_BACK) {
    screen = Screen::Menu;
    return true;
  }
  if (type == DSN_EV_CONFIRM || type == DSN_EV_TAP) {
    startRound();
    return true;
  }
  return false;
}

bool handlePlay(const uint32_t type, const int x, const int y) {
  if (secondsLeft() <= 0) {
    endRound();
    return true;
  }
  if (type == DSN_EV_BACK) {
    saveAndMenu();
    return true;
  }
  if (type == DSN_EV_CONFIRM || type == DSN_EV_NEXT) {
    answerRound(true);
    return true;
  }
  if (type == DSN_EV_PREV) {
    answerRound(false);
    return true;
  }
  if (type == DSN_EV_TAP) {
    if (passBand.contains(x, y)) {
      answerRound(false);
      return true;
    }
    if (gotBand.contains(x, y)) {
      answerRound(true);
      return true;
    }
  }
  return false;
}

bool handleResult(const uint32_t type, const int x, const int y) {
  const int cards = round.cards();
  const int pages = resultPages(cards);
  if (type == DSN_EV_BACK) {
    screen = Screen::Menu;
    return true;
  }
  if (type == DSN_EV_CONFIRM) {
    screen = Screen::Ready;
    return true;
  }
  if (type == DSN_EV_PREV || type == DSN_EV_NEXT) {
    const int step = type == DSN_EV_NEXT ? 1 : -1;
    const int next = pageAfter(resultPage, step, pages);
    if (next != resultPage) {
      resultPage = next;
      return true;
    }
    return false;
  }
  if (type == DSN_EV_TAP) {
    if (resultAgain.contains(x, y)) {
      screen = Screen::Ready;
      return true;
    }
    if (resultDone.contains(x, y)) {
      screen = Screen::Menu;
      return true;
    }
    if (pages > 1 && resultPips.contains(x, y)) {
      const int dir = x < ui::width() / 2 ? -1 : 1;
      const int next = pageAfter(resultPage, dir, pages);
      if (next != resultPage) {
        resultPage = next;
        return true;
      }
    }
  }
  return false;
}

bool handleEvent(const uint32_t ev) {
  const uint32_t type = DSN_EV_TYPE(ev);
  const int x = static_cast<int>(DSN_EV_X(ev));
  const int y = static_cast<int>(DSN_EV_Y(ev));
  switch (screen) {
    case Screen::Menu: return handleMenu(type, x, y);
    case Screen::Picker: return handlePicker(type, x, y);
    case Screen::HowTo: return handleHowTo(type);
    case Screen::Ready: return handleReady(type, x, y);
    case Screen::Play: return handlePlay(type, x, y);
    case Screen::Result: return handleResult(type, x, y);
  }
  return false;
}

}  // namespace

int main() {
  uint32_t seed = 0;
  dsn_random_bytes(&seed, sizeof seed);
  rngState = seed != 0 ? seed : 0x9E3779B9u;
  loadAll();
  bool redraw = true;
  for (;;) {
    if (redraw) {
      switch (screen) {
        case Screen::Menu: drawMenu(); break;
        case Screen::Picker: drawPicker(); break;
        case Screen::HowTo: drawHowTo(); break;
        case Screen::Ready: drawReady(); break;
        case Screen::Play: drawPlay(); break;
        case Screen::Result: drawResult(); break;
      }
      redraw = false;
    }
    if (screen == Screen::Play) {
      if (secondsLeft() <= 0) {
        endRound();
        redraw = true;
        continue;
      }
      const uint32_t ev = dsn_wait_event_timeout(250);
      if (ev == 0u) {
        if (startSec == 0) elapsedFallbackMs += 250u;
        const int left = secondsLeft();
        if (left <= 0) {
          endRound();
          redraw = true;
          continue;
        }
        if (fh::barSegments(left, roundSeconds) != lastBar) redraw = true;
        continue;
      }
      if (handleEvent(ev)) redraw = true;
      continue;
    }
    const uint32_t ev = dsn_wait_event();
    const uint32_t type = DSN_EV_TYPE(ev);
    if (type == DSN_EV_BACK && screen == Screen::Menu) {
      saveState();
      return 0;
    }
    if (handleEvent(ev)) redraw = true;
  }
}
