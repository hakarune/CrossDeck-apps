#include <stdio.h>
#include "logic.h"

static int fails;
#define CHECK(cond) do { if (!(cond)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); ++fails; } } while (0)

static void set_row(G2048State* s, int row, uint8_t a, uint8_t b, uint8_t c, uint8_t d) {
  s->cells[row * 4 + 0] = a;
  s->cells[row * 4 + 1] = b;
  s->cells[row * 4 + 2] = c;
  s->cells[row * 4 + 3] = d;
}

int main(void) {
  uint8_t line[4] = {1, 1, 2, 2};
  uint32_t score = 0;
  CHECK(g2048_slide_line(line, &score));
  CHECK(line[0] == 2 && line[1] == 3 && line[2] == 0 && line[3] == 0);
  CHECK(score == 4 + 8);
  uint8_t no_merge[4] = {2, 1, 2, 1};
  score = 0;
  CHECK(!g2048_slide_line(no_merge, &score) && score == 0);
  uint8_t pair[4] = {0, 2, 2, 0};
  CHECK(g2048_slide_line(pair, &score));
  CHECK(pair[0] == 3 && pair[1] == 0 && pair[2] == 0 && pair[3] == 0);
  uint8_t once[4] = {1, 1, 1, 1};
  score = 0;
  CHECK(g2048_slide_line(once, &score));
  CHECK(once[0] == 2 && once[1] == 2 && once[2] == 0 && once[3] == 0);

  G2048State s;
  g2048_start(&s, 12648430);
  int tiles = 0;
  for (int i = 0; i < G2048_CELLS; ++i) if (s.cells[i] != 0) tiles++;
  CHECK(tiles == 2);
  CHECK(g2048_can_move(&s));

  /* A tile at the bottom slides up and a new tile spawns. */
  G2048State m;
  for (int i = 0; i < G2048_CELLS; ++i) m.cells[i] = 0;
  m.cells[12] = 1;
  m.score = 0;
  m.moves = 0;
  m.rng = 77;
  CHECK(g2048_move(&m, 0));
  CHECK(m.cells[0] == 1);
  CHECK(m.moves == 1);
  int spawned = 0;
  for (int i = 0; i < G2048_CELLS; ++i) if (m.cells[i] != 0) spawned++;
  CHECK(spawned == 2);
  /* Full board with no adjacent equal tiles cannot move; one equal pair can. */
  G2048State full;
  full.score = 0;
  full.moves = 0;
  full.rng = 7;
  set_row(&full, 0, 1, 2, 1, 2);
  set_row(&full, 1, 2, 1, 2, 1);
  set_row(&full, 2, 1, 2, 1, 2);
  set_row(&full, 3, 2, 1, 2, 1);
  CHECK(!g2048_can_move(&full));
  full.cells[0] = 2;
  CHECK(g2048_can_move(&full));

  /* A vertical pair in the rightmost column is still a legal move. */
  G2048State right;
  right.score = 0;
  right.moves = 0;
  right.rng = 11;
  set_row(&right, 0, 1, 2, 1, 2);
  set_row(&right, 1, 2, 1, 2, 1);
  set_row(&right, 2, 1, 2, 1, 3);
  set_row(&right, 3, 2, 1, 2, 3);
  CHECK(g2048_can_move(&right));
  int shown_lost = 0;
  CHECK(g2048_result(&right, &shown_lost) == G2048_NONE);
  /* Sliding left and right are distinct moves, and score only rises on a merge. */
  G2048State dirs;
  for (int i = 0; i < G2048_CELLS; ++i) dirs.cells[i] = 0;
  dirs.cells[3] = 1;
  dirs.score = 0;
  dirs.moves = 0;
  dirs.rng = 13;
  CHECK(g2048_slide(&dirs, 3));
  CHECK(dirs.cells[0] == 1 && dirs.cells[3] == 0 && dirs.score == 0);

  G2048State win;
  for (int i = 0; i < G2048_CELLS; ++i) win.cells[i] = 0;
  win.cells[0] = G2048_WIN_EXP;
  win.score = win.moves = 0;
  win.rng = 9;
  int shown = 0;
  CHECK(g2048_result(&win, &shown) == G2048_WON);
  CHECK(shown == 1);
  CHECK(g2048_result(&win, &shown) == G2048_NONE);
  /* A full board with no equal neighbours reports LOST. */
  G2048State lost;
  lost.score = 0;
  lost.moves = 0;
  lost.rng = 17;
  set_row(&lost, 0, 1, 2, 1, 2);
  set_row(&lost, 1, 2, 1, 2, 1);
  set_row(&lost, 2, 1, 2, 1, 2);
  set_row(&lost, 3, 2, 1, 2, 1);
  int shown2 = 0;
  CHECK(g2048_result(&lost, &shown2) == G2048_LOST);
  if (fails) return 1;
  printf("doublingtiles logic: ok\n");
  return 0;
}
