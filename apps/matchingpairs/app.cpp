// Matching Pairs for CrossDeck: turn over two cards, keep the pairs you match.
// Ported from CrossRetro's kids pairs game. GPL-3.0-or-later.
#include "deckpp.h"
#include "kids/kidsdeck.h"
#include "logic.h"

namespace {

const char* const kHowTo[] = {
    "ALL THE CARDS ARE FACE DOWN. EVERY PICTURE IS ON TWO OF THEM.",
    "TAP TWO CARDS TO TURN THEM OVER. IF THEY MATCH, THEY ARE YOURS AND YOU GO AGAIN.",
    "IF THEY DO NOT MATCH, THEY STAY UP UNTIL THE NEXT CARD IS TURNED. REMEMBER WHERE THEY WERE!",
    "WHOEVER HAS THE MOST PAIRS AT THE END WINS. THE LEVEL SETS HOW MANY CARDS, AND HOW WELL THE DEVICE "
    "REMEMBERS.",
};

memory::Game game;
memory::Brain brain;
ui::Rect area;
// Button cursor: the card Confirm would turn over.
int cursor = 0;

kidsdeck::State& st() { return kidsdeck::state(); }

void layout(int& left, int& top, int& width, int& height, int& gap) {
  const int columns = game.columns < 1 ? 1 : game.columns;
  const int rows = game.rows < 1 ? 1 : game.rows;
  gap = columns >= 5 ? 8 : 12;
  // Cards a little taller than wide, as large as the table allows.
  width = (area.w - gap * (columns - 1)) / columns;
  height = (area.h - gap * (rows - 1)) / rows;
  if (height > width * 4 / 3) height = width * 4 / 3;
  if (width > height) width = height;
  left = area.x + (area.w - (width * columns + gap * (columns - 1))) / 2;
  top = area.y + (area.h - (height * rows + gap * (rows - 1))) / 2;
}

ui::Rect cardRect(const int at) {
  int left = 0;
  int top = 0;
  int width = 1;
  int height = 1;
  int gap = 12;
  layout(left, top, width, height, gap);
  const int columns = game.columns < 1 ? 1 : game.columns;
  return ui::Rect{left + (at % columns) * (width + gap), top + (at / columns) * (height + gap), width, height};
}

// Fits a picture inside box at its own aspect ratio, centred.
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

void drawFace(const ui::Rect& c, const int card) {
  ui::fill(c, DSN_COLOR_WHITE);
  const int frame = c.w >= 70 ? 3 : 2;
  ui::frame(c, DSN_COLOR_BLACK, frame, 0);
  const bool named = c.w >= 96 && c.h >= 120;
  const int nameH = named ? 18 : 0;
  const int pad = frame + 3;
  const ui::Rect art{c.x + pad, c.y + pad, c.w - pad * 2, c.h - pad * 2 - nameH};
  ui::picture(fitPicture(art, kidsart::kCardSide, kidsart::kCardSide), kidsart::cardBits(card),
              kidsart::kCardSide, kidsart::kCardSide, true);
  if (named) {
    ui::text(ui::Rect{c.x, c.y + c.h - pad - nameH, c.w, nameH}, kidsart::cardLabel(card), DSN_FONT_SMALL,
             DSN_ALIGN_CENTER, 1, 0);
  }
}

void drawBack(const ui::Rect& c) {
  ui::fill(c, DSN_COLOR_WHITE);
  const int inset = c.w >= 70 ? 5 : 3;
  const ui::Rect inner{c.x + inset, c.y + inset, c.w - inset * 2, c.h - inset * 2};
  ui::picture(fitPicture(inner, kidsart::kBackWidth, kidsart::kBackHeight),
              kidsart::backBits(kidsart::Back::Circuit), kidsart::kBackWidth, kidsart::kBackHeight, true);
  ui::frame(c, DSN_COLOR_BLACK, c.w >= 70 ? 3 : 2, 0);
}

int nextPlayable(const int from, const int dir) {
  const int n = game.count;
  if (n < 1) return -1;
  for (int step = 1; step <= n; ++step) {
    int i = from + dir * step;
    while (i < 0) i += n;
    while (i >= n) i -= n;
    if (memory::canFlip(game, i)) return i;
  }
  return -1;
}

void fixCursor() {
  if (game.count == 0) {
    cursor = 0;
    return;
  }
  if (cursor < 0 || cursor >= game.count) cursor = 0;
  if (memory::canFlip(game, cursor)) return;
  const int found = nextPlayable(cursor, 1);
  if (found >= 0) cursor = found;
}

void newGame() {
  memory::deal(game, st().level, st().rng);
  brain.reset();
  cursor = 0;
  fixCursor();
}

bool over() { return memory::over(game); }
int winner() { return memory::winner(game); }
int toAct() { return game.turn; }

bool flipCard(const int at) {
  if (memory::flip(game, at) == memory::Flip::Refused) return false;
  if (st().mode == kids::Mode::Device) brain.see(game, at, st().level, st().rng);
  return true;
}

void deviceStep() {
  const int at = brain.choose(game, st().rng);
  if (at < 0) return;
  if (memory::flip(game, at) != memory::Flip::Refused) brain.see(game, at, st().level, st().rng);
}

void drawPlay(const ui::Rect& r) {
  area = r;
  const bool buttons = !ui::hasTouch();
  for (int i = 0; i < game.count; ++i) {
    const ui::Rect c = cardRect(i);
    if (game.taken[i] != 0) {
      ui::fill(c, DSN_COLOR_LIGHT_GRAY);
      continue;
    }
    const bool faceUp = memory::isUp(game, i) || memory::isPeek(game, i);
    if (faceUp) {
      drawFace(c, game.face[i]);
    } else {
      drawBack(c);
    }
    if (memory::isUp(game, i)) {
      ui::frame(ui::Rect{c.x - 4, c.y - 4, c.w + 8, c.h + 8}, DSN_COLOR_BLACK, 3, 0);
    }
    if (buttons && i == cursor && !memory::over(game)) {
      ui::frame(ui::Rect{c.x - 4, c.y - 4, c.w + 8, c.h + 8}, DSN_COLOR_DARK_GRAY, 2, 6);
    }
  }
}

bool onTap(const int x, const int y) {
  for (int i = 0; i < game.count; ++i) {
    const ui::Rect c = cardRect(i);
    // A few pixels of slack round each card: small fingers land near, not on.
    if (x >= c.x - 4 && x < c.x + c.w + 4 && y >= c.y - 4 && y < c.y + c.h + 4) {
      if (!flipCard(i)) return false;
      cursor = i;
      fixCursor();
      return true;
    }
  }
  return false;
}

bool onKey(const uint32_t type) {
  if (type == DSN_EV_CONFIRM) {
    if (!memory::canFlip(game, cursor)) return false;
    if (!flipCard(cursor)) return false;
    fixCursor();
    return true;
  }
  const int dir = type == DSN_EV_NEXT ? 1 : -1;
  if (!memory::canFlip(game, cursor)) fixCursor();
  const int next = nextPlayable(cursor, dir);
  if (next < 0) return false;
  cursor = next;
  return true;
}

void statusLine(ui::Str<96>& out) {
  out.add(kidsdeck::seatName(0)).add(": ").add(game.pairs[0]);
  out.add("   ").add(kidsdeck::seatName(1)).add(": ").add(game.pairs[1]);
  out.add(". ");
  if (st().mode == kids::Mode::Device) {
    out.add(game.turn == 0 ? "YOUR TURN" : "THE DEVICE IS THINKING");
  } else {
    out.add(kidsdeck::seatName(game.turn)).add("'S TURN");
  }
}

void resultLine(ui::Str<96>& out) {
  const int hi = game.pairs[0] > game.pairs[1] ? game.pairs[0] : game.pairs[1];
  const int lo = game.pairs[0] > game.pairs[1] ? game.pairs[1] : game.pairs[0];
  out.add(hi).add(" PAIRS TO ").add(lo);
}

}  // namespace

int main() {
  static const kidsdeck::Game g = {
      "MATCHING PAIRS", kHowTo, 4, true, true, {"6 PAIRS", "8 PAIRS", "15 PAIRS"},
      "Menu\nTurn\nPrev\nNext",
      newGame, over, winner, toAct, deviceStep, drawPlay, onTap, onKey, statusLine, resultLine,
  };
  return kidsdeck::run(g);
}
