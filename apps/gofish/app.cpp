// Go Fish for CrossDeck: ask for a picture you hold and go again when you get
// it. Ported from CrossRetro's kids Go Fish. GPL-3.0-or-later.
#include "deckpp.h"
#include "kids/kidsdeck.h"
#include "logic.h"

namespace {

const char* const kHowTo[] = {
    "THERE ARE FOUR OF EVERY PICTURE. ANY TWO THE SAME ARE A PAIR, AND GO DOWN BY THEMSELVES.",
    "ON YOUR TURN, TAP ONE OF YOUR CARDS TO ASK FOR ITS PICTURE. IF THE OTHER PLAYER HAS ONE, YOU GET IT AND GO "
    "AGAIN.",
    "IF THEY DO NOT, GO FISH! YOU TAKE A CARD FROM THE POND. IF IT IS THE ONE YOU ASKED FOR, YOU GO AGAIN.",
    "WHEN ALL THE PAIRS ARE DOWN, WHOEVER HAS THE MOST WINS. THE LEVEL SETS HOW MUCH THE DEVICE REMEMBERS.",
};

constexpr int kHandColumns = 5;
constexpr int kStripHeight = 96;
constexpr int kPairsHeight = 30;

gofish::Game game;
gofish::Brain brain;
ui::Rect board;
// Button cursor: an index into the hand's ranks.
int cursor = 0;

kidsdeck::State& st() { return kidsdeck::state(); }

int viewSeat() { return st().mode == kids::Mode::Pass ? game.turn : 0; }

// The ranks in `seat`'s hand, in rank order; returns how many.
int hand(const int seat, int* ranks) {
  int n = 0;
  for (int r = 0; r < gofish::kRanks; ++r) {
    if (game.have[seat][r] != 0) ranks[n++] = r;
  }
  return n;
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
  const int line = ui::lineHeight(DSN_FONT_SMALL);
  const bool named = c.h >= 120 && ui::textFits(kidsart::cardLabel(card), c.w - 4, 1, DSN_FONT_SMALL, 0);
  const int nameH = named ? line : 0;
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
  ui::picture(fitPicture(inner, kidsart::kBackWidth, kidsart::kBackHeight), kidsart::backBits(kidsart::Back::Fish),
              kidsart::kBackWidth, kidsart::kBackHeight, true);
  ui::frame(c, DSN_COLOR_BLACK, c.w >= 70 ? 3 : 2, 0);
}

struct GridFit {
  int columns;
  int width;
  int height;
  int gap;
};

GridFit fitGrid(const ui::Rect& area, const int count, const int maxColumns) {
  GridFit best{1, 0, 0, 10};
  const int n = count < 1 ? 1 : count;
  for (int columns = 1; columns <= maxColumns && columns <= n; ++columns) {
    const int rows = (n + columns - 1) / columns;
    const int gap = 10;
    int width = (area.w - gap * (columns - 1)) / columns;
    const int height = (area.h - gap * (rows - 1)) / rows;
    if (width * 4 / 3 > height) width = height * 3 / 4;
    if (width > best.width) best = GridFit{columns, width, width * 4 / 3, gap};
  }
  return best;
}

ui::Rect cardGrid(const ui::Rect& area, const int index, const int count, const int maxColumns) {
  const GridFit fit = fitGrid(area, count, maxColumns);
  const int rows = (count + fit.columns - 1) / fit.columns;
  const int row = index / fit.columns;
  // The last row is centred on its own, so a short row sits under the middle.
  const int inRow = row == rows - 1 ? count - row * fit.columns : fit.columns;
  const int rowWidth = inRow * fit.width + (inRow - 1) * fit.gap;
  const int blockHeight = rows * fit.height + (rows - 1) * fit.gap;
  const int left = area.x + (area.w - rowWidth) / 2;
  const int top = area.y + (area.h - blockHeight) / 2;
  return ui::Rect{left + (index % fit.columns) * (fit.width + fit.gap), top + row * (fit.height + fit.gap), fit.width,
                  fit.height};
}

int cardGridAt(const ui::Rect& area, const int count, const int maxColumns, const int x, const int y) {
  for (int i = 0; i < count; ++i) {
    const ui::Rect card = cardGrid(area, i, count, maxColumns);
    if (x >= card.x - 5 && x < card.x + card.w + 5 && y >= card.y - 5 && y < card.y + card.h + 5) return i;
  }
  return -1;
}

ui::Rect handArea() { return ui::Rect{board.x, board.y + kStripHeight, board.w, board.h - kStripHeight - kPairsHeight}; }

void fixCursor() {
  int ranks[gofish::kRanks];
  const int n = hand(viewSeat(), ranks);
  if (n <= 0) {
    cursor = 0;
    return;
  }
  if (cursor < 0) cursor = 0;
  if (cursor >= n) cursor = n - 1;
}

void newGame() {
  gofish::deal(game, st().rng);
  brain.reset();
  cursor = 0;
}

bool over() { return gofish::over(game); }
int winner() { return gofish::winner(game); }
int toAct() { return game.turn; }

void deviceStep() {
  const int rank = brain.choose(game, 1, st().level, st().rng);
  if (rank < 0) return;
  if (gofish::ask(game, rank)) brain.watch(game, 1, st().level, st().rng);
}

void drawPlay(const ui::Rect& r) {
  board = r;
  fixCursor();
  const int me = viewSeat();
  const int them = 1 - me;

  // The other player's cards face down, with their pairs beside them.
  const int theirs = gofish::handSize(game, them);
  for (int i = 0; i < theirs && i < gofish::kRanks; ++i) {
    drawBack(ui::Rect{board.x + i * 26, board.y, 60, 84});
  }
  ui::Str<48> theirLine;
  theirLine.add(kidsdeck::seatName(them)).add(": ").add(game.pairs[them]).add(" PAIRS");
  const int labelX = board.x + 300;
  const int labelW = board.w - 300;
  ui::text(ui::Rect{labelX, board.y, labelW, 84}, theirLine.c_str(), DSN_FONT_SMALL, DSN_ALIGN_RIGHT, 3, 0);

  // Your hand, with the cursor on the card Confirm would ask for.
  const ui::Rect handBox = handArea();
  int ranks[gofish::kRanks];
  const int n = hand(me, ranks);
  if (n == 0) {
    ui::text(handBox, "NO CARDS LEFT", DSN_FONT_BODY);
  } else {
    const bool buttons = !ui::hasTouch();
    for (int i = 0; i < n; ++i) {
      const ui::Rect c = cardGrid(handBox, i, n, kHandColumns);
      drawFace(c, game.picture[ranks[i]]);
      if (buttons && i == cursor && game.turn == me) {
        ui::frame(ui::Rect{c.x - 4, c.y - 4, c.w + 8, c.h + 8}, DSN_COLOR_DARK_GRAY, 2, 6);
      }
    }
  }

  // Along the bottom: your pairs on the left, the pond on the right.
  ui::Str<48> mineLine;
  mineLine.add(kidsdeck::seatName(me)).add(": ").add(game.pairs[me]).add(" PAIRS");
  ui::text(ui::Rect{board.x, board.y + board.h - kPairsHeight + 4, board.w / 2, 22}, mineLine.c_str(), DSN_FONT_SMALL,
           DSN_ALIGN_LEFT, 1, 0);
  ui::Str<24> pondLine;
  pondLine.add("POND ").add(gofish::pondLeft(game));
  ui::text(ui::Rect{board.x + board.w / 2, board.y + board.h - kPairsHeight + 4, board.w / 2, 22}, pondLine.c_str(),
           DSN_FONT_SMALL, DSN_ALIGN_RIGHT, 1, 0);
}

bool askRank(const int rank) {
  if (game.turn != viewSeat()) return false;
  if (!gofish::ask(game, rank)) return false;
  if (st().mode == kids::Mode::Device) brain.watch(game, 1, st().level, st().rng);
  return true;
}

bool onTap(const int x, const int y) {
  if (game.turn != viewSeat()) return false;
  int ranks[gofish::kRanks];
  const int n = hand(viewSeat(), ranks);
  const int at = cardGridAt(handArea(), n, kHandColumns, x, y);
  if (at < 0) return false;
  if (!askRank(ranks[at])) return false;
  cursor = at;
  fixCursor();
  return true;
}

bool onKey(const uint32_t type) {
  if (game.turn != viewSeat()) return false;
  if (type != DSN_EV_CONFIRM && type != DSN_EV_PREV && type != DSN_EV_NEXT) return false;
  int ranks[gofish::kRanks];
  const int n = hand(viewSeat(), ranks);
  if (n <= 0) return false;
  fixCursor();
  if (type == DSN_EV_CONFIRM) {
    if (!askRank(ranks[cursor])) return false;
    fixCursor();
    return true;
  }
  const int dir = type == DSN_EV_NEXT ? 1 : -1;
  cursor = (cursor + dir + n) % n;
  return true;
}

void statusLine(ui::Str<96>& out) {
  if (game.lastRank == gofish::kNone) {
    out.add(kidsdeck::seatName(game.turn)).add(kidsdeck::isYou(game.turn) ? " GO FIRST." : " GOES FIRST.");
    return;
  }
  const int asker = game.lastSeat;
  const char* who = kidsdeck::seatName(asker);
  const char* other = kidsdeck::seatName(1 - asker);
  const char* wanted = kidsart::cardLabel(game.picture[game.lastRank]);
  const char* a = article(wanted);
  const bool mine = viewSeat() == asker;
  const char* drawn = game.lastDrawn == gofish::kNone ? "" : kidsart::cardLabel(game.picture[game.lastDrawn]);
  switch (static_cast<gofish::What>(game.lastWhat)) {
    case gofish::What::Gave:
      out.add(who).add(" ASKED FOR ").add(a).add(" ").add(wanted).add(". ").add(other).add(" HAD ONE!");
      return;
    case gofish::What::Lucky:
      out.add(who)
          .add(" ASKED FOR ")
          .add(a)
          .add(" ")
          .add(wanted)
          .add(". GO FISH! ")
          .add(who)
          .add(" FISHED UP ")
          .add(a)
          .add(" ")
          .add(wanted)
          .add(". GO AGAIN!");
      return;
    case gofish::What::GoFish:
      out.add(who).add(" ASKED FOR ").add(a).add(" ").add(wanted).add(". GO FISH!");
      if (mine) out.add(" YOU DREW ").add(article(drawn)).add(" ").add(drawn).add(".");
      return;
    case gofish::What::EmptyPond:
      out.add(who).add(" ASKED FOR ").add(a).add(" ").add(wanted).add(". THE POND IS EMPTY!");
      return;
    case gofish::What::Nothing:
      break;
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
      "GO FISH", kHowTo, 4, true, true, {"EASY", "NORMAL", "HARD"},
      "Menu\nAsk\nPrev\nNext",
      newGame, over, winner, toAct, deviceStep, drawPlay, onTap, onKey, statusLine, resultLine,
  };
  return kidsdeck::run(g);
}
