#pragma once

// Go Fish, Card Corner's way: four of each picture, and any two of a kind are a
// pair, laid down the moment you hold them. So a hand never holds two of
// anything, and is just the set of pictures in it. Ask the other player for a
// picture you hold; if they have it they hand it over and you go again. If not,
// GO FISH: draw from the pond, and go again only if you drew what you asked for.
// Most pairs at the end wins. Freestanding.

#include <cstdint>

#include "kids/KidsArt.h"
#include "kids/KidsCommon.h"

namespace gofish {

constexpr int kRanks = 10;
constexpr int kDeck = kRanks * 4;
constexpr int kDealEach = 7;
constexpr uint8_t kNone = 0xFF;

enum class What : uint8_t { Nothing = 0, Gave, GoFish, Lucky, EmptyPond };

struct Game {
  uint8_t dealt = 0;
  uint8_t turn = 0;
  uint8_t pondNext = 0;
  uint8_t pondSize = 0;
  // The picture each rank shows, chosen afresh every deal.
  uint8_t picture[kRanks] = {};
  uint8_t pond[kDeck] = {};
  uint8_t have[2][kRanks] = {};
  uint8_t claimed[kRanks] = {};
  uint8_t pairs[2] = {};
  // What just happened, so both screens can say it.
  uint8_t lastSeat = kNone;
  uint8_t lastRank = kNone;
  uint8_t lastWhat = 0;
  // The card drawn, shown only to the player who drew it.
  uint8_t lastDrawn = kNone;
};

inline int handSize(const Game& game, const int seat) {
  int n = 0;
  for (int r = 0; r < kRanks; ++r) n += game.have[seat][r];
  return n;
}

inline int pondLeft(const Game& game) { return game.pondSize - game.pondNext; }

inline bool over(const Game& game) { return game.dealt != 0 && game.pairs[0] + game.pairs[1] == kRanks * 2; }

inline int winner(const Game& game) {
  if (game.pairs[0] == game.pairs[1]) return -1;
  return game.pairs[0] > game.pairs[1] ? 0 : 1;
}

// A card into a hand: a pair goes straight down.
inline bool give(Game& game, const int seat, const int rank) {
  if (game.have[seat][rank] != 0) {
    game.have[seat][rank] = 0;
    ++game.claimed[rank];
    ++game.pairs[seat];
    return true;
  }
  game.have[seat][rank] = 1;
  return false;
}

inline int draw(Game& game, const int seat) {
  if (pondLeft(game) <= 0) return -1;
  const int rank = game.pond[game.pondNext++];
  give(game, seat, rank);
  return rank;
}

// Whoever is to move with an empty hand draws one, and with nothing to draw
// the turn passes. Called after every move.
inline void settle(Game& game) {
  for (int guard = 0; guard < 2 && !over(game); ++guard) {
    if (handSize(game, game.turn) > 0) return;
    if (draw(game, game.turn) >= 0) {
      // A drawn card can make a pair with nothing, so a hand of one stays one.
      if (handSize(game, game.turn) > 0) return;
      continue;
    }
    game.turn = static_cast<uint8_t>(1 - game.turn);
  }
}

inline void deal(Game& game, kids::Rng& rng) {
  game = Game{};
  uint8_t pool[64];
  const int pictures = kidsart::cardCount() < 64 ? kidsart::cardCount() : 64;
  for (int i = 0; i < pictures; ++i) pool[i] = static_cast<uint8_t>(i);
  kids::shuffle(pool, pictures, rng);
  for (int r = 0; r < kRanks; ++r) game.picture[r] = pool[r];
  for (int i = 0; i < kDeck; ++i) game.pond[i] = static_cast<uint8_t>(i % kRanks);
  kids::shuffle(game.pond, kDeck, rng);
  game.pondSize = kDeck;
  for (int i = 0; i < kDealEach * 2; ++i) draw(game, i % 2);
  game.dealt = 1;
  settle(game);
}

// Ask the other player for `rank`, which `seat` must hold. False if it may not.
inline bool ask(Game& game, const int rank) {
  const int seat = game.turn;
  if (rank < 0 || rank >= kRanks || game.have[seat][rank] == 0 || over(game)) return false;
  const int other = 1 - seat;
  game.lastSeat = static_cast<uint8_t>(seat);
  game.lastRank = static_cast<uint8_t>(rank);
  game.lastDrawn = kNone;
  if (game.have[other][rank] != 0) {
    game.have[other][rank] = 0;
    give(game, seat, rank);
    game.lastWhat = static_cast<uint8_t>(What::Gave);
  } else {
    const int drawn = draw(game, seat);
    if (drawn < 0) {
      game.lastWhat = static_cast<uint8_t>(What::EmptyPond);
      game.turn = static_cast<uint8_t>(other);
    } else {
      game.lastDrawn = static_cast<uint8_t>(drawn);
      if (drawn == rank) {
        game.lastWhat = static_cast<uint8_t>(What::Lucky);
      } else {
        game.lastWhat = static_cast<uint8_t>(What::GoFish);
        game.turn = static_cast<uint8_t>(other);
      }
    }
  }
  settle(game);
  return true;
}

inline bool plausible(const Game& game) {
  if (game.dealt == 0) return true;
  if (game.turn > 1 || game.pondSize > kDeck || game.pondNext > game.pondSize) return false;
  for (int r = 0; r < kRanks; ++r) {
    if (game.picture[r] >= kidsart::cardCount() || game.claimed[r] > 2) return false;
    if (game.have[0][r] > 1 || game.have[1][r] > 1) return false;
  }
  for (int i = 0; i < kDeck; ++i) {
    if (game.pond[i] >= kRanks) return false;
  }
  return game.lastRank == kNone || game.lastRank < kRanks;
}

// The device's player. It only knows what a player at the table would: what it
// holds, what it has been asked for and what it has asked for. Easy asks at
// random, and half the time forgets what you just said you did not have.
// Normal remembers half of what you ask for (you hold it, or you would
// not have asked) and does not ask twice running for a miss. Hard remembers
// nearly everything you ask for and every miss until you draw again.
struct Brain {
  uint8_t theyHave[kRanks] = {};
  uint8_t missed[kRanks] = {};

  void reset() {
    for (int r = 0; r < kRanks; ++r) theyHave[r] = missed[r] = 0;
  }

  static int recall(const kids::Level level) {
    return level == kids::Level::Easy ? 0 : level == kids::Level::Normal ? 50 : 90;
  }

  // After every ask, by either seat. `me` is the device's seat.
  void watch(const Game& game, const int me, const kids::Level level, kids::Rng& rng) {
    if (game.lastRank == kNone) return;
    const int rank = game.lastRank;
    const What what = static_cast<What>(game.lastWhat);
    if (game.lastSeat == me) {
      theyHave[rank] = 0;
      if (what != What::Gave) {
        missed[rank] = 1;
      }
      return;
    }
    // They asked: they held it. If it was handed over it is a pair now.
    if (what == What::Gave) {
      theyHave[rank] = 0;
    } else if (rng.below(100) < recall(level)) {
      // A miss leaves it in their hand; a lucky draw paired it, and both are
      // said out loud at the table.
      theyHave[rank] = what == What::Lucky ? 0 : 1;
    }
    // They drew, so what they lacked before is no longer known.
    if (what != What::Gave) {
      for (int r = 0; r < kRanks; ++r) missed[r] = 0;
    }
  }

  int choose(const Game& game, const int me, const kids::Level level, kids::Rng& rng) const {
    int held[kRanks];
    int n = 0;
    for (int r = 0; r < kRanks; ++r) {
      if (game.have[me][r] != 0) held[n++] = r;
    }
    if (n == 0) return -1;
    if (level == kids::Level::Easy) {
      // Forgetful: half the time it asks again for something you just said
      // you did not have, which hands the turn straight back.
      int again[kRanks];
      int a = 0;
      for (int i = 0; i < n; ++i) {
        if (missed[held[i]] != 0) again[a++] = held[i];
      }
      if (a > 0 && rng.oneIn(2)) return again[rng.below(a)];
      return held[rng.below(n)];
    }
    for (int i = 0; i < n; ++i) {
      if (theyHave[held[i]] != 0) return held[i];
    }
    int fresh[kRanks];
    int m = 0;
    for (int i = 0; i < n; ++i) {
      const bool skip =
          level == kids::Level::Hard ? missed[held[i]] != 0 : (held[i] == game.lastRank && game.lastSeat == me);
      if (!skip) fresh[m++] = held[i];
    }
    if (m > 0) return fresh[rng.below(m)];
    return held[rng.below(n)];
  }
};

}  // namespace gofish
