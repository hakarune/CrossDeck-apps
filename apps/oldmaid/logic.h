#pragma once

// Old Maid: two of every picture and one Old Maid. Pairs go down as soon as you
// hold them. On your turn, take one card, unseen, from the other player's hand;
// if it pairs, put the pair down. Whoever is left holding the Old Maid loses.
// Freestanding.
//
// The game has no decisions in it beyond which face-down card to take, so the
// level is its length, not the device's skill: 6, 9 or 12 pairs. The device
// never looks at your cards; it takes one at random, as a person would.

#include <cstdint>

#include "kids/KidsArt.h"
#include "kids/KidsCommon.h"

namespace oldmaid {

constexpr int kMaxPairs = 12;
constexpr int kMaxHand = kMaxPairs + 2;
constexpr uint8_t kMaid = 0xFE;
constexpr uint8_t kNone = 0xFF;

struct Game {
  uint8_t dealt = 0;
  uint8_t turn = 0;
  uint8_t pairsInDeck = 0;
  uint8_t count[2] = {};
  // Ranks 0..pairsInDeck-1, or kMaid.
  uint8_t hand[2][kMaxHand] = {};
  uint8_t picture[kMaxPairs] = {};
  uint8_t pairs[2] = {};
  // The last card taken: by whom, which, and whether it made a pair.
  uint8_t lastSeat = kNone;
  uint8_t lastCard = kNone;
  uint8_t lastPaired = 0;
};

constexpr int pairsFor(const kids::Level level) {
  return level == kids::Level::Easy ? 6 : level == kids::Level::Normal ? 9 : 12;
}

inline int cardsLeft(const Game& game) { return game.count[0] + game.count[1]; }

inline bool over(const Game& game) { return game.dealt != 0 && cardsLeft(game) <= 1; }

inline int holderOfMaid(const Game& game) {
  for (int seat = 0; seat < 2; ++seat) {
    for (int i = 0; i < game.count[seat]; ++i) {
      if (game.hand[seat][i] == kMaid) return seat;
    }
  }
  return -1;
}

inline int winner(const Game& game) {
  const int loser = holderOfMaid(game);
  return loser < 0 ? -1 : 1 - loser;
}

inline void removeAt(Game& game, const int seat, const int at) {
  for (int i = at; i + 1 < game.count[seat]; ++i) game.hand[seat][i] = game.hand[seat][i + 1];
  --game.count[seat];
}

// A card into a hand, pairing it off if its twin is there. True if it paired.
inline bool add(Game& game, const int seat, const uint8_t card) {
  if (card != kMaid) {
    for (int i = 0; i < game.count[seat]; ++i) {
      if (game.hand[seat][i] == card) {
        removeAt(game, seat, i);
        ++game.pairs[seat];
        return true;
      }
    }
  }
  if (game.count[seat] >= kMaxHand) return false;
  game.hand[seat][game.count[seat]++] = card;
  return false;
}

inline void shuffleHand(Game& game, const int seat, kids::Rng& rng) {
  kids::shuffle(game.hand[seat], game.count[seat], rng);
}

inline void deal(Game& game, const kids::Level level, kids::Rng& rng) {
  game = Game{};
  game.pairsInDeck = static_cast<uint8_t>(pairsFor(level));
  uint8_t pool[64];
  const int pictures = kidsart::cardCount() < 64 ? kidsart::cardCount() : 64;
  for (int i = 0; i < pictures; ++i) pool[i] = static_cast<uint8_t>(i);
  kids::shuffle(pool, pictures, rng);
  for (int r = 0; r < game.pairsInDeck; ++r) game.picture[r] = pool[r];
  uint8_t deck[kMaxPairs * 2 + 1];
  int n = 0;
  for (int r = 0; r < game.pairsInDeck; ++r) {
    deck[n++] = static_cast<uint8_t>(r);
    deck[n++] = static_cast<uint8_t>(r);
  }
  deck[n++] = kMaid;
  kids::shuffle(deck, n, rng);
  for (int i = 0; i < n; ++i) add(game, i % 2, deck[i]);
  shuffleHand(game, 0, rng);
  shuffleHand(game, 1, rng);
  game.dealt = 1;
}

// The player to move takes card `at` from the other's hand. The other player
// then shuffles what they hold, as anyone would.
inline bool take(Game& game, const int at, kids::Rng& rng) {
  if (over(game)) return false;
  const int seat = game.turn;
  const int other = 1 - seat;
  if (at < 0 || at >= game.count[other]) return false;
  const uint8_t card = game.hand[other][at];
  removeAt(game, other, at);
  game.lastSeat = static_cast<uint8_t>(seat);
  game.lastCard = card;
  game.lastPaired = add(game, seat, card) ? 1 : 0;
  shuffleHand(game, other, rng);
  // Your turn passes, unless you are now out of cards: then there is nothing
  // for the other player to take, and you take again from them.
  game.turn = static_cast<uint8_t>(other);
  if (!over(game) && game.count[seat] == 0) game.turn = static_cast<uint8_t>(seat);
  return true;
}

inline bool plausible(const Game& game) {
  if (game.dealt == 0) return true;
  if (game.turn > 1 || game.pairsInDeck > kMaxPairs || game.count[0] > kMaxHand || game.count[1] > kMaxHand) {
    return false;
  }
  for (int seat = 0; seat < 2; ++seat) {
    for (int i = 0; i < game.count[seat]; ++i) {
      if (game.hand[seat][i] != kMaid && game.hand[seat][i] >= game.pairsInDeck) return false;
    }
  }
  for (int r = 0; r < game.pairsInDeck; ++r) {
    if (game.picture[r] >= kidsart::cardCount()) return false;
  }
  return true;
}

}  // namespace oldmaid
