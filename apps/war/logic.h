#pragma once

// War, with cards numbered 1 to 10 and that many spots on each, so a child who
// cannot yet read numbers can count them. Both players turn over their top
// card; the bigger number takes both. A tie is a war: each puts one card face
// down and another face up, and the bigger of those takes the lot. Whoever
// holds every card wins. Freestanding.
//
// War has no decisions at all, so the level is the game's length: how many
// cards, and how many turns before whoever has more cards wins anyway. A war
// between two children with a forty-card deck can otherwise go on all evening.
//
// Turns alternate so the game travels over the link like the others: seat 0
// turns a card, then seat 1 turns one and the pair is settled.

#include <cstdint>

#include "kids/KidsArt.h"
#include "kids/KidsCommon.h"

namespace war {

constexpr int kDeck = 40;
constexpr uint8_t kNone = 0xFF;

enum class Result : uint8_t { None = 0, Took, War, OutOfCards };

struct Game {
  uint8_t dealt = 0;
  uint8_t turn = 0;
  uint8_t count[2] = {};
  // Each player's face-down pile, top first. Values 1..10.
  uint8_t pile[2][kDeck] = {};
  // The cards out on the table this battle, in the order played; the last of
  // each side is the one face up.
  uint8_t tableCount[2] = {};
  uint8_t table[2][kDeck / 2] = {};
  uint8_t battles = 0;
  uint8_t battleCap = 0;
  // The last settled battle, for the message: who took it, how many cards.
  uint8_t lastResult = 0;
  uint8_t lastWinner = kNone;
  uint8_t lastTaken = 0;
  // While a war is on, each side lays one face down before the face-up card.
  uint8_t atWar = 0;
  uint8_t shown[2] = {};
};

struct Length {
  int cards;
  int battles;
};

constexpr Length lengthFor(const kids::Level level) {
  return level == kids::Level::Easy ? Length{20, 30} : level == kids::Level::Normal ? Length{30, 60} : Length{40, 100};
}

inline void deal(Game& game, const kids::Level level, kids::Rng& rng) {
  game = Game{};
  const Length length = lengthFor(level);
  uint8_t deck[kDeck];
  for (int i = 0; i < length.cards; ++i) deck[i] = static_cast<uint8_t>(i % 10 + 1);
  kids::shuffle(deck, length.cards, rng);
  for (int i = 0; i < length.cards; ++i) {
    const int seat = i % 2;
    game.pile[seat][game.count[seat]++] = deck[i];
  }
  game.battleCap = static_cast<uint8_t>(length.battles);
  game.dealt = 1;
}

inline uint8_t popTop(Game& game, const int seat) {
  const uint8_t card = game.pile[seat][0];
  for (int i = 0; i + 1 < game.count[seat]; ++i) game.pile[seat][i] = game.pile[seat][i + 1];
  --game.count[seat];
  return card;
}

inline int total(const Game& game, const int seat) { return game.count[seat] + game.tableCount[seat]; }

inline bool over(const Game& game) {
  if (game.dealt == 0) return false;
  if (game.tableCount[0] == 0 && game.tableCount[1] == 0) {
    if (game.count[0] == 0 || game.count[1] == 0) return true;
    if (game.battles >= game.battleCap) return true;
  }
  return game.lastResult == static_cast<uint8_t>(Result::OutOfCards);
}

inline int winner(const Game& game) {
  if (total(game, 0) == total(game, 1)) return -1;
  return total(game, 0) > total(game, 1) ? 0 : 1;
}

inline uint8_t faceUp(const Game& game, const int seat) {
  return game.tableCount[seat] == 0 ? 0 : game.table[seat][game.tableCount[seat] - 1];
}

// The battle is settled: the bigger face-up card takes the table, or it is war.
inline void settle(Game& game) {
  const uint8_t a = faceUp(game, 0);
  const uint8_t b = faceUp(game, 1);
  if (a == b) {
    game.atWar = 1;
    game.lastResult = static_cast<uint8_t>(Result::War);
    game.lastWinner = kNone;
    // Somebody with no card to lay down loses the war, and the game.
    if (game.count[0] < 2 || game.count[1] < 2) {
      const int taker = game.count[0] >= game.count[1] ? 0 : 1;
      for (int seat = 0; seat < 2; ++seat) {
        for (int i = 0; i < game.tableCount[seat]; ++i) game.pile[taker][game.count[taker]++] = game.table[seat][i];
        game.tableCount[seat] = 0;
      }
      game.lastResult = static_cast<uint8_t>(Result::OutOfCards);
      game.lastWinner = static_cast<uint8_t>(taker);
    }
    return;
  }
  const int taker = a > b ? 0 : 1;
  int taken = 0;
  // The winner's own cards go under first, then the loser's: a fixed order, so
  // two devices agree.
  for (int k = 0; k < 2; ++k) {
    const int seat = k == 0 ? taker : 1 - taker;
    for (int i = 0; i < game.tableCount[seat]; ++i) {
      game.pile[taker][game.count[taker]++] = game.table[seat][i];
      ++taken;
    }
  }
  game.shown[0] = a;
  game.shown[1] = b;
  game.tableCount[0] = 0;
  game.tableCount[1] = 0;
  game.atWar = 0;
  ++game.battles;
  game.lastResult = static_cast<uint8_t>(Result::Took);
  game.lastWinner = static_cast<uint8_t>(taker);
  game.lastTaken = static_cast<uint8_t>(taken);
}

// The player to move turns their card (two at a war: one down, one up).
inline bool flip(Game& game) {
  if (over(game)) return false;
  const int seat = game.turn;
  if (game.count[seat] == 0) return false;
  if (seat == 0 && game.tableCount[0] == 0 && game.tableCount[1] == 0) {
    game.shown[0] = 0;
    game.shown[1] = 0;
  }
  if (game.atWar != 0 && game.count[seat] >= 2) game.table[seat][game.tableCount[seat]++] = popTop(game, seat);
  game.table[seat][game.tableCount[seat]++] = popTop(game, seat);
  if (seat == 1) {
    game.turn = 0;
    settle(game);
  } else {
    game.turn = 1;
    game.lastResult = 0;
  }
  return true;
}

inline bool plausible(const Game& game) {
  if (game.dealt == 0) return true;
  if (game.turn > 1 || game.count[0] + game.count[1] + game.tableCount[0] + game.tableCount[1] > kDeck) return false;
  if (game.tableCount[0] > kDeck / 2 || game.tableCount[1] > kDeck / 2) return false;
  for (int seat = 0; seat < 2; ++seat) {
    for (int i = 0; i < game.count[seat]; ++i) {
      if (game.pile[seat][i] < 1 || game.pile[seat][i] > 10) return false;
    }
  }
  return true;
}

}  // namespace war
