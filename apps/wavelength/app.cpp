// Wavelength for CrossDeck: guess where a clue sits on a twenty-slot spectrum.
// The rules, spectrum pairs and save codec are CrossRetro's WavelengthCore,
// WavelengthPairs and WavelengthSave, unchanged; this file owns the screen,
// the button and touch input, and the saved game. GPL-3.0-or-later.
#include "deckpp.h"
#include "logic.h"

namespace wl = wavelength;

namespace {

const char* const kHowTo[] = {
    "ONE PLAYER IS THE CLUE-GIVER. THEY SEE A HIDDEN NUMBER FROM 1 TO 20 ON A SPECTRUM BETWEEN TWO WORDS.",
    "THE CLUE-GIVER SAYS ONE CLUE OUT LOUD THAT SITS AT THAT NUMBER. THEN PASS THE READER TO THE GUESSERS.",
    "THE GUESSERS MOVE THE MARKER ALONG THE STRIP AND LOCK IT IN. EXACT IS 5 POINTS, ONE OFF IS 3, TWO OFF IS 1.",
    "THREE OR MORE PLAYERS SHARE ONE SCORE. THE DEVICE PASSES LEFT EACH ROUND. ROUND ONE IS PRACTICE AND DOES NOT SCORE.",
    "BUTTONS: PREV STEPS DOWN, NEXT STEPS UP, SELECT LOCKS IN OR CONFIRMS. TAP THE STRIP TO PLACE THE MARKER.",
};
constexpr int kHowToCount = 5;

constexpr wl::Mode kMode = wl::Mode::CoOp;

// Same numbering as CrossRetro's activity so the save's screen byte means the
// same thing. Count is not a screen.
enum class View : uint8_t {
  Menu = 0,
  HowTo = 1,
  PassLeft = 2,
  Pick = 3,
  Peek = 4,
  Clue = 5,
  Dial = 6,
  Call = 7,
  Reveal = 8,
  Summary = 9,
  Paused = 10,
  Resume = 11,
  Count = 12,
};
constexpr uint8_t kViewCount = static_cast<uint8_t>(View::Count);

class Game {
 public:
  Game(const uint32_t rngSeed, const uint32_t boot)
      : deck(wl::kPairCountEn), rng(rngSeed), bootId(boot == 0 ? 1u : boot) {}

  int run();

 private:
  // ---- Rules, deck and save state -------------------------------------------
  wl::Deck deck;
  wl::Rng rng;
  wl::Session session;
  wl::Record record;
  uint32_t bootId;

  bool sessionStarted = false;
  View view = View::Menu;
  View pausedFrom = View::Dial;
  View pendingView = View::Menu;
  int resumeMinutesAgo = -1;
  bool resumeRoundInFlight = false;
  int choice[2] = {-1, -1};
  int dealt = 0;
  int spectrum = -1;
  int target = 0;
  int guess = wl::kSlots / 2;
  int lastPoints = 0;
  bool callWasRight = false;
  bool practiceRound = true;
  bool hasPeeked = false;
  bool abandoned = false;
  int abandonedCount = 0;
  char clue[48] = {};

  // ---- UI state --------------------------------------------------------------
  int howToPage = 0;
  int menuSelected = 0;
  int pickSelected = 0;
  int pauseSelected = 0;
  int summarySelected = 0;
  int resumeSelected = 0;

  ui::Rect passRect = {};
  ui::Rect goRect = {};
  ui::Rect typeRect = {};
  ui::Rect startRect = {};
  ui::Rect lockRect = {};
  ui::Rect nextRect = {};
  ui::Rect menuRows[3] = {};
  ui::Rect pickRects[2] = {};
  ui::Rect summaryRows[2] = {};
  ui::Rect pauseRows[2] = {};
  ui::Rect resumeRows[2] = {};

  int stripX = 0;
  int stripW = 0;
  int stripTop = 0;
  int stripBottom = 0;

  // ---- Persistence -----------------------------------------------------------
  static uint32_t nowOrZero() {
    const int32_t t = dsn_time();
    return t > 0 ? static_cast<uint32_t>(t) : 0u;
  }

  static bool committed(const View v) {
    return v != View::Menu && v != View::HowTo && v != View::PassLeft && v != View::Pick && v != View::Summary &&
           v != View::Paused && v != View::Resume && v != View::Call;
  }

  bool resumable(const View v, const wl::Saved& s) const {
    switch (v) {
      case View::Peek:
      case View::Clue:
      case View::Dial:
      case View::Reveal:
        return s.spectrum >= 0 && s.spectrum < wl::kPairCountEn && s.target >= 1 && s.target <= wl::kSlots &&
               s.guess >= 1 && s.guess <= wl::kSlots;
      case View::Pick:
        return s.dealt > 0 && s.choice[0] >= 0 && s.choice[0] < wl::kPairCountEn &&
               (s.dealt < 2 || (s.choice[1] >= 0 && s.choice[1] < wl::kPairCountEn));
      case View::Paused:
        return s.resumeScreen < kViewCount && s.resumeScreen != static_cast<uint8_t>(View::Paused) &&
               resumable(static_cast<View>(s.resumeScreen), s);
      case View::PassLeft:
      case View::Menu:
        return true;
      case View::HowTo:
      case View::Summary:
      case View::Resume:
      case View::Call:
      default:
        return false;
    }
  }

  void loadState() {
    uint8_t bytes[wl::kSaveBytes] = {};
    const int read = store::load("wavelength.sav", bytes, static_cast<unsigned>(sizeof bytes));
    if (read <= 0) return;
    wl::Saved saved;
    if (!wl::unpack(bytes, static_cast<size_t>(read), saved)) return;

    record = saved.record;
    deck.forgetSeen();
    for (int i = 0; i < wl::kPairCountEn && i < wl::kMaxPairs; ++i) {
      if ((saved.seen[i / 32] & (1u << (i % 32))) != 0) deck.markSeen(i);
    }

    session = saved.session;
    sessionStarted = saved.sessionStarted;
    abandonedCount = saved.abandoned;

    const View wanted = saved.screen < kViewCount ? static_cast<View>(saved.screen) : View::Menu;
    if (!resumable(wanted, saved)) {
      view = View::Menu;
      practiceRound = session.isPractice();
    } else {
      view = wanted;
      pausedFrom = saved.resumeScreen < kViewCount ? static_cast<View>(saved.resumeScreen) : View::Dial;
      spectrum = saved.spectrum;
      choice[0] = saved.choice[0];
      choice[1] = saved.choice[1];
      dealt = saved.dealt;
      target = saved.target;
      guess = saved.guess >= 1 ? saved.guess : wl::kSlots / 2;
      lastPoints = saved.lastPoints;
      hasPeeked = saved.hasPeeked;
      practiceRound = saved.practiceRound;
      callWasRight = saved.callWasRight;
      abandoned = saved.abandonedRound;
    }

    const wl::Resume verdict = wl::resumeFor(saved, bootId);
    if (verdict == wl::Resume::Ask) {
      pendingView = view;
      const View under = pendingView == View::Paused ? pausedFrom : pendingView;
      resumeRoundInFlight = committed(under);
      resumeMinutesAgo = wl::minutesSince(saved.savedAt, nowOrZero());
      view = View::Resume;
      resumeSelected = 0;
    }
  }

  void saveState() {
    if (view == View::Resume) return;
    wl::Saved saved;
    saved.record = record;
    for (int i = 0; i < wl::kPairCountEn && i < wl::kMaxPairs; ++i) {
      if (deck.isSeen(i)) saved.seen[i / 32] |= (1u << (i % 32));
    }
    saved.session = session;
    saved.sessionStarted = sessionStarted;
    saved.abandoned = static_cast<uint16_t>(abandonedCount);
    saved.bootId = bootId;
    saved.savedAt = nowOrZero();
    saved.screen = static_cast<uint8_t>(view);
    saved.resumeScreen = static_cast<uint8_t>(pausedFrom);
    saved.spectrum = static_cast<int16_t>(spectrum);
    saved.choice[0] = static_cast<int16_t>(choice[0]);
    saved.choice[1] = static_cast<int16_t>(choice[1]);
    saved.dealt = static_cast<uint8_t>(dealt);
    saved.target = static_cast<uint8_t>(target);
    saved.guess = static_cast<uint8_t>(guess);
    saved.lastPoints = static_cast<uint8_t>(lastPoints);
    saved.hasPeeked = hasPeeked;
    saved.practiceRound = practiceRound;
    saved.callWasRight = callWasRight;
    saved.abandonedRound = abandoned;

    uint8_t bytes[wl::kSaveBytes] = {};
    const size_t written = wl::pack(saved, bytes, sizeof bytes);
    if (written == 0) return;
    store::save("wavelength.sav", bytes, static_cast<unsigned>(written));
  }

  // ---- State changes ---------------------------------------------------------
  bool go(const View next) {
    view = next;
    if (next == View::Pick) pickSelected = 0;
    if (next == View::HowTo) howToPage = 0;
    if (next == View::Summary) summarySelected = 0;
    if (next == View::Paused) pauseSelected = 0;
    saveState();
    return true;
  }

  bool sessionInProgress() const { return sessionStarted && session.round > 1; }
  int menuRowCount() const { return sessionInProgress() ? 3 : 2; }

  bool deal() {
    dealt = deck.dealChoice(rng, choice);
    if (dealt == 0) {
      deck.forgetSeen();
      dealt = deck.dealChoice(rng, choice);
    }
    if (dealt <= 0) {
      choice[0] = -1;
      choice[1] = -1;
      return go(View::Menu);
    }
    return go(View::Pick);
  }

  bool choose(const int which) {
    if (which < 0 || which >= dealt) return false;
    spectrum = choice[which];
    deck.markSeen(spectrum);
    target = wl::drawTarget(rng);
    hasPeeked = false;
    abandoned = false;
    guess = wl::kSlots / 2;
    clue[0] = '\0';
    practiceRound = session.isPractice();
    return go(View::Peek);
  }

  bool startRound() {
    sessionStarted = true;
    practiceRound = session.isPractice();
    abandoned = false;
    return go(View::PassLeft);
  }

  bool nextRound() {
    practiceRound = session.isPractice();
    abandoned = false;
    return go(View::PassLeft);
  }

  bool setGuess(const int slot) {
    if (slot < 1 || slot > wl::kSlots) return false;
    if (slot == guess) return false;
    guess = slot;
    saveState();
    return true;
  }

  bool step(const int delta) {
    const int next = guess + delta;
    if (next < 1 || next > wl::kSlots) return false;
    guess = next;
    saveState();
    return true;
  }

  bool makeCall(const wl::Call call) {
    callWasRight = wl::endCallCorrect(guess, target, call);
    const bool wasPractice = session.isPractice();
    lastPoints = session.record(guess, target, call, kMode);
    if (!wasPractice) {
      record.add(guess, target, call, kMode);
      const int avg = session.averageTenths();
      if (avg > record.bestRoundTenths) record.bestRoundTenths = static_cast<uint16_t>(avg);
    }
    return go(View::Reveal);
  }

  bool lockIn() { return makeCall(wl::Call::TowardTop); }

  void startNewSession() {
    session = wl::Session{};
    abandonedCount = 0;
    sessionStarted = false;
    practiceRound = true;
    guess = wl::kSlots / 2;
    spectrum = -1;
    target = 0;
    dealt = 0;
    choice[0] = -1;
    choice[1] = -1;
    hasPeeked = false;
    abandoned = false;
    lastPoints = 0;
    callWasRight = false;
    pausedFrom = View::Dial;
    clue[0] = '\0';
  }

  bool typeClue() {
    char buf[48] = {};
    const int n = dsn_text_input("CLUE", 4, buf, static_cast<uint32_t>(sizeof buf - 1));
    if (n <= 0) return false;
    int len = n;
    if (len > static_cast<int>(sizeof clue) - 1) len = static_cast<int>(sizeof clue) - 1;
    for (int i = 0; i < len; ++i) clue[i] = buf[i];
    clue[len] = '\0';
    return true;
  }

  // ---- Shared drawing helpers ------------------------------------------------
  static int margin() { return ui::width() < 400 ? 12 : 24; }
  int topY() const { return 12 + ui::lineHeight(DSN_FONT_TITLE) + 8; }
  int bottomY() const { return ui::height() - ui::hintBand() - 8; }

  void title(const char* s) const {
    ui::text(ui::Rect{0, 12, ui::width(), ui::lineHeight(DSN_FONT_TITLE)}, s, DSN_FONT_TITLE);
  }

  static void roundRect(const ui::Rect& r, const uint8_t color, const uint8_t radius) {
    dsn_fill_round(static_cast<int16_t>(r.x), static_cast<int16_t>(r.y), static_cast<int16_t>(r.w),
                   static_cast<int16_t>(r.h), color, radius, 15);
  }

  static void drawButton(const ui::Rect& r, const char* label, const bool selected) {
    if (selected) roundRect(r, DSN_COLOR_LIGHT_GRAY, 12);
    ui::frame(r, DSN_COLOR_BLACK, selected ? 3 : 2, 12);
    ui::text(r, label, DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
  }

  template <unsigned N>
  static void addTenths(ui::Str<N>& s, const int tenths) {
    s.add(tenths / 10).add(".").add(tenths % 10);
  }

  wl::Pair pairAt(const int index) const {
    if (index >= 0 && index < wl::kPairCountEn) return wl::kPairsEn[index];
    return wl::Pair{"CHARMING", "ANNOYING"};
  }

  int slotY(const int slot) const {
    if (wl::kSlots <= 1) return stripBottom;
    return stripBottom - (slot - 1) * (stripBottom - stripTop) / (wl::kSlots - 1);
  }

  int slotAt(const int x, const int y) const {
    if (stripBottom <= stripTop) return 0;
    if (x < stripX - 12 || x > stripX + stripW + 12) return 0;
    if (y < stripTop - 12 || y > stripBottom + 12) return 0;
    const int span = stripBottom - stripTop;
    int dy = stripBottom - y;
    if (dy < 0) dy = 0;
    if (dy > span) dy = span;
    int slot = 1 + (dy * (wl::kSlots - 1) + span / 2) / span;
    if (slot < 1) slot = 1;
    if (slot > wl::kSlots) slot = wl::kSlots;
    return slot;
  }

  void drawStrip(const ui::Rect& area, const int guessSlot, const bool showGuess, const int targetSlot,
                 const bool showTarget, const bool showBand) {
    const int lhB = ui::lineHeight(DSN_FONT_BODY);
    const int lhS = ui::lineHeight(DSN_FONT_SMALL);
    const int wordH = lhB * 2 + 4;
    const wl::Pair p = pairAt(spectrum);
    ui::text(ui::Rect{area.x, area.y, area.w, wordH}, p.top, DSN_FONT_BODY, DSN_ALIGN_CENTER, 2, DSN_TEXT_BOLD);
    ui::text(ui::Rect{area.x, area.y + area.h - wordH, area.w, wordH}, p.bottom, DSN_FONT_BODY, DSN_ALIGN_CENTER, 2,
             DSN_TEXT_BOLD);

    int trackX = area.x + 32;
    int trackW = area.w - 32;
    if (trackW < 40) trackW = 40;
    stripX = trackX;
    stripW = trackW;
    int yTop = area.y + wordH + 12;
    int yBot = area.y + area.h - wordH - 12;
    if (yBot <= yTop + 30) yBot = yTop + 30;
    stripTop = yTop;
    stripBottom = yBot;

    const int spacing = stripBottom > stripTop ? (stripBottom - stripTop) / (wl::kSlots - 1) : 8;
    int half = spacing / 3;
    if (half < 4) half = 4;
    if (half > 8) half = 8;
    const int barH = half * 2;

    if (showTarget && showBand) {
      int lo = targetSlot - wl::kBandRadius;
      if (lo < 1) lo = 1;
      int hi = targetSlot + wl::kBandRadius;
      if (hi > wl::kSlots) hi = wl::kSlots;
      int y0 = slotY(hi) - 2;
      int y1 = slotY(lo) + 2;
      if (y0 < stripTop - 8) y0 = stripTop - 8;
      if (y1 > stripBottom + 8) y1 = stripBottom + 8;
      if (y1 > y0) ui::fill(ui::Rect{trackX, y0, trackW, y1 - y0}, DSN_COLOR_LIGHT_GRAY);
    }

    for (int s = 1; s <= wl::kSlots; ++s) {
      const int y = slotY(s);
      dsn_line(static_cast<int16_t>(trackX), static_cast<int16_t>(y), static_cast<int16_t>(trackX + trackW),
               static_cast<int16_t>(y), 1, DSN_COLOR_DARK_GRAY);
      if (s == 1 || s == 5 || s == 10 || s == 15 || s == 20) {
        char num[4];
        deck_itoa(s, num, sizeof num);
        ui::text(ui::Rect{area.x, y - lhS / 2, 28, lhS}, num, DSN_FONT_SMALL, DSN_ALIGN_RIGHT, 1, 0);
      }
    }
    ui::frame(ui::Rect{trackX - 2, stripTop - 10, trackW + 4, stripBottom - stripTop + 20}, DSN_COLOR_BLACK, 2, 0);

    if (showGuess) {
      const int y = slotY(guessSlot);
      dsn_fill_round(static_cast<int16_t>(trackX + 4), static_cast<int16_t>(y - half),
                     static_cast<int16_t>(trackW - 8), static_cast<int16_t>(barH), DSN_COLOR_BLACK,
                     static_cast<uint8_t>(half), 15);
    }
    if (showTarget) {
      const int y = slotY(targetSlot);
      const int frameH = barH + 6;
      ui::frame(ui::Rect{trackX - 5, y - frameH / 2, trackW + 10, frameH}, DSN_COLOR_BLACK, 3, 4);
    }
  }

  // ---- Screens ---------------------------------------------------------------
  void drawMenu() {
    const int w = ui::width();
    const int m = margin();
    const int lhS = ui::lineHeight(DSN_FONT_SMALL);
    const int lhB = ui::lineHeight(DSN_FONT_BODY);
    title("WAVELENGTH");
    int y = topY();
    ui::Str<64> line;
    if (sessionInProgress()) {
      line.add("THIS SESSION: ").add(session.total).add(" PTS IN ").add(session.scoredRounds);
      line.add(session.scoredRounds == 1 ? " ROUND" : " ROUNDS");
    } else {
      line.add("NO SESSION RUNNING");
    }
    ui::text(ui::Rect{m, y, w - 2 * m, lhS + 4}, line.c_str(), DSN_FONT_SMALL);
    y += lhS + 6;
    line.clear();
    line.add("ALL TIME: ").add(record.rounds).add(record.rounds == 1 ? " ROUND, " : " ROUNDS, ");
    if (record.rounds > 0) {
      addTenths(line, record.averageTenths());
    } else {
      line.add("--");
    }
    line.add(" PTS/ROUND");
    ui::text(ui::Rect{m, y, w - 2 * m, lhS + 4}, line.c_str(), DSN_FONT_SMALL);
    y += lhS + 10;
    ui::fill(ui::Rect{m, y, w - 2 * m, 2}, DSN_COLOR_BLACK);

    const int rows = menuRowCount();
    if (menuSelected >= rows || menuSelected < 0) menuSelected = 0;
    const int rowH = lhB + 28;
    const int gap = 14;
    const int total = rows * rowH + (rows - 1) * gap;
    int start = y + 12 + (bottomY() - (y + 12) - total) / 2;
    if (start < y + 12) start = y + 12;
    for (int i = 0; i < rows; ++i) {
      const ui::Rect r{m, start + i * (rowH + gap), w - 2 * m, rowH};
      menuRows[i] = r;
      line.clear();
      if (i == 0) {
        if (sessionInProgress()) {
          line.add("PLAY ROUND ").add(session.round);
        } else {
          line.add("START");
        }
      } else if (i == 1) {
        line.add("HOW TO PLAY");
      } else {
        line.add("SEE THE SCORE SO FAR");
      }
      drawButton(r, line.c_str(), i == menuSelected);
    }
    ui::hints("Exit\nSelect\nUp\nDown");
  }

  void drawPassLeft() {
    const int w = ui::width();
    const int m = margin();
    const int lhS = ui::lineHeight(DSN_FONT_SMALL);
    const int lhB = ui::lineHeight(DSN_FONT_BODY);
    title("PASS LEFT");
    int y = topY();
    ui::Str<64> s;
    if (session.isPractice()) {
      s.add("PRACTICE ROUND");
    } else {
      s.add("ROUND ").add(session.round);
    }
    ui::text(ui::Rect{m, y, w - 2 * m, lhB + 6}, s.c_str(), DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
    y += lhB + 14;
    ui::fill(ui::Rect{m, y, w - 2 * m, 2}, DSN_COLOR_BLACK);
    y += 22;

    passRect = ui::Rect{m, bottomY() - 56, w - 2 * m, 52};
    int barTop = passRect.y - 16;
    ui::Str<128> note;
    if (abandoned) note.add("LAST ROUND ABANDONED. ");
    if (session.scoredRounds > 0) {
      note.add("THIS SESSION: ").add(session.total).add(" PTS IN ").add(session.scoredRounds);
      note.add(session.scoredRounds == 1 ? " ROUND." : " ROUNDS.");
    }
    if (abandonedCount > 0) note.add(" ABANDONED: ").add(abandonedCount).add(".");
    if (note.n > 0) {
      ui::text(ui::Rect{m, barTop - lhS * 2 - 6, w - 2 * m, lhS * 2 + 4}, note.c_str(), DSN_FONT_SMALL,
               DSN_ALIGN_CENTER, 2, 0);
      barTop -= lhS * 2 + 14;
    }
    if (barTop > y + lhB) {
      ui::text(ui::Rect{m, y, w - 2 * m, barTop - y},
               "PASS THE READER TO THE CLUE-GIVER. ONE PLAYER SAYS A CLUE OUT LOUD. THE OTHERS GUESS.",
               DSN_FONT_BODY, DSN_ALIGN_CENTER, 6, 0);
    }
    s.clear();
    if (session.isPractice()) {
      s.add("START PRACTICE");
    } else {
      s.add("START ROUND ").add(session.round);
    }
    drawButton(passRect, s.c_str(), true);
    ui::hints("Menu\nStart\n\n");
  }

  void drawPick() {
    const int w = ui::width();
    const int m = margin();
    const int lhB = ui::lineHeight(DSN_FONT_BODY);
    title("PICK A SPECTRUM");
    int y = topY();
    ui::Str<64> line;
    if (dealt < 2) {
      line.add("CLUE-GIVER: ONLY ONE SPECTRUM LEFT");
    } else {
      line.add("CLUE-GIVER: CHOOSE ONE SPECTRUM");
    }
    if (!session.isPractice()) line.add("  ROUND ").add(session.round);
    ui::text(ui::Rect{m, y, w - 2 * m, lhB * 2 + 4}, line.c_str(), DSN_FONT_BODY, DSN_ALIGN_CENTER, 2,
             DSN_TEXT_BOLD);
    y += lhB * 2 + 10;

    const int cards = dealt > 0 ? dealt : 1;
    if (pickSelected >= cards || pickSelected < 0) pickSelected = 0;
    const int gap = 16;
    int cardH = (bottomY() - y - gap * (cards - 1)) / cards;
    if (cardH > 260) cardH = 260;
    if (cardH < 140) cardH = 140;
    const int totalH = cards * cardH + (cards - 1) * gap;
    int start = y + (bottomY() - y - totalH) / 2;
    if (start < y) start = y;
    for (int i = 0; i < cards; ++i) {
      const ui::Rect r{m, start + i * (cardH + gap), w - 2 * m, cardH};
      pickRects[i] = r;
      const bool sel = i == pickSelected;
      if (sel) roundRect(r, DSN_COLOR_LIGHT_GRAY, 14);
      ui::frame(r, DSN_COLOR_BLACK, sel ? 4 : 2, 14);
      const wl::Pair p = pairAt(choice[i]);
      ui::text(ui::Rect{r.x + 16, r.y + 10, r.w - 32, r.h / 2 - 16}, p.top, DSN_FONT_BODY, DSN_ALIGN_CENTER, 2,
               DSN_TEXT_BOLD);
      ui::fill(ui::Rect{r.x + 24, r.y + r.h / 2, r.w - 48, 2}, DSN_COLOR_DARK_GRAY);
      ui::text(ui::Rect{r.x + 16, r.y + r.h / 2 + 10, r.w - 32, r.h / 2 - 20}, p.bottom, DSN_FONT_BODY,
               DSN_ALIGN_CENTER, 2, DSN_TEXT_BOLD);
    }
    ui::hints("Menu\nPick\nPrev\nNext");
  }

  void drawPeek() {
    const int w = ui::width();
    const int m = margin();
    const int lhS = ui::lineHeight(DSN_FONT_SMALL);
    const int lhB = ui::lineHeight(DSN_FONT_BODY);
    title("WAVELENGTH");
    int y = topY();
    ui::Str<64> s;
    if (session.isPractice()) {
      s.add("PRACTICE");
    } else {
      s.add("ROUND ").add(session.round);
    }
    ui::text(ui::Rect{m, y, w - 2 * m, lhS + 4}, s.c_str(), DSN_FONT_SMALL, DSN_ALIGN_RIGHT, 1, 0);
    ui::text(ui::Rect{m, y, w - 2 * m, lhS + 4}, "CLUE-GIVER ONLY", DSN_FONT_SMALL, DSN_ALIGN_LEFT, 1, 0);
    y += lhS + 6;
    s.clear();
    s.add("YOUR TARGET IS SLOT ").add(target).add(" OF 20");
    ui::text(ui::Rect{m, y, w - 2 * m, lhB + 6}, s.c_str(), DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
    y += lhB + 10;
    goRect = ui::Rect{m, bottomY() - 56, w - 2 * m, 52};
    int stripH = goRect.y - 12 - y;
    if (stripH < 120) stripH = 120;
    drawStrip(ui::Rect{m, y, w - 2 * m, stripH}, 0, false, target, true, false);
    drawButton(goRect, "I HAVE A CLUE", true);
    ui::hints("Pause\nNext\n\n");
  }

  void drawClue() {
    const int w = ui::width();
    const int m = margin();
    const int lhS = ui::lineHeight(DSN_FONT_SMALL);
    const int lhB = ui::lineHeight(DSN_FONT_BODY);
    title("SAY YOUR CLUE");
    int y = topY();
    ui::Str<64> s;
    if (session.isPractice()) {
      s.add("PRACTICE");
    } else {
      s.add("ROUND ").add(session.round);
    }
    ui::text(ui::Rect{m, y, w - 2 * m, lhS + 4}, s.c_str(), DSN_FONT_SMALL, DSN_ALIGN_RIGHT, 1, 0);
    ui::text(ui::Rect{m, y, w - 2 * m, lhS + 4}, "CLUE-GIVER", DSN_FONT_SMALL, DSN_ALIGN_LEFT, 1, 0);
    y += lhS + 8;
    ui::text(ui::Rect{m, y, w - 2 * m, lhB * 3 + 8},
             "SAY ONE CLUE OUT LOUD THAT SITS AT YOUR TARGET, THEN PASS THE READER TO THE GUESSERS.",
             DSN_FONT_BODY, DSN_ALIGN_CENTER, 3, DSN_TEXT_BOLD);
    y += lhB * 3 + 16;
    const wl::Pair p = pairAt(spectrum);
    ui::text(ui::Rect{m, y, w - 2 * m, lhB * 2 + 4}, p.top, DSN_FONT_BODY, DSN_ALIGN_CENTER, 2, DSN_TEXT_BOLD);
    y += lhB * 2 + 12;
    ui::text(ui::Rect{m, y, w - 2 * m, lhB * 2 + 4}, p.bottom, DSN_FONT_BODY, DSN_ALIGN_CENTER, 2, DSN_TEXT_BOLD);
    y += lhB * 2 + 16;
    if (clue[0] != '\0') {
      s.clear();
      s.add("TYPED CLUE: ").add(clue);
      ui::text(ui::Rect{m, y, w - 2 * m, lhS * 2 + 4}, s.c_str(), DSN_FONT_SMALL, DSN_ALIGN_CENTER, 2, 0);
    }
    startRect = ui::Rect{m, bottomY() - 56, w - 2 * m, 52};
    typeRect = ui::Rect{m, startRect.y - 12 - 46, w - 2 * m, 46};
    drawButton(typeRect, "TYPE CLUE", false);
    drawButton(startRect, "START GUESSING", true);
    ui::hints("Pause\nStart\n\n");
  }

  void drawDial() {
    const int w = ui::width();
    const int m = margin();
    const int lhS = ui::lineHeight(DSN_FONT_SMALL);
    title("WAVELENGTH");
    int y = topY();
    ui::Str<64> s;
    if (session.isPractice()) {
      s.add("PRACTICE");
    } else {
      s.add("ROUND ").add(session.round);
    }
    ui::text(ui::Rect{m, y, w - 2 * m, lhS + 4}, s.c_str(), DSN_FONT_SMALL, DSN_ALIGN_RIGHT, 1, 0);
    ui::text(ui::Rect{m, y, w - 2 * m, lhS + 4}, "WHERE DOES THE CLUE SIT?", DSN_FONT_SMALL, DSN_ALIGN_LEFT, 1, 0);
    y += lhS + 6;
    if (clue[0] != '\0') {
      s.clear();
      s.add("CLUE: ").add(clue);
      ui::text(ui::Rect{m, y, w - 2 * m, lhS * 2 + 4}, s.c_str(), DSN_FONT_SMALL, DSN_ALIGN_CENTER, 2, 0);
      y += lhS * 2 + 4;
    }
    lockRect = ui::Rect{m, bottomY() - 56, w - 2 * m, 52};
    s.clear();
    s.add("LOCK IN AT ").add(guess);
    drawButton(lockRect, s.c_str(), true);
    int stripH = lockRect.y - 12 - y;
    if (stripH < 120) stripH = 120;
    drawStrip(ui::Rect{m, y, w - 2 * m, stripH}, guess, true, 0, false, false);
    ui::hints("Pause\nLock\nLower\nHigher");
  }

  void drawReveal() {
    const int w = ui::width();
    const int m = margin();
    const int lhS = ui::lineHeight(DSN_FONT_SMALL);
    const int lhB = ui::lineHeight(DSN_FONT_BODY);
    const int lhT = ui::lineHeight(DSN_FONT_TITLE);
    title("ROUND RESULT");
    int y = topY();
    ui::Str<64> s;
    if (practiceRound) {
      s.add("PRACTICE ROUND");
    } else if (lastPoints > 0) {
      s.add("+").add(lastPoints).add(lastPoints == 1 ? " POINT" : " POINTS");
    } else {
      s.add("0 POINTS");
    }
    ui::text(ui::Rect{m, y, w - 2 * m, lhT + 4}, s.c_str(), DSN_FONT_TITLE);
    y += lhT + 4;

    int d = guess - target;
    if (d < 0) d = -d;
    s.clear();
    if (practiceRound) {
      s.add("IT DOES NOT SCORE. GUESS ").add(guess).add(", TARGET ").add(target).add(".");
    } else if (d == 0) {
      s.add("EXACT! GUESS ").add(guess).add(" MATCHED THE TARGET.");
    } else if (d == 1) {
      s.add("ONE OFF. GUESS ").add(guess).add(", TARGET ").add(target).add(".");
    } else if (d == 2) {
      s.add("TWO OFF. GUESS ").add(guess).add(", TARGET ").add(target).add(".");
    } else {
      s.add("TOO FAR OFF. GUESS ").add(guess).add(", TARGET ").add(target).add(".");
    }
    ui::text(ui::Rect{m, y, w - 2 * m, lhB * 2 + 4}, s.c_str(), DSN_FONT_BODY, DSN_ALIGN_CENTER, 2, DSN_TEXT_BOLD);
    y += lhB * 2 + 8;

    s.clear();
    s.add("TOTAL: ").add(session.total).add(" PTS IN ").add(session.scoredRounds);
    s.add(session.scoredRounds == 1 ? " SCORED ROUND" : " SCORED ROUNDS");
    ui::text(ui::Rect{m, y, w - 2 * m, lhS + 4}, s.c_str(), DSN_FONT_SMALL, DSN_ALIGN_CENTER, 1, 0);
    y += lhS + 10;

    nextRect = ui::Rect{m, bottomY() - 56, w - 2 * m, 52};
    int stripH = nextRect.y - 12 - y;
    if (stripH < 120) stripH = 120;
    drawStrip(ui::Rect{m, y, w - 2 * m, stripH}, guess, true, target, true, true);
    drawButton(nextRect, "NEXT ROUND", true);
    ui::hints("Menu\nNext\n\n");
  }

  void drawSummary() {
    const int w = ui::width();
    const int m = margin();
    const int lhS = ui::lineHeight(DSN_FONT_SMALL);
    const int lhB = ui::lineHeight(DSN_FONT_BODY);
    const int lhT = ui::lineHeight(DSN_FONT_TITLE);
    title("SCORE");
    int y = topY();
    ui::Str<64> s;
    s.add(session.total);
    ui::text(ui::Rect{m, y, w - 2 * m, lhT + 4}, s.c_str(), DSN_FONT_TITLE);
    y += lhT + 4;
    s.clear();
    s.add(session.total == 1 ? "POINT" : "POINTS").add(" IN ").add(session.scoredRounds);
    s.add(session.scoredRounds == 1 ? " SCORED ROUND" : " SCORED ROUNDS");
    ui::text(ui::Rect{m, y, w - 2 * m, lhB + 6}, s.c_str(), DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
    y += lhB + 6;
    if (abandonedCount > 0) {
      s.clear();
      s.add(abandonedCount).add(" ABANDONED");
      ui::text(ui::Rect{m, y, w - 2 * m, lhS + 4}, s.c_str(), DSN_FONT_SMALL, DSN_ALIGN_CENTER, 1, 0);
      y += lhS + 4;
    }
    y += 6;
    ui::fill(ui::Rect{m, y, w - 2 * m, 2}, DSN_COLOR_BLACK);
    y += 18;

    if (session.scoredRounds > 0) {
      s.clear();
      s.add("THIS SESSION: ");
      addTenths(s, session.averageTenths());
      s.add(" PTS/ROUND");
      ui::text(ui::Rect{m, y, w - 2 * m, lhB + 6}, s.c_str(), DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
      y += lhB + 8;
      s.clear();
      s.add("A GOOD TABLE: ");
      addTenths(s, wl::kGoodTableTenths);
      ui::text(ui::Rect{m, y, w - 2 * m, lhS + 4}, s.c_str(), DSN_FONT_SMALL, DSN_ALIGN_CENTER, 1, 0);
      y += lhS + 12;
    } else {
      ui::text(ui::Rect{m, y, w - 2 * m, lhB * 2 + 4}, "ONLY THE PRACTICE ROUND SO FAR. IT DOES NOT SCORE.",
               DSN_FONT_BODY, DSN_ALIGN_CENTER, 2, 0);
      y += lhB * 2 + 12;
    }
    s.clear();
    s.add("ALL TIME: ").add(record.rounds).add(record.rounds == 1 ? " ROUND, " : " ROUNDS, ");
    if (record.rounds > 0) {
      addTenths(s, record.averageTenths());
    } else {
      s.add("--");
    }
    s.add(" PTS/ROUND");
    ui::text(ui::Rect{m, y, w - 2 * m, lhS + 4}, s.c_str(), DSN_FONT_SMALL, DSN_ALIGN_CENTER, 1, 0);

    const int btnH = 52;
    const int gap = 12;
    summaryRows[0] = ui::Rect{m, bottomY() - 2 * btnH - gap, w - 2 * m, btnH};
    summaryRows[1] = ui::Rect{m, bottomY() - btnH, w - 2 * m, btnH};
    s.clear();
    s.add("PLAY ROUND ").add(session.round);
    drawButton(summaryRows[0], s.c_str(), summarySelected == 0);
    drawButton(summaryRows[1], "END THE SESSION", summarySelected == 1);
    ui::hints("Menu\nSelect\nUp\nDown");
  }

  void drawPaused() {
    const int w = ui::width();
    const int m = margin();
    const int lhS = ui::lineHeight(DSN_FONT_SMALL);
    const int lhB = ui::lineHeight(DSN_FONT_BODY);
    const int lhT = ui::lineHeight(DSN_FONT_TITLE);
    title("PAUSED");
    int y = topY();
    ui::Str<64> s;
    if (practiceRound) {
      s.add("PRACTICE ROUND");
    } else {
      s.add("ROUND ").add(session.round);
    }
    ui::text(ui::Rect{m, y, w - 2 * m, lhT + 4}, s.c_str(), DSN_FONT_TITLE);
    y += lhT + 8;
    s.clear();
    s.add("THIS SESSION: ").add(session.total).add(" PTS IN ").add(session.scoredRounds);
    s.add(session.scoredRounds == 1 ? " ROUND" : " ROUNDS");
    ui::text(ui::Rect{m, y, w - 2 * m, lhB + 6}, s.c_str(), DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
    y += lhB + 14;
    if (abandonedCount > 0) {
      s.clear();
      s.add("ABANDONED THIS SESSION: ").add(abandonedCount);
      ui::text(ui::Rect{m, y, w - 2 * m, lhS + 4}, s.c_str(), DSN_FONT_SMALL, DSN_ALIGN_CENTER, 1, 0);
      y += lhS + 10;
    }
    ui::text(ui::Rect{m, y, w - 2 * m, lhB * 3 + 8},
             "KEEP PLAYING TO RETURN TO THE ROUND. ABANDONING PASSES THE READER ON WITHOUT SCORING.",
             DSN_FONT_BODY, DSN_ALIGN_CENTER, 3, 0);
    const int btnH = 52;
    const int gap = 12;
    pauseRows[0] = ui::Rect{m, bottomY() - 2 * btnH - gap, w - 2 * m, btnH};
    pauseRows[1] = ui::Rect{m, bottomY() - btnH, w - 2 * m, btnH};
    drawButton(pauseRows[0], "KEEP PLAYING", pauseSelected == 0);
    drawButton(pauseRows[1], "ABANDON THIS ROUND", pauseSelected == 1);
    ui::hints("Back\nSelect\nUp\nDown");
  }

  void drawResume() {
    const int w = ui::width();
    const int m = margin();
    const int lhS = ui::lineHeight(DSN_FONT_SMALL);
    const int lhB = ui::lineHeight(DSN_FONT_BODY);
    const int lhT = ui::lineHeight(DSN_FONT_TITLE);
    title("WAVELENGTH");
    int y = topY();
    ui::text(ui::Rect{m, y, w - 2 * m, lhB + 6}, "A GAME WAS LEFT UNFINISHED.", DSN_FONT_BODY, DSN_ALIGN_CENTER, 1,
             DSN_TEXT_BOLD);
    y += lhB + 12;
    ui::text(ui::Rect{m, y, w - 2 * m, lhT + 4}, "IS THIS THE SAME GROUP?", DSN_FONT_TITLE);
    y += lhT + 14;
    ui::Str<64> s;
    s.add(session.total).add(session.total == 1 ? " POINT" : " POINTS").add(" IN ").add(session.scoredRounds);
    s.add(session.scoredRounds == 1 ? " ROUND" : " ROUNDS");
    ui::text(ui::Rect{m, y, w - 2 * m, lhB + 6}, s.c_str(), DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
    y += lhB + 8;
    if (resumeMinutesAgo >= 0) {
      s.clear();
      const int mins = resumeMinutesAgo;
      if (mins < 60) {
        s.add("LEFT ").add(mins).add(mins == 1 ? " MINUTE AGO" : " MINUTES AGO");
      } else if (mins < 60 * 24) {
        s.add("LEFT ").add(mins / 60).add(mins < 120 ? " HOUR AGO" : " HOURS AGO");
      } else {
        s.add("LEFT ").add(mins / (60 * 24)).add(mins < 60 * 48 ? " DAY AGO" : " DAYS AGO");
      }
      ui::text(ui::Rect{m, y, w - 2 * m, lhS + 4}, s.c_str(), DSN_FONT_SMALL, DSN_ALIGN_CENTER, 1, 0);
      y += lhS + 6;
    }
    if (resumeRoundInFlight) {
      ui::text(ui::Rect{m, y, w - 2 * m, lhS + 4}, "A ROUND WAS ALREADY IN PLAY.", DSN_FONT_SMALL, DSN_ALIGN_CENTER, 1,
               0);
      y += lhS + 6;
    }
    ui::text(ui::Rect{m, y, w - 2 * m, lhS * 4 + 8},
             "IF IT IS, CARRY ON. THE ROUND AND THE SCORE ARE WAITING. IF IT IS NOT, START A NEW GAME. THAT DROPS "
             "THE SCORE ABOVE; THE ALL-TIME RECORD IS KEPT.",
             DSN_FONT_SMALL, DSN_ALIGN_CENTER, 4, 0);
    const int btnH = 52;
    const int gap = 12;
    resumeRows[0] = ui::Rect{m, bottomY() - 2 * btnH - gap, w - 2 * m, btnH};
    resumeRows[1] = ui::Rect{m, bottomY() - btnH, w - 2 * m, btnH};
    s.clear();
    s.add("CARRY ON ROUND ").add(session.round);
    drawButton(resumeRows[0], s.c_str(), resumeSelected == 0);
    drawButton(resumeRows[1], "START A NEW GAME", resumeSelected == 1);
    ui::hints("Exit\nSelect\nUp\nDown");
  }

  void drawHowTo() {
    const int w = ui::width();
    const int m = margin();
    const int lhS = ui::lineHeight(DSN_FONT_SMALL);
    title("HOW TO PLAY");
    const int top = topY();
    const int pageY = bottomY() - 44;
    ui::text(ui::Rect{m, top + 12, w - 2 * m, pageY - top - 24}, kHowTo[howToPage], DSN_FONT_BODY, DSN_ALIGN_CENTER, 12,
             0);
    ui::Str<64> page;
    page.add(howToPage + 1).add(" / ").add(kHowToCount);
    ui::text(ui::Rect{0, pageY, w, lhS + 4}, page.c_str(), DSN_FONT_SMALL);
    ui::hints("Menu\nNext\nPrev\nNext");
  }

  void draw() {
    dsn_clear();
    switch (view) {
      case View::Menu: drawMenu(); break;
      case View::HowTo: drawHowTo(); break;
      case View::PassLeft: drawPassLeft(); break;
      case View::Pick: drawPick(); break;
      case View::Peek: drawPeek(); break;
      case View::Clue: drawClue(); break;
      case View::Dial: drawDial(); break;
      case View::Reveal: drawReveal(); break;
      case View::Summary: drawSummary(); break;
      case View::Paused: drawPaused(); break;
      case View::Resume: drawResume(); break;
      case View::Call:
      default: drawMenu(); break;
    }
    dsn_refresh();
  }

  // ---- Input -----------------------------------------------------------------
  bool activateMenu(const int row) {
    if (row == 0) return startRound();
    if (row == 1) return go(View::HowTo);
    if (row == 2 && sessionInProgress()) return go(View::Summary);
    return false;
  }

  bool onMenu(const uint32_t type, const int x, const int y) {
    const int rows = menuRowCount();
    if (menuSelected >= rows || menuSelected < 0) menuSelected = 0;
    if (type == DSN_EV_PREV) {
      menuSelected = (menuSelected + rows - 1) % rows;
      return true;
    }
    if (type == DSN_EV_NEXT) {
      menuSelected = (menuSelected + 1) % rows;
      return true;
    }
    if (type == DSN_EV_CONFIRM) return activateMenu(menuSelected);
    if (type == DSN_EV_TAP) {
      for (int i = 0; i < rows; ++i) {
        if (menuRows[i].contains(x, y)) return activateMenu(i);
      }
    }
    return false;
  }

  bool onHowTo(const uint32_t type) {
    if (type == DSN_EV_BACK) return go(View::Menu);
    if (type == DSN_EV_PREV) {
      if (howToPage > 0) {
        --howToPage;
        return true;
      }
      return false;
    }
    if (type == DSN_EV_CONFIRM || type == DSN_EV_NEXT || type == DSN_EV_TAP) {
      ++howToPage;
      if (howToPage >= kHowToCount) return go(View::Menu);
      return true;
    }
    return false;
  }

  bool onPassLeft(const uint32_t type, const int x, const int y) {
    if (type == DSN_EV_BACK) return go(View::Menu);
    if (type == DSN_EV_CONFIRM) return deal();
    if (type == DSN_EV_TAP && passRect.contains(x, y)) return deal();
    return false;
  }

  bool onPick(const uint32_t type, const int x, const int y) {
    if (type == DSN_EV_BACK) return go(View::Menu);
    const int cards = dealt > 0 ? dealt : 1;
    if (pickSelected >= cards || pickSelected < 0) pickSelected = 0;
    if (type == DSN_EV_PREV) {
      if (cards < 2) return false;
      pickSelected = (pickSelected + cards - 1) % cards;
      return true;
    }
    if (type == DSN_EV_NEXT) {
      if (cards < 2) return false;
      pickSelected = (pickSelected + 1) % cards;
      return true;
    }
    if (type == DSN_EV_CONFIRM) return choose(pickSelected);
    if (type == DSN_EV_TAP) {
      for (int i = 0; i < cards; ++i) {
        if (pickRects[i].contains(x, y)) return choose(i);
      }
    }
    return false;
  }

  bool onPeek(const uint32_t type, const int x, const int y) {
    if (type == DSN_EV_BACK) {
      pausedFrom = view;
      return go(View::Paused);
    }
    if (type == DSN_EV_CONFIRM || (type == DSN_EV_TAP && goRect.contains(x, y))) {
      hasPeeked = true;
      return go(View::Clue);
    }
    return false;
  }

  bool onClue(const uint32_t type, const int x, const int y) {
    if (type == DSN_EV_BACK) {
      pausedFrom = view;
      return go(View::Paused);
    }
    if (type == DSN_EV_CONFIRM) return go(View::Dial);
    if (type == DSN_EV_TAP) {
      if (typeRect.contains(x, y)) return typeClue();
      if (startRect.contains(x, y)) return go(View::Dial);
    }
    return false;
  }

  bool onDial(const uint32_t type, const int x, const int y) {
    if (type == DSN_EV_BACK) {
      pausedFrom = view;
      return go(View::Paused);
    }
    if (type == DSN_EV_PREV) return step(-1);
    if (type == DSN_EV_NEXT) return step(1);
    if (type == DSN_EV_CONFIRM) return lockIn();
    if (type == DSN_EV_TAP) {
      if (lockRect.contains(x, y)) return lockIn();
      const int slot = slotAt(x, y);
      if (slot != 0) return setGuess(slot);
    }
    return false;
  }

  bool onReveal(const uint32_t type, const int x, const int y) {
    if (type == DSN_EV_BACK) return go(View::Menu);
    if (type == DSN_EV_CONFIRM || (type == DSN_EV_TAP && nextRect.contains(x, y))) return nextRound();
    return false;
  }

  bool activateSummary(const int which) {
    if (which == 0) {
      abandoned = false;
      practiceRound = session.isPractice();
      return go(View::PassLeft);
    }
    if (which == 1) {
      startNewSession();
      return go(View::Menu);
    }
    return false;
  }

  bool onSummary(const uint32_t type, const int x, const int y) {
    if (type == DSN_EV_BACK) return go(View::Menu);
    if (summarySelected != 0 && summarySelected != 1) summarySelected = 0;
    if (type == DSN_EV_PREV || type == DSN_EV_NEXT) {
      summarySelected = (summarySelected + 1) % 2;
      return true;
    }
    if (type == DSN_EV_CONFIRM) return activateSummary(summarySelected);
    if (type == DSN_EV_TAP) {
      for (int i = 0; i < 2; ++i) {
        if (summaryRows[i].contains(x, y)) return activateSummary(i);
      }
    }
    return false;
  }

  bool activatePause(const int which) {
    if (which == 0) return go(pausedFrom);
    if (which == 1) {
      ++abandonedCount;
      abandoned = true;
      return go(View::PassLeft);
    }
    return false;
  }

  bool onPaused(const uint32_t type, const int x, const int y) {
    if (type == DSN_EV_BACK) return go(pausedFrom);
    if (pauseSelected != 0 && pauseSelected != 1) pauseSelected = 0;
    if (type == DSN_EV_PREV || type == DSN_EV_NEXT) {
      pauseSelected = (pauseSelected + 1) % 2;
      return true;
    }
    if (type == DSN_EV_CONFIRM) return activatePause(pauseSelected);
    if (type == DSN_EV_TAP) {
      for (int i = 0; i < 2; ++i) {
        if (pauseRows[i].contains(x, y)) return activatePause(i);
      }
    }
    return false;
  }

  bool activateResume(const int which) {
    if (which == 0) return go(pendingView);
    if (which == 1) {
      startNewSession();
      return go(View::Menu);
    }
    return false;
  }

  bool onResume(const uint32_t type, const int x, const int y) {
    if (resumeSelected != 0 && resumeSelected != 1) resumeSelected = 0;
    if (type == DSN_EV_PREV || type == DSN_EV_NEXT) {
      resumeSelected = (resumeSelected + 1) % 2;
      return true;
    }
    if (type == DSN_EV_CONFIRM) return activateResume(resumeSelected);
    if (type == DSN_EV_TAP) {
      for (int i = 0; i < 2; ++i) {
        if (resumeRows[i].contains(x, y)) return activateResume(i);
      }
    }
    return false;
  }
};

int Game::run() {
  loadState();
  bool redraw = true;
  for (;;) {
    if (redraw) draw();
    redraw = true;
    const uint32_t ev = dsn_wait_event();
    const uint32_t type = DSN_EV_TYPE(ev);
    const int x = static_cast<int>(DSN_EV_X(ev));
    const int y = static_cast<int>(DSN_EV_Y(ev));
    // Leaving the "whose game is this" question undecided must not stamp this
    // launch on the save: it is asked again next time.
    if (type == DSN_EV_BACK && view == View::Resume) return 0;
    if (type == DSN_EV_BACK && view == View::Menu) {
      saveState();
      return 0;
    }
    switch (view) {
      case View::Menu: redraw = onMenu(type, x, y); break;
      case View::HowTo: redraw = onHowTo(type); break;
      case View::PassLeft: redraw = onPassLeft(type, x, y); break;
      case View::Pick: redraw = onPick(type, x, y); break;
      case View::Peek: redraw = onPeek(type, x, y); break;
      case View::Clue: redraw = onClue(type, x, y); break;
      case View::Dial: redraw = onDial(type, x, y); break;
      case View::Reveal: redraw = onReveal(type, x, y); break;
      case View::Summary: redraw = onSummary(type, x, y); break;
      case View::Paused: redraw = onPaused(type, x, y); break;
      case View::Resume: redraw = onResume(type, x, y); break;
      case View::Call:
      default: redraw = false; break;
    }
  }
}

}  // namespace

int main() {
  uint32_t seed = 0;
  if (dsn_random_bytes(&seed, static_cast<uint32_t>(sizeof seed)) < 0 || seed == 0) {
    seed = dsn_random();
  }
  if (seed == 0) seed = 0x9E3779B9u;
  uint32_t boot = 0;
  if (dsn_random_bytes(&boot, static_cast<uint32_t>(sizeof boot)) < 0 || boot == 0) {
    boot = dsn_random();
  }
  if (boot == 0) boot = 1;
  Game game(seed, boot);
  return game.run();
}
