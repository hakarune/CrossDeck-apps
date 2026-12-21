#include <stdio.h>
#include "logic.h"

static int fails;
#define CHECK(cond) do { if (!(cond)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); ++fails; } } while (0)

int main(void) {
  MsGame g;
  ms_start(&g);
  CHECK(g.state == MS_PLAYING && !g.planted);
  const int first = 34;
  CHECK(ms_reveal(&g, first, 12345));
  CHECK(g.planted);
  CHECK(!g.mine[first]);
  int nb[8];
  const int n = ms_neighbors(first, nb);
  for (int i = 0; i < n; ++i) CHECK(!g.mine[nb[i]]);
  int mines = 0;
  for (int i = 0; i < MS_CELLS; ++i) mines += g.mine[i];
  CHECK(mines == MS_MINES);
  CHECK(g.revealed[first]);
  CHECK(g.revealed_count >= 1);
  CHECK(!ms_reveal(&g, first, 12345));
  const int revealed_before = g.revealed_count;
  ms_toggle_flag(&g, first);
  CHECK(!g.flagged[first] && ms_flags(&g) == 0);
  CHECK(g.revealed_count == revealed_before);

  /* Flag toggles only hidden cells and does not reveal. */
  int hidden = -1;
  for (int i = 0; i < MS_CELLS; ++i) {
    if (!g.revealed[i]) { hidden = i; break; }
  }
  CHECK(hidden >= 0);
  ms_toggle_flag(&g, hidden);
  CHECK(g.flagged[hidden] && ms_flags(&g) == 1);
  CHECK(!ms_reveal(&g, hidden, 12345));
  CHECK(!g.revealed[hidden]);
  ms_toggle_flag(&g, hidden);
  CHECK(!g.flagged[hidden] && ms_flags(&g) == 0);

  /* Revealing a mine loses. */
  int mine_cell = -1;
  for (int i = 0; i < MS_CELLS; ++i) if (g.mine[i]) { mine_cell = i; break; }
  CHECK(mine_cell >= 0);
  CHECK(ms_reveal(&g, mine_cell, 12345));
  CHECK(g.state == MS_LOST);
  CHECK(!ms_reveal(&g, hidden, 12345));

  /* Clearing every safe cell wins; mines stay unrevealed. */
  MsGame w;
  ms_start(&w);
  ms_plant(&w, 0, 99);
  for (int i = 0; i < MS_CELLS; ++i) {
    if (w.mine[i]) continue;
    ms_reveal(&w, i, 99);
  }
  CHECK(w.state == MS_WON);
  for (int i = 0; i < MS_CELLS; ++i) {
    if (w.mine[i]) CHECK(!w.revealed[i]);
  }

  /* A wide open field floods in one go without overrunning the stack. */
  MsGame big;
  ms_start(&big);
  for (int i = 0; i < MS_CELLS; ++i) {
    big.mine[i] = i < MS_MINES ? 1 : 0;
  }
  big.planted = 1;
  for (int i = 0; i < MS_CELLS; ++i) {
    int cnt = 0;
    for (int j = 0; j < MS_CELLS; ++j) {
      if (!big.mine[j]) continue;
      int rr = i / MS_COLS - j / MS_COLS;
      int cc = i % MS_COLS - j % MS_COLS;
      if (rr < 0) rr = -rr;
      if (cc < 0) cc = -cc;
      if (rr <= 1 && cc <= 1 && (rr != 0 || cc != 0)) ++cnt;
    }
    big.adjacent[i] = (uint8_t)cnt;
  }
  CHECK(ms_reveal(&big, MS_CELLS - 1, 1));
  CHECK(big.state == MS_WON);
  CHECK(big.revealed_count == MS_CELLS - MS_MINES);

  /* Two seeds give deterministic boards of the right shape. */
  MsGame a, b;
  ms_start(&a);
  ms_start(&b);
  ms_plant(&a, 5, 42);
  ms_plant(&b, 5, 42);
  for (int i = 0; i < MS_CELLS; ++i) CHECK(a.mine[i] == b.mine[i]);
  if (fails) return 1;
  printf("minesweeper logic: ok\n");
  return 0;
}
