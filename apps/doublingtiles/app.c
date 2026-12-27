/* Doubling Tiles (2048) for CrossDeck. Ported from CrossRetro. GPL-3.0-or-later. */
#include "deck.h"
#include "emblem.h"
#include "logic.h"

#define MARGIN 24

static G2048State state;
static int win_shown;
static int banner = G2048_NONE; /* G2048_WON or G2048_LOST banner on screen */

static int append_text(char* dst, int cap, int pos, const char* s) {
  while (*s && pos < cap - 1) dst[pos++] = *s++;
  dst[pos] = '\0';
  return pos;
}

static int hint_band(void) {
  DsnDevice dev;
  if (dsn_device(&dev, (uint32_t)sizeof dev) > 0 && dev.hint_height > 0) return (int)dev.hint_height;
  return 0;
}

static void layout(int* ox, int* oy, int* cell, int* grid) {
  const int w = dsn_screen_width();
  const int h = dsn_screen_height();
  const int title_h = dsn_line_height(DSN_FONT_TITLE);
  const int body_h = dsn_line_height(DSN_FONT_BODY);
  const int top = 12 + title_h + body_h + 28;
  const int bottom = body_h * 2 + 28 + hint_band();
  int avail_h = h - top - bottom;
  int g = w - 2 * MARGIN;
  if (avail_h < g) g = avail_h;
  if (g < 100) g = 100;
  *cell = g / G2048_SIDE;
  *grid = *cell * G2048_SIDE;
  *ox = (w - *grid) / 2;
  *oy = top;
}

static void draw(void) {
  int ox, oy, cell, grid;
  layout(&ox, &oy, &cell, &grid);
  const int w = dsn_screen_width();
  const int title_h = dsn_line_height(DSN_FONT_TITLE);
  const int body_h = dsn_line_height(DSN_FONT_BODY);
  static const char title[] = "DOUBLING TILES";
  static const char hints[] = "Back\nNew\nUp\nDown";
  static const char won_msg[] = "You win! Confirm to keep going";
  static const char lost_msg[] = "Game over. Confirm for a new game";
  char score_text[32];
  int n = append_text(score_text, sizeof score_text, 0, "Score ");
  n = deck_itoa((int)(state.score & 0x7FFFFFFFu), score_text + n, (int)sizeof score_text - n);
  (void)n;

  dsn_clear();
  dsn_text_box(0, 12, w, title_h, title, (uint32_t)(sizeof title - 1), DSN_FONT_TITLE, DSN_ALIGN_CENTER, 1, 0);
  emblem_draw(16, 12 + title_h / 2 - 24, 48);
  dsn_text_box(0, 12 + title_h + 6, w, body_h, score_text, (uint32_t)deck_strlen(score_text), DSN_FONT_BODY,
               DSN_ALIGN_CENTER, 1, 0);

  for (int r = 0; r < G2048_SIDE; ++r) {
    for (int c = 0; c < G2048_SIDE; ++c) {
      const int x = ox + c * cell;
      const int y = oy + r * cell;
      const uint8_t exp = state.cells[r * G2048_SIDE + c];
      if (exp != 0) {
        dsn_fill(x + 3, y + 3, cell - 6, cell - 6, exp >= G2048_WIN_EXP ? DSN_COLOR_DARK_GRAY : DSN_COLOR_LIGHT_GRAY);
      }
      dsn_stroke(x, y, cell, cell, DSN_COLOR_DARK_GRAY, 1, 0, 0);
      if (exp != 0) {
        char num[16];
        const int len = deck_itoa((int)(1u << exp), num, sizeof num);
        const uint8_t font = exp >= 7 ? DSN_FONT_BODY : DSN_FONT_TITLE;
        const int lh = dsn_line_height(font);
        dsn_text_box(x, y + (cell - lh) / 2, cell, lh, num, (uint32_t)len, font, DSN_ALIGN_CENTER, 1, 0);
      }
    }
  }

  const int sy = oy + grid + 8;
  if (banner == G2048_WON) {
    dsn_text_box(0, sy, w, body_h, won_msg, (uint32_t)(sizeof won_msg - 1), DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, 0);
  } else if (banner == G2048_LOST) {
    dsn_text_box(0, sy, w, body_h, lost_msg, (uint32_t)(sizeof lost_msg - 1), DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, 0);
  } else {
    static const char tip[] = "Swipe or use the keys";
    dsn_text_box(0, sy, w, body_h, tip, (uint32_t)(sizeof tip - 1), DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, 0);
  }
  dsn_button_hints(hints, (uint32_t)(sizeof hints - 1));
  dsn_refresh();
}

static void new_game(void) {
  g2048_start(&state, dsn_random() | 1u);
  win_shown = 0;
  banner = G2048_NONE;
  draw();
}

static void after_result(void) {
  const int result = g2048_result(&state, &win_shown);
  if (result == G2048_WON) banner = G2048_WON;
  else if (result == G2048_LOST) banner = G2048_LOST;
  draw();
}

static void do_move(int dir) {
  if (banner == G2048_LOST) return;
  if (!g2048_move(&state, dir)) return;
  if (banner == G2048_WON) banner = G2048_NONE;
  after_result();
}

int main(void) {
  new_game();
  for (;;) {
    const uint32_t ev = dsn_wait_event();
    const uint32_t type = DSN_EV_TYPE(ev);
    if (type == DSN_EV_BACK) return 0;
    if (type == DSN_EV_SWIPE_UP) { do_move(0); continue; }
    if (type == DSN_EV_SWIPE_RIGHT) { do_move(1); continue; }
    if (type == DSN_EV_SWIPE_DOWN) { do_move(2); continue; }
    if (type == DSN_EV_SWIPE_LEFT) { do_move(3); continue; }
    if (type == DSN_EV_PREV) {
      do_move((ev & DSN_EV_HORIZONTAL) ? 3 : 0);
      continue;
    }
    if (type == DSN_EV_NEXT) {
      do_move((ev & DSN_EV_HORIZONTAL) ? 1 : 2);
      continue;
    }
    if (type == DSN_EV_CONFIRM) {
      if (banner == G2048_LOST) {
        new_game();
      } else if (banner == G2048_WON) {
        banner = G2048_NONE;
        after_result();
      } else {
        new_game();
      }
    }
  }
}
