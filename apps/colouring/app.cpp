// Colouring for CrossDeck: choose a shade and tap a space in an outline picture.
// Ported from CrossRetro's kids Colouring. GPL-3.0-or-later.
#include "deckpp.h"
#include "kids/KidsArt.h"
#include "kids/kidsdeck.h"
#include "logic.h"

namespace {

const char* const kHowTo[] = {
    "TAP A COLOUR AT THE BOTTOM, THEN TAP A SPACE IN THE PICTURE TO FILL IT.",
    "WHITE RUBS A SPACE OUT AGAIN. WITH THE BUTTONS: PREV AND NEXT MOVE THE CURSOR OVER THE COLOURS, "
    "DONE AND THE SPACES, AND SELECT CHOOSES.",
    "TAP DONE WHEN YOUR PICTURE IS FINISHED. THE LEVEL CHOOSES PICTURES WITH BIGGER OR SMALLER SPACES.",
};

const char* const kShadeNames[colouring::ShadeCount] = {"WHITE", "LIGHT", "DARK", "BLACK"};

// Button cursor: the four shades, then DONE, then one entry for each space.
constexpr int kFocusDone = colouring::ShadeCount;
constexpr int kFocusRegion0 = colouring::ShadeCount + 1;
constexpr int kMaxRegions = 64;

colouring::Game game;
uint8_t bits[kidsart::kBigBytes];
uint8_t mask[kidsart::kBigBytes];
uint8_t covered[kidsart::kBigBytes];
uint8_t seedsX[kMaxRegions];
uint8_t seedsY[kMaxRegions];
int seedCount = 0;
int pages = 0;
int focus = kFocusRegion0;
ui::Rect area;
ui::Rect page;
ui::Rect swatchRects[colouring::ShadeCount];
ui::Rect doneRect;

kidsdeck::State& st() { return kidsdeck::state(); }

uint8_t shadeColor(const uint8_t shade) {
  switch (shade) {
    case colouring::Light:
      return DSN_COLOR_LIGHT_GRAY;
    case colouring::Dark:
      return DSN_COLOR_DARK_GRAY;
    case colouring::Black:
      return DSN_COLOR_BLACK;
    default:
      return DSN_COLOR_WHITE;
  }
}

const char* shadeName(const int shade) {
  if (shade < 0 || shade >= colouring::ShadeCount) return "";
  return kShadeNames[shade];
}

void layout() {
  const int sw = 64;
  const int gap = 12;
  const int bandGap = 16;
  const int doneH = 48;
  int pageSide = area.w;
  const int maxSide = area.h - bandGap - sw;
  if (pageSide > maxSide) pageSide = maxSide;
  if (pageSide < 1) pageSide = 1;
  const int totalH = pageSide + bandGap + sw;
  const int y = area.y + (area.h - totalH) / 2;
  page = ui::Rect{area.x + (area.w - pageSide) / 2, y, pageSide, pageSide};
  const int paletteW = colouring::ShadeCount * sw + (colouring::ShadeCount - 1) * gap;
  int doneW = area.w - paletteW - gap;
  if (doneW < 0) doneW = 0;
  const int totalW = paletteW + gap + doneW;
  const int x0 = area.x + (area.w - totalW) / 2;
  const int py = page.y + pageSide + bandGap;
  for (int s = 0; s < colouring::ShadeCount; ++s) {
    swatchRects[s] = ui::Rect{x0 + s * (sw + gap), py, sw, sw};
  }
  doneRect = ui::Rect{x0 + paletteW + gap, py + (sw - doneH) / 2, doneW, doneH};
}

// One seed in each white space of the decoded picture, in reading order, so the
// button cursor can step through the spaces.
void findRegions() {
  seedCount = 0;
  for (int i = 0; i < kidsart::kBigBytes; ++i) covered[i] = 0;
  for (int y = 0; y < kidsart::kBigSide && seedCount < kMaxRegions; ++y) {
    for (int x = 0; x < kidsart::kBigSide && seedCount < kMaxRegions; ++x) {
      if (kidsart::inkAt(bits, x, y) || colouring::maskAt(covered, x, y)) continue;
      if (!colouring::region(bits, x, y, mask)) continue;
      for (int i = 0; i < kidsart::kBigBytes; ++i) {
        covered[i] = static_cast<uint8_t>(covered[i] | mask[i]);
      }
      seedsX[seedCount] = static_cast<uint8_t>(x);
      seedsY[seedCount] = static_cast<uint8_t>(y);
      ++seedCount;
    }
  }
}

void newGame() {
  const int picture = colouring::pictureFor(st().level, pages++);
  colouring::start(game, picture);
  kidsart::decodeBig(picture, bits);
  findRegions();
  focus = seedCount > 0 ? kFocusRegion0 : 0;
}

bool over() { return game.done != 0; }
int winner() { return 0; }
int toAct() { return 0; }
void deviceStep() {}

void drawPage() {
  for (int i = 0; i < game.count; ++i) {
    const colouring::Fill& fill = game.fills[i];
    if (fill.shade == colouring::White) continue;
    if (!colouring::region(bits, fill.x, fill.y, mask)) continue;
    const uint8_t color = shadeColor(fill.shade);
    for (int py = 0; py < kidsart::kBigSide; ++py) {
      const int y0 = page.y + py * page.h / kidsart::kBigSide;
      const int y1 = page.y + (py + 1) * page.h / kidsart::kBigSide;
      int px = 0;
      while (px < kidsart::kBigSide) {
        if (!colouring::maskAt(mask, px, py)) {
          ++px;
          continue;
        }
        const int start = px;
        while (px < kidsart::kBigSide && colouring::maskAt(mask, px, py)) ++px;
        const int x0 = page.x + start * page.w / kidsart::kBigSide;
        const int x1 = page.x + px * page.w / kidsart::kBigSide;
        if (x1 > x0 && y1 > y0) ui::fill(ui::Rect{x0, y0, x1 - x0, y1 - y0}, color);
      }
    }
  }
  ui::picture(page, bits, kidsart::kBigSide, kidsart::kBigSide, true);
}

void drawPlay(const ui::Rect& r) {
  area = r;
  layout();
  const bool buttons = !ui::hasTouch();
  drawPage();
  if (buttons && focus >= kFocusRegion0 && focus < kFocusRegion0 + seedCount) {
    const int i = focus - kFocusRegion0;
    const int cx = page.x + (seedsX[i] * page.w + page.w / 2) / kidsart::kBigSide;
    const int cy = page.y + (seedsY[i] * page.h + page.h / 2) / kidsart::kBigSide;
    const ui::Rect marker{cx - 11, cy - 11, 22, 22};
    ui::fill(marker, DSN_COLOR_WHITE);
    ui::frame(marker, DSN_COLOR_BLACK, 3, 4);
  }
  for (int s = 0; s < colouring::ShadeCount; ++s) {
    const ui::Rect sr = swatchRects[s];
    ui::fill(sr, shadeColor(static_cast<uint8_t>(s)));
    ui::frame(sr, DSN_COLOR_BLACK, 2, 8);
    if (game.brush == s) {
      ui::frame(ui::Rect{sr.x - 4, sr.y - 4, sr.w + 8, sr.h + 8}, DSN_COLOR_BLACK, 4, 12);
    }
    if (buttons && focus == s) {
      ui::frame(ui::Rect{sr.x - 8, sr.y - 8, sr.w + 16, sr.h + 16}, DSN_COLOR_DARK_GRAY, 2, 14);
    }
  }
  ui::fill(doneRect, DSN_COLOR_LIGHT_GRAY);
  ui::frame(doneRect, DSN_COLOR_BLACK, 3, 12);
  ui::text(doneRect, "DONE", DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
  if (buttons && focus == kFocusDone) {
    ui::frame(ui::Rect{doneRect.x - 4, doneRect.y - 4, doneRect.w + 8, doneRect.h + 8}, DSN_COLOR_DARK_GRAY, 2, 14);
  }
}

bool onTap(const int x, const int y) {
  for (int s = 0; s < colouring::ShadeCount; ++s) {
    if (swatchRects[s].contains(x, y)) {
      if (game.brush == s) return false;
      game.brush = static_cast<uint8_t>(s);
      return true;
    }
  }
  if (doneRect.contains(x, y)) {
    if (game.done) return false;
    game.done = 1;
    return true;
  }
  if (!page.contains(x, y)) return false;
  const int side = page.w < 1 ? 1 : page.w;
  const int px = (x - page.x) * kidsart::kBigSide / side;
  const int py = (y - page.y) * kidsart::kBigSide / side;
  if (px < 0 || py < 0 || px >= kidsart::kBigSide || py >= kidsart::kBigSide) return false;
  return colouring::paint(game, bits, px, py, mask);
}

bool onKey(const uint32_t type) {
  if (type == DSN_EV_CONFIRM) {
    if (focus >= 0 && focus < colouring::ShadeCount) {
      const uint8_t next = static_cast<uint8_t>(focus);
      if (game.brush == next) return false;
      game.brush = next;
      return true;
    }
    if (focus == kFocusDone) {
      if (game.done) return false;
      game.done = 1;
      return true;
    }
    if (focus >= kFocusRegion0 && focus < kFocusRegion0 + seedCount) {
      const int i = focus - kFocusRegion0;
      return colouring::paint(game, bits, seedsX[i], seedsY[i], mask);
    }
    return false;
  }
  if (type != DSN_EV_PREV && type != DSN_EV_NEXT) return false;
  const int total = kFocusRegion0 + seedCount;
  if (total <= 0) return false;
  focus = (focus + (type == DSN_EV_NEXT ? 1 : total - 1)) % total;
  return true;
}

void statusLine(ui::Str<96>& out) {
  out.add(kidsart::bigLabel(game.picture)).add(" - ").add(shadeName(game.brush)).add(" BRUSH");
  if (!ui::hasTouch()) {
    out.add(" - CURSOR: ");
    if (focus < colouring::ShadeCount) {
      out.add(shadeName(focus));
    } else if (focus == kFocusDone) {
      out.add("DONE");
    } else {
      out.add("SPACE ").add(focus - kFocusRegion0 + 1);
    }
  }
}

void resultLine(ui::Str<96>& out) { out.add("WHAT A LOVELY ").add(kidsart::bigLabel(game.picture)).add("!"); }

}  // namespace

int main() {
  static const kidsdeck::Game g = {
      "COLOURING", kHowTo, 3, false, false, {"BIG SPACES", "MEDIUM", "SMALL SPACES"},
      "Menu\nSelect\nPrev\nNext",
      newGame, over, winner, toAct, deviceStep, drawPlay, onTap, onKey, statusLine, resultLine,
  };
  return kidsdeck::run(g);
}
