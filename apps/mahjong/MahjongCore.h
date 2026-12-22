#pragma once

// From CrossRetro's MahjongCore.h. GPL-3.0-or-later.
// MAHJONG's rules, scoring and the three device players, freestanding: no
// Arduino, no renderer, no storage, so host-tests/mahjong can play thousands
// of hands on a laptop.
//
// Casual Hong Kong rules on the 136-tile set (no flowers):
//   - A winning hand is four sets (chow, pung or kong) and a pair.
//   - Any player may claim a discard to win, to pung or to kong it; only the
//     next player may chow it. A win beats a pung or kong, which beats a chow,
//     and between two wins the one nearer in turn order takes it.
//   - Four of a kind in hand may be declared as a kong; a kong draws a
//     replacement tile from the back of the wall.
//   - When the wall runs out the hand is a draw.
//   - Scoring is in faan (see Hand below) and a hand needs none to win. The
//     points are 2 to the faan, capped at 64: on a discard the discarder pays
//     three times that, on a self-draw each other player pays it once.
//   - The prevailing wind is always east. The deal passes to the next player
//     unless the dealer wins.
//
// Seat 0 is the player. Play runs 0, 1, 2, 3: seat 1 sits on the player's
// right, 2 across, 3 on the left, so the player chows seat 3's discards. In a
// nearby match seat 2 is the other person (Game::humans), and each device plays
// the same hand turned so that its own person is seat 0 (see MahjongLink.h).

#include <cstddef>
#include <cstdint>

#include "MahjongKinds.h"

namespace mj4 {

constexpr int kSeats = 4;
constexpr int kWallTiles = 136;
constexpr int kNoSeat = 0xFF;
constexpr int kMaxDiscards = 32;
constexpr int kMaxMelds = 4;

enum class MeldType : uint8_t { Chow, Pung, Kong, ConcealedKong };

struct Meld {
  MeldType type = MeldType::Pung;
  uint8_t kind = 0;  // a chow's lowest tile
};

struct Player {
  uint8_t counts[mahjong::kKinds]{};  // the concealed hand
  Meld melds[kMaxMelds];
  uint8_t meldCount = 0;
  uint8_t discards[kMaxDiscards]{};
  uint8_t discardCount = 0;
  int16_t score = 0;
};

enum class Phase : uint8_t {
  Draw,         // the seat to play draws next
  Act,          // the seat to play holds 3n+2 tiles and must discard (or win, or kong)
  Claims,       // a discard is on the table: the other seats may claim it
  PlayerClaim,  // ...and a person (Game::asking) has a claim to accept or pass
  Over,         // the hand is finished: won, or drawn when the wall ran out
};

enum class Level : uint8_t { Easy = 0, Normal = 1 };

// What a win scored, by name: Hand bits are the faan the hand earned.
enum Hand : uint16_t {
  SelfDrawn = 1u << 0,       // 1
  Concealed = 1u << 1,       // 1: no claimed sets, won on a discard
  AllChows = 1u << 2,        // 1
  AllPungs = 1u << 3,        // 3
  HalfFlush = 1u << 4,       // 3: one suit and honours
  FullFlush = 1u << 5,       // 7: one suit, no honours
  DragonPung = 1u << 6,      // 1 for each dragon pung
  SeatWind = 1u << 7,        // 1
  PrevailingWind = 1u << 8,  // 1: a pung of east winds
  AllHonours = 1u << 9,      // 10
};

struct Result {
  uint8_t winner = kNoSeat;  // kNoSeat when the wall ran out
  uint8_t payer = kNoSeat;   // the discarder, or kNoSeat for a self-draw
  uint8_t tile = mahjong::kNoKind;
  uint8_t faan = 0;
  uint16_t hands = 0;  // Hand bits
  uint8_t dragonPungs = 0;
  int16_t points = 0;
};

struct Game {
  uint8_t wall[kWallTiles]{};
  uint8_t wallPos = 0;  // next tile drawn from the front
  uint8_t wallEnd = 0;  // one past the last tile; kongs replace from here
  Player players[kSeats];
  uint8_t dealer = 0;
  uint8_t turn = 0;
  Phase phase = Phase::Over;
  uint8_t discard = mahjong::kNoKind;  // the tile up for claim
  uint8_t discarder = kNoSeat;
  uint8_t drawn = mahjong::kNoKind;  // the turn player's fresh tile, if any
  Level level = Level::Normal;
  uint16_t hands = 0;  // hands played this match
  bool started = false;
  Result result;
  uint32_t rng = 1;
  // Which seats a person plays, one bit each: seat 0 alone, or seats 0 and 2 in
  // a nearby match. Every other seat is a device player.
  uint8_t humans = 1;
  // The person being asked about the discard on the table, during PlayerClaim.
  uint8_t asking = kNoSeat;
  // Each person's answer to that discard (a Claim, or kUnasked) and the chow
  // they chose. Collected from everyone with a claim before any is settled, so a
  // win across the table still beats a pung beside you.
  uint8_t answer[kSeats] = {0xFF, 0xFF, 0xFF, 0xFF};
  uint8_t answerBase[kSeats] = {};
};

// The seat wind of a seat this hand: 0 east, 1 south, 2 west, 3 north.
inline int seatWind(const Game& game, const int seat) { return (seat - game.dealer + kSeats) % kSeats; }
inline int handSize(const Player& p) {
  int n = 0;
  for (const uint8_t c : p.counts) n += c;
  return n;
}
inline bool isHuman(const Game& game, const int seat) {
  return seat >= 0 && seat < kSeats && ((game.humans >> seat) & 1);
}
inline int wallLeft(const Game& game) { return game.wallEnd > game.wallPos ? game.wallEnd - game.wallPos : 0; }

void newMatch(Game& game, uint32_t seed);
void startHand(Game& game);

// --- hand analysis -----------------------------------------------------------

// Whether concealed `counts` complete a hand alongside `melds` claimed sets.
bool isComplete(const uint8_t* counts, int melds);
// Tiles short of a winning hand (0 = ready to win on the right tile; -1 = won).
int shanten(const uint8_t* counts, int melds);
// Faan and hand names for a complete hand; `winTile` already in counts.
Result score(const Game& game, int seat, uint8_t winTile, bool selfDrawn);

// --- the player's options ------------------------------------------------------

struct Options {
  bool win = false;
  bool pung = false;
  bool kong = false;
  // Up to three chows, by their lowest tile.
  uint8_t chows[3]{};
  uint8_t chowCount = 0;
};
// What `seat` may do with the discard on the table.
Options claimOptions(const Game& game, int seat = 0);
// Whether `seat`, on its own turn, may declare a win or a concealed kong.
bool canSelfDraw(const Game& game, int seat = 0);
int concealedKongs(const Game& game, uint8_t* kinds, int seat = 0);  // fills up to 4

// --- moves -------------------------------------------------------------------

// The device's next step, one at a time so the panel can show each: a draw, a
// discard, a claim. Returns false when it is the player's move or the hand is
// over.
bool step(Game& game);

// A person's moves on their own turn. Each checks it is `seat`'s turn and that
// `seat` is a person's.
bool playerDiscard(Game& game, uint8_t kind, int seat = 0);
bool playerSelfDraw(Game& game, int seat = 0);
bool playerKong(Game& game, uint8_t kind, int seat = 0);

// The discard the device would make from `seat`'s hand: what its players do,
// and what the tests use to play seat 0.
uint8_t suggestDiscard(const Game& game, int seat);

enum class Claim : uint8_t { Pass, Win, Pung, Kong, Chow };
constexpr uint8_t kUnasked = 0xFF;
// The answer of the person being asked (Game::asking); `chowBase` picks the
// chow. Settles the discard once nobody else is left to ask.
bool playerClaim(Game& game, Claim claim, uint8_t chowBase = 0);

// --- save --------------------------------------------------------------------

constexpr size_t kSaveBytes = 640;
void encode(const Game& game, uint8_t* out);
bool decode(const uint8_t* in, Game& game);

}  // namespace mj4
