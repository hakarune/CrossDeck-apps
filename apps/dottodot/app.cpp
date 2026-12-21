// Dot to Dot for CrossDeck. Ported from CrossRetro's kids Dot to Dot.
// GPL-3.0-or-later.
#include "deckpp.h"
#include "kids/kidsdeck.h"
#include "logic.h"

namespace {

const char* const kHowTo[] = {
    "TAP THE DOTS IN ORDER: 1, THEN 2, THEN 3. THE NEXT DOT HAS A BIG RING ROUND IT.",
    "A LINE JOINS EACH DOT TO THE LAST ONE. JOIN THEM ALL AND SEE WHAT THE PICTURE IS! "
    "WITH THE BUTTONS, PREV AND NEXT MOVE THE CURSOR AND SELECT JOINS THE NEXT DOT.",
    "THE LEVEL SETS HOW MANY DOTS THERE ARE: 10, 20 OR 40.",
};

dottodot::Game game;
uint8_t bits[kidsart::kBigBytes];
ui::Rect page;
// The last picture drawn, so a new game picks a different one.
int lastPicture = -1;
// Button cursor: the dot currently highlighted on a button-only device.
int cursor = 0;

kidsdeck::State& st() { return kidsdeck::state(); }

void newGame() {
  const int count = kidsart::bigCount();
  int picture = st().rng.below(count);
  if (count > 1 && picture == lastPicture) picture = (picture + 1) % count;
  lastPicture = picture;
  dottodot::start(game, st().level, picture);
  kidsart::decodeBig(picture, bits);
  cursor = 0;
}

bool over() { return game.done != 0; }
int winner() { return 0; }
int toAct() { return 0; }
void deviceStep() {}

void drawPlay(const ui::Rect& r) {
  const int side = r.w < r.h ? r.w : r.h;
  const int pageSide = side < 1 ? 1 : side;
  page = ui::Rect{r.x + (r.w - side) / 2, r.y + (r.h - side) / 2, side, side};
  auto sx = [&](const int px) { return page.x + px * pageSide / kidsart::kBigSide; };
  auto sy = [&](const int py) { return page.y + py * pageSide / kidsart::kBigSide; };

  if (game.done) ui::picture(page, bits, kidsart::kBigSide, kidsart::kBigSide, true);

  const int n = dottodot::dotCount(game);
  const int joined = game.done ? n : game.next;
  const int last = joined + (game.done ? 1 : 0);
  for (int i = 1; i < last; ++i) {
    int x0 = 0;
    int y0 = 0;
    int x1 = 0;
    int y1 = 0;
    dottodot::dotAt(game, i - 1, x0, y0);
    dottodot::dotAt(game, i, x1, y1);
    dsn_line(static_cast<int16_t>(sx(x0)), static_cast<int16_t>(sy(y0)), static_cast<int16_t>(sx(x1)),
             static_cast<int16_t>(sy(y1)), 4, DSN_COLOR_BLACK);
  }
  if (game.done) return;

  const int cx = page.x + page.w / 2;
  const int cy = page.y + page.h / 2;
  const int boxW = 30;
  const int boxH = 20;
  const int gap = 16;
  const bool buttons = !ui::hasTouch();
  for (int i = 0; i < n; ++i) {
    int px = 0;
    int py = 0;
    dottodot::dotAt(game, i, px, py);
    const int x = sx(px);
    const int y = sy(py);
    if (i == game.next) ui::frame(ui::Rect{x - 14, y - 14, 28, 28}, DSN_COLOR_BLACK, 4, 14);
    if (buttons && cursor == i && i != game.next) {
      ui::frame(ui::Rect{x - 12, y - 12, 24, 24}, DSN_COLOR_DARK_GRAY, 2, 0);
    }
    const int rad = i < game.next ? 5 : 6;
    dsn_fill_round(static_cast<int16_t>(x - rad), static_cast<int16_t>(y - rad), static_cast<int16_t>(rad * 2),
                   static_cast<int16_t>(rad * 2), DSN_COLOR_BLACK, static_cast<uint8_t>(rad), 15);

    // Put the number outside the middle of the picture, clear of the ring.
    bool right = x >= cx;
    bool below = y >= cy;
    int lx = right ? x + gap : x - gap - boxW;
    if (lx < r.x || lx + boxW > r.x + r.w) {
      right = !right;
      lx = right ? x + gap : x - gap - boxW;
    }
    int ly = below ? y + gap : y - gap - boxH;
    if (ly < r.y || ly + boxH > r.y + r.h) {
      below = !below;
      ly = below ? y + gap : y - gap - boxH;
    }
    if (lx < r.x) lx = r.x;
    if (lx + boxW > r.x + r.w) lx = r.x + r.w - boxW;
    if (ly < r.y) ly = r.y;
    if (ly + boxH > r.y + r.h) ly = r.y + r.h - boxH;

    ui::Str<8> label;
    label.add(i + 1);
    ui::text(ui::Rect{lx, ly, boxW, boxH}, label.c_str(), DSN_FONT_SMALL,
             right ? DSN_ALIGN_LEFT : DSN_ALIGN_RIGHT, 1, 0);
  }
}

bool joinNext() {
  if (game.done) return false;
  int x = 0;
  int y = 0;
  dottodot::dotAt(game, game.next, x, y);
  if (!dottodot::tap(game, x, y, 1)) return false;
  cursor = game.done ? 0 : game.next;
  return true;
}

bool onTap(const int x, const int y) {
  if (game.done) return false;
  const int side = page.w < 1 ? 1 : page.w;
  // A finger's reach, in picture pixels: about 40 screen pixels.
  const int reach = 40 * kidsart::kBigSide / side;
  const int px = (x - page.x) * kidsart::kBigSide / side;
  const int py = (y - page.y) * kidsart::kBigSide / side;
  if (!dottodot::tap(game, px, py, reach)) return false;
  cursor = game.done ? 0 : game.next;
  return true;
}

bool onKey(const uint32_t type) {
  if (game.done) return false;
  if (type == DSN_EV_CONFIRM) {
    if (cursor != game.next) {
      cursor = game.next;
      return true;
    }
    return joinNext();
  }
  const int n = dottodot::dotCount(game);
  if (n < 1) return false;
  cursor = (cursor + (type == DSN_EV_NEXT ? 1 : n - 1)) % n;
  return true;
}

void statusLine(ui::Str<96>& out) {
  if (game.done) {
    out.add("ALL DOTS JOINED");
    return;
  }
  const int next = game.next + 1;
  if (!ui::hasTouch() && cursor != game.next) {
    out.add("DOT ").add(cursor + 1).add(" SELECTED. NEXT IS DOT ").add(next);
  } else if (!ui::hasTouch()) {
    out.add("JOIN DOT NUMBER ").add(next);
  } else {
    out.add("TAP DOT NUMBER ").add(next);
  }
}

void resultLine(ui::Str<96>& out) {
  const char* name = kidsart::bigLabel(game.picture);
  const char first = name[0];
  const bool vowel = first == 'A' || first == 'E' || first == 'I' || first == 'O' || first == 'U';
  out.add("IT'S ").add(vowel ? "AN " : "A ").add(name).add("!");
}

}  // namespace

int main() {
  static const kidsdeck::Game g = {
      "DOT TO DOT", kHowTo, 3, false, false, {"10 DOTS", "20 DOTS", "40 DOTS"},
      "Menu\nJoin\nPrev\nNext",
      newGame, over, winner, toAct, deviceStep, drawPlay, onTap, onKey, statusLine, resultLine,
  };
  return kidsdeck::run(g);
}
