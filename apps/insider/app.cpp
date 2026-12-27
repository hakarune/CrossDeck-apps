// Insider for CrossDeck: a party game for four to eight players on one reader.
// The rules and word deck are CrossRetro's InsiderCore and InsiderWords,
// unchanged; this file owns the screens, privacy pass, timer and save.
// GPL-3.0-or-later.
#include "deckpp.h"
#include "emblem.h"
#include "logic.h"

namespace {

constexpr uint8_t kSaveVersion = 1;
constexpr int kNothingChosen = -2;
constexpr int kHowToPages = 5;
constexpr int kMenuItems = 4;
constexpr int kRevealItems = 2;

const char* const kHowToTitles[kHowToPages] = {
    "THE ROLES",
    "THE DEAL",
    "THE QUESTIONS",
    "THE VOTE",
    "THE TWIST",
};

const char* const kHowToBodies[kHowToPages] = {
    "IN A GAME OF FIVE: ONE MASTER, ONE INSIDER, THREE CITIZENS. THE MASTER AND THE INSIDER BOTH KNOW A "
    "SECRET WORD. THE CITIZENS KNOW NOTHING AT ALL.",
    "PASS THE DEVICE ROUND THE TABLE. EACH PLAYER TAPS TO SEE THEIR OWN ROLE, THEN HANDS IT ON. WHEN "
    "EVERYONE HAS LOOKED, THE LAST PLAYER STARTS THE CLOCK.",
    "ASK THE MASTER YES-OR-NO QUESTIONS. YOU HAVE FIVE MINUTES TO SAY THE SECRET WORD OUT LOUD. IF YOU "
    "SAY IT, SELECT WE SAID THE WORD.",
    "NOW VOTE ON WHO THE INSIDER WAS. TAP A SEAT OR USE PREV AND NEXT TO CHOOSE, THEN CONFIRM. YOU CAN "
    "ALSO SAY NOBODY WAS THE INSIDER.",
    "BEFORE THE ROLES ARE DEALT, ONE ROLE IS THROWN AWAY FACE DOWN. NOBODY SEES WHICH ONE. IF IT WAS THE "
    "INSIDER, THERE IS NO INSIDER, AND NOBODY IS A REAL ANSWER.",
};

const char* const kAdviceMaster = "ANSWER YES OR NO. NOTHING ELSE.";
const char* const kAdviceInsider = "YOU KNOW IT. DO NOT LOOK LIKE IT.";
const char* const kAdviceCitizen = "FIND THE WORD. THEN FIND THE INSIDER.";

enum class View : uint8_t { Menu, HowTo, Pass, Questions, Vote, Reveal };

struct SaveState {
  uint8_t version;
  uint8_t players;
  uint16_t rounds;
  uint16_t won;
  uint16_t lost;
  uint16_t outOfTime;
  uint32_t recent;
  uint8_t deck[insider::Deck::kMaskBytes];
};

insider::Deck deck;
insider::Record record;
insider::Round round;
View view = View::Menu;
int players = 5;
int seat = 0;
bool revealed = false;
int menuSelected = 2;
int howToPage = 0;
int voteCursor = 0;
int chosen = kNothingChosen;
int accused = insider::kNoInsider;
insider::Outcome outcome = insider::Outcome::Won;
int revealSelected = 0;
uint32_t rngState = 0x9E3779B9u;
int32_t startSec = 0;
uint32_t elapsedFallbackMs = 0;
int lastTick = -1;

ui::Rect menuMinus;
ui::Rect menuPlus;
ui::Rect menuDeal;
ui::Rect menuHow;
ui::Rect passAction;
ui::Rect questionsButton;
ui::Rect voteSeats[insider::kMaxPlayers];
ui::Rect voteNobody;
ui::Rect voteConfirm;
ui::Rect revealAgain;
ui::Rect revealMenu;

// ---- Shared drawing helpers -------------------------------------------------

int margin() { return ui::width() < 400 ? 12 : 24; }

int topY() { return 12 + ui::lineHeight(DSN_FONT_TITLE) + 8; }

int bottomY() { return ui::height() - ui::hintBand() - 8; }

void title(const char* text) {
  ui::text(ui::Rect{0, 12, ui::width(), ui::lineHeight(DSN_FONT_TITLE)}, text, DSN_FONT_TITLE);
}

void roundFill(const ui::Rect& r, const uint8_t color, const uint8_t radius) {
  dsn_fill_round(static_cast<int16_t>(r.x), static_cast<int16_t>(r.y), static_cast<int16_t>(r.w),
                 static_cast<int16_t>(r.h), color, radius, 15);
}

void drawSelectable(const ui::Rect& r, const char* label, const bool selected) {
  if (selected) roundFill(r, DSN_COLOR_LIGHT_GRAY, 12);
  ui::frame(r, DSN_COLOR_BLACK, selected ? 3 : 2, 12);
  ui::text(r, label, DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
}

uint8_t fittedFont(const char* text, const int maxW) {
  const uint32_t n = ui::len(text);
  if (n == 0) return DSN_FONT_BODY;
  const uint8_t fonts[3] = {DSN_FONT_TITLE, DSN_FONT_BODY, DSN_FONT_SMALL};
  for (int i = 0; i < 3; ++i) {
    const uint32_t m = dsn_measure_text(text, n, fonts[i], 0);
    const int w = static_cast<int>(m >> 16);
    if (w > 0 && w <= maxW) return fonts[i];
  }
  return DSN_FONT_SMALL;
}

int textHeight(const uint8_t font) {
  const int lh = ui::lineHeight(font);
  return lh + (font == DSN_FONT_TITLE ? 8 : font == DSN_FONT_BODY ? 6 : 4);
}

void arrowRight(const int x, const int y, const int len) {
  dsn_line(static_cast<int16_t>(x), static_cast<int16_t>(y), static_cast<int16_t>(x + len), static_cast<int16_t>(y),
           2, DSN_COLOR_BLACK);
  dsn_triangle(static_cast<int16_t>(x + len - 9), static_cast<int16_t>(y - 7),
               static_cast<int16_t>(x + len - 9), static_cast<int16_t>(y + 7), static_cast<int16_t>(x + len),
               static_cast<int16_t>(y), DSN_COLOR_BLACK);
}

void arrowDown(const int x, const int y, const int len) {
  dsn_line(static_cast<int16_t>(x), static_cast<int16_t>(y), static_cast<int16_t>(x), static_cast<int16_t>(y + len),
           2, DSN_COLOR_BLACK);
  dsn_triangle(static_cast<int16_t>(x - 7), static_cast<int16_t>(y + len - 9), static_cast<int16_t>(x + 7),
               static_cast<int16_t>(y + len - 9), static_cast<int16_t>(x), static_cast<int16_t>(y + len),
               DSN_COLOR_BLACK);
}

const char* roleName(const insider::Role role) {
  switch (role) {
    case insider::Role::Master:
      return "MASTER";
    case insider::Role::Insider:
      return "INSIDER";
    case insider::Role::Citizen:
    default:
      return "CITIZEN";
  }
}

const char* roleAdvice(const insider::Role role) {
  switch (role) {
    case insider::Role::Master:
      return kAdviceMaster;
    case insider::Role::Insider:
      return kAdviceInsider;
    case insider::Role::Citizen:
    default:
      return kAdviceCitizen;
  }
}

const char* roleLetter(const insider::Role role) {
  switch (role) {
    case insider::Role::Master:
      return "M";
    case insider::Role::Insider:
      return "I";
    case insider::Role::Citizen:
    default:
      return "C";
  }
}

void drawRoleBadge(const ui::Rect& r, const insider::Role role) {
  const int radius = r.w / 2;
  if (role == insider::Role::Master) {
    roundFill(r, DSN_COLOR_BLACK, static_cast<uint8_t>(radius));
    ui::text(r, roleLetter(role), DSN_FONT_TITLE, DSN_ALIGN_CENTER, 1,
             static_cast<uint8_t>(DSN_TEXT_BOLD | DSN_TEXT_INVERTED));
  } else if (role == insider::Role::Insider) {
    roundFill(r, DSN_COLOR_WHITE, static_cast<uint8_t>(radius));
    ui::frame(r, DSN_COLOR_BLACK, 3, static_cast<uint8_t>(radius));
    ui::text(r, roleLetter(role), DSN_FONT_TITLE, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
  } else {
    roundFill(r, DSN_COLOR_LIGHT_GRAY, static_cast<uint8_t>(radius));
    ui::frame(r, DSN_COLOR_BLACK, 2, static_cast<uint8_t>(radius));
    ui::text(r, roleLetter(role), DSN_FONT_TITLE, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
  }
}

void drawChip(const ui::Rect& r, const int number, const bool filled) {
  if (filled) {
    roundFill(r, DSN_COLOR_BLACK, 10);
  } else {
    roundFill(r, DSN_COLOR_WHITE, 10);
    ui::frame(r, DSN_COLOR_BLACK, 2, 10);
  }
  ui::Str<8> label;
  label.add(number);
  ui::text(r, label.c_str(), DSN_FONT_TITLE, DSN_ALIGN_CENTER, 1,
           filled ? static_cast<uint8_t>(DSN_TEXT_BOLD | DSN_TEXT_INVERTED) : DSN_TEXT_BOLD);
}

void formatClock(const int seconds, ui::Str<16>& out) {
  const int clamped = seconds < 0 ? 0 : seconds;
  const int mins = clamped / 60;
  const int secs = clamped % 60;
  out.add(mins).add(":").add(secs < 10 ? "0" : "").add(secs);
}

void drawClockBar(const ui::Rect& trough, const int secondsLeft) {
  ui::frame(trough, DSN_COLOR_BLACK, 2, 10);
  const ui::Rect inner{trough.x + 4, trough.y + 4, trough.w - 8, trough.h - 8};
  int left = 0;
  if (secondsLeft > 0) {
    left = (secondsLeft * 10 + insider::kQuestionSeconds - 1) / insider::kQuestionSeconds;
    if (left > 10) left = 10;
  }
  if (left > 0) {
    const int fillW = inner.w * left / 10;
    roundFill(ui::Rect{inner.x, inner.y, fillW, inner.h}, DSN_COLOR_BLACK, 6);
    for (int i = 1; i < left; ++i) {
      const int at = inner.x + inner.w * i / 10;
      ui::fill(ui::Rect{at, inner.y, 3, inner.h}, DSN_COLOR_WHITE);
    }
  }
}

void drawRecordGrid(const ui::Rect& box) {
  constexpr int kCols = 8;
  constexpr int kGap = 6;
  const int cell = (box.w - (kCols - 1) * kGap) / kCols;
  for (int i = 0; i < 16; ++i) {
    const ui::Rect at{box.x + (i % kCols) * (cell + kGap), box.y + (i / kCols) * (cell + kGap), cell, cell};
    switch (record.at(i)) {
      case insider::Outcome::Won:
        roundFill(at, DSN_COLOR_BLACK, 4);
        break;
      case insider::Outcome::Lost:
        roundFill(at, DSN_COLOR_WHITE, 4);
        ui::frame(at, DSN_COLOR_BLACK, 2, 4);
        break;
      case insider::Outcome::OutOfTime:
        roundFill(at, DSN_COLOR_WHITE, 4);
        ui::frame(at, DSN_COLOR_BLACK, 2, 4);
        dsn_line(static_cast<int16_t>(at.x + 4), static_cast<int16_t>(at.y + 4),
                 static_cast<int16_t>(at.x + at.w - 4), static_cast<int16_t>(at.y + at.h - 4), 2, DSN_COLOR_BLACK);
        dsn_line(static_cast<int16_t>(at.x + at.w - 4), static_cast<int16_t>(at.y + 4),
                 static_cast<int16_t>(at.x + 4), static_cast<int16_t>(at.y + at.h - 4), 2, DSN_COLOR_BLACK);
        break;
      case insider::Outcome::Unplayed:
      default:
        roundFill(at, DSN_COLOR_LIGHT_GRAY, 4);
        break;
    }
  }
}

// ---- Save -------------------------------------------------------------------

void saveState() {
  SaveState st{};
  st.version = kSaveVersion;
  st.players = static_cast<uint8_t>(players);
  st.rounds = record.rounds;
  st.won = record.won;
  st.lost = record.lost;
  st.outOfTime = record.outOfTime;
  st.recent = record.recent;
  const uint8_t* mask = deck.mask();
  for (int i = 0; i < insider::Deck::kMaskBytes; ++i) st.deck[i] = mask[i];
  store::save("insider.sav", &st, sizeof st);
}

void loadAll() {
  deck.reset();
  record = insider::Record{};
  players = 5;
  SaveState st{};
  if (store::load("insider.sav", &st, sizeof st) != static_cast<int>(sizeof st) || st.version != kSaveVersion) return;
  players = st.players >= insider::kMinPlayers && st.players <= insider::kMaxPlayers ? st.players : 5;
  record.rounds = st.rounds;
  record.won = st.won;
  record.lost = st.lost;
  record.outOfTime = st.outOfTime;
  record.recent = st.recent;
  deck.setMask(st.deck);
}

// ---- The clock --------------------------------------------------------------

int secondsLeft() {
  int left;
  if (startSec > 0) {
    const int32_t now = dsn_time();
    if (now > 0) {
      const int32_t elapsed = now >= startSec ? now - startSec : 0;
      left = insider::kQuestionSeconds - static_cast<int>(elapsed);
    } else {
      left = insider::kQuestionSeconds - static_cast<int>(elapsedFallbackMs / 1000u);
    }
  } else {
    left = insider::kQuestionSeconds - static_cast<int>(elapsedFallbackMs / 1000u);
  }
  if (left < 0) left = 0;
  if (left > insider::kQuestionSeconds) left = insider::kQuestionSeconds;
  return left;
}

void startClock() {
  startSec = dsn_time();
  if (startSec < 0) startSec = 0;
  elapsedFallbackMs = 0;
  lastTick = insider::clockTick(insider::kQuestionSeconds);
  view = View::Questions;
}

// ---- State changes ----------------------------------------------------------

void goMenu() { view = View::Menu; }

void goVote() {
  view = View::Vote;
  chosen = kNothingChosen;
  voteCursor = 0;
}

void settle(const insider::Outcome result) {
  outcome = result;
  record.push(result);
  saveState();
  revealSelected = 0;
  view = View::Reveal;
}

void dealRound() {
  insider::Rng rng(rngState);
  const int word = deck.draw(rng);
  round.deal(players, word, rng);
  rngState = rng.state();
  seat = 0;
  revealed = false;
  chosen = kNothingChosen;
  accused = insider::kNoInsider;
  saveState();
  view = View::Pass;
}

void advancePass() {
  if (!revealed) {
    revealed = true;
    return;
  }
  revealed = false;
  if (seat + 1 < round.players()) {
    ++seat;
    return;
  }
  startClock();
}

// ---- Vote helpers -----------------------------------------------------------

int voteOptionCount() { return round.players(); }

int voteConfirmIndex() { return voteOptionCount(); }

int voteItemCount() { return voteOptionCount() + 1; }

int optionForSeat(const int targetSeat) {
  const int master = round.masterSeat();
  int index = 0;
  for (int s = 0; s < round.players(); ++s) {
    if (s == master) continue;
    if (s == targetSeat) return index;
    ++index;
  }
  return -1;
}

int targetForOption(const int option) {
  const int master = round.masterSeat();
  int index = 0;
  for (int s = 0; s < round.players(); ++s) {
    if (s == master) continue;
    if (index == option) return s;
    ++index;
  }
  return insider::kNoInsider;
}

bool commitVote() {
  if (chosen == kNothingChosen) return false;
  accused = chosen;
  settle(round.judge(accused));
  return true;
}

// ---- Screens ----------------------------------------------------------------

void drawMenu() {
  title("INSIDER");
  const int w = ui::width();
  const int m = margin();
  const int avail = w - 2 * m;
  const int lhSmall = ui::lineHeight(DSN_FONT_SMALL);
  int y = topY();

  const int step = 64;
  const int gap = 6;
  int chip = 50;
  if (players * chip + (players - 1) * gap > avail) chip = (avail - (players - 1) * gap) / players;
  const int cell = (avail - 7 * 6) / 8;
  const int howH = 52;
  const int dealH = 64;
  const int btnGap = 12;
  // Everything below as far as the last line of text, and the two buttons.
  const int text = (step + 24) + (lhSmall * 2 + 14) + 2 * (lhSmall + 10) + (chip + 18) + (2 * cell + 24) + (lhSmall + 8);
  y += emblem_row(y, bottomY() - howH - btnGap - dealH - y - text);
  menuMinus = ui::Rect{m, y, step, step};
  menuPlus = ui::Rect{w - m - step, y, step, step};
  drawSelectable(menuMinus, "-", menuSelected == 0);
  drawSelectable(menuPlus, "+", menuSelected == 1);
  ui::Str<24> headline;
  headline.add(players).add(" PLAYERS");
  ui::text(ui::Rect{m + step + 8, y, avail - 2 * step - 16, step}, headline.c_str(), DSN_FONT_TITLE, DSN_ALIGN_CENTER,
           1, DSN_TEXT_BOLD);
  y += step + 12;

  ui::fill(ui::Rect{m, y, avail, 2}, DSN_COLOR_BLACK);
  y += 12;

  ui::Str<96> stats;
  stats.add(record.rounds).add(" ROUNDS, ").add(record.won).add(" CAUGHT, ").add(record.lost).add(" GOT AWAY, ")
      .add(record.outOfTime).add(" RAN OUT");
  ui::text(ui::Rect{m, y, avail, lhSmall * 2 + 4}, stats.c_str(), DSN_FONT_SMALL, DSN_ALIGN_LEFT, 2, 0);
  y += lhSmall * 2 + 14;

  ui::text(ui::Rect{m, y, avail, lhSmall + 4}, "AT THE TABLE", DSN_FONT_SMALL, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
  y += lhSmall + 10;

  const int chairsW = players * chip + (players - 1) * gap;
  const int chairsX = m + (avail - chairsW) / 2;
  for (int i = 0; i < players; ++i) {
    drawChip(ui::Rect{chairsX + i * (chip + gap), y, chip, chip}, i + 1, false);
  }
  y += chip + 18;

  ui::text(ui::Rect{m, y, avail, lhSmall + 4}, "LAST 16 ROUNDS", DSN_FONT_SMALL, DSN_ALIGN_CENTER, 1,
           DSN_TEXT_BOLD);
  y += lhSmall + 10;

  const int gridW = 8 * cell + 7 * 6;
  const int gridH = 2 * cell + 6;
  const ui::Rect grid{m + (avail - gridW) / 2, y, gridW, gridH};
  drawRecordGrid(grid);

  ui::text(ui::Rect{m, grid.y + grid.h + 18, avail, lhSmall + 4}, "FOUR TO EIGHT PLAYERS, ONE DEVICE.", DSN_FONT_SMALL,
           DSN_ALIGN_CENTER, 1, 0);

  const int bottom = bottomY();
  menuHow = ui::Rect{m, bottom - howH, avail, howH};
  menuDeal = ui::Rect{m, menuHow.y - btnGap - dealH, avail, dealH};
  drawSelectable(menuDeal, "DEAL", menuSelected == 2);
  drawSelectable(menuHow, "HOW TO PLAY", menuSelected == 3);
  ui::hints("Exit\nSelect\nPrev\nNext");
}

void drawHowToFigure(const int page, const int figureTop, const int figureH) {
  const int w = ui::width();
  const int m = margin();
  const int avail = w - 2 * m;
  const int lhTitle = ui::lineHeight(DSN_FONT_TITLE);
  const int lhBody = ui::lineHeight(DSN_FONT_BODY);
  const int lhSmall = ui::lineHeight(DSN_FONT_SMALL);

  if (page == 0) {
    const int cardGap = 12;
    const int cardW = (avail - 2 * cardGap) / 3;
    const int cardH = 200;
    const int cardY = figureTop + (figureH - cardH) / 2;
    const char* names[3] = {"MASTER", "INSIDER", "CITIZEN"};
    const char* counts[3] = {"1", "1", "3"};
    const insider::Role roles[3] = {insider::Role::Master, insider::Role::Insider, insider::Role::Citizen};
    for (int i = 0; i < 3; ++i) {
      const ui::Rect card{m + i * (cardW + cardGap), cardY, cardW, cardH};
      roundFill(card, DSN_COLOR_WHITE, 12);
      ui::frame(card, DSN_COLOR_BLACK, 2, 12);
      drawRoleBadge(ui::Rect{card.x + (cardW - 56) / 2, card.y + 16, 56, 56}, roles[i]);
      ui::text(ui::Rect{card.x + 4, card.y + 88, cardW - 8, lhBody + 6}, names[i], DSN_FONT_BODY, DSN_ALIGN_CENTER, 1,
               DSN_TEXT_BOLD);
      ui::text(ui::Rect{card.x + 4, card.y + 126, cardW - 8, lhTitle + 8}, counts[i], DSN_FONT_TITLE,
               DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
    }
  } else if (page == 1) {
    const int devW = 96;
    const int devH = 132;
    const int devGap = 44;
    const int total = 3 * devW + 2 * devGap;
    const int startX = m + (avail - total) / 2;
    const int devY = figureTop + 34;
    for (int i = 0; i < 3; ++i) {
      const ui::Rect dev{startX + i * (devW + devGap), devY, devW, devH};
      roundFill(dev, DSN_COLOR_WHITE, 10);
      ui::frame(dev, DSN_COLOR_BLACK, 2, 10);
      roundFill(ui::Rect{dev.x + 12, dev.y + 18, devW - 24, devH - 36}, DSN_COLOR_LIGHT_GRAY, 6);
      ui::Str<12> label;
      label.add("P").add(i + 1);
      ui::text(ui::Rect{dev.x, dev.y + devH / 2 - lhBody / 2, devW, lhBody + 4}, label.c_str(), DSN_FONT_BODY,
               DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
      if (i < 2) arrowRight(dev.x + devW + 8, devY + devH / 2, devGap - 16);
    }
    ui::text(ui::Rect{m, devY + devH + 10, avail, lhSmall + 4}, "EACH SEAT LOOKS, THEN HANDS IT ON", DSN_FONT_SMALL,
             DSN_ALIGN_CENTER, 1, 0);
  } else if (page == 2) {
    ui::text(ui::Rect{m, figureTop + 16, avail, lhTitle + 8}, "? ? ?", DSN_FONT_TITLE, DSN_ALIGN_CENTER, 1,
             DSN_TEXT_BOLD);
    drawClockBar(ui::Rect{m + 24, figureTop + 104, avail - 48, 46}, 180);
    ui::Str<16> clock;
    clock.add("5:00");
    ui::text(ui::Rect{m, figureTop + 166, avail, lhTitle + 8}, clock.c_str(), DSN_FONT_TITLE, DSN_ALIGN_CENTER, 1,
             DSN_TEXT_BOLD);
    ui::text(ui::Rect{m, figureTop + 210, avail, lhSmall + 4}, "FIVE MINUTES FOR YES-OR-NO QUESTIONS", DSN_FONT_SMALL,
             DSN_ALIGN_CENTER, 1, 0);
  } else if (page == 3) {
    const int chipSize = 64;
    const int gap = 10;
    const int total = 5 * chipSize + 4 * gap;
    const int startX = m + (avail - total) / 2;
    const int rowY = figureTop + 54;
    for (int i = 0; i < 5; ++i) {
      drawChip(ui::Rect{startX + i * (chipSize + gap), rowY, chipSize, chipSize}, i + 1, i == 3);
    }
    ui::text(ui::Rect{m, rowY + chipSize + 26, avail, lhBody + 6}, "WHO WAS THE INSIDER?", DSN_FONT_BODY,
             DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
    ui::text(ui::Rect{m, rowY + chipSize + 64, avail, lhSmall + 4}, "OR SAY NOBODY WAS", DSN_FONT_SMALL,
             DSN_ALIGN_CENTER, 1, 0);
  } else {
    const int cardGap = 10;
    const int cardW = (avail - 4 * cardGap) / 5;
    const int cardH = 100;
    const int cardsY = figureTop + 6;
    for (int i = 0; i < 5; ++i) {
      const ui::Rect card{m + i * (cardW + cardGap), cardsY, cardW, cardH};
      roundFill(card, DSN_COLOR_WHITE, 8);
      ui::frame(card, DSN_COLOR_BLACK, 2, 8);
      ui::text(card, i == 1 ? "I" : "C", DSN_FONT_TITLE, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
    }
    arrowDown(w / 2, cardsY + cardH + 8, 28);
    const ui::Rect back{m + (avail - 76) / 2, cardsY + cardH + 46, 76, 88};
    roundFill(back, DSN_COLOR_LIGHT_GRAY, 8);
    ui::frame(back, DSN_COLOR_BLACK, 2, 8);
    ui::text(back, "?", DSN_FONT_TITLE, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
    ui::text(ui::Rect{m, back.y + back.h + 8, avail, lhSmall + 4}, "ONE GOES BACK, FACE DOWN", DSN_FONT_SMALL,
             DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
  }
}

void drawHowTo() {
  title("HOW TO PLAY");
  const int w = ui::width();
  const int m = margin();
  const int avail = w - 2 * m;
  const int lhTitle = ui::lineHeight(DSN_FONT_TITLE);
  const int lhSmall = ui::lineHeight(DSN_FONT_SMALL);
  if (howToPage < 0) howToPage = 0;
  if (howToPage >= kHowToPages) howToPage = kHowToPages - 1;

  ui::Str<16> counter;
  counter.add(howToPage + 1).add("/").add(kHowToPages);
  ui::text(ui::Rect{w - 100, 16, 76, lhSmall + 4}, counter.c_str(), DSN_FONT_SMALL, DSN_ALIGN_RIGHT, 1, 0);

  int y = topY() + 4;
  ui::text(ui::Rect{m, y, avail, lhTitle + 4}, kHowToTitles[howToPage], DSN_FONT_TITLE, DSN_ALIGN_LEFT, 1,
           DSN_TEXT_BOLD);
  y += lhTitle + 8;

  const int figureH = 270;
  drawHowToFigure(howToPage, y, figureH);
  y += figureH + 10;

  const int footerY = bottomY() - 26;
  const int footerTextY = footerY - lhSmall - 10;
  const int bodyH = footerTextY - y - 8;
  if (bodyH > 20) {
    ui::text(ui::Rect{m, y, avail, bodyH}, kHowToBodies[howToPage], DSN_FONT_BODY, DSN_ALIGN_CENTER, 8, 0);
  }

  constexpr int kDot = 12;
  constexpr int kGap = 10;
  const int row = kHowToPages * kDot + (kHowToPages - 1) * kGap;
  const int startX = m + (avail - row) / 2;
  for (int i = 0; i < kHowToPages; ++i) {
    const ui::Rect at{startX + i * (kDot + kGap), footerY, kDot, kDot};
    if (i == howToPage) {
      roundFill(at, DSN_COLOR_BLACK, 6);
    } else {
      roundFill(at, DSN_COLOR_WHITE, 6);
      ui::frame(at, DSN_COLOR_BLACK, 1, 6);
    }
  }
  ui::text(ui::Rect{m, footerTextY, avail, lhSmall + 4}, "TAP OR SELECT TO CONTINUE", DSN_FONT_SMALL, DSN_ALIGN_CENTER,
           1, 0);
  ui::hints("Menu\nNext\nPrev\nNext");
}

void drawPass() {
  title("PASS IT ON");
  const int w = ui::width();
  const int m = margin();
  const int avail = w - 2 * m;
  const int lhTitle = ui::lineHeight(DSN_FONT_TITLE);
  const int lhBody = ui::lineHeight(DSN_FONT_BODY);
  const int lhSmall = ui::lineHeight(DSN_FONT_SMALL);
  const int top = topY();
  const int bottom = bottomY();

  ui::Str<16> progress;
  progress.add(seat + 1).add(" OF ").add(round.players());
  ui::text(ui::Rect{w - 160, 16, 136, lhSmall + 4}, progress.c_str(), DSN_FONT_SMALL, DSN_ALIGN_RIGHT, 1, 0);

  if (!revealed) {
    const int dot = 30;
    const int dotGap = 10;
    const int rowW = round.players() * dot + (round.players() - 1) * dotGap;
    const int startX = m + (avail - rowW) / 2;
    const int dotsY = bottom - dot;
    for (int i = 0; i < round.players(); ++i) {
      const ui::Rect at{startX + i * (dot + dotGap), dotsY, dot, dot};
      if (i < seat) {
        roundFill(at, DSN_COLOR_BLACK, 8);
      } else if (i == seat) {
        roundFill(at, DSN_COLOR_WHITE, 8);
        ui::frame(at, DSN_COLOR_BLACK, 3, 8);
      } else {
        roundFill(at, DSN_COLOR_WHITE, 8);
        ui::frame(at, DSN_COLOR_DARK_GRAY, 2, 8);
      }
    }

    int centerY = top + (dotsY - top) / 2 - (lhTitle + 16 + lhBody * 2) / 2;
    if (centerY < top) centerY = top;
    ui::Str<24> who;
    who.add("PLAYER ").add(seat + 1);
    ui::text(ui::Rect{m, centerY, avail, lhTitle + 8}, who.c_str(), DSN_FONT_TITLE, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
    ui::text(ui::Rect{m, centerY + lhTitle + 16, avail, lhBody * 2 + 8}, "TAP OR PRESS SELECT\nTO SEE YOUR ROLE",
             DSN_FONT_BODY, DSN_ALIGN_CENTER, 2, 0);
    passAction = ui::Rect{m, top, avail, bottom - top};
    ui::hints("Menu\nReveal\n\n");
    return;
  }

  const int btnH = 56;
  passAction = ui::Rect{m, bottom - btnH, avail, btnH};
  ui::Str<32> label;
  if (seat + 1 >= round.players()) {
    label.add("START THE CLOCK");
  } else {
    label.add("PASS TO PLAYER ").add(seat + 2);
  }
  drawSelectable(passAction, label.c_str(), true);

  const ui::Rect card{m, top, avail, passAction.y - 12 - top};
  roundFill(card, DSN_COLOR_WHITE, 12);
  ui::frame(card, DSN_COLOR_BLACK, 2, 12);

  const insider::Role role = round.roleOf(seat);
  const bool knowsWord = role != insider::Role::Citizen;
  const int cardX = card.x + 16;
  const int cardW = card.w - 32;
  int y = card.y + 24;

  drawRoleBadge(ui::Rect{card.x + (card.w - 64) / 2, y, 64, 64}, role);
  y += 64 + 14;
  ui::text(ui::Rect{m, y, avail, lhTitle + 4}, roleName(role), DSN_FONT_TITLE, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
  y += lhTitle + 12;

  if (knowsWord) {
    ui::text(ui::Rect{m, y, avail, lhSmall + 4}, "THE WORD IS", DSN_FONT_SMALL, DSN_ALIGN_CENTER, 1,
             DSN_TEXT_BOLD);
    y += lhSmall + 8;
    const char* word = round.secretWord();
    const uint8_t font = fittedFont(word, cardW - 24);
    const int wordH = textHeight(font);
    ui::text(ui::Rect{cardX, y, cardW, wordH}, word, font, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
    y += wordH + 18;
  } else {
    y += 20;
  }

  int adviceY = y + 8;
  const int adviceH = lhBody * 3;
  if (adviceY + adviceH > card.y + card.h - 12) adviceY = card.y + card.h - 12 - adviceH;
  if (adviceY < y) adviceY = y;
  ui::text(ui::Rect{cardX, adviceY, cardW, adviceH}, roleAdvice(role), DSN_FONT_BODY, DSN_ALIGN_CENTER, 3, 0);
  ui::hints(seat + 1 >= round.players() ? "Menu\nStart\n\n" : "Menu\nNext\n\n");
}

void drawQuestions() {
  title("QUESTIONS");
  const int w = ui::width();
  const int m = margin();
  const int avail = w - 2 * m;
  const int lhTitle = ui::lineHeight(DSN_FONT_TITLE);
  const int lhBody = ui::lineHeight(DSN_FONT_BODY);
  const int lhSmall = ui::lineHeight(DSN_FONT_SMALL);

  ui::Str<24> countLabel;
  countLabel.add(round.players()).add(" PLAYERS");
  ui::text(ui::Rect{w - 160, 16, 136, lhSmall + 4}, countLabel.c_str(), DSN_FONT_SMALL, DSN_ALIGN_RIGHT, 1, 0);

  const int bottom = bottomY();
  const int btnH = 56;
  questionsButton = ui::Rect{m, bottom - btnH, avail, btnH};
  drawSelectable(questionsButton, "WE SAID THE WORD", true);

  const int bodyTop = topY();
  const int bodyBottom = questionsButton.y - 16;
  const int blockH = lhBody + 8 + 14 + lhTitle + 8 + 10 + 46 + 20 + lhSmall + 4;
  int y = bodyTop + (bodyBottom - bodyTop - blockH) / 2;
  if (y < bodyTop) y = bodyTop;

  ui::Str<32> asking;
  asking.add("PLAYER ").add(round.masterSeat() + 1).add(" ANSWERS");
  ui::text(ui::Rect{m, y, avail, lhBody + 8}, asking.c_str(), DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
  y += lhBody + 8 + 14;

  const int left = secondsLeft();
  ui::Str<16> clockDigits;
  formatClock(left, clockDigits);
  ui::text(ui::Rect{m, y, avail, lhTitle + 8}, clockDigits.c_str(), DSN_FONT_TITLE, DSN_ALIGN_CENTER, 1,
           DSN_TEXT_BOLD);
  y += lhTitle + 8 + 10;

  drawClockBar(ui::Rect{m, y, avail, 46}, left);
  y += 46 + 20;
  ui::text(ui::Rect{m, y, avail, lhSmall + 4}, "ASK ANYTHING. YES OR NO ONLY.", DSN_FONT_SMALL, DSN_ALIGN_CENTER, 1, 0);
  ui::hints("Menu\nWord said\n\n");
}

void drawVote() {
  title("THE VOTE");
  const int w = ui::width();
  const int m = margin();
  const int avail = w - 2 * m;
  const int lhTitle = ui::lineHeight(DSN_FONT_TITLE);
  const int lhBody = ui::lineHeight(DSN_FONT_BODY);
  const int lhSmall = ui::lineHeight(DSN_FONT_SMALL);
  const int top = topY();
  const int bottom = bottomY();

  const bool ready = chosen != kNothingChosen;
  ui::Str<32> confirmLabel;
  if (!ready) {
    confirmLabel.add("CHOOSE SOMEBODY");
  } else if (chosen == insider::kNoInsider) {
    confirmLabel.add("SAY NOBODY");
  } else {
    confirmLabel.add("ACCUSE PLAYER ").add(chosen + 1);
  }
  const int btnH = 56;
  voteConfirm = ui::Rect{m, bottom - btnH, avail, btnH};
  drawSelectable(voteConfirm, confirmLabel.c_str(), voteCursor == voteConfirmIndex());

  ui::text(ui::Rect{m, top, avail, lhBody + 6}, "WHO WAS THE INSIDER?", DSN_FONT_BODY, DSN_ALIGN_CENTER, 1,
           DSN_TEXT_BOLD);

  constexpr int kCols = 4;
  constexpr int kChipGap = 14;
  int chip = (avail - (kCols - 1) * kChipGap) / kCols;
  if (chip > 100) chip = 100;
  const int gridW = kCols * chip + (kCols - 1) * kChipGap;
  const int gridX = m + (avail - gridW) / 2;
  const int gridY = top + lhBody + 16;
  const int master = round.masterSeat();

  for (int i = 0; i < round.players(); ++i) {
    const ui::Rect at{gridX + (i % kCols) * (chip + kChipGap), gridY + (i / kCols) * (chip + kChipGap), chip, chip};
    voteSeats[i] = at;
    if (i == master) {
      roundFill(at, DSN_COLOR_LIGHT_GRAY, 10);
      ui::frame(at, DSN_COLOR_DARK_GRAY, 2, 10);
      ui::Str<8> num;
      num.add(i + 1);
      ui::text(ui::Rect{at.x, at.y + 8, at.w, lhTitle + 4}, num.c_str(), DSN_FONT_TITLE, DSN_ALIGN_CENTER, 1, 0);
      ui::text(ui::Rect{at.x, at.y + at.h - lhSmall - 8, at.w, lhSmall + 4}, "MASTER", DSN_FONT_SMALL,
               DSN_ALIGN_CENTER, 1, 0);
      continue;
    }
    const int option = optionForSeat(i);
    const bool active = chosen == i;
    if (active) {
      roundFill(at, DSN_COLOR_BLACK, 10);
      ui::Str<8> num;
      num.add(i + 1);
      ui::text(at, num.c_str(), DSN_FONT_TITLE, DSN_ALIGN_CENTER, 1,
               static_cast<uint8_t>(DSN_TEXT_BOLD | DSN_TEXT_INVERTED));
    } else {
      drawChip(at, i + 1, false);
    }
    if (option == voteCursor) {
      ui::frame(ui::Rect{at.x - 4, at.y - 4, at.w + 8, at.h + 8}, DSN_COLOR_BLACK, 3, 14);
    }
  }

  const int nobodyY = gridY + 2 * chip + kChipGap + 16;
  voteNobody = ui::Rect{m, nobodyY, avail, 52};
  const bool nobodyActive = chosen == insider::kNoInsider;
  if (nobodyActive) {
    roundFill(voteNobody, DSN_COLOR_BLACK, 12);
    ui::frame(voteNobody, DSN_COLOR_BLACK, 2, 12);
    ui::text(voteNobody, "NOBODY WAS", DSN_FONT_BODY, DSN_ALIGN_CENTER, 1,
             static_cast<uint8_t>(DSN_TEXT_BOLD | DSN_TEXT_INVERTED));
  } else {
    ui::frame(voteNobody, DSN_COLOR_BLACK, 2, 12);
    ui::text(voteNobody, "NOBODY WAS", DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
  }
  if (voteCursor == voteOptionCount() - 1) {
    ui::frame(ui::Rect{voteNobody.x - 4, voteNobody.y - 4, voteNobody.w + 8, voteNobody.h + 8}, DSN_COLOR_BLACK, 3,
              14);
  }

  ui::text(ui::Rect{m, voteConfirm.y - lhSmall - 14, avail, lhSmall + 4}, "SOMETIMES THE ROLE WAS NEVER DEALT.",
           DSN_FONT_SMALL, DSN_ALIGN_CENTER, 1, 0);
  ui::hints("Menu\nSelect\nPrev\nNext");
}

void drawReveal() {
  title("INSIDER");
  const int w = ui::width();
  const int m = margin();
  const int avail = w - 2 * m;
  const int lhBody = ui::lineHeight(DSN_FONT_BODY);
  const int lhSmall = ui::lineHeight(DSN_FONT_SMALL);
  const int top = topY();
  const int bottom = bottomY();

  const bool hadInsider = round.insiderSeat() != insider::kNoInsider;
  const char* verdict = "TIME UP";
  if (outcome == insider::Outcome::Won) {
    verdict = hadInsider ? "CAUGHT" : "NOBODY, AND YOU KNEW IT";
  } else if (outcome == insider::Outcome::Lost) {
    verdict = hadInsider ? "THEY GOT AWAY" : "THERE WAS NOBODY";
  }

  const ui::Rect capsule{m, top, avail, 80};
  roundFill(capsule, DSN_COLOR_BLACK, 16);
  const uint8_t verdictFont = fittedFont(verdict, avail - 24);
  const int verdictH = textHeight(verdictFont);
  ui::text(ui::Rect{capsule.x + 12, capsule.y + (capsule.h - verdictH) / 2, capsule.w - 24, verdictH}, verdict,
           verdictFont, DSN_ALIGN_CENTER, 1, static_cast<uint8_t>(DSN_TEXT_BOLD | DSN_TEXT_INVERTED));
  int y = capsule.y + capsule.h + 20;

  if (hadInsider) {
    ui::text(ui::Rect{m, y, avail, lhSmall + 4}, "THE INSIDER WAS", DSN_FONT_SMALL, DSN_ALIGN_CENTER, 1,
             DSN_TEXT_BOLD);
    y += lhSmall + 10;
    drawChip(ui::Rect{m + (avail - 96) / 2, y, 96, 96}, round.insiderSeat() + 1, true);
    y += 96 + 14;
  } else {
    ui::text(ui::Rect{m, y, avail, lhBody * 2 + 8}, "THERE WAS NO INSIDER.\nTHE ROLE WAS NEVER DEALT.", DSN_FONT_BODY,
             DSN_ALIGN_CENTER, 2, DSN_TEXT_BOLD);
    y += lhBody * 2 + 8 + 14;
  }

  if (outcome == insider::Outcome::Lost) {
    ui::Str<40> said;
    if (accused == insider::kNoInsider) {
      said.add("YOU SAID NOBODY");
    } else {
      said.add("YOU ACCUSED PLAYER ").add(accused + 1);
    }
    ui::text(ui::Rect{m, y, avail, lhBody + 6}, said.c_str(), DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, 0);
    y += lhBody + 10;
  }

  y += 18;
  ui::text(ui::Rect{m, y, avail, lhSmall + 4}, "THE WORD WAS", DSN_FONT_SMALL, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
  y += lhSmall + 12;
  const char* word = round.secretWord();
  const uint8_t wordFont = fittedFont(word, avail - 32);
  ui::text(ui::Rect{m + 16, y, avail - 32, textHeight(wordFont)}, word, wordFont, DSN_ALIGN_CENTER, 1,
           DSN_TEXT_BOLD);

  const int btnH = 60;
  const int btnGap = 12;
  const int halfW = (avail - btnGap) / 2;
  const int btnY = bottom - btnH;
  revealAgain = ui::Rect{m, btnY, halfW, btnH};
  revealMenu = ui::Rect{m + halfW + btnGap, btnY, avail - halfW - btnGap, btnH};
  drawSelectable(revealAgain, "DEAL AGAIN", revealSelected == 0);
  drawSelectable(revealMenu, "BACK TO MENU", revealSelected == 1);
  ui::hints("Menu\nSelect\nPrev\nNext");
}

void draw() {
  dsn_clear();
  switch (view) {
    case View::Menu:
      drawMenu();
      break;
    case View::HowTo:
      drawHowTo();
      break;
    case View::Pass:
      drawPass();
      break;
    case View::Questions:
      drawQuestions();
      break;
    case View::Vote:
      drawVote();
      break;
    case View::Reveal:
      drawReveal();
      break;
  }
  dsn_refresh();
}

// ---- Input ------------------------------------------------------------------

void changePlayers(const int delta) {
  const int next = players + delta;
  if (next < insider::kMinPlayers || next > insider::kMaxPlayers) return;
  players = next;
  saveState();
}

bool activateMenu(const int item) {
  if (item == 0) {
    changePlayers(-1);
    return true;
  }
  if (item == 1) {
    changePlayers(1);
    return true;
  }
  if (item == 2) {
    dealRound();
    return true;
  }
  if (item == 3) {
    howToPage = 0;
    view = View::HowTo;
    return true;
  }
  return false;
}

bool onMenu(const uint32_t type, const int x, const int y) {
  if (menuSelected < 0 || menuSelected >= kMenuItems) menuSelected = 0;
  if (type == DSN_EV_PREV) {
    menuSelected = (menuSelected + kMenuItems - 1) % kMenuItems;
    return true;
  }
  if (type == DSN_EV_NEXT) {
    menuSelected = (menuSelected + 1) % kMenuItems;
    return true;
  }
  if (type == DSN_EV_CONFIRM) return activateMenu(menuSelected);
  if (type == DSN_EV_TAP) {
    if (menuMinus.contains(x, y)) {
      menuSelected = 0;
      return activateMenu(0);
    }
    if (menuPlus.contains(x, y)) {
      menuSelected = 1;
      return activateMenu(1);
    }
    if (menuDeal.contains(x, y)) {
      menuSelected = 2;
      return activateMenu(2);
    }
    if (menuHow.contains(x, y)) {
      menuSelected = 3;
      return activateMenu(3);
    }
  }
  return false;
}

bool onHowTo(const uint32_t type) {
  if (type == DSN_EV_BACK) {
    goMenu();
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
      goMenu();
    }
    return true;
  }
  return false;
}

bool onPass(const uint32_t type, const int x, const int y) {
  if (type == DSN_EV_BACK) {
    goMenu();
    return true;
  }
  if (type == DSN_EV_CONFIRM) {
    advancePass();
    return true;
  }
  if (type == DSN_EV_TAP) {
    if (!revealed || passAction.contains(x, y)) {
      advancePass();
      return true;
    }
  }
  return false;
}

bool onQuestions(const uint32_t type, const int x, const int y) {
  if (type == DSN_EV_BACK) {
    goMenu();
    return true;
  }
  if (type == DSN_EV_CONFIRM || (type == DSN_EV_TAP && questionsButton.contains(x, y))) {
    goVote();
    return true;
  }
  return false;
}

bool onVote(const uint32_t type, const int x, const int y) {
  if (type == DSN_EV_BACK) {
    goMenu();
    return true;
  }
  if (type == DSN_EV_PREV) {
    voteCursor = (voteCursor + voteItemCount() - 1) % voteItemCount();
    return true;
  }
  if (type == DSN_EV_NEXT) {
    voteCursor = (voteCursor + 1) % voteItemCount();
    return true;
  }
  if (type == DSN_EV_CONFIRM) {
    if (voteCursor == voteConfirmIndex()) return commitVote();
    if (voteCursor >= 0 && voteCursor < voteOptionCount()) {
      chosen = targetForOption(voteCursor);
      voteCursor = voteConfirmIndex();
      return true;
    }
    return false;
  }
  if (type == DSN_EV_TAP) {
    const int master = round.masterSeat();
    for (int i = 0; i < round.players(); ++i) {
      if (i == master) continue;
      if (voteSeats[i].contains(x, y)) {
        chosen = i;
        voteCursor = voteConfirmIndex();
        return true;
      }
    }
    if (voteNobody.contains(x, y)) {
      chosen = insider::kNoInsider;
      voteCursor = voteConfirmIndex();
      return true;
    }
    if (voteConfirm.contains(x, y)) return commitVote();
  }
  return false;
}

bool onReveal(const uint32_t type, const int x, const int y) {
  if (type == DSN_EV_BACK) {
    goMenu();
    return true;
  }
  if (type == DSN_EV_PREV || type == DSN_EV_NEXT) {
    revealSelected = (revealSelected + 1) % kRevealItems;
    return true;
  }
  if (type == DSN_EV_CONFIRM) {
    if (revealSelected == 0) {
      dealRound();
    } else {
      goMenu();
    }
    return true;
  }
  if (type == DSN_EV_TAP) {
    if (revealAgain.contains(x, y)) {
      dealRound();
      return true;
    }
    if (revealMenu.contains(x, y)) {
      goMenu();
      return true;
    }
  }
  return false;
}

bool handleEvent(const uint32_t ev) {
  const uint32_t type = DSN_EV_TYPE(ev);
  const int x = static_cast<int>(DSN_EV_X(ev));
  const int y = static_cast<int>(DSN_EV_Y(ev));
  switch (view) {
    case View::Menu:
      return onMenu(type, x, y);
    case View::HowTo:
      return onHowTo(type);
    case View::Pass:
      return onPass(type, x, y);
    case View::Questions:
      return onQuestions(type, x, y);
    case View::Vote:
      return onVote(type, x, y);
    case View::Reveal:
      return onReveal(type, x, y);
  }
  return false;
}

}  // namespace

int main() {
  uint32_t seed = 0;
  if (dsn_random_bytes(&seed, static_cast<uint32_t>(sizeof seed)) < 0 || seed == 0) {
    seed = dsn_random();
  }
  if (seed == 0) seed = 0x9E3779B9u;
  rngState = seed;
  loadAll();

  bool redraw = true;
  for (;;) {
    if (redraw) {
      draw();
      redraw = false;
    }
    if (view == View::Questions) {
      if (secondsLeft() <= 0) {
        accused = insider::kNoInsider;
        settle(insider::Outcome::OutOfTime);
        redraw = true;
        continue;
      }
      const uint32_t ev = dsn_wait_event_timeout(250);
      if (ev == 0u) {
        if (startSec == 0) elapsedFallbackMs += 250u;
        if (secondsLeft() <= 0) {
          accused = insider::kNoInsider;
          settle(insider::Outcome::OutOfTime);
          redraw = true;
          continue;
        }
        const int tick = insider::clockTick(secondsLeft());
        if (tick != lastTick) {
          lastTick = tick;
          redraw = true;
        }
        continue;
      }
      redraw = handleEvent(ev);
      continue;
    }

    const uint32_t ev = dsn_wait_event();
    const uint32_t type = DSN_EV_TYPE(ev);
    if (type == DSN_EV_BACK && view == View::Menu) {
      saveState();
      return 0;
    }
    redraw = handleEvent(ev);
  }
}
