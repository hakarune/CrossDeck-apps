/* Minesweeper rules, freestanding C. Ported from CrossRetro's MinesweeperCore.
 * GPL-3.0-or-later. */
#ifndef MINESWEEPER_LOGIC_H
#define MINESWEEPER_LOGIC_H

#include <stdint.h>

#define MS_COLS 8
#define MS_ROWS 10
#define MS_CELLS (MS_COLS * MS_ROWS)
#define MS_MINES 10

#define MS_PLAYING 0
#define MS_WON 1
#define MS_LOST 2

typedef struct {
  uint8_t mine[MS_CELLS];
  uint8_t revealed[MS_CELLS];
  uint8_t flagged[MS_CELLS];
  uint8_t adjacent[MS_CELLS];
  uint8_t planted;
  uint8_t state;
  uint8_t revealed_count;
} MsGame;

static inline uint32_t ms_rand(uint32_t* state) {
  uint32_t x = *state;
  x ^= x << 13;
  x ^= x >> 17;
  x ^= x << 5;
  *state = x ? x : 0x9E3779B9u;
  return *state;
}

static inline void ms_start(MsGame* g) {
  for (int i = 0; i < MS_CELLS; ++i) {
    g->mine[i] = 0;
    g->revealed[i] = 0;
    g->flagged[i] = 0;
    g->adjacent[i] = 0;
  }
  g->planted = 0;
  g->state = MS_PLAYING;
  g->revealed_count = 0;
}

static inline int ms_neighbors(int cell, int out[8]) {
  const int r = cell / MS_COLS;
  const int c = cell % MS_COLS;
  int n = 0;
  for (int dr = -1; dr <= 1; ++dr) {
    for (int dc = -1; dc <= 1; ++dc) {
      if (!dr && !dc) continue;
      const int nr = r + dr;
      const int nc = c + dc;
      if (nr >= 0 && nr < MS_ROWS && nc >= 0 && nc < MS_COLS) out[n++] = nr * MS_COLS + nc;
    }
  }
  return n;
}

/* Lays the mines after the first tap so that cell and its neighbours are safe. */
static inline void ms_plant(MsGame* g, int safe_cell, uint32_t seed) {
  uint8_t blocked[MS_CELLS];
  for (int i = 0; i < MS_CELLS; ++i) blocked[i] = 0;
  blocked[safe_cell] = 1;
  int nb[8];
  int n = ms_neighbors(safe_cell, nb);
  for (int i = 0; i < n; ++i) blocked[nb[i]] = 1;
  int candidates[MS_CELLS];
  int count = 0;
  for (int i = 0; i < MS_CELLS; ++i) {
    if (!blocked[i]) candidates[count++] = i;
  }
  uint32_t rng = seed ? seed : 0xA5A5A5A5u;
  int placed = 0;
  while (placed < MS_MINES && count > 0) {
    const int pick = (int)(ms_rand(&rng) % (uint32_t)count);
    const int cell = candidates[pick];
    candidates[pick] = candidates[--count];
    g->mine[cell] = 1;
    ++placed;
  }
  for (int i = 0; i < MS_CELLS; ++i) {
    int adj = 0;
    const int cnt = ms_neighbors(i, nb);
    for (int k = 0; k < cnt; ++k) adj += g->mine[nb[k]];
    g->adjacent[i] = (uint8_t)adj;
  }
  g->planted = 1;
}

static inline void ms_flood(MsGame* g, int start) {
  int stack[MS_CELLS];
  int top = 0;
  /* Mark a cell when it is pushed, so each cell is queued once and the stack
   * can never hold more than MS_CELLS entries. */
  g->revealed[start] = 1;
  g->revealed_count++;
  stack[top++] = start;
  while (top > 0) {
    const int cell = stack[--top];
    if (g->adjacent[cell] != 0) continue;
    int nb[8];
    const int cnt = ms_neighbors(cell, nb);
    for (int i = 0; i < cnt; ++i) {
      if (!g->revealed[nb[i]] && !g->flagged[nb[i]] && !g->mine[nb[i]]) {
        g->revealed[nb[i]] = 1;
        g->revealed_count++;
        stack[top++] = nb[i];
      }
    }
  }
}

static inline int ms_reveal(MsGame* g, int cell, uint32_t seed) {
  if (g->state != MS_PLAYING || cell < 0 || cell >= MS_CELLS || g->flagged[cell] || g->revealed[cell]) return 0;
  if (!g->planted) ms_plant(g, cell, seed);
  if (g->mine[cell]) {
    g->revealed[cell] = 1;
    g->state = MS_LOST;
    return 1;
  }
  ms_flood(g, cell);
  if (g->revealed_count >= MS_CELLS - MS_MINES) g->state = MS_WON;
  return 1;
}

static inline void ms_toggle_flag(MsGame* g, int cell) {
  if (g->state != MS_PLAYING || cell < 0 || cell >= MS_CELLS || g->revealed[cell]) return;
  g->flagged[cell] ^= 1;
}

static inline int ms_flags(const MsGame* g) {
  int count = 0;
  for (int i = 0; i < MS_CELLS; ++i) count += g->flagged[i];
  return count;
}

#endif
