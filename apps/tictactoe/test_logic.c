#include <stdio.h>
#include "logic.h"

static int fails;
#define CHECK(cond) do { if (!(cond)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); ++fails; } } while (0)

int main(void) {
  TtGame g;
  tt_start(&g);
  CHECK(g.turn == TT_X);
  CHECK(!tt_play(&g, 9));
  CHECK(!tt_play(&g, -1));
  CHECK(tt_play(&g, 0));
  CHECK(g.cell[0] == TT_X && g.turn == TT_O && g.last == 0);
  CHECK(!tt_play(&g, 0));
  CHECK(tt_play(&g, 3));
  CHECK(tt_play(&g, 1));
  CHECK(tt_play(&g, 4));
  CHECK(tt_play(&g, 2));
  CHECK(g.outcome == TT_X_WINS);
  int line[3];
  CHECK(tt_winning_line(&g, line) == 0 && line[0] == 0 && line[1] == 1 && line[2] == 2);
  CHECK(!tt_play(&g, 5));

  /* Draw. */
  tt_start(&g);
  const int draw_moves[9] = {0, 1, 2, 4, 3, 5, 7, 6, 8};
  for (int i = 0; i < 9; ++i) CHECK(tt_play(&g, draw_moves[i]));
  CHECK(g.outcome == TT_DRAW);
  CHECK(tt_best_move(&g) == -1);

  /* Hard opponent never loses: play it against every opening move and then
   * greedily against itself. */
  for (int first = 0; first < TT_CELLS; ++first) {
    tt_start(&g);
    CHECK(tt_play(&g, first));
    while (g.outcome == TT_RUNNING) {
      const int move = tt_best_move(&g);
      CHECK(move >= 0 && g.cell[move] == TT_EMPTY);
      CHECK(tt_play(&g, move));
      if (g.outcome != TT_RUNNING) break;
      /* Opponent picks the first empty cell. */
      for (int c = 0; c < TT_CELLS; ++c) {
        if (g.cell[c] == TT_EMPTY) { CHECK(tt_play(&g, c)); break; }
      }
    }
    CHECK(g.outcome == TT_DRAW || g.outcome == TT_O_WINS);
  }
  /* The computer player takes an immediate win when it has one. */
  tt_start(&g);
  g.cell[0] = TT_O;
  g.cell[1] = TT_O;
  g.cell[3] = TT_X;
  g.cell[4] = TT_X;
  g.turn = TT_O;
  CHECK(tt_best_move(&g) == 2);

  /* And blocks an immediate threat when it has no win of its own. */
  tt_start(&g);
  g.cell[0] = TT_X;
  g.cell[1] = TT_X;
  g.cell[4] = TT_O;
  g.turn = TT_O;
  CHECK(tt_best_move(&g) == 2);

  if (fails) return 1;
  printf("tictactoe logic: ok\n");
  return 0;
}
