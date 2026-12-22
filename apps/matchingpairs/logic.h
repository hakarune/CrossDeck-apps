#pragma once

// Matching Pairs: pairs of picture cards face down; turn two over, keep them if they
// match and go again, else they go back and the turn passes. Freestanding.
//
// The levels are the size of the table: 6 pairs, 8 pairs, 15 pairs. Against the
// device the level is also how well it remembers (MemoryBrain below), the way
// Card Corner's Sleepy, Clever and Sneaky Fox do: it never peeks, it only
// forgets less.

#include <cstdint>

#include "kids/KidsArt.h"
#include "kids/KidsCommon.h"

namespace memory {

constexpr int kMaxCards = 30;
constexpr uint8_t kNone = 0xFF;

// The whole game, as it travels between two devices. Bytes only, so there is no
// padding (LinkPlay's rule).
struct Game {
  uint8_t dealt = 0;
  uint8_t columns = 0;
  uint8_t rows = 0;
  uint8_t count = 0;
  uint8_t face[kMaxCards] = {};
  // 0 on the table, 1 or 2 taken by seat 0 or 1.
  uint8_t taken[kMaxCards] = {};
  // The cards turned over this turn.
  uint8_t up[2] = {kNone, kNone};
  // The last turn's two cards that did not match. They stay face up until the
  // next player turns a card, so whoever plays next has seen them, as they
  // would have at a real table.
  uint8_t peek[2] = {kNone, kNone};
  uint8_t turn = 0;
  uint8_t pairs[2] = {};
  // 1 in a game with one player, which keeps the turn on a miss.
  uint8_t solo = 0;
};

struct Size {
  int columns;
  int rows;
};

constexpr Size sizeFor(const kids::Level level) {
  return level == kids::Level::Easy ? Size{3, 4} : level == kids::Level::Normal ? Size{4, 4} : Size{5, 6};
}

inline void deal(Game& game, const kids::Level level, kids::Rng& rng, const bool solo = false) {
  game = Game{};
  const Size size = sizeFor(level);
  game.columns = static_cast<uint8_t>(size.columns);
  game.rows = static_cast<uint8_t>(size.rows);
  game.count = static_cast<uint8_t>(size.columns * size.rows);
  // Which pictures: a random pick from the whole set, so no two games show the
  // same animals.
  uint8_t pool[64];
  const int pictures = kidsart::cardCount() < 64 ? kidsart::cardCount() : 64;
  for (int i = 0; i < pictures; ++i) pool[i] = static_cast<uint8_t>(i);
  kids::shuffle(pool, pictures, rng);
  for (int i = 0; i < game.count; ++i) game.face[i] = pool[i / 2];
  kids::shuffle(game.face, game.count, rng);
  game.solo = solo ? 1 : 0;
  game.dealt = 1;
}

inline bool onTable(const Game& game, const int at) { return at >= 0 && at < game.count && game.taken[at] == 0; }

inline bool isUp(const Game& game, const int at) { return game.up[0] == at || game.up[1] == at; }

inline bool isPeek(const Game& game, const int at) { return game.peek[0] == at || game.peek[1] == at; }

inline bool canFlip(const Game& game, const int at) { return onTable(game, at) && !isUp(game, at); }

inline int remaining(const Game& game) {
  int n = 0;
  for (int i = 0; i < game.count; ++i) n += game.taken[i] == 0 ? 1 : 0;
  return n;
}

inline bool over(const Game& game) { return game.dealt != 0 && remaining(game) == 0; }

// What a flip did.
enum class Flip : uint8_t { Refused, First, Match, Miss };

inline Flip flip(Game& game, const int at) {
  if (!canFlip(game, at)) return Flip::Refused;
  if (game.up[0] == kNone) {
    game.peek[0] = kNone;
    game.peek[1] = kNone;
    game.up[0] = static_cast<uint8_t>(at);
    return Flip::First;
  }
  game.up[1] = static_cast<uint8_t>(at);
  const int a = game.up[0];
  const int b = game.up[1];
  game.up[0] = kNone;
  game.up[1] = kNone;
  if (game.face[a] == game.face[b]) {
    game.taken[a] = static_cast<uint8_t>(game.turn + 1);
    game.taken[b] = static_cast<uint8_t>(game.turn + 1);
    ++game.pairs[game.turn];
    return Flip::Match;
  }
  game.peek[0] = static_cast<uint8_t>(a);
  game.peek[1] = static_cast<uint8_t>(b);
  if (game.solo == 0) game.turn = static_cast<uint8_t>(1 - game.turn);
  return Flip::Miss;
}

inline int winner(const Game& game) {
  if (game.pairs[0] == game.pairs[1]) return -1;
  return game.pairs[0] > game.pairs[1] ? 0 : 1;
}

inline bool plausible(const Game& game) {
  if (game.dealt == 0) return true;
  if (game.count > kMaxCards || game.count != game.columns * game.rows || game.count % 2 != 0) return false;
  if (game.turn > 1) return false;
  for (int i = 0; i < game.count; ++i) {
    if (game.face[i] >= kidsart::cardCount() || game.taken[i] > 2) return false;
  }
  for (int k = 0; k < 2; ++k) {
    if (game.up[k] != kNone && game.up[k] >= game.count) return false;
    if (game.peek[k] != kNone && game.peek[k] >= game.count) return false;
  }
  return true;
}

// The device's memory. It sees every card turned, by anyone, and keeps each one
// with a chance set by the level: Easy forgets almost everything, Hard almost
// nothing. It never looks at a card nobody has turned.
struct Brain {
  uint8_t known[kMaxCards] = {};  // the picture + 1, or 0 for not remembered

  void reset() {
    for (uint8_t& k : known) k = 0;
  }

  // Per cent chance of keeping a card seen.
  static constexpr int recall(const kids::Level level) {
    return level == kids::Level::Easy ? 15 : level == kids::Level::Normal ? 50 : 85;
  }

  void see(const Game& game, const int at, const kids::Level level, kids::Rng& rng) {
    if (at < 0 || at >= game.count) return;
    if (rng.below(100) < recall(level)) known[at] = static_cast<uint8_t>(game.face[at] + 1);
  }

  // The next card for the device to turn.
  int choose(const Game& game, kids::Rng& rng) const {
    const int first = game.up[0] == kNone ? -1 : game.up[0];
    if (first >= 0) {
      // The match of the card already up, if it remembers one.
      for (int i = 0; i < game.count; ++i) {
        if (i != first && onTable(game, i) && known[i] == game.face[first] + 1) return i;
      }
    } else {
      // A pair it remembers both halves of.
      for (int i = 0; i < game.count; ++i) {
        if (!onTable(game, i) || known[i] == 0) continue;
        for (int j = i + 1; j < game.count; ++j) {
          if (onTable(game, j) && known[j] == known[i]) return i;
        }
      }
    }
    // Otherwise a card it does not remember, so the turn learns something.
    int unknown[kMaxCards];
    int n = 0;
    for (int i = 0; i < game.count; ++i) {
      if (canFlip(game, i) && known[i] == 0) unknown[n++] = i;
    }
    if (n > 0) return unknown[rng.below(n)];
    int any[kMaxCards];
    n = 0;
    for (int i = 0; i < game.count; ++i) {
      if (canFlip(game, i)) any[n++] = i;
    }
    return n > 0 ? any[rng.below(n)] : -1;
  }
};

}  // namespace memory
