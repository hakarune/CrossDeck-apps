#pragma once

// Dots & Boxes: take turns drawing a line between two neighbouring dots. Close
// the fourth side of a box and it is yours, and you draw again. Most boxes at
// the end wins. Freestanding.
//
// The level is both the board (3 by 3 boxes, 4 by 4, 5 by 5) and the device:
// Easy draws almost anywhere and often misses a box it could take; Normal takes
// every box it can and mostly avoids drawing a box's third side; Hard never
// gives a box away while it has a choice, and when it must, gives the fewest.

#include <cstdint>

#include "kids/KidsCommon.h"

namespace dots {

constexpr int kMaxBoxes = 5;
constexpr int kMaxH = (kMaxBoxes + 1) * kMaxBoxes;
constexpr int kMaxV = kMaxBoxes * (kMaxBoxes + 1);

struct Game {
  uint8_t dealt = 0;
  uint8_t turn = 0;
  uint8_t cols = 0;
  uint8_t rows = 0;
  // Horizontal lines, (rows + 1) rows of `cols`; vertical, `rows` rows of
  // cols + 1. 0 undrawn, else the drawer's seat + 1.
  uint8_t h[kMaxH] = {};
  uint8_t v[kMaxV] = {};
  // 0 open, else the owner's seat + 1.
  uint8_t box[kMaxBoxes * kMaxBoxes] = {};
  uint8_t score[2] = {};
  // The last line drawn: 0 none, 1 horizontal, 2 vertical; and its index.
  uint8_t lastKind = 0;
  uint8_t lastIndex = 0;
};

// A line: horizontal (kind 1) or vertical (kind 2), by index.
struct Line {
  uint8_t kind;
  uint8_t index;
};

constexpr int sizeFor(const kids::Level level) {
  return level == kids::Level::Easy ? 3 : level == kids::Level::Normal ? 4 : 5;
}

inline void deal(Game& game, const kids::Level level) {
  game = Game{};
  game.cols = static_cast<uint8_t>(sizeFor(level));
  game.rows = game.cols;
  game.dealt = 1;
}

inline int hCount(const Game& game) { return (game.rows + 1) * game.cols; }
inline int vCount(const Game& game) { return game.rows * (game.cols + 1); }

inline bool drawn(const Game& game, const Line line) {
  return line.kind == 1 ? game.h[line.index] != 0 : game.v[line.index] != 0;
}

inline bool valid(const Game& game, const Line line) {
  if (line.kind == 1) return line.index < hCount(game);
  if (line.kind == 2) return line.index < vCount(game);
  return false;
}

// How many sides of box (r, c) are drawn.
inline int sides(const Game& game, const int r, const int c) {
  return (game.h[r * game.cols + c] != 0) + (game.h[(r + 1) * game.cols + c] != 0) +
         (game.v[r * (game.cols + 1) + c] != 0) + (game.v[r * (game.cols + 1) + c + 1] != 0);
}

// The (up to two) boxes a line borders.
inline int boxesOf(const Game& game, const Line line, int* rs, int* cs) {
  int n = 0;
  if (line.kind == 1) {
    const int r = line.index / game.cols;
    const int c = line.index % game.cols;
    if (r > 0) {
      rs[n] = r - 1;
      cs[n++] = c;
    }
    if (r < game.rows) {
      rs[n] = r;
      cs[n++] = c;
    }
  } else {
    const int r = line.index / (game.cols + 1);
    const int c = line.index % (game.cols + 1);
    if (c > 0) {
      rs[n] = r;
      cs[n++] = c - 1;
    }
    if (c < game.cols) {
      rs[n] = r;
      cs[n++] = c;
    }
  }
  return n;
}

inline bool over(const Game& game) { return game.dealt != 0 && game.score[0] + game.score[1] == game.cols * game.rows; }

inline int winner(const Game& game) {
  if (game.score[0] == game.score[1]) return -1;
  return game.score[0] > game.score[1] ? 0 : 1;
}

// Draws a line for the player to move. Returns how many boxes it closed (and
// the same player draws again if any), or -1 if it may not be drawn.
inline int play(Game& game, const Line line) {
  if (over(game) || !valid(game, line) || drawn(game, line)) return -1;
  const uint8_t mark = static_cast<uint8_t>(game.turn + 1);
  if (line.kind == 1) {
    game.h[line.index] = mark;
  } else {
    game.v[line.index] = mark;
  }
  game.lastKind = line.kind;
  game.lastIndex = line.index;
  int rs[2];
  int cs[2];
  const int n = boxesOf(game, line, rs, cs);
  int closed = 0;
  for (int i = 0; i < n; ++i) {
    if (sides(game, rs[i], cs[i]) == 4 && game.box[rs[i] * game.cols + cs[i]] == 0) {
      game.box[rs[i] * game.cols + cs[i]] = mark;
      ++game.score[game.turn];
      ++closed;
    }
  }
  if (closed == 0) game.turn = static_cast<uint8_t>(1 - game.turn);
  return closed;
}

inline int openLines(const Game& game, Line* out) {
  int n = 0;
  for (int i = 0; i < hCount(game); ++i) {
    if (game.h[i] == 0) out[n++] = Line{1, static_cast<uint8_t>(i)};
  }
  for (int i = 0; i < vCount(game); ++i) {
    if (game.v[i] == 0) out[n++] = Line{2, static_cast<uint8_t>(i)};
  }
  return n;
}

// Boxes this line would close, and boxes it would leave on three sides.
inline void effect(const Game& game, const Line line, int& closes, int& gives) {
  closes = 0;
  gives = 0;
  int rs[2];
  int cs[2];
  const int n = boxesOf(game, line, rs, cs);
  for (int i = 0; i < n; ++i) {
    const int s = sides(game, rs[i], cs[i]);
    if (s == 3) ++closes;
    if (s == 2) ++gives;
  }
}

// How many boxes the other player could take in a row after this line, by
// playing it out greedily on a copy.
inline int giveaway(const Game& game, const Line line) {
  Game copy = game;
  if (play(copy, line) != 0) return 0;
  const int taker = copy.turn;
  Line lines[kMaxH + kMaxV];
  int taken = 0;
  for (int guard = 0; guard < kMaxH + kMaxV && copy.turn == taker && !over(copy); ++guard) {
    const int n = openLines(copy, lines);
    bool found = false;
    for (int i = 0; i < n; ++i) {
      int closes = 0;
      int gives = 0;
      effect(copy, lines[i], closes, gives);
      if (closes > 0) {
        taken += play(copy, lines[i]);
        found = true;
        break;
      }
    }
    if (!found) break;
  }
  return taken;
}

inline Line choose(const Game& game, const kids::Level level, kids::Rng& rng) {
  Line lines[kMaxH + kMaxV];
  const int n = openLines(game, lines);
  if (n == 0) return Line{0, 0};
  Line taking[kMaxH + kMaxV];
  Line safe[kMaxH + kMaxV];
  int t = 0;
  int s = 0;
  for (int i = 0; i < n; ++i) {
    int closes = 0;
    int gives = 0;
    effect(game, lines[i], closes, gives);
    if (closes > 0) taking[t++] = lines[i];
    if (closes == 0 && gives == 0) safe[s++] = lines[i];
  }
  if (level == kids::Level::Easy) {
    if (t > 0 && rng.oneIn(2)) return taking[rng.below(t)];
    return lines[rng.below(n)];
  }
  if (t > 0) return taking[rng.below(t)];
  const bool careful = level == kids::Level::Hard || rng.below(100) < 75;
  if (s > 0 && careful) return safe[rng.below(s)];
  if (level == kids::Level::Hard) {
    // Forced to give something: give the least.
    int best = -1;
    int fewest = 1000;
    for (int i = 0; i < n; ++i) {
      const int g = giveaway(game, lines[i]);
      if (g < fewest) {
        fewest = g;
        best = i;
      }
    }
    if (best >= 0) return lines[best];
  }
  return lines[rng.below(n)];
}

inline bool plausible(const Game& game) {
  if (game.dealt == 0) return true;
  if (game.cols < 3 || game.cols > kMaxBoxes || game.rows != game.cols || game.turn > 1) return false;
  for (int i = 0; i < kMaxH; ++i) {
    if (game.h[i] > 2 || game.v[i] > 2) return false;
  }
  for (int i = 0; i < kMaxBoxes * kMaxBoxes; ++i) {
    if (game.box[i] > 2) return false;
  }
  return true;
}

}  // namespace dots
