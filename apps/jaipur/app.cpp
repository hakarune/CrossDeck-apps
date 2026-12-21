// Jaipur for CrossDeck. The rules and the opponent are CrossRetro's
// JaipurCore, JaipurBrain and JaipurLink, unchanged; this file draws the
// market, goods, tokens and scores and reads taps and buttons.
// GPL-3.0-or-later.
#include "deckpp.h"
#include "kids/kidsdeck.h"
#include "logic.h"

namespace jp = jaipur;

namespace {

const char* const kGoodNames[jp::kGoodCount] = {"DIAMOND", "GOLD", "SILVER", "CLOTH", "SPICE", "LEATHER"};

// The same, short enough for the narrow boxes of the market and your hand.
const char* const kShortNames[jp::kGoodCount] = {"DIAM", "GOLD", "SILV", "CLTH", "SPIC", "LTHR"};

const char* const kHowTo[] = {
    "THE RICHER TRADER TAKES A SEAL OF EXCELLENCE. TWO SEALS WIN THE GAME, SO A MATCH IS TWO OR THREE ROUNDS.",
    "ON YOUR TURN, TAKE CARDS FROM THE MARKET OR SELL FROM YOUR HAND. TAP CARDS TO PICK THEM AND TAP THE BUTTON AT "
    "THE BOTTOM TO ACT.",
    "TAKE ONE GOOD, OR EVERY CAMEL AT ONCE, OR TRADE AT LEAST TWO FOR TWO. CAMELS COUNT AS PAYMENT, BUT CAN NEVER BE "
    "TAKEN IN A TRADE.",
    "SELL ANY NUMBER OF ONE GOOD. ITS TOKENS COME OFF THE TOP, HIGHEST FIRST, SO SELLING EARLY PAYS MORE.",
    "SELL THREE OR MORE OF ONE GOOD AT ONCE AND TAKE A FACE-DOWN BONUS TOKEN. IT IS TURNED OVER WHEN THE ROUND IS "
    "SCORED.",
    "CAMELS NEVER SELL AND NEVER COUNT AGAINST YOUR SEVEN-CARD HAND. THE BIGGER HERD TAKES FIVE RUPEES WHEN THE ROUND "
    "ENDS; EQUAL HERDS TIE.",
    "THREE EMPTY GOODS PILES OR AN EMPTY DECK END THE ROUND ON THE SPOT. COUNT UP, TAKE THE SEAL, AND DEAL AGAIN WITH "
    "THE LOSER GOING FIRST.",
    "DIAMOND, GOLD AND SILVER SELL TWO OR MORE AT A TIME. A TRADE CANNOT TAKE AND GIVE THE SAME GOOD. WITH THE "
    "BUTTONS: PREV AND NEXT MOVE THE CURSOR AND SELECT PICKS OR ACTS.",
};

constexpr int kCursorMarket = 0;
constexpr int kCursorHand = jp::kMarketSlots;
constexpr int kCursorHerd = kCursorHand + jp::kGoodCount;
constexpr int kCursorCommit = kCursorHerd + 1;
constexpr int kCursorCount = kCursorCommit + 1;

struct Boxes {
  ui::Rect score;
  ui::Rect market[jp::kMarketSlots];
  ui::Rect piles[jp::kGoodCount];
  ui::Rect bonus[jp::kBonusStacks];
  ui::Rect hand[jp::kGoodCount];
  ui::Rect herd;
  ui::Rect theirs;
  ui::Rect commit;
};

// Everything mutable lives here, on the stack in main: no global constructors.
struct App {
  jp::Game game;
  Boxes boxes;
  int cursor;
  bool finalRoundShown;
  uint8_t selMarket;
  uint8_t selHand[jp::kGoodCount];
  uint8_t selCamels;
  bool selCamelTake;
};

App* gApp = nullptr;
App& app() { return *gApp; }
kidsdeck::State& st() { return kidsdeck::state(); }

int popcount8(uint8_t v) {
  int n = 0;
  while (v) {
    v &= static_cast<uint8_t>(v - 1);
    ++n;
  }
  return n;
}

const char* cardName(const uint8_t card) {
  if (card == jp::kCamel) return "CAMEL";
  if (card == jp::kEmpty) return "";
  return kGoodNames[card];
}

const char* playerName(const int seat) {
  if (st().mode == kids::Mode::Pass) return seat == 0 ? "PLAYER 1" : "PLAYER 2";
  return seat == 0 ? "YOU" : "THE DEVICE";
}

int seatNow() { return st().mode == kids::Mode::Pass ? static_cast<int>(app().game.turn) : 0; }

bool myTurn() {
  const jp::Game& g = app().game;
  return g.currentPhase() == jp::Phase::Playing && static_cast<int>(g.turn) == seatNow();
}

void clearSelection() {
  App& a = app();
  a.selMarket = 0;
  a.selCamels = 0;
  a.selCamelTake = false;
  for (int g = 0; g < jp::kGoodCount; ++g) a.selHand[g] = 0;
}

bool selectionEmpty() {
  const App& a = app();
  if (a.selMarket != 0 || a.selCamels != 0 || a.selCamelTake) return false;
  for (int g = 0; g < jp::kGoodCount; ++g) {
    if (a.selHand[g] != 0) return false;
  }
  return true;
}

void tapMarket(const int slot) {
  App& a = app();
  const uint8_t card = a.game.market[slot];
  if (card == jp::kEmpty) return;
  if (card == jp::kCamel) {
    const bool was = a.selCamelTake;
    clearSelection();
    a.selCamelTake = !was;
    return;
  }
  if (a.selCamelTake) clearSelection();
  a.selMarket ^= static_cast<uint8_t>(1u << slot);
  if (a.selMarket != 0) {
    for (int g = 0; g < jp::kGoodCount; ++g) a.selHand[g] = 0;
  } else {
    a.selCamels = 0;
  }
}

void tapHand(const int good) {
  App& a = app();
  const int seat = seatNow();
  if (a.selCamelTake) clearSelection();
  if (a.game.hand[seat][good] == 0) return;
  int most = a.game.hand[seat][good];
  if (a.selMarket != 0) {
    const int wanted = popcount8(a.selMarket);
    if (most > wanted) most = wanted;
  }
  a.selHand[good] = static_cast<uint8_t>(a.selHand[good] >= most ? 0 : a.selHand[good] + 1);
  if (a.selMarket == 0) {
    for (int g = 0; g < jp::kGoodCount; ++g) {
      if (g != good) a.selHand[g] = 0;
    }
    a.selCamels = 0;
  }
}

void tapHerd() {
  App& a = app();
  if (a.selCamelTake) clearSelection();
  if (a.selMarket == 0) return;
  const int seat = seatNow();
  int most = a.game.herd[seat];
  const int wanted = popcount8(a.selMarket);
  if (most > wanted) most = wanted;
  a.selCamels = static_cast<uint8_t>(a.selCamels >= most ? 0 : a.selCamels + 1);
}

bool selectionMove(jp::Move& out) {
  App& a = app();
  if (a.selCamelTake) {
    out = jp::Move::takeCamels();
    return a.game.isLegal(out);
  }
  const int marketPicked = popcount8(a.selMarket);
  int handPicked = 0;
  int onlyGood = -1;
  for (int g = 0; g < jp::kGoodCount; ++g) {
    if (a.selHand[g] == 0) continue;
    handPicked += a.selHand[g];
    onlyGood = onlyGood < 0 ? g : -2;
  }
  if (marketPicked == 1 && handPicked == 0 && a.selCamels == 0) {
    int slot = 0;
    while (((a.selMarket >> slot) & 1) == 0) ++slot;
    out = jp::Move::takeOne(slot);
    return a.game.isLegal(out);
  }
  if (marketPicked >= 1) {
    out = jp::Move();
    out.kind = jp::Move::Kind::Exchange;
    out.marketMask = a.selMarket;
    out.giveCamels = a.selCamels;
    for (int g = 0; g < jp::kGoodCount; ++g) out.give[g] = a.selHand[g];
    return a.game.isLegal(out);
  }
  if (onlyGood >= 0) {
    out = jp::Move::sell(static_cast<jp::Good>(onlyGood), a.selHand[onlyGood]);
    return a.game.isLegal(out);
  }
  return false;
}

bool applyMove(const jp::Move& move) {
  App& a = app();
  if (!a.game.isLegal(move)) return false;
  if (!a.game.apply(move)) return false;
  clearSelection();
  a.cursor = 0;
  return true;
}

bool commitSelection() {
  jp::Move move;
  if (!selectionMove(move)) return false;
  return applyMove(move);
}

bool advanceRound() {
  App& a = app();
  if (a.game.currentPhase() == jp::Phase::RoundOver) {
    a.game.startNextRound(st().rng.next());
    clearSelection();
    a.cursor = 0;
    return true;
  }
  if (a.game.currentPhase() == jp::Phase::GameOver) {
    a.finalRoundShown = true;
    return true;
  }
  return false;
}

void activateItem(const int item) {
  if (item >= 0 && item < jp::kMarketSlots) {
    tapMarket(item);
  } else if (item >= kCursorHand && item < kCursorHerd) {
    tapHand(item - kCursorHand);
  } else if (item == kCursorHerd) {
    tapHerd();
  } else if (item == kCursorCommit) {
    commitSelection();
  }
}

void newGame() {
  App& a = app();
  a.game.newGame(st().rng.next(), 0);
  clearSelection();
  a.cursor = 0;
  a.finalRoundShown = false;
}

bool over() {
  const jp::Game& g = app().game;
  return g.currentPhase() == jp::Phase::GameOver && app().finalRoundShown;
}

int winner() { return app().game.matchWinner(); }

int toAct() {
  const jp::Game& g = app().game;
  if (g.currentPhase() != jp::Phase::Playing) {
    return st().mode == kids::Mode::Pass ? static_cast<int>(g.turn) : 0;
  }
  return static_cast<int>(g.turn);
}

void deviceStep() {
  App& a = app();
  if (a.game.currentPhase() != jp::Phase::Playing) return;
  if (a.game.turn != 1) return;
  const jp::Observation obs = jp::observe(a.game, 1);
  uint32_t rng = st().rng.next();
  jp::Skill skill = jp::Skill::Merchant;
  if (st().level == kids::Level::Hard) {
    skill = jp::Skill::Maharaja;
  } else if (st().level == kids::Level::Normal) {
    skill = st().rng.oneIn(2) ? jp::Skill::Maharaja : jp::Skill::Merchant;
  }
  const jp::Move move = jp::chooseMove(obs, skill, rng);
  if (!a.game.apply(move)) return;
  clearSelection();
  a.cursor = 0;
}

// ---- drawing helpers -------------------------------------------------------

void roundFill(const ui::Rect& r, const uint8_t color, const uint8_t radius) {
  dsn_fill_round(static_cast<int16_t>(r.x), static_cast<int16_t>(r.y), static_cast<int16_t>(r.w),
                 static_cast<int16_t>(r.h), color, radius, 15);
}

ui::Rect cellIn(const ui::Rect& band, const int count, const int index, const int gap) {
  const int cell = (band.w - (count - 1) * gap) / count;
  return ui::Rect{band.x + index * (cell + gap), band.y, cell, band.h};
}

void drawMarketCard(const ui::Rect& box, const uint8_t card, const bool selected, const bool dim, const bool cursor) {
  if (card == jp::kEmpty) {
    ui::frame(box, DSN_COLOR_DARK_GRAY, 1, 4);
    ui::text(ui::Rect{box.x, box.y + (box.h - ui::lineHeight(DSN_FONT_SMALL)) / 2, box.w,
                      ui::lineHeight(DSN_FONT_SMALL)},
             "EMPTY", DSN_FONT_SMALL, DSN_ALIGN_CENTER, 1, 0);
  } else {
    ui::fill(box, selected ? DSN_COLOR_LIGHT_GRAY : DSN_COLOR_WHITE);
    if (dim) {
      ui::frame(box, DSN_COLOR_DARK_GRAY, 1, 6);
    } else {
      ui::frame(box, DSN_COLOR_BLACK, selected ? 3 : 2, 6);
    }
    const int lh = ui::lineHeight(DSN_FONT_SMALL);
    const char* name = cardName(card);
    if (card != jp::kCamel && !ui::textFits(name, box.w - 4, 1, DSN_FONT_SMALL, DSN_TEXT_BOLD)) name = kShortNames[card];
    ui::text(ui::Rect{box.x + 2, box.y + (box.h - lh) / 2, box.w - 4, lh}, name, DSN_FONT_SMALL, DSN_ALIGN_CENTER, 1,
             selected ? DSN_TEXT_BOLD : 0);
  }
  if (cursor) ui::frame(ui::Rect{box.x - 3, box.y - 3, box.w + 6, box.h + 6}, DSN_COLOR_DARK_GRAY, 2, 8);
}

void drawHandCounter(const ui::Rect& box, const int good, const int held, const int picked, const bool cursor) {
  const int lhB = ui::lineHeight(DSN_FONT_BODY);
  const int lhS = ui::lineHeight(DSN_FONT_SMALL);
  ui::fill(box, held == 0 ? DSN_COLOR_LIGHT_GRAY : (picked > 0 ? DSN_COLOR_LIGHT_GRAY : DSN_COLOR_WHITE));
  if (held == 0) {
    ui::frame(box, DSN_COLOR_DARK_GRAY, 1, 6);
  } else {
    ui::frame(box, DSN_COLOR_BLACK, picked > 0 ? 3 : 2, 6);
  }
  ui::Str<16> count;
  if (picked > 0) {
    count.add(picked).add("/").add(held);
  } else {
    count.add(held);
  }
  const int block = lhB + 4 + lhS;
  const int top = box.y + (box.h - block) / 2;
  ui::text(ui::Rect{box.x, top, box.w, lhB}, count.c_str(), DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
  ui::text(ui::Rect{box.x + 1, top + lhB + 4, box.w - 2, lhS}, kShortNames[good], DSN_FONT_SMALL, DSN_ALIGN_CENTER, 1,
           0);
  if (cursor) ui::frame(ui::Rect{box.x - 3, box.y - 3, box.w + 6, box.h + 6}, DSN_COLOR_DARK_GRAY, 2, 8);
}

void drawPile(const ui::Rect& box, const int good) {
  const jp::Game& game = app().game;
  const int depth = game.goodsDepth[good];
  const int left = jp::kPileDepth[good] - depth;
  const int lhB = ui::lineHeight(DSN_FONT_BODY);
  const int lhS = ui::lineHeight(DSN_FONT_SMALL);
  ui::fill(box, left > 0 ? DSN_COLOR_WHITE : DSN_COLOR_LIGHT_GRAY);
  if (left > 0) {
    ui::frame(box, DSN_COLOR_BLACK, 2, 6);
  } else {
    ui::frame(box, DSN_COLOR_DARK_GRAY, 1, 6);
  }
  ui::Str<16> value;
  if (left > 0) {
    value.add(game.nextTokenValue(static_cast<jp::Good>(good), depth));
  } else {
    value.add("-");
  }
  ui::text(ui::Rect{box.x, box.y + 3, box.w, lhB}, value.c_str(), DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
  ui::text(ui::Rect{box.x + 1, box.y + 3 + lhB + 1, box.w - 2, lhS}, kShortNames[good], DSN_FONT_SMALL,
           DSN_ALIGN_CENTER, 1, 0);

  const int totalPips = jp::kPileDepth[good];
  const int pipGap = 2;
  const int cell = (box.w - 8) / totalPips;
  int pip = cell - pipGap;
  if (pip > 6) pip = 6;
  if (pip < 2) pip = 2;
  const int pipY = box.y + box.h - pip - 5;
  const int span = totalPips * pip + (totalPips - 1) * pipGap;
  const int startX = box.x + (box.w - span) / 2;
  for (int i = 0; i < totalPips; ++i) {
    const ui::Rect dot{startX + i * (pip + pipGap), pipY, pip, pip};
    if (i < depth) {
      ui::frame(dot, DSN_COLOR_DARK_GRAY, 1, 0);
    } else {
      ui::fill(dot, DSN_COLOR_BLACK);
    }
  }
}

void drawBonusStack(const ui::Rect& box, const int stack) {
  const jp::Game& game = app().game;
  const int left = jp::kBonusDepth[stack] - game.bonusDepth[stack];
  const int lhB = ui::lineHeight(DSN_FONT_BODY);
  ui::fill(box, left > 0 ? DSN_COLOR_WHITE : DSN_COLOR_LIGHT_GRAY);
  ui::frame(box, left > 0 ? DSN_COLOR_BLACK : DSN_COLOR_DARK_GRAY, left > 0 ? 2 : 1, 6);
  ui::Str<16> label;
  label.add(stack + 3).add("+ x").add(left);
  ui::text(ui::Rect{box.x, box.y + (box.h - lhB) / 2, box.w, lhB}, label.c_str(), DSN_FONT_BODY, DSN_ALIGN_CENTER, 1,
           DSN_TEXT_BOLD);
}

void drawHerdBox(const ui::Rect& box, const int camels, const int picked, const bool tappable, const bool cursor) {
  const int lhB = ui::lineHeight(DSN_FONT_BODY);
  ui::fill(box, picked > 0 ? DSN_COLOR_LIGHT_GRAY : DSN_COLOR_WHITE);
  if (tappable) {
    ui::frame(box, DSN_COLOR_BLACK, picked > 0 ? 3 : 2, 6);
  } else {
    ui::frame(box, DSN_COLOR_DARK_GRAY, 1, 6);
  }
  ui::Str<32> label;
  if (picked > 0) {
    label.add("YOUR CAMELS ").add(picked).add("/").add(camels);
  } else {
    label.add("YOUR ").add(camels).add(camels == 1 ? " CAMEL" : " CAMELS");
  }
  ui::text(ui::Rect{box.x + 4, box.y + (box.h - lhB) / 2, box.w - 8, lhB}, label.c_str(), DSN_FONT_BODY,
           DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
  if (cursor) ui::frame(ui::Rect{box.x - 3, box.y - 3, box.w + 6, box.h + 6}, DSN_COLOR_DARK_GRAY, 2, 8);
}

void drawTheirSide(const ui::Rect& box, const int them) {
  const jp::Game& game = app().game;
  const int lhS = ui::lineHeight(DSN_FONT_SMALL);
  ui::fill(box, DSN_COLOR_WHITE);
  ui::frame(box, DSN_COLOR_DARK_GRAY, 1, 6);
  ui::Str<48> label;
  label.add(them == 0 ? "YOU" : "DEVICE").add(" ").add(game.handSize(them)).add(" + ").add(game.herd[them]);
  label.add(game.herd[them] == 1 ? " CAMEL" : " CAMELS");
  ui::text(ui::Rect{box.x + 4, box.y + (box.h - lhS) / 2, box.w - 8, lhS}, label.c_str(), DSN_FONT_SMALL,
           DSN_ALIGN_CENTER, 1, 0);
}

void drawScoreStrip(const ui::Rect& box) {
  const jp::Game& game = app().game;
  const int lhB = ui::lineHeight(DSN_FONT_BODY);
  const int seat = seatNow();
  const int them = 1 - seat;
  const int yours = game.visibleScore(seat, seat);
  const int theirs = game.visibleScore(seat, them);
  const int theirBonus = game.bonusTokenCount(them);
  ui::Str<80> text;
  text.add("R").add(static_cast<int>(game.round)).add("  SEALS ").add(static_cast<int>(game.seals[seat])).add("-");
  text.add(static_cast<int>(game.seals[them])).add("  YOU ").add(yours);
  text.add("  THEM ").add(theirs);
  if (theirBonus > 0) text.add("+").add(theirBonus).add("?");
  text.add("  DECK ").add(game.deckRemaining());
  ui::text(ui::Rect{box.x, box.y, box.w, lhB}, text.c_str(), DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
}

void layoutBoard(App& a, const ui::Rect& area) {
  const int scoreH = 28;
  const int marketH = 112;
  const int pilesH = 82;
  const int bonusH = 34;
  const int handH = 92;
  const int bottomH = 42;
  const int commitH = 44;
  const int fixed = scoreH + marketH + pilesH + bonusH + handH + bottomH + commitH;
  int gap = (area.h - fixed) / 6;
  if (gap > 12) gap = 12;
  if (gap < 4) gap = 4;
  const int total = fixed + gap * 6;
  int y = area.y + (area.h - total) / 2;
  if (y < area.y) y = area.y;

  a.boxes.score = ui::Rect{area.x, y, area.w, scoreH};
  y += scoreH + gap;

  const ui::Rect marketBand{area.x, y, area.w, marketH};
  for (int i = 0; i < jp::kMarketSlots; ++i) a.boxes.market[i] = cellIn(marketBand, jp::kMarketSlots, i, 6);
  y += marketH + gap;

  const ui::Rect pilesBand{area.x, y, area.w, pilesH};
  for (int g = 0; g < jp::kGoodCount; ++g) a.boxes.piles[g] = cellIn(pilesBand, jp::kGoodCount, g, 4);
  y += pilesH + gap;

  const ui::Rect bonusBand{area.x, y, (area.w * 3) / 5, bonusH};
  for (int b = 0; b < jp::kBonusStacks; ++b) a.boxes.bonus[b] = cellIn(bonusBand, jp::kBonusStacks, b, 6);
  y += bonusH + gap;

  const ui::Rect handBand{area.x, y, area.w, handH};
  for (int g = 0; g < jp::kGoodCount; ++g) a.boxes.hand[g] = cellIn(handBand, jp::kGoodCount, g, 5);
  y += handH + gap;

  const ui::Rect bottomBand{area.x, y, area.w, bottomH};
  a.boxes.herd = ui::Rect{bottomBand.x, bottomBand.y, bottomBand.w * 42 / 100, bottomBand.h};
  // Their half says more, so it is the wider one.
  a.boxes.theirs = ui::Rect{bottomBand.x + bottomBand.w * 42 / 100 + 10, bottomBand.y,
                            bottomBand.w - bottomBand.w * 42 / 100 - 10, bottomBand.h};
  y += bottomH + gap;

  a.boxes.commit = ui::Rect{area.x, y, area.w, commitH};
}

void verdictText(ui::Str<48>& out) {
  const jp::Game& game = app().game;
  if (game.currentPhase() == jp::Phase::GameOver) {
    const int w = game.matchWinner();
    if (w < 0) {
      out.add("DRAWN MATCH");
    } else if (st().mode != kids::Mode::Pass && w == 0) {
      out.add("YOU WIN THE MATCH");
    } else {
      out.add(playerName(w)).add(" WINS THE MATCH");
    }
    return;
  }
  const int w = game.roundWinner();
  if (w < 0) {
    out.add("A DEAD HEAT, NO SEAL");
  } else if (st().mode != kids::Mode::Pass && w == 0) {
    out.add("YOU TAKE THE SEAL");
  } else {
    out.add(playerName(w)).add(" TAKES THE SEAL");
  }
}

void capsuleLabel(ui::Str<64>& out) {
  App& a = app();
  const jp::Game& game = a.game;
  if (game.currentPhase() != jp::Phase::Playing) {
    out.add(game.currentPhase() == jp::Phase::GameOver ? "SEE RESULT" : "NEXT ROUND");
    return;
  }
  if (!myTurn()) {
    out.add(st().mode == kids::Mode::Pass ? "OTHER PLAYER" : "THE DEVICE IS TRADING");
    return;
  }
  if (a.selCamelTake) {
    const int n = game.marketCamels();
    out.add("TAKE ").add(n).add(n == 1 ? " CAMEL" : " CAMELS");
    return;
  }
  const int marketPicked = popcount8(a.selMarket);
  int handPicked = 0;
  int onlyGood = -1;
  for (int g = 0; g < jp::kGoodCount; ++g) {
    if (a.selHand[g] == 0) continue;
    handPicked += a.selHand[g];
    onlyGood = onlyGood < 0 ? g : -2;
  }
  if (marketPicked == 1 && handPicked == 0 && a.selCamels == 0) {
    int slot = 0;
    while (((a.selMarket >> slot) & 1) == 0) ++slot;
    out.add("TAKE ").add(cardName(game.market[slot]));
    return;
  }
  if (marketPicked >= 1) {
    out.add("EXCHANGE ").add(handPicked + a.selCamels).add(" FOR ").add(marketPicked);
    return;
  }
  if (onlyGood >= 0) {
    const jp::Good good = static_cast<jp::Good>(onlyGood);
    if (jp::sellsInPairs(good) && a.selHand[onlyGood] < 2) {
      out.add(kGoodNames[onlyGood]).add(" SELLS IN PAIRS");
      return;
    }
    const int value = game.saleValue(good, a.selHand[onlyGood]);
    out.add("SELL ").add(static_cast<int>(a.selHand[onlyGood])).add(" ").add(kGoodNames[onlyGood]).add(" -> ").add(value);
    return;
  }
  out.add("YOUR MOVE");
}

void drawRound(const ui::Rect& area) {
  App& a = app();
  const jp::Game& game = a.game;
  const int lhT = ui::lineHeight(DSN_FONT_TITLE);
  const int lhB = ui::lineHeight(DSN_FONT_BODY);
  int y = area.y;

  ui::Str<24> heading;
  heading.add(game.currentPhase() == jp::Phase::GameOver ? "FINAL ROUND " : "ROUND ").add(static_cast<int>(game.round));
  ui::text(ui::Rect{area.x, y, area.w, lhT}, heading.c_str(), DSN_FONT_TITLE, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
  y += lhT + 4;

  ui::Str<48> verdict;
  verdictText(verdict);
  const int bannerH = lhB + 14;
  roundFill(ui::Rect{area.x, y, area.w, bannerH}, DSN_COLOR_BLACK, static_cast<uint8_t>(bannerH / 2));
  ui::text(ui::Rect{area.x, y + (bannerH - lhB) / 2, area.w, lhB}, verdict.c_str(), DSN_FONT_BODY, DSN_ALIGN_CENTER, 1,
           DSN_TEXT_INVERTED | DSN_TEXT_BOLD);
  y += bannerH + 8;

  const int labelW = 118;
  const int colW = (area.w - labelW) / 2;
  ui::text(ui::Rect{area.x + labelW, y, colW, lhB}, playerName(0), DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
  ui::text(ui::Rect{area.x + labelW + colW, y, colW, lhB}, playerName(1), DSN_FONT_BODY, DSN_ALIGN_CENTER, 1,
           DSN_TEXT_BOLD);
  y += lhB + 4;

  const int totalH = lhT + 6;
  const int sealsH = 24;
  const int promptH = lhB + 20;
  const int promptY = area.y + area.h - promptH;
  const int sealsY = promptY - 10 - sealsH;
  const int totalY = sealsY - 6 - totalH;
  int rowH = (totalY - 8 - y) / 8;
  if (rowH > 44) rowH = 44;
  if (rowH < 20) rowH = 20;

  for (int g = 0; g < jp::kGoodCount; ++g) {
    const int rowY = y + g * rowH;
    ui::text(ui::Rect{area.x + 4, rowY + (rowH - lhB) / 2, labelW - 8, lhB}, kGoodNames[g], DSN_FONT_BODY, DSN_ALIGN_LEFT,
             1, 0);
    ui::Str<16> left;
    left.add(game.goodsRupees(0, static_cast<jp::Good>(g)));
    ui::Str<16> right;
    right.add(game.goodsRupees(1, static_cast<jp::Good>(g)));
    ui::text(ui::Rect{area.x + labelW, rowY + (rowH - lhB) / 2, colW, lhB}, left.c_str(), DSN_FONT_BODY,
             DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
    ui::text(ui::Rect{area.x + labelW + colW, rowY + (rowH - lhB) / 2, colW, lhB}, right.c_str(), DSN_FONT_BODY,
             DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
    ui::fill(ui::Rect{area.x, rowY + rowH - 1, area.w, 1}, DSN_COLOR_LIGHT_GRAY);
  }

  const int bonusRowY = y + jp::kGoodCount * rowH;
  ui::text(ui::Rect{area.x + 4, bonusRowY + (rowH - lhB) / 2, labelW - 8, lhB}, "BONUS", DSN_FONT_BODY, DSN_ALIGN_LEFT,
           1, 0);
  {
    ui::Str<16> left;
    left.add(game.bonusRupees(0));
    ui::Str<16> right;
    right.add(game.bonusRupees(1));
    ui::text(ui::Rect{area.x + labelW, bonusRowY + (rowH - lhB) / 2, colW, lhB}, left.c_str(), DSN_FONT_BODY,
             DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
    ui::text(ui::Rect{area.x + labelW + colW, bonusRowY + (rowH - lhB) / 2, colW, lhB}, right.c_str(), DSN_FONT_BODY,
             DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
    ui::fill(ui::Rect{area.x, bonusRowY + rowH - 1, area.w, 1}, DSN_COLOR_LIGHT_GRAY);
  }

  const int camelRowY = y + (jp::kGoodCount + 1) * rowH;
  ui::text(ui::Rect{area.x + 4, camelRowY + (rowH - lhB) / 2, labelW - 8, lhB}, "CAMEL TOKEN", DSN_FONT_BODY,
           DSN_ALIGN_LEFT, 1, 0);
  {
    const int camelSeat = game.camelTokenSeat();
    ui::Str<16> left;
    left.add(camelSeat == 0 ? jp::kCamelTokenValue : 0);
    ui::Str<16> right;
    right.add(camelSeat == 1 ? jp::kCamelTokenValue : 0);
    ui::text(ui::Rect{area.x + labelW, camelRowY + (rowH - lhB) / 2, colW, lhB}, left.c_str(), DSN_FONT_BODY,
             DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
    ui::text(ui::Rect{area.x + labelW + colW, camelRowY + (rowH - lhB) / 2, colW, lhB}, right.c_str(), DSN_FONT_BODY,
             DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
  }

  ui::text(ui::Rect{area.x + 4, totalY + (totalH - lhB) / 2, labelW - 8, lhB}, "RUPEES", DSN_FONT_BODY, DSN_ALIGN_LEFT,
           1, 0);
  {
    ui::Str<16> left;
    left.add(game.score(0));
    ui::Str<16> right;
    right.add(game.score(1));
    ui::text(ui::Rect{area.x + labelW, totalY + (totalH - lhT) / 2, colW, lhT}, left.c_str(), DSN_FONT_TITLE,
             DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
    ui::text(ui::Rect{area.x + labelW + colW, totalY + (totalH - lhT) / 2, colW, lhT}, right.c_str(), DSN_FONT_TITLE,
             DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
  }

  ui::text(ui::Rect{area.x + 4, sealsY + (sealsH - lhB) / 2, labelW - 8, lhB}, "SEALS", DSN_FONT_BODY, DSN_ALIGN_LEFT,
           1, 0);
  const int pip = 16;
  const int pipGap = 8;
  const int span = jp::kSealsToWin * pip + (jp::kSealsToWin - 1) * pipGap;
  for (int s = 0; s < 2; ++s) {
    const int colX = area.x + labelW + s * colW;
    const int startX = colX + (colW - span) / 2;
    for (int i = 0; i < jp::kSealsToWin; ++i) {
      const ui::Rect dot{startX + i * (pip + pipGap), sealsY + (sealsH - pip) / 2, pip, pip};
      if (i < game.seals[s]) {
        roundFill(dot, DSN_COLOR_BLACK, static_cast<uint8_t>(pip / 2));
      } else {
        ui::frame(dot, DSN_COLOR_BLACK, 2, static_cast<uint8_t>(pip / 2));
      }
    }
  }

  const int promptW = area.w < 260 ? area.w : 260;
  const int promptX = area.x + (area.w - promptW) / 2;
  roundFill(ui::Rect{promptX, promptY, promptW, promptH}, DSN_COLOR_BLACK, static_cast<uint8_t>(promptH / 2));
  ui::Str<24> prompt;
  prompt.add(game.currentPhase() == jp::Phase::GameOver ? "SEE RESULT" : "NEXT ROUND");
  ui::text(ui::Rect{promptX, promptY + (promptH - lhB) / 2, promptW, lhB}, prompt.c_str(), DSN_FONT_BODY,
           DSN_ALIGN_CENTER, 1, DSN_TEXT_INVERTED | DSN_TEXT_BOLD);
}

void drawPlay(const ui::Rect& area) {
  App& a = app();
  const jp::Game& game = a.game;
  if (game.currentPhase() != jp::Phase::Playing) {
    drawRound(area);
    return;
  }
  layoutBoard(a, area);
  const int seat = seatNow();
  const int them = 1 - seat;
  const bool yours = myTurn();
  const bool handFull = game.handSize(seat) >= jp::kHandLimit;

  drawScoreStrip(a.boxes.score);

  for (int i = 0; i < jp::kMarketSlots; ++i) {
    const uint8_t card = game.market[i];
    const bool selected = card == jp::kCamel ? a.selCamelTake : (((a.selMarket >> i) & 1) != 0);
    const bool dim = !yours || (card != jp::kCamel && handFull && a.selMarket == 0 && !a.selCamelTake);
    drawMarketCard(a.boxes.market[i], card, selected, dim, a.cursor == kCursorMarket + i);
  }
  for (int g = 0; g < jp::kGoodCount; ++g) drawPile(a.boxes.piles[g], g);
  for (int b = 0; b < jp::kBonusStacks; ++b) drawBonusStack(a.boxes.bonus[b], b);
  for (int g = 0; g < jp::kGoodCount; ++g) {
    drawHandCounter(a.boxes.hand[g], g, game.hand[seat][g], a.selHand[g], a.cursor == kCursorHand + g);
  }
  drawHerdBox(a.boxes.herd, game.herd[seat], a.selCamels, yours && a.selMarket != 0, a.cursor == kCursorHerd);
  drawTheirSide(a.boxes.theirs, them);

  ui::Str<64> capsule;
  capsuleLabel(capsule);
  jp::Move move;
  const bool canCommit = yours && selectionMove(move);
  const ui::Rect box = a.boxes.commit;
  if (canCommit) {
    roundFill(box, DSN_COLOR_BLACK, 10);
  } else {
    roundFill(box, DSN_COLOR_LIGHT_GRAY, 10);
    ui::frame(box, DSN_COLOR_BLACK, 1, 10);
  }
  const int lhB = ui::lineHeight(DSN_FONT_BODY);
  ui::text(ui::Rect{box.x, box.y + (box.h - lhB) / 2, box.w, lhB}, capsule.c_str(), DSN_FONT_BODY, DSN_ALIGN_CENTER, 1,
           (canCommit ? DSN_TEXT_INVERTED : 0) | DSN_TEXT_BOLD);
  if (a.cursor == kCursorCommit) {
    ui::frame(ui::Rect{box.x - 3, box.y - 3, box.w + 6, box.h + 6}, DSN_COLOR_DARK_GRAY, 2, 12);
  }
}

bool onTap(const int x, const int y) {
  App& a = app();
  if (a.game.currentPhase() != jp::Phase::Playing) return advanceRound();
  if (!myTurn()) return false;
  for (int i = 0; i < jp::kMarketSlots; ++i) {
    if (a.boxes.market[i].contains(x, y)) {
      a.cursor = kCursorMarket + i;
      tapMarket(i);
      return true;
    }
  }
  for (int g = 0; g < jp::kGoodCount; ++g) {
    if (a.boxes.hand[g].contains(x, y)) {
      a.cursor = kCursorHand + g;
      tapHand(g);
      return true;
    }
  }
  if (a.boxes.herd.contains(x, y)) {
    a.cursor = kCursorHerd;
    tapHerd();
    return true;
  }
  if (a.boxes.commit.contains(x, y)) {
    a.cursor = kCursorCommit;
    return commitSelection();
  }
  if (!selectionEmpty()) {
    clearSelection();
    return true;
  }
  return false;
}

bool onKey(const uint32_t type) {
  if (type != DSN_EV_CONFIRM && type != DSN_EV_PREV && type != DSN_EV_NEXT) return false;
  App& a = app();
  if (a.game.currentPhase() != jp::Phase::Playing) {
    if (type == DSN_EV_CONFIRM) return advanceRound();
    return false;
  }
  if (!myTurn()) return false;
  if (a.cursor < 0 || a.cursor >= kCursorCount) a.cursor = 0;
  if (type == DSN_EV_PREV || type == DSN_EV_NEXT) {
    const int dir = type == DSN_EV_NEXT ? 1 : -1;
    a.cursor = (a.cursor + dir + kCursorCount) % kCursorCount;
    return true;
  }
  activateItem(a.cursor);
  return true;
}

void statusLine(ui::Str<96>& out) {
  const jp::Game& game = app().game;
  const jp::Phase phase = game.currentPhase();
  if (phase != jp::Phase::Playing) {
    if (phase == jp::Phase::GameOver) {
      out.add("MATCH OVER. ");
    } else {
      out.add("ROUND ").add(static_cast<int>(game.round)).add(" OVER. ");
    }
    ui::Str<48> verdict;
    verdictText(verdict);
    out.add(verdict.c_str()).add(".");
    return;
  }
  if (!game.hasLastMove()) {
    out.add("ROUND ").add(static_cast<int>(game.round)).add(". ").add(playerName(game.turn));
    out.add(st().mode != kids::Mode::Pass && game.turn == 0 ? " GO FIRST." : " GOES FIRST.");
    return;
  }
  out.add(playerName(game.lastMover()));
  switch (game.lastMoveKind()) {
    case jp::Move::Kind::TakeOne:
      out.add(" TOOK A ").add(cardName(game.lastCard));
      break;
    case jp::Move::Kind::TakeCamels: {
      const int n = game.lastCount;
      out.add(" TOOK ").add(n).add(n == 1 ? " CAMEL" : " CAMELS");
      break;
    }
    case jp::Move::Kind::Exchange:
      out.add(" TRADED ").add(static_cast<int>(game.lastCount)).add(" CARDS");
      break;
    case jp::Move::Kind::Sell:
      out.add(" SOLD ")
          .add(static_cast<int>(game.lastCount))
          .add(" ")
          .add(kGoodNames[game.lastCard])
          .add(" FOR ")
          .add(game.lastSaleValue());
      break;
  }
  if (game.lastTookBonus()) out.add(" + BONUS");
  out.add(". ");
  if (static_cast<int>(game.turn) == seatNow()) {
    out.add("YOUR MOVE");
  } else if (st().mode == kids::Mode::Pass) {
    out.add(playerName(game.turn)).add("'S MOVE");
  } else {
    out.add("THE DEVICE MOVES");
  }
}

void resultLine(ui::Str<96>& out) {
  const jp::Game& game = app().game;
  out.add("SEALS ").add(static_cast<int>(game.seals[0])).add("-").add(static_cast<int>(game.seals[1]));
  out.add("   LAST ROUND ").add(game.score(0)).add("-").add(game.score(1));
}

}  // namespace

int main() {
  App state{};
  gApp = &state;
  static const kidsdeck::Game g = {
      "JAIPUR",
      kHowTo,
      8,
      true,
      true,
      {"EASY", "NORMAL", "HARD"},
      "Menu\nSelect\nPrev\nNext",
      newGame,
      over,
      winner,
      toAct,
      deviceStep,
      drawPlay,
      onTap,
      onKey,
      statusLine,
      resultLine,
  };
  return kidsdeck::run(g);
}
