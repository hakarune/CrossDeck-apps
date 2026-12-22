#pragma once

// From CrossRetro's MahjongLink.h. GPL-3.0-or-later.
// MAHJONG over the nearby link: two people, two device players.
//
// The link carries one packet of shared state per turn, 192 bytes at most
// (linkplay::kMaxPayloadBytes), and a Mahjong table does not fit in that: the
// wall alone is 136 tiles. So the packet does not carry the table. It carries
// how this hand BEGAN -- the wall's seed, the dealer, the scores -- and every
// decision a person has made since, in order. Each device replays the hand from
// that: the device players are deterministic (their only randomness is in the
// game state), so both devices arrive at the same table.
//
// The two people sit across from each other, seats 0 and 2 of the HOST's table
// (the device that went first). Each device plays the hand turned so that its
// own person is seat 0, which is what every screen assumes; the turn is two
// seats, so the order of play, who chows whom and the claim priorities are all
// the same on both. MahjongCore mixes a seat's wind, not its number, into the
// device players' tie-breaks for exactly this reason.
//
// Whoever has a decision to make holds the link's turn. Freestanding (no radio,
// no screen) so host-tests/mahjong can play whole matches through it.

#include <cstdint>
#include <type_traits>

#include "MahjongCore.h"

namespace mj4link {

// A link match is this many hands; then the higher score wins it.
constexpr int kMatchHands = 8;
constexpr int kLogBytes = 174;

struct State {
  uint32_t handRng = 1;  // the rng the hand's wall is shuffled from
  int16_t score[mj4::kSeats] = {};
  uint16_t hands = 0;  // hands finished this match
  uint8_t dealer = 0;
  uint8_t level = 0;
  uint8_t count = 0;  // decisions in log
  uint8_t version = 1;
  uint8_t log[kLogBytes] = {};
};
static_assert(sizeof(State) == 192, "one link packet");
static_assert(std::is_trivially_copyable<State>::value, "sent as bytes");
static_assert(std::has_unique_object_representations_v<State>, "no padding to disagree about");

// The turn between the host's table and a device's own: 0 on the host, 2 on the
// other device. A seat number on one table is (seat + turn) % 4 on the other.
constexpr int kGuestTurn = 2;

// A fresh match from `seed`.
void beginMatch(State& state, uint32_t seed, mj4::Level level);

// The seat whose decision the hand is waiting for, or kNoSeat when it is over.
int pendingSeat(const mj4::Game& game);

// Builds the hand on this device's table (`turn` as above) and plays it forward
// through every logged decision, stopping at the next decision nobody has made
// yet, or the end of the hand. False if the log does not fit the hand -- a
// packet from a different build -- and the game is then not to be trusted.
bool replay(const State& state, int turn, mj4::Game& game);

// Moves, as logged. Each applies to whichever person the hand is waiting for.
namespace move {
constexpr uint8_t kKong = 40;      // + kind
constexpr uint8_t kSelfDraw = 80;  // a win on your own draw
constexpr uint8_t kPass = 90;
constexpr uint8_t kWin = 91;
constexpr uint8_t kPung = 92;
constexpr uint8_t kClaimKong = 93;
constexpr uint8_t kChow = 100;  // + the chow's lowest tile
// A discard is the tile's kind, 0..33.
}  // namespace move

// Applies `m` to `game` for the person it is waiting for. False if it is not a
// legal move there.
bool apply(mj4::Game& game, uint8_t m);
// Records `m` after the decisions already logged. False when the log is full,
// which a hand cannot reach: two people make well under a hundred decisions in
// one, against room for 174.
bool append(State& state, uint8_t m);

// Starts the next hand from `finished`, a hand over on this device's table.
void nextHand(State& state, const mj4::Game& finished, int turn);
bool matchOver(const State& state);

}  // namespace mj4link
