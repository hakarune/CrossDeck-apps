// From CrossRetro's MahjongLink.cpp. GPL-3.0-or-later.
#include "MahjongLink.h"

namespace mj4link {

using mj4::Game;
using mj4::kSeats;

void beginMatch(State& state, const uint32_t seed, const mj4::Level level) {
  state = State{};
  state.handRng = seed ? seed : 1u;
  state.level = static_cast<uint8_t>(level);
}

int pendingSeat(const Game& game) {
  if (game.phase == mj4::Phase::Act && mj4::isHuman(game, game.turn)) return game.turn;
  if (game.phase == mj4::Phase::PlayerClaim) return game.asking;
  return mj4::kNoSeat;
}

bool apply(Game& game, const uint8_t m) {
  const int seat = pendingSeat(game);
  if (seat == mj4::kNoSeat) return false;
  if (game.phase == mj4::Phase::Act) {
    if (m < mahjong::kKinds) return mj4::playerDiscard(game, m, seat);
    if (m >= move::kKong && m < move::kKong + mahjong::kKinds) {
      return mj4::playerKong(game, static_cast<uint8_t>(m - move::kKong), seat);
    }
    if (m == move::kSelfDraw) return mj4::playerSelfDraw(game, seat);
    return false;
  }
  switch (m) {
    case move::kPass:
      return mj4::playerClaim(game, mj4::Claim::Pass);
    case move::kWin:
      return mj4::playerClaim(game, mj4::Claim::Win);
    case move::kPung:
      return mj4::playerClaim(game, mj4::Claim::Pung);
    case move::kClaimKong:
      return mj4::playerClaim(game, mj4::Claim::Kong);
    default:
      if (m >= move::kChow && m < move::kChow + 27) {
        return mj4::playerClaim(game, mj4::Claim::Chow, static_cast<uint8_t>(m - move::kChow));
      }
      return false;
  }
}

namespace {

void runDevices(Game& game) {
  // A hand is at most a few hundred steps; the bound only stops a broken state
  // from spinning forever.
  for (int guard = 0; guard < 2000 && mj4::step(game); ++guard) {
  }
}

}  // namespace

bool replay(const State& state, const int turn, Game& game) {
  game = Game{};
  game.level = state.level == 0 ? mj4::Level::Easy : mj4::Level::Normal;
  game.rng = state.handRng;
  game.dealer = static_cast<uint8_t>((state.dealer + turn) % kSeats);
  game.hands = state.hands;
  game.humans = 0x05;  // seats 0 and 2, on either table
  for (int s = 0; s < kSeats; ++s) game.players[s].score = state.score[(s + turn) % kSeats];
  mj4::startHand(game);
  runDevices(game);
  for (int i = 0; i < state.count && i < kLogBytes; ++i) {
    if (!apply(game, state.log[i])) return false;
    runDevices(game);
  }
  return true;
}

bool append(State& state, const uint8_t m) {
  if (state.count >= kLogBytes) return false;
  state.log[state.count++] = m;
  return true;
}

void nextHand(State& state, const Game& finished, const int turn) {
  State next = state;
  next.handRng = finished.rng;
  next.hands = finished.hands;
  next.dealer = static_cast<uint8_t>((finished.dealer - turn + kSeats) % kSeats);
  for (int s = 0; s < kSeats; ++s) next.score[(s + turn) % kSeats] = finished.players[s].score;
  next.count = 0;
  for (uint8_t& b : next.log) b = 0;
  state = next;
}

bool matchOver(const State& state) { return state.hands >= kMatchHands; }

}  // namespace mj4link
