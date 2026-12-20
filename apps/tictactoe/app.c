/* Tic Tac Toe for CrossDeck. Ported from CrossRetro's tictactoe. GPL-3.0-or-later. */
#include "deck.h"
#include "logic.h"

#define MARGIN 28

static TtGame game;
static int screen = 0; /* 0 menu, 1 game */
static int menu_selected = 0;
static int vs_device = 1;
static int cursor_row = 1;
static int cursor_col = 1;

static void layout(int* ox, int* oy, int* cell, int* grid) {
  const int w = dsn_screen_width();
  const int h = dsn_screen_height();
  const int title_h = dsn_line_height(DSN_FONT_TITLE);
  const int body_h = dsn_line_height(DSN_FONT_BODY);
  const int top = 12 + title_h + 20;
  const int bottom = body_h * 2 + 28;
  const int avail_h = h - top - bottom;
  int g = w - 2 * MARGIN;
  if (avail_h < g) g = avail_h;
  if (g < 90) g = 90;
  *cell = g / TT_SIDE;
  *grid = *cell * TT_SIDE;
  *ox = (w - *grid) / 2;
  *oy = top;
}

static void draw_menu(void) {
  const int w = dsn_screen_width();
  const int h = dsn_screen_height();
  const int title_h = dsn_line_height(DSN_FONT_TITLE);
  const int body_h = dsn_line_height(DSN_FONT_BODY);
  static const char title[] = "Tic Tac Toe";
  static const char opt0[] = "Play vs Device";
  static const char opt1[] = "Two Players";
  static const char hints[] = "Back\nSelect\nUp\nDown";
  dsn_clear();
  dsn_text_box(0, 12, w, title_h, title, (uint32_t)(sizeof title - 1), DSN_FONT_TITLE, DSN_ALIGN_CENTER, 1, 0);
  const int row_h = body_h + 24;
  const int top = h / 2 - row_h;
  for (int i = 0; i < 2; ++i) {
    const int y = top + i * (row_h + 12);
    const int x = MARGIN;
    const int rw = w - 2 * MARGIN;
    if (i == menu_selected) dsn_fill(x, y, rw, row_h, DSN_COLOR_LIGHT_GRAY);
    dsn_stroke(x, y, rw, row_h, i == menu_selected ? DSN_COLOR_BLACK : DSN_COLOR_DARK_GRAY,
               i == menu_selected ? 2 : 1, 0, 0);
    const char* label = i == 0 ? opt0 : opt1;
    const uint32_t len = (uint32_t)(i == 0 ? sizeof opt0 - 1 : sizeof opt1 - 1);
    dsn_text_box(x, y + (row_h - body_h) / 2, rw, body_h, label, len, DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, 0);
  }
  dsn_button_hints(hints, (uint32_t)(sizeof hints - 1));
  dsn_refresh();
}

static const char* status_line(void) {
  if (game.outcome == TT_X_WINS) return "X wins";
  if (game.outcome == TT_O_WINS) return "O wins";
  if (game.outcome == TT_DRAW) return "Draw";
  return game.turn == TT_X ? "X to play" : "O to play";
}

static uint32_t status_len(void) {
  static const char x[] = "X wins";
  static const char o[] = "O wins";
  static const char d[] = "Draw";
  static const char xt[] = "X to play";
  static const char ot[] = "O to play";
  const char* s = status_line();
  if (s == x) return (uint32_t)(sizeof x - 1);
  if (s == o) return (uint32_t)(sizeof o - 1);
  if (s == d) return (uint32_t)(sizeof d - 1);
  if (s == xt) return (uint32_t)(sizeof xt - 1);
  return (uint32_t)(sizeof ot - 1);
}

static void draw_game(void) {
  int ox, oy, cell, grid;
  layout(&ox, &oy, &cell, &grid);
  const int w = dsn_screen_width();
  const int title_h = dsn_line_height(DSN_FONT_TITLE);
  const int body_h = dsn_line_height(DSN_FONT_BODY);
  static const char title[] = "Tic Tac Toe";
  static const char x_mark[] = "X";
  static const char o_mark[] = "O";
  static const char again[] = "Confirm: new game";
  static const char hints[] = "Back\nPlace\nUp\nDown";
  dsn_clear();
  dsn_text_box(0, 12, w, title_h, title, (uint32_t)(sizeof title - 1), DSN_FONT_TITLE, DSN_ALIGN_CENTER, 1, 0);
  for (int r = 0; r < TT_SIDE; ++r) {
    for (int c = 0; c < TT_SIDE; ++c) {
      const int x = ox + c * cell;
      const int y = oy + r * cell;
      dsn_stroke(x, y, cell, cell, DSN_COLOR_DARK_GRAY, 1, 0, 0);
      const uint8_t mark = game.cell[r * TT_SIDE + c];
      if (mark != TT_EMPTY) {
        const char* s = mark == TT_X ? x_mark : o_mark;
        const uint32_t len = (uint32_t)(mark == TT_X ? sizeof x_mark - 1 : sizeof o_mark - 1);
        dsn_text_box(x, y + (cell - title_h) / 2, cell, title_h, s, len, DSN_FONT_TITLE, DSN_ALIGN_CENTER, 1, 0);
      }
    }
  }
  dsn_stroke(ox + cursor_col * cell + 2, oy + cursor_row * cell + 2, cell - 4, cell - 4, DSN_COLOR_BLACK, 2, 0, 0);
  const int ty = oy + grid + 8;
  dsn_text_box(0, ty, w, body_h, status_line(), status_len(), DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, 0);
  if (game.outcome != TT_RUNNING) {
    dsn_text_box(0, ty + body_h + 4, w, body_h, again, (uint32_t)(sizeof again - 1), DSN_FONT_BODY,
                 DSN_ALIGN_CENTER, 1, 0);
  }
  dsn_button_hints(hints, (uint32_t)(sizeof hints - 1));
  dsn_refresh();
}

static void start_game(int device) {
  vs_device = device;
  tt_start(&game);
  cursor_row = 1;
  cursor_col = 1;
  screen = 1;
  draw_game();
}

static void device_move(void) {
  if (!vs_device || game.outcome != TT_RUNNING || game.turn != TT_O) return;
  const int move = tt_best_move(&game);
  if (move < 0) return;
  tt_play(&game, move);
  cursor_row = move / TT_SIDE;
  cursor_col = move % TT_SIDE;
}

static void place_at(int r, int c) {
  if (r < 0 || r >= TT_SIDE || c < 0 || c >= TT_SIDE) return;
  cursor_row = r;
  cursor_col = c;
  if (game.outcome != TT_RUNNING) {
    start_game(vs_device);
    return;
  }
  if (!tt_play(&game, r * TT_SIDE + c)) return;
  device_move();
  draw_game();
}

int main(void) {
  draw_menu();
  for (;;) {
    const uint32_t ev = dsn_wait_event();
    const uint32_t type = DSN_EV_TYPE(ev);
    if (screen == 0) {
      if (type == DSN_EV_BACK) return 0;
      if (type == DSN_EV_PREV) {
        menu_selected = menu_selected == 0 ? 1 : 0;
        draw_menu();
      } else if (type == DSN_EV_NEXT) {
        menu_selected = menu_selected == 0 ? 1 : 0;
        draw_menu();
      } else if (type == DSN_EV_CONFIRM) {
        start_game(menu_selected == 0);
      } else if (type == DSN_EV_TAP) {
        const int w = dsn_screen_width();
        const int h = dsn_screen_height();
        const int body_h = dsn_line_height(DSN_FONT_BODY);
        const int row_h = body_h + 24;
        const int top = h / 2 - row_h;
        const int x = (int)DSN_EV_X(ev);
        const int y = (int)DSN_EV_Y(ev);
        if (x >= MARGIN && x < w - MARGIN) {
          for (int i = 0; i < 2; ++i) {
            const int ry = top + i * (row_h + 12);
            if (y >= ry && y < ry + row_h) {
              menu_selected = i;
              start_game(i == 0);
              break;
            }
          }
        }
      }
      continue;
    }
    if (type == DSN_EV_BACK) {
      screen = 0;
      draw_menu();
    } else if (type == DSN_EV_PREV || type == DSN_EV_NEXT) {
      const int dir = type == DSN_EV_PREV ? -1 : 1;
      if (ev & DSN_EV_HORIZONTAL) {
        cursor_col = (cursor_col + dir + TT_SIDE) % TT_SIDE;
      } else {
        cursor_row = (cursor_row + dir + TT_SIDE) % TT_SIDE;
      }
      draw_game();
    } else if (type == DSN_EV_CONFIRM) {
      place_at(cursor_row, cursor_col);
    } else if (type == DSN_EV_TAP) {
      int ox, oy, cell, grid;
      layout(&ox, &oy, &cell, &grid);
      const int x = (int)DSN_EV_X(ev);
      const int y = (int)DSN_EV_Y(ev);
      if (x >= ox && y >= oy && x < ox + grid && y < oy + grid) {
        place_at((y - oy) / cell, (x - ox) / cell);
      }
    }
  }
}
