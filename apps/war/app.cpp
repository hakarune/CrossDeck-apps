// War for CrossDeck: the bigger number takes both cards. Ported from CrossRetro's
// kids War. GPL-3.0-or-later.
#include "deckpp.h"
#include "kids/KidsArt.h"
#include "kids/kidsdeck.h"
#include "logic.h"

namespace {

const char* const kHowTo[] = {
    "EVERY CARD HAS A NUMBER, AND THAT MANY SPOTS TO COUNT.",
    "TAP TO TURN OVER YOUR TOP CARD. THE BIGGER NUMBER WINS, AND TAKES BOTH CARDS.",
    "THE SAME NUMBER IS A WAR! EACH PLAYER PUTS ONE CARD FACE DOWN AND ONE FACE UP, AND THE BIGGER ONE TAKES "
    "THEM ALL.",
    "WHOEVER GETS ALL THE CARDS WINS, OR WHOEVER HAS MORE WHEN TIME IS UP. THE LEVEL SETS HOW LONG A GAME IS.",
};

war::Game game;
ui::Rect area;

kidsdeck::State& st() { return kidsdeck::state(); }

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

void drawBack(const ui::Rect& c) {
  ui::fill(c, DSN_COLOR_WHITE);
  const int inset = c.w >= 70 ? 5 : 3;
  const ui::Rect inner{c.x + inset, c.y + inset, c.w - inset * 2, c.h - inset * 2};
  ui::picture(fitPicture(inner, kidsart::kBackWidth, kidsart::kBackHeight), kidsart::backBits(kidsart::Back::Fish),
              kidsart::kBackWidth, kidsart::kBackHeight, true);
  ui::frame(c, DSN_COLOR_BLACK, c.w >= 70 ? 2 : 1, 0);
}

void drawNumberCard(const ui::Rect& c, const int value) {
  ui::fill(c, DSN_COLOR_WHITE);
  ui::frame(c, DSN_COLOR_BLACK, 3, 0);
  ui::Str<8> number;
  number.add(value);
  const int numH = ui::lineHeight(DSN_FONT_TITLE) + 4;
  ui::text(ui::Rect{c.x, c.y + 2, c.w, numH}, number.c_str(), DSN_FONT_TITLE, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
  // The spots, in rows of up to four, like a domino you can count.
  const int across = value <= 4 ? value : (value <= 6 ? 3 : 4);
  const int rows = (value + across - 1) / across;
  int d = c.w / 7;
  if (d < 2) d = 2;
  const int stepX = c.w / (across + 1);
  const int areaTop = c.y + 2 + numH;
  int areaH = c.y + c.h - areaTop - 4;
  if (areaH < 1) areaH = 1;
  const int stepY = rows > 0 ? areaH / (rows + 1) : 0;
  for (int i = 0; i < value; ++i) {
    const int row = i / across;
    const int inRow = row == rows - 1 ? value - row * across : across;
    const int col = i % across;
    const int offset = (across - inRow) * stepX / 2;
    const int cx = c.x + offset + (col + 1) * stepX;
    const int cy = areaTop + (row + 1) * stepY;
    dsn_fill_round(static_cast<int16_t>(cx - d / 2), static_cast<int16_t>(cy - d / 2), static_cast<int16_t>(d),
                   static_cast<int16_t>(d), DSN_COLOR_BLACK, static_cast<uint8_t>(d / 2), 15);
  }
}

void newGame() { war::deal(game, st().level, st().rng); }

bool over() { return war::over(game); }
int winner() { return war::winner(game); }
int toAct() { return game.turn; }

void deviceStep() {
  if (!war::over(game) && game.turn == 1) war::flip(game);
}

void drawPlay(const ui::Rect& r) {
  area = r;
  // Seat 1 across the top, seat 0 at the bottom.
  const int half = area.h / 2;
  for (int k = 0; k < 2; ++k) {
    const int seat = k == 0 ? 1 : 0;
    const ui::Rect band{area.x, area.y + k * half, area.w, half - 8};
    ui::Str<48> label;
    label.add(kidsdeck::seatName(seat)).add(": ").add(war::total(game, seat)).add(" CARDS");
    ui::text(ui::Rect{band.x, band.y, band.w, 26}, label.c_str(), DSN_FONT_SMALL, DSN_ALIGN_LEFT, 1, DSN_TEXT_BOLD);
    int cardH = band.h - 34;
    if (cardH < 1) cardH = 1;
    int cardW = cardH * 3 / 4;
    const int maxW = band.w * 3 / 10;
    if (cardW > maxW) {
      cardW = maxW;
      cardH = cardW * 4 / 3;
    }
    if (cardW < 1) cardW = 1;
    if (cardH < 1) cardH = 1;
    int cardTop = band.y + 30;
    if (band.h - 30 > cardH) cardTop += (band.h - 30 - cardH) / 2;
    // The pile, face down, on the left; the card in play on the right.
    if (game.count[seat] > 0) drawBack(ui::Rect{band.x, cardTop, cardW, cardH});
    const int face = game.tableCount[seat] > 0 ? war::faceUp(game, seat) : game.shown[seat];
    const ui::Rect playRect{band.x + band.w - cardW, cardTop, cardW, cardH};
    if (face > 0) {
      drawNumberCard(playRect, face);
      if (game.lastResult == static_cast<uint8_t>(war::Result::Took) && game.lastWinner == seat &&
          game.tableCount[0] == 0) {
        ui::frame(playRect, DSN_COLOR_BLACK, 4, 8);
      }
    }
    if (game.tableCount[seat] > 1) {
      ui::Str<24> under;
      under.add("+").add(game.tableCount[seat] - 1).add(" DOWN");
      const int midW = band.w - cardW * 2 - 16;
      if (midW > 0) {
        ui::text(ui::Rect{band.x + cardW + 8, cardTop + cardH / 2 - 14, midW, 28}, under.c_str(), DSN_FONT_SMALL,
                 DSN_ALIGN_CENTER, 1, 0);
      }
    }
  }
}

bool onTap(const int x, const int y) {
  if (!area.contains(x, y)) return false;
  return war::flip(game);
}

bool onKey(const uint32_t type) {
  if (type == DSN_EV_CONFIRM) return war::flip(game);
  return false;
}

void statusLine(ui::Str<96>& out) {
  if (game.lastResult == static_cast<uint8_t>(war::Result::War)) {
    out.add("THE SAME! IT'S A WAR!");
  } else if (game.lastResult == static_cast<uint8_t>(war::Result::Took) && game.lastWinner != war::kNone) {
    out.add(kidsdeck::seatName(game.lastWinner))
        .add(game.lastWinner == 0 && kidsdeck::state().mode != kids::Mode::Pass ? " TAKE " : " TAKES ")
        .add(game.lastTaken)
        .add(game.lastTaken == 1 ? " CARD" : " CARDS");
  }
}

void resultLine(ui::Str<96>& out) {
  const int a = war::total(game, 0);
  const int b = war::total(game, 1);
  out.add(a > b ? a : b).add(" CARDS TO ").add(a > b ? b : a);
}

}  // namespace

int main() {
  static const kidsdeck::Game g = {
      "WAR", kHowTo, 4, true, true, {"SHORT", "MEDIUM", "LONG"},
      "Menu\nFlip\n\n",
      newGame, over, winner, toAct, deviceStep, drawPlay, onTap, onKey, statusLine, resultLine,
  };
  return kidsdeck::run(g);
}
