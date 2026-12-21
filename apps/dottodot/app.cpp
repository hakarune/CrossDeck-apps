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

bool touching(const ui::Rect& a, const ui::Rect& b) {
  return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
}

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
  }

  // Numbers for the dots still to join, the next one first. Each goes on the
  // side of its dot facing out of the picture if that is free, or on the
  // first free side; one with no room waits until its neighbours are joined.
  const int cx = page.x + page.w / 2;
  const int cy = page.y + page.h / 2;
  const int line = ui::lineHeight(DSN_FONT_SMALL);
  const int inkH = line * 3 / 5;
  ui::Rect used[kidsart::kDots];
  int usedCount = 0;
  for (int i = game.next; i < n; ++i) {
    int px = 0;
    int py = 0;
    dottodot::dotAt(game, i, px, py);
    const int x = sx(px);
    const int y = sy(py);
    const int gap = i == game.next ? 17 : 10;
    ui::Str<8> label;
    label.add(i + 1);
    const int w = ui::textWidth(label.c_str(), ui::len(label.c_str()), DSN_FONT_SMALL, 0) + 2;
    const int h = x >= cx ? 1 : -1;
    const int v = y >= cy ? 1 : -1;
    const int sides[8][2] = {{h, v}, {h, 0}, {0, v}, {h, -v}, {-h, v}, {-h, 0}, {0, -v}, {-h, -v}};
    for (const auto& side : sides) {
      const ui::Rect at{side[0] == 0 ? x - w / 2 : side[0] > 0 ? x + gap : x - gap - w,
                        side[1] == 0 ? y - inkH / 2 : side[1] > 0 ? y + gap - 2 : y - gap + 2 - inkH, w, inkH};
      bool room = at.x >= r.x - 16 && at.y >= r.y - 12 && at.x + w <= r.x + r.w + 16 && at.y + inkH <= r.y + r.h + 12;
      for (int k = 0; k < usedCount && room; ++k) room = !touching(at, used[k]);
      for (int k = 0; k < n && room; ++k) {
        int ox = 0;
        int oy = 0;
        dottodot::dotAt(game, k, ox, oy);
        room = !touching(at, ui::Rect{sx(ox) - 6, sy(oy) - 6, 12, 12});
      }
      if (!room) continue;
      used[usedCount++] = at;
      ui::text(ui::Rect{at.x, at.y - (line - inkH) / 2, w, line}, label.c_str(), DSN_FONT_SMALL, DSN_ALIGN_CENTER, 1,
               i == game.next ? DSN_TEXT_BOLD : 0);
      break;
    }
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
