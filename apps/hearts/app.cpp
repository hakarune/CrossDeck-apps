// Hearts for CrossDeck. The rules and opponents are CrossRetro's HeartsCore
// and HeartsBrain, unchanged; this file lays the table out in portrait, draws
// the cards with the shared suit art, and reads taps and buttons.
// GPL-3.0-or-later.
#include "cards/CardSuits.h"
#include "deckpp.h"
#include "logic.h"

namespace {

enum class Screen : uint8_t { Menu, Play, Score, HowTo };

constexpr int kResults = 64;
constexpr uint8_t kSaveVersion = 1;

// One line of the how-to pages, four pages like CrossRetro's Hearts.
struct HowToPage {
  const char* title;
  const char* lines[5];
};

const HowToPage kHowTo[] = {
    {"WHAT IT COSTS",
     {"EVERY HEART YOU TAKE COSTS ONE.", "THE QUEEN OF SPADES COSTS 13.", "SO 26 POINTS GO OUT EVERY HAND.",
      "LOWEST SCORE WINS, AT 100.", nullptr}},
    {"TAKING A TRICK",
     {"THE TWO OF CLUBS OPENS A HAND.", "FOLLOW THE SUIT LED IF YOU CAN.", "HIGHEST CARD OF THAT SUIT TAKES IT",
      "AND LEADS THE NEXT TRICK.", nullptr}},
    {"THE TWO THAT CATCH PEOPLE",
     {"YOU MAY NOT LEAD A HEART UNTIL", "SOMEBODY HAS DISCARDED ONE.", "ON TRICK ONE, NO HEART AND NO",
      "QUEEN, UNLESS THAT IS ALL YOU HOLD.", "A DIM CARD IS ONE THE RULES REFUSE."}},
    {"PASSING, AND THE MOON",
     {"EACH HAND YOU PASS THREE CARDS:", "LEFT, RIGHT, ACROSS, THEN NOBODY.", "TAKE ALL 26 AND YOU SCORE NOTHING",
      "WHILE EVERYONE ELSE TAKES 26.", "THAT IS THE MOON. IT IS RARE."}},
};
constexpr int kHowToCount = static_cast<int>(sizeof(kHowTo) / sizeof(kHowTo[0]));

// Plain structs with no default member initializers: globals of these stay
// zero-initialized and need no global constructor at start-up.
struct Results {
  uint8_t last[kResults];
  uint8_t count;
};

struct Hit {
  int x;
  int y;
  int w;
  int h;
};

// The game lives in raw storage and is constructed by main: Hearts' Game has
// default member initializers, which would otherwise emit a global constructor
// the runtime never runs.
alignas(hearts::Game) uint8_t gameStore[sizeof(hearts::Game)];

hearts::Game& G() { return *reinterpret_cast<hearts::Game*>(gameStore); }

Results results;
bool hasGame = false;
bool sharp = true;
Screen screen = Screen::Menu;
int menuSelected = 0;
int howToPage = 0;
bool confirmingNew = false;
uint32_t rng = 1;

bool picked[hearts::kHandSize];
int pickedCount = 0;
int cursor = 0;
const char* refused = nullptr;

char statusBuf[128];
char subBuf[96];

Hit handHit[hearts::kHandSize];
int handHitCount = 0;
Hit passSlotHit[3];
int passSlotIndex[3];
Hit passButtonHit;
bool hasPassButton = false;
Hit menuButtonHit;
bool hasMenuButton = false;
Hit menuRowHit[4];
int menuRowCount = 0;
Hit scoreNextHit;

int top() { return 12 + ui::lineHeight(DSN_FONT_TITLE) + 8; }
int bottom() { return ui::height() - ui::hintBand() - 8; }

void title(const char* text) {
  ui::text(ui::Rect{0, 12, ui::width(), ui::lineHeight(DSN_FONT_TITLE)}, text, DSN_FONT_TITLE, DSN_ALIGN_CENTER, 1, 0);
}

void roundFill(const ui::Rect& r, const uint8_t color, const uint8_t radius) {
  dsn_fill_round(static_cast<int16_t>(r.x), static_cast<int16_t>(r.y), static_cast<int16_t>(r.w),
                 static_cast<int16_t>(r.h), color, radius, 15);
}

Hit toHit(const ui::Rect& r) {
  Hit h;
  h.x = r.x;
  h.y = r.y;
  h.w = r.w;
  h.h = r.h;
  return h;
}

bool hitAt(const Hit& h, const int x, const int y) {
  return x >= h.x && y >= h.y && x < h.x + h.w && y < h.y + h.h;
}

// ---- Words ---------------------------------------------------------------------

const char* seatName(const hearts::Seat seat) {
  switch (seat) {
    case hearts::Seat::South:
      return "YOU";
    case hearts::Seat::West:
      return "WEST";
    case hearts::Seat::North:
      return "NORTH";
    case hearts::Seat::East:
      return "EAST";
  }
  return "?";
}

const char* takesVerb(const hearts::Seat seat) { return seat == hearts::Seat::South ? "TAKE" : "TAKES"; }

const char* passName(const hearts::Pass pass) {
  switch (pass) {
    case hearts::Pass::Left:
      return "LEFT";
    case hearts::Pass::Right:
      return "RIGHT";
    case hearts::Pass::Across:
      return "ACROSS";
    case hearts::Pass::Hold:
      return "NOBODY";
  }
  return "?";
}

const char* placeLabel(const int place) {
  switch (place) {
    case 1:
      return "1ST";
    case 2:
      return "2ND";
    case 3:
      return "3RD";
    case 4:
      return "4TH";
    default:
      return "-";
  }
}

char seatInitial(const hearts::Seat seat) {
  switch (seat) {
    case hearts::Seat::South:
      return 'Y';
    case hearts::Seat::West:
      return 'W';
    case hearts::Seat::North:
      return 'N';
    case hearts::Seat::East:
      return 'E';
  }
  return '?';
}

hearts::Skill skill() { return sharp ? hearts::Skill::Sharp : hearts::Skill::Rookie; }

// ---- Files ---------------------------------------------------------------------

void saveSkill() {
  const uint8_t v = sharp ? 1 : 0;
  store::save("level.bin", &v, 1);
}

void recordResult(const int place) {
  if (results.count >= kResults) {
    for (int i = 1; i < kResults; ++i) results.last[i - 1] = results.last[i];
    results.count = static_cast<uint8_t>(kResults - 1);
  }
  results.last[results.count++] = static_cast<uint8_t>(place);
  store::save("results.bin", &results, sizeof results);
}

void saveGame() {
  if (!hasGame) return;
  uint8_t buf[1 + sizeof(hearts::Game)];
  buf[0] = kSaveVersion;
  deck_memcpy(buf + 1, &G(), sizeof(hearts::Game));
  store::save("game.bin", buf, sizeof buf);
}

bool loadGame() {
  uint8_t buf[1 + sizeof(hearts::Game)];
  if (store::load("game.bin", buf, sizeof buf) != static_cast<int>(sizeof buf)) return false;
  if (buf[0] != kSaveVersion) return false;
  hearts::Game loaded;
  loaded = hearts::Game{};
  deck_memcpy(&loaded, buf + 1, sizeof(hearts::Game));
  if (!hearts::isConsistent(loaded)) return false;
  if (loaded.phase == hearts::Phase::GameOver) return false;
  G() = loaded;
  return true;
}

void loadAll() {
  uint8_t v = 0;
  if (store::load("level.bin", &v, 1) == 1) sharp = v != 0;
  results.count = 0;
  Results tmp;
  if (store::load("results.bin", &tmp, sizeof tmp) == static_cast<int>(sizeof tmp) && tmp.count <= kResults) {
    results = tmp;
  }
  hasGame = loadGame();
}

// ---- Cards ---------------------------------------------------------------------

const freeink::Icon& suitIcon(const uint8_t card, const bool big) {
  switch (cards::suitOf(card)) {
    case cards::Suit::Clubs:
      return big ? icon_clubSolid_46 : icon_clubSolid_18;
    case cards::Suit::Spades:
      return big ? icon_spadeSolid_46 : icon_spadeSolid_18;
    case cards::Suit::Hearts:
      return big ? icon_heartOutline_46 : icon_heartOutline_18;
    default:
      return big ? icon_diamondOutline_46 : icon_diamondOutline_18;
  }
}

void drawIcon(const freeink::Icon& i, const int x, const int y) {
  dsn_bitmap(static_cast<int16_t>(x), static_cast<int16_t>(y), static_cast<int16_t>(i.w), static_cast<int16_t>(i.h),
             i.bits, static_cast<uint32_t>((i.w + 7) / 8 * i.h), i.w, i.h, 0, 0, DSN_COLOR_BLACK, 0);
}

// look: 0 normal, 1 dimmed (the rules refuse it), 2 picked to pass.
void drawCardFace(const ui::Rect& r, const uint8_t card, const int visibleW, const uint8_t look) {
  roundFill(r, look == 1 ? DSN_COLOR_LIGHT_GRAY : DSN_COLOR_WHITE, 5);
  ui::frame(r, DSN_COLOR_BLACK, look == 2 ? 3 : 1, 5);
  const int lh = ui::lineHeight(DSN_FONT_SMALL);
  int rankW = visibleW - 4;
  if (rankW < 8) rankW = 8;
  if (rankW > 30) rankW = 30;
  ui::text(ui::Rect{r.x + 4, r.y + 3, rankW, lh}, cards::rankLabel(cards::rankOf(card)), DSN_FONT_SMALL,
           DSN_ALIGN_LEFT, 1, DSN_TEXT_BOLD);
  drawIcon(suitIcon(card, false), r.x + 4, r.y + 3 + lh + 2);
  if (visibleW >= r.w && r.w >= 54 && r.h >= 84) {
    drawIcon(suitIcon(card, true), r.x + (r.w - 46) / 2, r.y + r.h - 8 - 46);
  }
  if (look == 2) {
    int tabW = visibleW - 8;
    if (tabW > r.w - 8) tabW = r.w - 8;
    if (tabW < 6) tabW = 6;
    ui::fill(ui::Rect{r.x + 4, r.y + r.h - 16, tabW, 7}, DSN_COLOR_BLACK);
  }
}

void drawMiniBack(const ui::Rect& r, const bool inverted) {
  roundFill(r, inverted ? DSN_COLOR_WHITE : DSN_COLOR_DARK_GRAY, 3);
  ui::frame(r, DSN_COLOR_BLACK, 1, 3);
}

int handCardW() { return ui::width() < 440 ? 66 : 76; }
int handCardH() { return handCardW() * 142 / 100; }

// ---- Actions -------------------------------------------------------------------

void focusLegalCursor() {
  const hearts::Hand& hand = G().hands[hearts::seatIndex(hearts::Seat::South)];
  if (G().phase == hearts::Phase::Playing) {
    for (int i = 0; i < hand.count; ++i) {
      if (hearts::isLegalPlay(G(), hearts::Seat::South, hand.at(i))) {
        cursor = i;
        return;
      }
    }
    cursor = 0;
  }
}

void fixCursor() {
  const int count = G().hands[hearts::seatIndex(hearts::Seat::South)].count;
  int limit = count;
  if (G().phase == hearts::Phase::Passing) limit = count + 1;
  if (limit <= 0) {
    cursor = 0;
  } else if (cursor < 0 || cursor >= limit) {
    cursor = 0;
  }
}

void botsPass() {
  if (G().phase != hearts::Phase::Passing) return;
  if (G().passDirection() == hearts::Pass::Hold) return;
  for (int s = 1; s < hearts::kSeats; ++s) {
    if (G().passingCount[s] == hearts::kPassCount) continue;
    hearts::Observation obs;
    hearts::observe(G(), static_cast<hearts::Seat>(s), obs);
    uint8_t three[hearts::kPassCount];
    hearts::decidePass(obs, skill(), rng, three);
    hearts::setPass(G(), static_cast<hearts::Seat>(s), three, hearts::kPassCount);
  }
}

void advanceBots() {
  int guard = 0;
  while (G().phase == hearts::Phase::Playing && G().turn != hearts::Seat::South && guard++ < 16) {
    hearts::Observation obs;
    hearts::observe(G(), G().turn, obs);
    uint8_t card = hearts::decidePlay(obs, skill(), rng);
    if (card == hearts::kNoCard || !hearts::isLegalPlay(G(), G().turn, card)) {
      uint8_t legal[hearts::kHandSize];
      const int n = hearts::legalPlays(G(), G().turn, legal);
      if (n <= 0) break;
      card = legal[0];
    }
    if (!hearts::playCard(G(), card)) break;
  }
}

void startHand() {
  deck_memset(picked, 0, sizeof picked);
  pickedCount = 0;
  refused = nullptr;
  hasPassButton = false;
  cursor = 0;
  if (G().phase == hearts::Phase::Passing) {
    if (G().passDirection() == hearts::Pass::Hold) {
      hearts::commitPass(G());
    } else {
      botsPass();
    }
  }
  if (G().phase == hearts::Phase::Playing) {
    advanceBots();
    focusLegalCursor();
  }
}

void startNewGame() {
  hearts::newGame(G(), rng);
  hasGame = true;
  confirmingNew = false;
  startHand();
  screen = Screen::Play;
  saveGame();
}

void resumeGame() {
  confirmingNew = false;
  refused = nullptr;
  if (G().phase == hearts::Phase::HandOver || G().phase == hearts::Phase::GameOver) {
    screen = Screen::Score;
  } else {
    screen = Screen::Play;
    startHand();
  }
}

void togglePick(const int index) {
  const hearts::Hand& hand = G().hands[hearts::seatIndex(hearts::Seat::South)];
  if (index < 0 || index >= hand.count) return;
  if (picked[index]) {
    picked[index] = false;
    --pickedCount;
  } else if (pickedCount < hearts::kPassCount) {
    picked[index] = true;
    ++pickedCount;
  } else {
    for (int i = 0; i < hand.count; ++i) {
      if (picked[i]) {
        picked[i] = false;
        --pickedCount;
        break;
      }
    }
    picked[index] = true;
    ++pickedCount;
  }
  refused = nullptr;
}

bool submitPass() {
  if (G().phase != hearts::Phase::Passing) return false;
  if (pickedCount != hearts::kPassCount) {
    refused = "PICK THREE CARDS TO PASS";
    return true;
  }
  const hearts::Hand& hand = G().hands[hearts::seatIndex(hearts::Seat::South)];
  uint8_t three[hearts::kPassCount];
  int n = 0;
  for (int i = 0; i < hand.count && n < hearts::kPassCount; ++i) {
    if (picked[i]) three[n++] = hand.at(i);
  }
  if (n != hearts::kPassCount || !hearts::setPass(G(), hearts::Seat::South, three, hearts::kPassCount)) {
    refused = "THE RULES REFUSE THAT";
    return true;
  }
  deck_memset(picked, 0, sizeof picked);
  pickedCount = 0;
  refused = nullptr;
  if (hearts::passReady(G())) hearts::commitPass(G());
  cursor = 0;
  if (G().phase == hearts::Phase::Playing) {
    advanceBots();
    focusLegalCursor();
  }
  saveGame();
  return true;
}

bool playHumanCard(const int index) {
  if (G().phase != hearts::Phase::Playing) return false;
  const hearts::Hand& hand = G().hands[hearts::seatIndex(hearts::Seat::South)];
  if (index < 0 || index >= hand.count) return false;
  const uint8_t card = hand.at(index);
  if (G().turn != hearts::Seat::South) {
    refused = "NOT YOUR TURN YET";
    return true;
  }
  if (!hearts::isLegalPlay(G(), hearts::Seat::South, card)) {
    if (G().firstTrick() && G().trick.empty()) {
      refused = "THE TWO OF CLUBS OPENS";
    } else if (!G().trick.empty() && hand.hasSuit(G().trick.ledSuit()) && cards::suitOf(card) != G().trick.ledSuit()) {
      refused = "YOU STILL HOLD THAT SUIT";
    } else if (G().firstTrick() && hearts::penaltyOf(card) > 0) {
      refused = "NO POINTS ON TRICK ONE";
    } else if (G().trick.empty() && hearts::isHeart(card) && !G().heartsBroken) {
      refused = "HEARTS ARE NOT BROKEN";
    } else {
      refused = "THE RULES REFUSE THAT";
    }
    return true;
  }
  refused = nullptr;
  hearts::playCard(G(), card);
  if (G().phase == hearts::Phase::Playing) {
    advanceBots();
    focusLegalCursor();
  }
  return true;
}

bool continueTrick() {
  if (G().phase != hearts::Phase::TrickTaken) return false;
  refused = nullptr;
  hearts::sweepTrick(G());
  if (G().phase == hearts::Phase::HandOver || G().phase == hearts::Phase::GameOver) {
    cursor = 0;
    screen = Screen::Score;
    if (G().phase == hearts::Phase::GameOver) {
      const int me = hearts::seatIndex(hearts::Seat::South);
      int place = 1;
      for (int s = 0; s < hearts::kSeats; ++s) {
        if (s != me && G().total[s] < G().total[me]) ++place;
      }
      recordResult(place);
      hasGame = false;
      store::remove("game.bin");
    } else {
      saveGame();
    }
    return true;
  }
  if (G().phase == hearts::Phase::Playing) {
    advanceBots();
    focusLegalCursor();
    saveGame();
  }
  return true;
}

void scorePrimary() {
  if (G().phase == hearts::Phase::HandOver) {
    hearts::nextHand(G(), rng);
    startHand();
    screen = Screen::Play;
    saveGame();
  } else if (G().phase == hearts::Phase::GameOver) {
    startNewGame();
  }
}

void leaveToMenu() {
  if (hasGame) saveGame();
  screen = Screen::Menu;
  menuSelected = 0;
  confirmingNew = false;
  refused = nullptr;
  hasPassButton = false;
  cursor = 0;
}

int menuRowsCount() { return hasGame ? 4 : 3; }

const char* menuRowLabel(const int i) {
  if (hasGame) {
    if (i == 0) return "RESUME";
    if (i == 1) return confirmingNew ? "DISCARD IT?" : "NEW GAME";
    if (i == 2) return sharp ? "TABLE: SHARP" : "TABLE: ROOKIE";
    return "HOW TO PLAY";
  }
  if (i == 0) return "PLAY";
  if (i == 1) return sharp ? "TABLE: SHARP" : "TABLE: ROOKIE";
  return "HOW TO PLAY";
}

void menuChoose(const int i) {
  menuSelected = i;
  const int action = hasGame ? i : (i == 0 ? 0 : (i == 1 ? 2 : 3));
  if (action == 0) {
    confirmingNew = false;
    if (hasGame) {
      resumeGame();
    } else {
      startNewGame();
    }
  } else if (action == 1) {
    if (hasGame && !confirmingNew) {
      confirmingNew = true;
    } else {
      confirmingNew = false;
      startNewGame();
    }
  } else if (action == 2) {
    confirmingNew = false;
    sharp = !sharp;
    saveSkill();
  } else {
    confirmingNew = false;
    howToPage = 0;
    screen = Screen::HowTo;
  }
}

// ---- Status lines --------------------------------------------------------------

const char* statusLine() {
  if (refused != nullptr) return refused;
  ui::Str<96> out;
  switch (G().phase) {
    case hearts::Phase::Passing:
      out.add("PICK THREE TO PASS ").add(passName(G().passDirection()));
      break;
    case hearts::Phase::Playing:
      if (G().turn != hearts::Seat::South) {
        out.add(seatName(G().turn)).add(" IS THINKING");
      } else if (G().trick.empty()) {
        out.add(G().firstTrick() ? "LEAD THE TWO OF CLUBS" : "YOUR LEAD");
      } else {
        out.add("FOLLOW ").add(cards::suitName(G().trick.ledSuit()));
      }
      break;
    case hearts::Phase::TrickTaken: {
      const hearts::Seat winner = G().trick.winner();
      const int points = G().trick.points();
      out.add(seatName(winner)).add(" ").add(takesVerb(winner)).add(" IT");
      if (points > 0) {
        out.add(", ").add(points).add(points == 1 ? " POINT" : " POINTS");
      }
      break;
    }
    case hearts::Phase::HandOver:
      out.add("HAND OVER");
      break;
    case hearts::Phase::GameOver:
      out.add("GAME OVER");
      break;
  }
  deck_copy(statusBuf, sizeof statusBuf, out.c_str());
  return statusBuf;
}

const char* subStatusLine() {
  ui::Str<96> out;
  if (G().phase == hearts::Phase::Passing) {
    out.add(pickedCount).add(" OF 3 PICKED");
  } else {
    const bool queenSeen = G().played[static_cast<int>(cards::Suit::Spades) * cards::kRanks + cards::kQueen];
    out.add(G().heartsBroken ? "HEARTS BROKEN" : "HEARTS UNBROKEN");
    out.add("   ").add(queenSeen ? "QUEEN SEEN" : "QUEEN UNSEEN");
  }
  deck_copy(subBuf, sizeof subBuf, out.c_str());
  return subBuf;
}

int takenNow(const int s) {
  int t = G().taken[s];
  if (G().phase == hearts::Phase::TrickTaken && G().trick.count == hearts::kSeats &&
      hearts::seatIndex(G().trick.winner()) == s) {
    t += G().trick.points();
  }
  return t;
}

bool seatOnTurn(const hearts::Seat seat) {
  return G().phase == hearts::Phase::Playing && G().turn == seat;
}

// ---- Drawing: shared chrome ----------------------------------------------------

void drawHeaderMenuButton() {
  const int h = ui::lineHeight(DSN_FONT_SMALL) + 12;
  const int bw = 68;
  const ui::Rect r{ui::width() - 12 - bw, 10, bw, h};
  roundFill(r, DSN_COLOR_WHITE, 8);
  ui::frame(r, DSN_COLOR_BLACK, 1, 8);
  ui::text(r, "MENU", DSN_FONT_SMALL, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
  menuButtonHit = toHit(r);
  hasMenuButton = true;
}

// ---- Drawing: play -------------------------------------------------------------

void drawNorthPlaque(const ui::Rect& r) {
  const hearts::Seat seat = hearts::Seat::North;
  const int s = hearts::seatIndex(seat);
  const bool invert = seatOnTurn(seat);
  const int taken = takenNow(s);
  const int total = G().total[s] + taken;
  roundFill(r, invert ? DSN_COLOR_BLACK : DSN_COLOR_WHITE, 8);
  ui::frame(r, DSN_COLOR_BLACK, invert ? 0 : 1, 8);
  const uint8_t flags = invert ? DSN_TEXT_INVERTED : 0;
  ui::text(ui::Rect{r.x + 12, r.y, r.w / 3, r.h}, "NORTH", DSN_FONT_BODY, DSN_ALIGN_LEFT, 1,
           static_cast<uint8_t>(flags | DSN_TEXT_BOLD));
  ui::Str<24> cards;
  cards.add(G().hands[s].count).add(" CARDS");
  ui::text(ui::Rect{r.x + r.w / 3, r.y, r.w / 3, r.h}, cards.c_str(), DSN_FONT_SMALL, DSN_ALIGN_CENTER, 1, flags);
  ui::Str<16> tot;
  tot.add(total);
  ui::text(ui::Rect{r.x + r.w - 78, r.y, 60, r.h}, tot.c_str(), DSN_FONT_BODY, DSN_ALIGN_RIGHT, 1,
           static_cast<uint8_t>(flags | DSN_TEXT_BOLD));
  if (taken > 0) {
    const ui::Rect pill{r.x + r.w - 134, r.y + 10, 46, r.h - 20};
    roundFill(pill, invert ? DSN_COLOR_WHITE : DSN_COLOR_BLACK, static_cast<uint8_t>(pill.h / 2));
    ui::Str<16> points;
    points.add("+").add(taken);
    ui::text(pill, points.c_str(), DSN_FONT_SMALL, DSN_ALIGN_CENTER, 1,
             static_cast<uint8_t>(invert ? DSN_TEXT_BOLD : (DSN_TEXT_BOLD | DSN_TEXT_INVERTED)));
  }
}

void drawSidePlaque(const ui::Rect& r, const hearts::Seat seat) {
  const int s = hearts::seatIndex(seat);
  const bool invert = seatOnTurn(seat);
  const int taken = takenNow(s);
  const int total = G().total[s] + taken;
  roundFill(r, invert ? DSN_COLOR_BLACK : DSN_COLOR_WHITE, 8);
  ui::frame(r, DSN_COLOR_BLACK, invert ? 0 : 1, 8);
  const uint8_t flags = invert ? DSN_TEXT_INVERTED : 0;
  ui::text(ui::Rect{r.x + 2, r.y + 4, r.w - 4, 22}, seatName(seat), DSN_FONT_BODY, DSN_ALIGN_CENTER, 1,
           static_cast<uint8_t>(flags | DSN_TEXT_BOLD));
  const int miniW = 14;
  const int miniH = 20;
  const int step = 7;
  const int span = miniW + step * 4;
  const int bx = r.x + (r.w - span) / 2;
  for (int k = 0; k < 5; ++k) {
    drawMiniBack(ui::Rect{bx + k * step, r.y + 28, miniW, miniH}, invert);
  }
  ui::Str<24> cards;
  cards.add(G().hands[s].count).add(" CARDS");
  ui::text(ui::Rect{r.x + 2, r.y + 51, r.w - 4, 16}, cards.c_str(), DSN_FONT_SMALL, DSN_ALIGN_CENTER, 1, flags);
  ui::Str<24> hand;
  hand.add("TAKEN ").add(taken);
  ui::text(ui::Rect{r.x + 2, r.y + 68, r.w - 4, 16}, hand.c_str(), DSN_FONT_SMALL, DSN_ALIGN_CENTER, 1, flags);
  ui::Str<24> tot;
  tot.add("TOTAL ").add(total);
  ui::text(ui::Rect{r.x + 2, r.y + 87, r.w - 4, 22}, tot.c_str(), DSN_FONT_SMALL, DSN_ALIGN_CENTER, 1,
           static_cast<uint8_t>(flags | DSN_TEXT_BOLD));
}

void drawEmptySlot(const ui::Rect& r, const char initial, const bool onTurn) {
  roundFill(r, DSN_COLOR_LIGHT_GRAY, 6);
  ui::frame(r, DSN_COLOR_BLACK, onTurn ? 3 : 1, 6);
  const char label[2] = {initial, '\0'};
  ui::text(r, label, DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
}

void drawPassPanel(const ui::Rect& panel) {
  const hearts::Hand& hand = G().hands[hearts::seatIndex(hearts::Seat::South)];
  roundFill(panel, DSN_COLOR_WHITE, 12);
  ui::frame(panel, DSN_COLOR_BLACK, 2, 12);
  ui::Str<40> heading;
  heading.add("PASSING ").add(passName(G().passDirection()));
  ui::text(ui::Rect{panel.x + 8, panel.y + 14, panel.w - 16, 24}, heading.c_str(), DSN_FONT_BODY, DSN_ALIGN_CENTER, 1,
           DSN_TEXT_BOLD);
  uint8_t chosen[hearts::kPassCount];
  int from[hearts::kPassCount];
  for (int i = 0; i < hearts::kPassCount; ++i) {
    chosen[i] = hearts::kNoCard;
    from[i] = -1;
  }
  int n = 0;
  for (int i = 0; i < hand.count && n < hearts::kPassCount; ++i) {
    if (picked[i]) {
      chosen[n] = hand.at(i);
      from[n] = i;
      ++n;
    }
  }
  const int cw = 68;
  const int ch = 94;
  const int gap = 14;
  const int span = cw * hearts::kPassCount + gap * (hearts::kPassCount - 1);
  const int sx = panel.x + (panel.w - span) / 2;
  const int sy = panel.y + 52;
  for (int i = 0; i < hearts::kPassCount; ++i) {
    const ui::Rect slot{sx + i * (cw + gap), sy, cw, ch};
    passSlotHit[i] = toHit(slot);
    passSlotIndex[i] = from[i];
    if (chosen[i] == hearts::kNoCard) {
      roundFill(slot, DSN_COLOR_LIGHT_GRAY, 6);
      ui::frame(slot, DSN_COLOR_BLACK, 1, 6);
      ui::Str<4> num;
      num.add(i + 1);
      ui::text(slot, num.c_str(), DSN_FONT_SMALL, DSN_ALIGN_CENTER, 1, 0);
    } else {
      drawCardFace(slot, chosen[i], slot.w, 0);
    }
  }
  ui::text(ui::Rect{panel.x + 8, panel.y + 164, panel.w - 16, 18}, "TAP A CHOSEN CARD TO TAKE IT BACK",
           DSN_FONT_SMALL, DSN_ALIGN_CENTER, 1, 0);
}

void drawHand(const int handY) {
  const hearts::Hand& hand = G().hands[hearts::seatIndex(hearts::Seat::South)];
  const int count = hand.count;
  handHitCount = count;
  if (count <= 0) return;
  const int W = ui::width();
  const int cw = handCardW();
  const int ch = handCardH();
  const int avail = W - 24;
  int step = cw + 10;
  if (count > 1) {
    const int maxStep = (avail - cw) / (count - 1);
    if (maxStep < step) step = maxStep;
  }
  if (step < 20) step = 20;
  const int span = cw + step * (count - 1);
  const int x0 = (W - span) / 2;
  for (int i = 0; i < count; ++i) {
    const ui::Rect r{x0 + step * i, handY, cw, ch};
    const int visibleW = (i + 1 < count) ? (step < cw ? step : cw) : cw;
    handHit[i] = Hit{r.x, r.y, visibleW, ch};
    const uint8_t card = hand.at(i);
    uint8_t look = 0;
    if (G().phase == hearts::Phase::Passing) {
      look = picked[i] ? 2 : 0;
    } else if (G().phase == hearts::Phase::Playing) {
      const bool legal =
          hearts::isLegalCard(hand, G().trick, G().heartsBroken, G().firstTrick(), card);
      look = legal ? 0 : 1;
    }
    drawCardFace(r, card, visibleW, look);
  }
  if ((G().phase == hearts::Phase::Passing || G().phase == hearts::Phase::Playing) && cursor >= 0 &&
      cursor < count) {
    const Hit h = handHit[cursor];
    ui::frame(ui::Rect{h.x - 3, h.y - 3, h.w + 6, h.h + 6}, DSN_COLOR_BLACK, 3, 7);
  }
}

void drawPlay() {
  const int W = ui::width();
  hasMenuButton = false;
  hasPassButton = false;
  passSlotIndex[0] = passSlotIndex[1] = passSlotIndex[2] = -1;
  handHitCount = 0;
  fixCursor();
  dsn_clear();
  title("HEARTS");
  drawHeaderMenuButton();

  const int lhBody = ui::lineHeight(DSN_FONT_BODY);
  const int lhSmall = ui::lineHeight(DSN_FONT_SMALL);
  const int statusY = top();
  ui::text(ui::Rect{16, statusY, W - 32, lhBody + 2}, statusLine(), DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
  ui::text(ui::Rect{16, statusY + lhBody + 2, W - 32, lhSmall + 2}, subStatusLine(), DSN_FONT_SMALL, DSN_ALIGN_CENTER,
           1, 0);
  const int tableTop = statusY + lhBody + 2 + lhSmall + 6;
  const int handH = handCardH();
  const int handY = bottom() - handH;
  const int southBarY = handY - 48;
  const int tableBottom = southBarY - 8;

  // North plaque across the top, the two side plaques beside the trick.
  drawNorthPlaque(ui::Rect{12, tableTop + 2, W - 24, 44});

  const int trickTop = tableTop + 52;
  const int trickBottom = tableBottom - 4;
  const int cwT = 68;
  const int chT = 94;
  const int gapY = 14;
  const int totalH = chT * 3 + gapY * 2;
  int baseY = trickTop + (trickBottom - trickTop - totalH) / 2;
  if (baseY < trickTop) baseY = trickTop;
  const int centerX = W / 2;
  const int middleY = baseY + chT + gapY;

  const int sideW = 88;
  const int sideH = 118;
  const int sideY = middleY + chT / 2 - sideH / 2;
  drawSidePlaque(ui::Rect{12, sideY, sideW, sideH}, hearts::Seat::West);
  drawSidePlaque(ui::Rect{W - 12 - sideW, sideY, sideW, sideH}, hearts::Seat::East);

  ui::Rect trickSlots[hearts::kSeats];
  trickSlots[hearts::seatIndex(hearts::Seat::South)] =
      ui::Rect{centerX - cwT / 2, baseY + 2 * (chT + gapY), cwT, chT};
  trickSlots[hearts::seatIndex(hearts::Seat::West)] =
      ui::Rect{centerX - cwT / 2 - 16 - cwT, middleY, cwT, chT};
  trickSlots[hearts::seatIndex(hearts::Seat::North)] = ui::Rect{centerX - cwT / 2, baseY, cwT, chT};
  trickSlots[hearts::seatIndex(hearts::Seat::East)] = ui::Rect{centerX + cwT / 2 + 16, middleY, cwT, chT};

  if (G().phase == hearts::Phase::Passing) {
    const int px = 104;
    const int pw = W - 208;
    const int ph = 214;
    int py = trickTop + (trickBottom - trickTop - ph) / 2;
    if (py < trickTop) py = trickTop;
    drawPassPanel(ui::Rect{px, py, pw, ph});
  } else {
    for (int s = 0; s < hearts::kSeats; ++s) {
      const hearts::Seat seat = static_cast<hearts::Seat>(s);
      const uint8_t card = G().trick.played[s];
      if (card == hearts::kNoCard) {
        drawEmptySlot(trickSlots[s], seatInitial(seat), G().phase == hearts::Phase::Playing && G().turn == seat);
      } else {
        drawCardFace(trickSlots[s], card, trickSlots[s].w, 0);
      }
    }
    if (!G().trick.empty()) {
      const hearts::Seat winner = G().trick.winner();
      const ui::Rect slot = trickSlots[hearts::seatIndex(winner)];
      ui::frame(ui::Rect{slot.x - 5, slot.y - 5, slot.w + 10, slot.h + 10}, DSN_COLOR_BLACK, 4, 10);
    }
  }

  // Your line above the hand: picked count and Pass while passing, or the
  // running score and trick number while playing.
  if (G().phase == hearts::Phase::Passing) {
    ui::Str<24> line;
    line.add("PICKED ").add(pickedCount).add(" OF 3");
    ui::text(ui::Rect{16, southBarY + 8, 200, lhBody + 2}, line.c_str(), DSN_FONT_BODY, DSN_ALIGN_LEFT, 1,
             DSN_TEXT_BOLD);
    const int bw = 140;
    const int bh = 38;
    const ui::Rect b{W - 16 - bw, southBarY, bw, bh};
    const bool enabled = pickedCount == hearts::kPassCount;
    roundFill(b, enabled ? DSN_COLOR_LIGHT_GRAY : DSN_COLOR_WHITE, 10);
    ui::frame(b, DSN_COLOR_BLACK, enabled ? 3 : 1, 10);
    ui::text(b, "PASS", DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
    passButtonHit = toHit(b);
    hasPassButton = true;
    if (cursor == G().hands[hearts::seatIndex(hearts::Seat::South)].count) {
      ui::frame(ui::Rect{b.x - 4, b.y - 4, b.w + 8, b.h + 8}, DSN_COLOR_BLACK, 2, 12);
    }
  } else {
    const int s = hearts::seatIndex(hearts::Seat::South);
    const int taken = takenNow(s);
    const int total = G().total[s] + taken;
    ui::Str<64> me;
    me.add("YOU  TAKEN +").add(taken).add("  TOTAL ").add(total);
    ui::text(ui::Rect{16, southBarY + 10, W / 2 + 70, lhSmall + 4}, me.c_str(), DSN_FONT_SMALL, DSN_ALIGN_LEFT, 1, 0);
    int shown = G().trickNumber >= hearts::kTricks ? hearts::kTricks : G().trickNumber + 1;
    ui::Str<24> trick;
    trick.add("TRICK ").add(shown).add("/").add(hearts::kTricks);
    ui::text(ui::Rect{W / 2 + 70, southBarY + 10, W - 16 - (W / 2 + 70), lhSmall + 4}, trick.c_str(), DSN_FONT_SMALL,
             DSN_ALIGN_RIGHT, 1, 0);
  }

  drawHand(handY);
  if (G().phase == hearts::Phase::TrickTaken) {
    ui::hints("Menu\nContinue\n\n");
  } else {
    ui::hints("Menu\nSelect\nPrev\nNext");
  }
  dsn_refresh();
}

// ---- Drawing: menu, score, how-to ----------------------------------------------

void fillStats(int& played, int& won, int& best) {
  played = 0;
  won = 0;
  best = 0;
  for (int i = 0; i < results.count; ++i) {
    const int p = results.last[i];
    if (p < 1 || p > hearts::kSeats) continue;
    ++played;
    if (p == 1) ++won;
    if (best == 0 || p < best) best = p;
  }
}

void drawMenu() {
  hasMenuButton = false;
  hasPassButton = false;
  dsn_clear();
  title("HEARTS");
  const int W = ui::width();
  const int m = 24;
  const int rowH = ui::lineHeight(DSN_FONT_BODY) + 28;
  const int gap = 14;
  const int rows = menuRowsCount();
  menuRowCount = rows;
  const int total = rows * rowH + (rows - 1) * gap;
  const int areaTop = top() + 20;
  const int areaBottom = bottom() - 80;
  int y = areaTop + (areaBottom - areaTop - total) / 2;
  if (y < areaTop) y = areaTop;
  for (int i = 0; i < rows; ++i) {
    const ui::Rect r{m, y, W - 2 * m, rowH};
    menuRowHit[i] = toHit(r);
    const bool sel = i == menuSelected;
    if (sel) roundFill(r, DSN_COLOR_LIGHT_GRAY, 12);
    ui::frame(r, DSN_COLOR_BLACK, sel ? 3 : 2, 12);
    ui::text(r, menuRowLabel(i), DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
    y += rowH + gap;
  }
  ui::Str<64> info;
  if (hasGame) {
    info.add("HAND ").add(static_cast<int>(G().handNumber) + 1);
    info.add(G().phase == hearts::Phase::HandOver ? " SCORED" : " IN PLAY");
  } else {
    info.add("FOUR SEATS. LOWEST SCORE WINS.");
  }
  ui::text(ui::Rect{m, y + 2, W - 2 * m, 20}, info.c_str(), DSN_FONT_SMALL, DSN_ALIGN_CENTER, 1, 0);

  int played = 0;
  int won = 0;
  int best = 0;
  fillStats(played, won, best);
  ui::Str<96> stats;
  stats.add("GAMES ").add(played).add("   WON ").add(won).add("   BEST ").add(best >= 1 && best <= 4 ? placeLabel(best) : "-");
  ui::text(ui::Rect{m, bottom() - 32, W - 2 * m, 24}, stats.c_str(), DSN_FONT_SMALL, DSN_ALIGN_CENTER, 1, 0);
  ui::hints("Exit\nSelect\nUp\nDown");
  dsn_refresh();
}

void drawScore() {
  const int W = ui::width();
  const int m = 16;
  const int lhBody = ui::lineHeight(DSN_FONT_BODY);
  const int lhTitle = ui::lineHeight(DSN_FONT_TITLE);
  const bool gameOver = G().phase == hearts::Phase::GameOver;
  dsn_clear();
  title("HEARTS");
  drawHeaderMenuButton();

  int y = top();
  ui::text(ui::Rect{m, y, W - 2 * m, lhTitle}, gameOver ? "GAME OVER" : "HAND OVER", DSN_FONT_TITLE,
           DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
  y += lhTitle + 4;

  if (G().lastHand.moon) {
    const ui::Rect banner{m, y, W - 2 * m, 38};
    roundFill(banner, DSN_COLOR_BLACK, 8);
    ui::Str<64> moon;
    moon.add(seatName(G().lastHand.shooter)).add(" SHOT THE MOON");
    ui::text(banner, moon.c_str(), DSN_FONT_BODY, DSN_ALIGN_CENTER, 1,
             static_cast<uint8_t>(DSN_TEXT_BOLD | DSN_TEXT_INVERTED));
    y += 46;
  }

  const int footH = 46;
  const int footY = bottom() - footH;
  const int gap = 12;
  const int noteH = lhBody + 8;
  const int availTop = y + 6;
  const int availBottom = footY - 10;
  int rowH = (availBottom - availTop - noteH - 12 - 8 - gap * (hearts::kSeats - 1)) / hearts::kSeats;
  if (rowH > 90) rowH = 90;
  if (rowH < 40) rowH = 40;
  const int blockH = rowH * hearts::kSeats + gap * (hearts::kSeats - 1) + 12 + noteH;
  int rowsTop = availTop + (availBottom - availTop - blockH) / 2;
  if (rowsTop < availTop) rowsTop = availTop;

  const hearts::Seat bestSeat = hearts::leader(G());
  const bool tied = hearts::isTied(G());
  const hearts::Seat kOrder[hearts::kSeats] = {hearts::Seat::South, hearts::Seat::West, hearts::Seat::North,
                                               hearts::Seat::East};
  for (int i = 0; i < hearts::kSeats; ++i) {
    const hearts::Seat seat = kOrder[i];
    const int s = hearts::seatIndex(seat);
    const ui::Rect row{m, rowsTop + i * (rowH + gap), W - 2 * m, rowH};
    const bool me = seat == hearts::Seat::South;
    const bool champion = gameOver && !tied && seat == bestSeat;
    if (champion) {
      roundFill(row, DSN_COLOR_BLACK, 8);
    } else {
      roundFill(row, DSN_COLOR_WHITE, 8);
      ui::frame(row, DSN_COLOR_BLACK, me ? 2 : 1, 8);
    }
    const uint8_t flags = champion ? DSN_TEXT_INVERTED : 0;
    ui::text(ui::Rect{row.x + 14, row.y, 110, rowH}, seatName(seat), DSN_FONT_BODY, DSN_ALIGN_LEFT, 1,
             static_cast<uint8_t>(flags | DSN_TEXT_BOLD));
    ui::Str<16> delta;
    delta.add("+").add(G().lastHand.scored[s]);
    ui::text(ui::Rect{row.x + 126, row.y, 64, rowH}, delta.c_str(), DSN_FONT_BODY, DSN_ALIGN_RIGHT, 1, flags);
    const int midX = row.x + 206;
    const int midW = row.w - 206 - 96;
    if (!gameOver) {
      const ui::Rect track{midX, row.y + rowH / 2 - 8, midW, 16};
      int filled = midW > 0 ? G().total[s] * midW / hearts::kTargetScore : 0;
      if (filled > midW) filled = midW;
      if (G().total[s] > 0 && filled < 26) filled = 26;
      if (filled > midW) filled = midW;
      if (filled > 4) roundFill(ui::Rect{track.x, track.y, filled, track.h}, DSN_COLOR_LIGHT_GRAY, 8);
      ui::frame(track, DSN_COLOR_BLACK, 1, 8);
    } else {
      int place = 1;
      for (int other = 0; other < hearts::kSeats; ++other) {
        if (G().total[other] < G().total[s]) ++place;
      }
      ui::text(ui::Rect{midX, row.y, midW, rowH}, placeLabel(place), DSN_FONT_BODY, DSN_ALIGN_CENTER, 1,
               static_cast<uint8_t>(flags | DSN_TEXT_BOLD));
    }
    ui::Str<16> total;
    total.add(G().total[s]);
    ui::text(ui::Rect{row.x + row.w - 84, row.y, 68, rowH}, total.c_str(), DSN_FONT_BODY, DSN_ALIGN_RIGHT, 1,
             static_cast<uint8_t>(flags | DSN_TEXT_BOLD));
  }

  const int me = hearts::seatIndex(hearts::Seat::South);
  const int best = hearts::seatIndex(bestSeat);
  int second = -1;
  for (int s = 0; s < hearts::kSeats; ++s) {
    if (s == best) continue;
    if (second < 0 || G().total[s] < G().total[second]) second = s;
  }
  ui::Str<112> note;
  if (gameOver) {
    if (tied) {
      note.add("TIED ON ").add(G().total[best]);
    } else {
      note.add(seatName(bestSeat)).add(best == me ? " WIN BY " : " WINS BY ").add(G().total[second] - G().total[best]);
    }
  } else if (tied) {
    if (G().total[me] == G().total[best]) {
      note.add("LEVEL ON ").add(G().total[me]);
    } else {
      int level = 0;
      for (int s = 0; s < hearts::kSeats; ++s) {
        if (G().total[s] == G().total[best]) ++level;
      }
      const char* const kCounts[hearts::kSeats + 1] = {"NOBODY", "ONE", "TWO", "THREE", "ALL FOUR"};
      note.add(kCounts[level]).add(" LEAD ON ").add(G().total[best]).add(". YOU ARE ")
          .add(G().total[me] - G().total[best]).add(" BEHIND");
    }
  } else if (best == me) {
    note.add("YOU LEAD BY ").add(G().total[second] - G().total[me]);
  } else {
    note.add(seatName(bestSeat)).add(" LEADS. YOU ARE ").add(G().total[me] - G().total[best]).add(" BEHIND");
  }
  const int noteY = rowsTop + hearts::kSeats * rowH + (hearts::kSeats - 1) * gap + 12;
  ui::text(ui::Rect{m, noteY, W - 2 * m, noteH}, note.c_str(), DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);

  const ui::Rect go{m, footY, 210, footH};
  roundFill(go, DSN_COLOR_LIGHT_GRAY, 10);
  ui::frame(go, DSN_COLOR_BLACK, 3, 10);
  ui::text(go, gameOver ? "PLAY AGAIN" : "NEXT HAND", DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
  scoreNextHit = toHit(go);
  ui::text(ui::Rect{m + 226, footY, W - m - (m + 226), footH}, "LOWEST WINS. FIRST TO 100 ENDS IT", DSN_FONT_SMALL,
           DSN_ALIGN_RIGHT, 2, 0);
  ui::hints("Menu\nNext\n\n");
  dsn_refresh();
}

int howToLineCount(const int page) {
  int n = 0;
  for (int i = 0; i < 5; ++i) {
    if (kHowTo[page].lines[i] == nullptr) break;
    ++n;
  }
  return n;
}

void drawHowTo() {
  hasMenuButton = false;
  hasPassButton = false;
  const int page = (howToPage < 0 || howToPage >= kHowToCount) ? 0 : howToPage;
  const int W = ui::width();
  const int m = 24;
  const int lhBody = ui::lineHeight(DSN_FONT_BODY);
  const int lhTitle = ui::lineHeight(DSN_FONT_TITLE);
  dsn_clear();
  title("HOW TO PLAY");
  int y = top() + 16;
  ui::text(ui::Rect{m, y, W - 2 * m, lhTitle}, kHowTo[page].title, DSN_FONT_TITLE, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
  y += lhTitle + 16;
  const int lines = howToLineCount(page);
  for (int i = 0; i < lines; ++i) {
    ui::text(ui::Rect{m, y, W - 2 * m, lhBody + 4}, kHowTo[page].lines[i], DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, 0);
    y += lhBody + 12;
  }
  ui::Str<16> num;
  num.add(page + 1).add(" / ").add(kHowToCount);
  ui::text(ui::Rect{m, bottom() - 42, 120, 24}, num.c_str(), DSN_FONT_SMALL, DSN_ALIGN_LEFT, 1, 0);
  const ui::Rect next{W - m - 140, bottom() - 52, 140, 40};
  roundFill(next, DSN_COLOR_LIGHT_GRAY, 10);
  ui::frame(next, DSN_COLOR_BLACK, 2, 10);
  ui::text(next, page + 1 < kHowToCount ? "NEXT" : "GOT IT", DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
  ui::hints("Menu\nNext\nBack\nNext");
  dsn_refresh();
}

int handAt(const int x, const int y) {
  for (int i = 0; i < handHitCount; ++i) {
    if (hitAt(handHit[i], x, y)) return i;
  }
  return -1;
}

bool howToAdvance() {
  if (howToPage + 1 < kHowToCount) {
    ++howToPage;
  } else {
    howToPage = 0;
    screen = Screen::Menu;
  }
  return true;
}

}  // namespace

int main() {
  uint32_t seed = 0;
  dsn_random_bytes(&seed, sizeof seed);
  rng = seed;
  G() = hearts::Game{};
  loadAll();
  bool redraw = true;
  for (;;) {
    if (redraw) {
      switch (screen) {
        case Screen::Menu:
          drawMenu();
          break;
        case Screen::Play:
          drawPlay();
          break;
        case Screen::Score:
          drawScore();
          break;
        case Screen::HowTo:
          drawHowTo();
          break;
      }
    }
    redraw = false;
    const uint32_t ev = dsn_wait_event();
    const uint32_t type = DSN_EV_TYPE(ev);
    const int x = static_cast<int>(DSN_EV_X(ev));
    const int y = static_cast<int>(DSN_EV_Y(ev));
    switch (screen) {
      case Screen::Menu: {
        const int rows = menuRowsCount();
        if (menuSelected >= rows) menuSelected = 0;
        menuRowCount = rows;
        if (type == DSN_EV_BACK) {
          if (hasGame) saveGame();
          return 0;
        }
        if (type == DSN_EV_PREV) {
          menuSelected = (menuSelected + rows - 1) % rows;
          redraw = true;
        } else if (type == DSN_EV_NEXT) {
          menuSelected = (menuSelected + 1) % rows;
          redraw = true;
        } else if (type == DSN_EV_CONFIRM) {
          menuChoose(menuSelected);
          redraw = true;
        } else if (type == DSN_EV_TAP) {
          for (int i = 0; i < menuRowCount; ++i) {
            if (hitAt(menuRowHit[i], x, y)) {
              menuChoose(i);
              redraw = true;
              break;
            }
          }
        }
        break;
      }
      case Screen::Play: {
        if (type == DSN_EV_BACK) {
          leaveToMenu();
          redraw = true;
          break;
        }
        if (type == DSN_EV_TAP) {
          if (hasMenuButton && hitAt(menuButtonHit, x, y)) {
            leaveToMenu();
            redraw = true;
            break;
          }
          if (G().phase == hearts::Phase::TrickTaken) {
            redraw = continueTrick();
            break;
          }
          if (G().phase == hearts::Phase::Passing) {
            if (hasPassButton && hitAt(passButtonHit, x, y)) {
              const int count = G().hands[hearts::seatIndex(hearts::Seat::South)].count;
              cursor = count;
              redraw = submitPass();
              break;
            }
            bool done = false;
            for (int i = 0; i < hearts::kPassCount; ++i) {
              if (passSlotIndex[i] >= 0 && hitAt(passSlotHit[i], x, y)) {
                togglePick(passSlotIndex[i]);
                redraw = true;
                done = true;
                break;
              }
            }
            if (done) break;
            const int at = handAt(x, y);
            if (at >= 0) {
              cursor = at;
              togglePick(at);
              redraw = true;
            }
            break;
          }
          if (G().phase == hearts::Phase::Playing) {
            const int at = handAt(x, y);
            if (at >= 0) {
              cursor = at;
              redraw = playHumanCard(at);
            }
            break;
          }
          break;
        }
        if (type == DSN_EV_CONFIRM || type == DSN_EV_PREV || type == DSN_EV_NEXT) {
          if (G().phase == hearts::Phase::TrickTaken) {
            if (type == DSN_EV_CONFIRM) redraw = continueTrick();
            break;
          }
          fixCursor();
          const int count = G().hands[hearts::seatIndex(hearts::Seat::South)].count;
          if (G().phase == hearts::Phase::Passing) {
            const int limit = count + 1;
            if (type == DSN_EV_PREV) {
              cursor = (cursor + limit - 1) % limit;
              redraw = true;
            } else if (type == DSN_EV_NEXT) {
              cursor = (cursor + 1) % limit;
              redraw = true;
            } else if (cursor >= count) {
              redraw = submitPass();
            } else {
              togglePick(cursor);
              redraw = true;
            }
            break;
          }
          if (G().phase == hearts::Phase::Playing && count > 0) {
            if (type == DSN_EV_PREV) {
              cursor = (cursor + count - 1) % count;
              redraw = true;
            } else if (type == DSN_EV_NEXT) {
              cursor = (cursor + 1) % count;
              redraw = true;
            } else {
              redraw = playHumanCard(cursor);
            }
          }
          break;
        }
        break;
      }
      case Screen::Score: {
        if (type == DSN_EV_BACK) {
          leaveToMenu();
          redraw = true;
          break;
        }
        if (type == DSN_EV_TAP) {
          if (hasMenuButton && hitAt(menuButtonHit, x, y)) {
            leaveToMenu();
            redraw = true;
            break;
          }
          if (hitAt(scoreNextHit, x, y)) {
            scorePrimary();
            redraw = true;
          }
          break;
        }
        if (type == DSN_EV_CONFIRM) {
          scorePrimary();
          redraw = true;
        }
        break;
      }
      case Screen::HowTo: {
        if (type == DSN_EV_BACK) {
          howToPage = 0;
          screen = Screen::Menu;
          redraw = true;
        } else if (type == DSN_EV_PREV) {
          if (howToPage > 0) {
            --howToPage;
            redraw = true;
          }
        } else if (type == DSN_EV_NEXT || type == DSN_EV_CONFIRM || type == DSN_EV_TAP) {
          redraw = howToAdvance();
        }
        break;
      }
    }
  }
}
