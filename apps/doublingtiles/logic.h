/* 2048 rules, freestanding C. Ported from CrossRetro's Game2048Core. GPL-3.0-or-later. */
#ifndef DOUBLINGTILES_LOGIC_H
#define DOUBLINGTILES_LOGIC_H

#include <stdint.h>

#define G2048_SIDE 4
#define G2048_CELLS 16
#define G2048_WIN_EXP 11

#define G2048_NONE 0
#define G2048_WON 1
#define G2048_LOST 2

typedef struct {
  uint8_t cells[G2048_CELLS]; /* exponents: 0 empty, 1 = 2, 11 = 2048 */
  uint32_t score;
  uint32_t moves;
  uint32_t rng;
} G2048State;

static inline uint32_t g2048_rand(G2048State* s) {
  uint32_t x = s->rng;
  x ^= x << 13;
  x ^= x >> 17;
  x ^= x << 5;
  s->rng = x ? x : 0x1234567u;
  return s->rng;
}

static inline int g2048_spawn(G2048State* s) {
  int empty[G2048_CELLS];
  int count = 0;
  for (int i = 0; i < G2048_CELLS; ++i) {
    if (s->cells[i] == 0) empty[count++] = i;
  }
  if (count == 0) return 0;
  const uint32_t r = g2048_rand(s);
  const int slot = empty[r % (uint32_t)count];
  s->cells[slot] = (r / 16u) % 10u == 0 ? 2 : 1;
  return 1;
}

static inline void g2048_start(G2048State* s, uint32_t seed) {
  for (int i = 0; i < G2048_CELLS; ++i) s->cells[i] = 0;
  s->score = 0;
  s->moves = 0;
  s->rng = seed ? seed : 1;
  g2048_spawn(s);
  g2048_spawn(s);
}

/* Slides one line of four exponents toward index 0. Returns 1 if changed and
 * adds merged values (2^exp) to score. */
static inline int g2048_slide_line(uint8_t line[4], uint32_t* score) {
  uint8_t out[4] = {0, 0, 0, 0};
  int n = 0;
  int changed = 0;
  int merged = 0;
  for (int i = 0; i < 4; ++i) {
    if (line[i] == 0) continue;
    if (n > 0 && !merged && out[n - 1] == line[i] && out[n - 1] < 30) {
      out[n - 1] = (uint8_t)(out[n - 1] + 1);
      *score += 1u << out[n - 1];
      changed = 1;
      merged = 1;
    } else {
      out[n++] = line[i];
      merged = 0;
    }
  }
  for (int i = 0; i < 4; ++i) {
    if (line[i] != out[i]) changed = 1;
    line[i] = out[i];
  }
  return changed;
}

/* dir: 0 up, 1 right, 2 down, 3 left. */
static inline int g2048_slide(G2048State* s, int dir) {
  int changed = 0;
  for (int a = 0; a < 4; ++a) {
    uint8_t line[4];
    for (int b = 0; b < 4; ++b) {
      int r, c;
      if (dir == 0) { r = b; c = a; }
      else if (dir == 1) { r = a; c = 3 - b; }
      else if (dir == 2) { r = 3 - b; c = a; }
      else { r = a; c = b; }
      line[b] = s->cells[r * 4 + c];
    }
    if (g2048_slide_line(line, &s->score)) changed = 1;
    for (int b = 0; b < 4; ++b) {
      int r, c;
      if (dir == 0) { r = b; c = a; }
      else if (dir == 1) { r = a; c = 3 - b; }
      else if (dir == 2) { r = 3 - b; c = a; }
      else { r = a; c = b; }
      s->cells[r * 4 + c] = line[b];
    }
  }
  return changed;
}

static inline int g2048_can_move(const G2048State* s) {
  for (int i = 0; i < G2048_CELLS; ++i) {
    if (s->cells[i] == 0) return 1;
  }
  for (int r = 0; r < 4; ++r) {
    for (int c = 0; c < 4; ++c) {
      const uint8_t v = s->cells[r * 4 + c];
      if (c < 3 && v == s->cells[r * 4 + c + 1]) return 1;
      if (r < 3 && v == s->cells[(r + 1) * 4 + c]) return 1;
    }
  }
  return 0;
}

static inline int g2048_move(G2048State* s, int dir) {
  if (!g2048_slide(s, dir)) return 0;
  s->moves++;
  g2048_spawn(s);
  return 1;
}

static inline uint8_t g2048_highest(const G2048State* s) {
  uint8_t best = 0;
  for (int i = 0; i < G2048_CELLS; ++i) {
    if (s->cells[i] > best) best = s->cells[i];
  }
  return best;
}

static inline int g2048_result(const G2048State* s, int* win_shown) {
  if (!*win_shown && g2048_highest(s) >= G2048_WIN_EXP) {
    *win_shown = 1;
    return G2048_WON;
  }
  return g2048_can_move(s) ? G2048_NONE : G2048_LOST;
}

#endif
