/* Tic tac toe rules, freestanding C. Ported from CrossRetro's TicTacToeCore
 * and TicTacToeBrain (GPL-3.0-or-later). */
#ifndef TICTACTOE_LOGIC_H
#define TICTACTOE_LOGIC_H

#include <stdint.h>

#define TT_SIDE 3
#define TT_CELLS 9

#define TT_EMPTY 0
#define TT_X 1
#define TT_O 2

#define TT_RUNNING 0
#define TT_X_WINS 1
#define TT_O_WINS 2
#define TT_DRAW 3

typedef struct {
  uint8_t cell[TT_CELLS];
  uint8_t turn;
  uint8_t outcome;
  int8_t last;
} TtGame;

static const int8_t TT_LINES[8][3] = {
    {0, 1, 2}, {3, 4, 5}, {6, 7, 8}, {0, 3, 6}, {1, 4, 7}, {2, 5, 8}, {0, 4, 8}, {2, 4, 6},
};

static inline void tt_start(TtGame* g) {
  for (int i = 0; i < TT_CELLS; ++i) g->cell[i] = TT_EMPTY;
  g->turn = TT_X;
  g->outcome = TT_RUNNING;
  g->last = -1;
}

static inline uint8_t tt_other(uint8_t mark) { return mark == TT_X ? TT_O : TT_X; }

static inline int tt_can_play(const TtGame* g, int cell) {
  return g->outcome == TT_RUNNING && cell >= 0 && cell < TT_CELLS && g->cell[cell] == TT_EMPTY;
}

/* Returns the index of the first winning line, or -1. */
static inline int tt_winning_line(const TtGame* g, int line[3]) {
  for (int i = 0; i < 8; ++i) {
    const uint8_t a = g->cell[TT_LINES[i][0]];
    if (a != TT_EMPTY && a == g->cell[TT_LINES[i][1]] && a == g->cell[TT_LINES[i][2]]) {
      if (line) {
        line[0] = TT_LINES[i][0];
        line[1] = TT_LINES[i][1];
        line[2] = TT_LINES[i][2];
      }
      return i;
    }
  }
  return -1;
}

static inline void tt_update_outcome(TtGame* g) {
  const int win = tt_winning_line(g, 0);
  if (win >= 0) {
    g->outcome = g->cell[TT_LINES[win][0]] == TT_X ? TT_X_WINS : TT_O_WINS;
    return;
  }
  for (int i = 0; i < TT_CELLS; ++i) {
    if (g->cell[i] == TT_EMPTY) return;
  }
  g->outcome = TT_DRAW;
}

static inline int tt_play(TtGame* g, int cell) {
  if (!tt_can_play(g, cell)) return 0;
  g->cell[cell] = g->turn;
  g->last = (int8_t)cell;
  tt_update_outcome(g);
  if (g->outcome == TT_RUNNING) g->turn = tt_other(g->turn);
  return 1;
}

/* The marks of one side as bits, a cell to a bit. */
static inline int tt_bits(const TtGame* g, uint8_t side) {
  int bits = 0;
  for (int i = 0; i < TT_CELLS; ++i) bits |= (g->cell[i] == side) << i;
  return bits;
}

static inline int tt_bits_win(int b) {
  /* Three in a row, a column, and the two diagonals. */
  return (b & (b >> 1) & (b >> 2) & 0x49) || (b & (b >> 3) & (b >> 6)) || (b & 0x111) == 0x111 || (b & 0x54) == 0x54;
}

/* Value of the position for the side to move, whose marks are `own`; the other
 * side has just moved. Depth makes a win now beat the same win later. Exact
 * between low and high; outside them only on which side it lies, and the
 * moves that cannot matter are not looked at. */
static inline int tt_value(int own, int other, int depth, int low, int high) {
  if (tt_bits_win(other)) return -(1000 + depth);
  const int taken = own | other;
  if (taken == 0x1FF) return 0;
  int best = -2000;
  for (int bit = 1; bit < 0x200; bit <<= 1) {
    if (taken & bit) continue;
    const int score = -tt_value(other, own | bit, depth - 1, -high, -low);
    if (score <= best) continue;
    best = score;
    if (best > low) low = best;
    if (low >= high) break;
  }
  return best;
}

/* Perfect-play move. Ties prefer centre, corners, edges, then lower index. */
static inline int tt_best_move(const TtGame* g) {
  if (g->outcome != TT_RUNNING) return -1;
  static const int8_t PREFERRED[TT_CELLS] = {4, 0, 2, 6, 8, 1, 3, 5, 7};
  const int own = tt_bits(g, g->turn);
  const int other = tt_bits(g, tt_other(g->turn));
  int best_cell = -1;
  int best_score = -3000;
  for (int i = 0; i < TT_CELLS; ++i) {
    const int cell = PREFERRED[i];
    if (g->cell[cell] != TT_EMPTY) continue;
    const int score = -tt_value(other, own | (1 << cell), 8, -3000, -best_score);
    if (score > best_score) {
      best_score = score;
      best_cell = cell;
    }
  }
  return best_cell;
}

#endif
