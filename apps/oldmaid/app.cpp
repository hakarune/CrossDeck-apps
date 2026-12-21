// Old Maid for CrossDeck: two of every picture and one Old Maid. Ported from
// CrossRetro's kids Old Maid. GPL-3.0-or-later.
#include "deckpp.h"
#include "kids/kidsdeck.h"
#include "logic.h"

namespace {

const char* const kHowTo[] = {
    "THERE ARE TWO OF EVERY PICTURE, AND ONE OLD MAID. PAIRS GO DOWN BY THEMSELVES.",
    "ON YOUR TURN, TAP ONE OF THE OTHER PLAYER'S CARDS TO TAKE IT. YOU CANNOT SEE WHAT IT IS!",
    "IF IT MATCHES A CARD YOU HAVE, THE PAIR GOES DOWN. THEN IT IS THEIR TURN TO TAKE ONE OF YOURS.",
    "WHOEVER IS LEFT HOLDING THE OLD MAID AT THE END LOSES. THE LEVEL SETS HOW MANY PAIRS THERE ARE.",
};

constexpr int kColumns = 7;
constexpr int kGap = 8;
constexpr int kRowGap = 6;
constexpr int kLabelH = 20;
constexpr int kLabelGap = 4;

oldmaid::Game game;
ui::Rect area;
// The face-down cards of the other hand, as drawn, for taps.
ui::Rect tapRects[oldmaid::kMaxHand];
int tapCount = 0;
// Button cursor: a card in the other hand.
int cursor = 0;

kidsdeck::State& st() { return kidsdeck::state(); }

// Whose cards the screen is showing. A device game always shows seat 0,
// the player; a pass and play game shows the seat whose turn it is.
int viewSeat() { return st().mode == kids::Mode::Pass ? game.turn : 0; }

void fixCursor() {
  const int n = game.count[1 - viewSeat()];
  if (n <= 0) {
    cursor = 0;
  } else if (cursor < 0) {
    cursor = 0;
  } else if (cursor >= n) {
    cursor = n - 1;
  }
}

const char* article(const char* word) {
  if (word == nullptr) return "A";
  switch (word[0]) {
    case 'A':
    case 'E':
    case 'I':
    case 'O':
    case 'U':
      return "AN";
    default:
      return "A";
  }
}

ui::Rect fitPicture(const ui::Rect& box, const int bw, const int bh) {
  if (bw <= 0 || bh <= 0) return box;
  int w = box.w;
  int h = box.h;
  if (w * bh > h * bw) {
    w = h * bw / bh;
  } else {
    h = w * bh / bw;
  }
  if (w < 1) w = 1;
  if (h < 1) h = 1;
  return ui::Rect{box.x + (box.w - w) / 2, box.y + (box.h - h) / 2, w, h};
}

void drawFace(const ui::Rect& c, const uint8_t card) {
  ui::fill(c, DSN_COLOR_WHITE);
  const int frame = c.w >= 70 ? 3 : 2;
  ui::frame(c, DSN_COLOR_BLACK, frame, 0);
  const bool named = c.w >= 96 && c.h >= 120;
  const int nameH = named ? 18 : 0;
  const int pad = frame + 3;
  const ui::Rect art{c.x + pad, c.y + pad, c.w - pad * 2, c.h - pad * 2 - nameH};
  const bool maid = card == oldmaid::kMaid;
  const uint8_t* bits = maid ? kidsart::oldMaidBits() : kidsart::cardBits(game.picture[card]);
  ui::picture(fitPicture(art, kidsart::kCardSide, kidsart::kCardSide), bits, kidsart::kCardSide,
              kidsart::kCardSide, true);
  if (named) {
    ui::text(ui::Rect{c.x, c.y + c.h - pad - nameH, c.w, nameH},
             maid ? "OLD MAID" : kidsart::cardLabel(game.picture[card]), DSN_FONT_SMALL, DSN_ALIGN_CENTER, 1, 0);
  }
}

void drawBack(const ui::Rect& c) {
  ui::fill(c, DSN_COLOR_WHITE);
  const int inset = c.w >= 70 ? 5 : 3;
  const ui::Rect inner{c.x + inset, c.y + inset, c.w - inset * 2, c.h - inset * 2};
  ui::picture(fitPicture(inner, kidsart::kBackWidth, kidsart::kBackHeight),
              kidsart::backBits(kidsart::Back::Maid), kidsart::kBackWidth, kidsart::kBackHeight, true);
  ui::frame(c, DSN_COLOR_BLACK, c.w >= 70 ? 3 : 2, 0);
}

ui::Rect gridCard(const int top, const int index, const int count, const int cardW, const int cardH) {
  const int row = index / kColumns;
  const int col = index % kColumns;
  const int first = row * kColumns;
  int inRow = count - first;
  if (inRow > kColumns) inRow = kColumns;
  if (inRow < 1) inRow = 1;
  const int rowW = inRow * cardW + (inRow - 1) * kGap;
  const int left = area.x + (area.w - rowW) / 2;
  return ui::Rect{left + col * (cardW + kGap), top + row * (cardH + kRowGap), cardW, cardH};
}

void newGame() {
  oldmaid::deal(game, st().level, st().rng);
  cursor = 0;
  tapCount = 0;
  fixCursor();
}

bool over() { return oldmaid::over(game); }
int winner() { return oldmaid::winner(game); }
int toAct() { return game.turn; }

void deviceStep() {
  if (oldmaid::over(game) || game.count[0] <= 0) return;
  const int at = st().rng.below(game.count[0]);
  oldmaid::take(game, at, st().rng);
  fixCursor();
}

void drawPlay(const ui::Rect& r) {
  area = r;
  fixCursor();
  const int me = viewSeat();
  const int them = 1 - me;

  const int cardW = (area.w - kGap * (kColumns - 1)) / kColumns;
  const int cardH = cardW * 4 / 3;
  const int gridH = cardH * 2 + kRowGap;
  const int blockH = kLabelH + kLabelGap + gridH;
  const int halfH = area.h / 2;
  const int theirBlockY = area.y + (halfH - blockH) / 2;
  const int myBlockY = area.y + halfH + (halfH - blockH) / 2;

  ui::Str<48> theirs;
  theirs.add(kidsdeck::seatName(them)).add(": ").add(game.count[them]).add(" CARDS");
  ui::text(ui::Rect{area.x, theirBlockY, area.w, kLabelH}, theirs.c_str(), DSN_FONT_SMALL, DSN_ALIGN_CENTER, 1,
           DSN_TEXT_BOLD);

  ui::Str<48> mine;
  mine.add(kidsdeck::seatName(me)).add(": ").add(game.pairs[me]).add(" PAIRS DOWN");
  ui::text(ui::Rect{area.x, myBlockY, area.w, kLabelH}, mine.c_str(), DSN_FONT_SMALL, DSN_ALIGN_CENTER, 1,
           DSN_TEXT_BOLD);

  ui::fill(ui::Rect{area.x + area.w / 2 - 80, area.y + halfH - 1, 160, 2}, DSN_COLOR_LIGHT_GRAY);

  const int theirTop = theirBlockY + kLabelH + kLabelGap;
  tapCount = game.count[them];
  for (int i = 0; i < tapCount; ++i) {
    const ui::Rect c = gridCard(theirTop, i, tapCount, cardW, cardH);
    tapRects[i] = c;
    drawBack(c);
  }
  if (!ui::hasTouch() && !oldmaid::over(game) && tapCount > 0) {
    const ui::Rect c = tapRects[cursor];
    ui::frame(ui::Rect{c.x - 4, c.y - 4, c.w + 8, c.h + 8}, DSN_COLOR_DARK_GRAY, 2, 6);
  }

  const int myTop = myBlockY + kLabelH + kLabelGap;
  for (int i = 0; i < game.count[me]; ++i) {
    drawFace(gridCard(myTop, i, game.count[me], cardW, cardH), game.hand[me][i]);
  }
}

bool onTap(const int x, const int y) {
  if (oldmaid::over(game)) return false;
  const int me = viewSeat();
  if (game.turn != me) return false;
  const int them = 1 - me;
  if (tapCount != game.count[them]) return false;
  for (int i = 0; i < tapCount; ++i) {
    const ui::Rect c = tapRects[i];
    // A few pixels of slack round each card: small fingers land near, not on.
    if (x >= c.x - 5 && x < c.x + c.w + 5 && y >= c.y - 5 && y < c.y + c.h + 5) {
      cursor = i;
      if (!oldmaid::take(game, i, st().rng)) return false;
      fixCursor();
      return true;
    }
  }
  return false;
}

bool onKey(const uint32_t type) {
  if (oldmaid::over(game)) return false;
  const int me = viewSeat();
  if (game.turn != me) return false;
  const int n = game.count[1 - me];
  if (n <= 0) return false;
  fixCursor();
  if (type == DSN_EV_CONFIRM) {
    if (!oldmaid::take(game, cursor, st().rng)) return false;
    fixCursor();
    return true;
  }
  if (type == DSN_EV_PREV || type == DSN_EV_NEXT) {
    // kidsdeck passes only the masked event type, so left and right arrive as
    // the same PREV and NEXT as up and down; walk the hand in one cycle.
    cursor = (cursor + (type == DSN_EV_NEXT ? 1 : n - 1)) % n;
    return true;
  }
  return false;
}

void statusLine(ui::Str<96>& out) {
  const int me = viewSeat();
  if (game.lastSeat == oldmaid::kNone) {
    if (st().mode == kids::Mode::Device) {
      out.add(ui::say("TAP ONE OF THE DEVICE'S CARDS TO TAKE IT.", "PICK ONE OF THE DEVICE'S CARDS TO TAKE."));
    } else {
      out.add(kidsdeck::seatName(game.turn)).add(kidsdeck::isYou(game.turn) ? " GO FIRST. " : " GOES FIRST. ")
          .add(ui::say("TAP ONE OF THEIR CARDS.", "PICK ONE OF THEIR CARDS."));
    }
    return;
  }
  const int taker = game.lastSeat;
  const bool maid = game.lastCard == oldmaid::kMaid;
  const char* name = maid ? "OLD MAID" : kidsart::cardLabel(game.picture[game.lastCard]);
  if (taker == me) {
    out.add("YOU TOOK ");
    if (maid) {
      out.add("THE ");
    } else {
      out.add(article(name)).add(" ");
    }
    out.add(name);
  } else {
    out.add(kidsdeck::seatName(taker)).add(" TOOK YOUR ").add(name);
  }
  out.add(game.lastPaired ? " AND MADE A PAIR!" : ".");
}

void resultLine(ui::Str<96>& out) {
  const int loser = oldmaid::holderOfMaid(game);
  out.add(loser < 0 ? "NOBODY" : kidsdeck::seatName(loser)).add(" HAD THE OLD MAID");
}

}  // namespace

int main() {
  static const kidsdeck::Game g = {
      "OLD MAID", kHowTo, 4, true, true, {"6 PAIRS", "9 PAIRS", "12 PAIRS"},
      "Menu\nTake\nPrev\nNext",
      newGame, over, winner, toAct, deviceStep, drawPlay, onTap, onKey, statusLine, resultLine,
  };
  return kidsdeck::run(g);
}
