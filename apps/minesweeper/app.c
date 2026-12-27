/* Minesweeper for CrossDeck. Ported from CrossRetro's minesweeper. GPL-3.0-or-later. */
#include "deck.h"
#include "emblem.h"
#include "logic.h"

#define MARGIN 12

static MsGame game;
static int cursor_row = 4;
static int cursor_col = 3;
static uint32_t seed = 1;

static int hint_band(void) {
  DsnDevice dev;
  if (dsn_device(&dev, (uint32_t)sizeof dev) > 0 && dev.hint_height > 0) return (int)dev.hint_height;
  return 0;
}

static void layout(int* ox, int* oy, int* cell, int* grid_w, int* grid_h) {
  const int w = dsn_screen_width();
  const int h = dsn_screen_height();
  const int title_h = dsn_line_height(DSN_FONT_TITLE);
  const int body_h = dsn_line_height(DSN_FONT_BODY);
  const int top = 12 + title_h + body_h + 20;
  const int bottom = body_h + 28 + hint_band();
  int cw = (w - 2 * MARGIN) / MS_COLS;
  int ch = (h - top - bottom) / MS_ROWS;
  int c = cw < ch ? cw : ch;
  if (c < 16) c = 16;
  *cell = c;
  *grid_w = c * MS_COLS;
  *grid_h = c * MS_ROWS;
  *ox = (w - *grid_w) / 2;
  *oy = top;
}

static void draw(void) {
  int ox, oy, cell, gw, gh;
  layout(&ox, &oy, &cell, &gw, &gh);
  const int w = dsn_screen_width();
  const int title_h = dsn_line_height(DSN_FONT_TITLE);
  const int body_h = dsn_line_height(DSN_FONT_BODY);
  static const char title[] = "Minesweeper";
  static const char hints[] = "Back\nDig\nUp\nDown";
  static const char won_msg[] = "Cleared! Confirm for a new field";
  static const char lost_msg[] = "Boom! Confirm for a new field";
  static const char playing_msg[] = "Hold Confirm to flag";
  dsn_clear();
  dsn_text_box(0, 12, w, title_h, title, (uint32_t)(sizeof title - 1), DSN_FONT_TITLE, DSN_ALIGN_CENTER, 1, 0);
  emblem_draw(16, 12 + title_h / 2 - 24, 48);
  for (int r = 0; r < MS_ROWS; ++r) {
    for (int c = 0; c < MS_COLS; ++c) {
      const int i = r * MS_COLS + c;
      const int x = ox + c * cell;
      const int y = oy + r * cell;
      const int show_mine = game.state == MS_LOST && game.mine[i];
      if (game.revealed[i]) {
        if (show_mine) {
          static const char mine[] = "*";
          dsn_text_box(x, y + (cell - body_h) / 2, cell, body_h, mine, 1, DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, 0);
        } else if (game.adjacent[i] > 0) {
          char num[2];
          num[0] = (char)('0' + game.adjacent[i]);
          num[1] = '\0';
          dsn_text_box(x, y + (cell - body_h) / 2, cell, body_h, num, 1, DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, 0);
        }
        dsn_stroke(x, y, cell, cell, DSN_COLOR_LIGHT_GRAY, 1, 0, 0);
      } else {
        dsn_fill(x + 2, y + 2, cell - 4, cell - 4, DSN_COLOR_LIGHT_GRAY);
        dsn_stroke(x, y, cell, cell, DSN_COLOR_DARK_GRAY, 1, 0, 0);
        if (show_mine) {
          static const char mine[] = "*";
          dsn_text_box(x, y + (cell - body_h) / 2, cell, body_h, mine, 1, DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, 0);
        } else if (game.flagged[i]) {
          static const char flag[] = "F";
          dsn_text_box(x, y + (cell - body_h) / 2, cell, body_h, flag, 1, DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, 0);
        }
      }
    }
  }
  dsn_stroke(ox + cursor_col * cell + 1, oy + cursor_row * cell + 1, cell - 2, cell - 2, DSN_COLOR_BLACK, 2, 0, 0);
  const int sy = oy + gh + 8;
  if (game.state == MS_WON) {
    dsn_text_box(0, sy, w, body_h, won_msg, (uint32_t)(sizeof won_msg - 1), DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, 0);
  } else if (game.state == MS_LOST) {
    dsn_text_box(0, sy, w, body_h, lost_msg, (uint32_t)(sizeof lost_msg - 1), DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, 0);
  } else {
    dsn_text_box(0, sy, w, body_h, playing_msg, (uint32_t)(sizeof playing_msg - 1), DSN_FONT_BODY,
                 DSN_ALIGN_CENTER, 1, 0);
  }
  dsn_button_hints(hints, (uint32_t)(sizeof hints - 1));
  dsn_refresh();
}

static void new_game(void) {
  ms_start(&game);
  cursor_row = 4;
  cursor_col = 3;
  seed = dsn_random() | 1u;
  draw();
}

static void reveal_at(int r, int c) {
  if (r < 0 || r >= MS_ROWS || c < 0 || c >= MS_COLS) return;
  const int old_row = cursor_row;
  const int old_col = cursor_col;
  cursor_row = r;
  cursor_col = c;
  if (game.state != MS_PLAYING) {
    new_game();
    return;
  }
  const int revealed = ms_reveal(&game, r * MS_COLS + c, seed);
  if (revealed || cursor_row != old_row || cursor_col != old_col) draw();
}

static void flag_at(int r, int c) {
  if (r < 0 || r >= MS_ROWS || c < 0 || c >= MS_COLS) return;
  if (game.state != MS_PLAYING) return;
  const int before = ms_flags(&game);
  ms_toggle_flag(&game, r * MS_COLS + c);
  if (ms_flags(&game) != before) draw();
}

static int cell_from_point(int x, int y, int* r, int* c) {
  int ox, oy, cell, gw, gh;
  layout(&ox, &oy, &cell, &gw, &gh);
  if (x < ox || y < oy || x >= ox + gw || y >= oy + gh) return 0;
  *c = (x - ox) / cell;
  *r = (y - oy) / cell;
  return 1;
}

int main(void) {
  new_game();
  for (;;) {
    const uint32_t ev = dsn_wait_event();
    const uint32_t type = DSN_EV_TYPE(ev);
    if (type == DSN_EV_BACK) return 0;
    if (type == DSN_EV_CONFIRM) {
      if (ev & DSN_EV_LONG_PRESS_FLAG) {
        flag_at(cursor_row, cursor_col);
      } else {
        reveal_at(cursor_row, cursor_col);
      }
      continue;
    }
    if (type == DSN_EV_LONG_PRESS) {
      int r, c;
      if (cell_from_point((int)DSN_EV_X(ev), (int)DSN_EV_Y(ev), &r, &c)) flag_at(r, c);
      else flag_at(cursor_row, cursor_col);
      continue;
    }
    if (type == DSN_EV_PREV || type == DSN_EV_NEXT) {
      const int dir = type == DSN_EV_PREV ? -1 : 1;
      if (ev & DSN_EV_HORIZONTAL) {
        cursor_col = (cursor_col + dir + MS_COLS) % MS_COLS;
      } else {
        cursor_row = (cursor_row + dir + MS_ROWS) % MS_ROWS;
      }
      draw();
      continue;
    }
    if (type == DSN_EV_TAP) {
      int r, c;
      if (cell_from_point((int)DSN_EV_X(ev), (int)DSN_EV_Y(ev), &r, &c)) reveal_at(r, c);
      continue;
    }
  }
}
