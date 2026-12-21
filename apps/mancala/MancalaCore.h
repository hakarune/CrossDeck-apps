#pragma once

// FORK CHANGE (CrossRetro): Mancala, the rules. Freestanding: no renderer, no
// Activity, no storage.
//
// The Kalah rules, which are what most people mean by mancala: six pits a side
// with four seeds in each, and a store at each end.
//
//   - A move picks up every seed in one of your pits and sows them one at a
//     time into the pits after it, going round the board the same way each
//     time, into your own store but never the other player's.
//   - The last seed landing in your own store gives you another move.
//   - The last seed landing in an empty pit of yours, when the pit across from
//     it has seeds, takes that seed and all of those across into your store.
//   - When either side's six pits are all empty the game ends, and the seeds
//     still on the other side go to that side's own store. Most seeds wins.
//
// Holes are numbered round the board in sowing order:
//
//   0-5   side 0's pits     6   side 0's store
//   7-12  side 1's pits     13  side 1's store
//
// Side 0 moves first. The pit across from pit i is 12 - i.

#include <cstddef>
#include <cstdint>

namespace mancala {

constexpr int kPits = 6;
constexpr int kStartSeeds = 4;
constexpr int kHoles = 2 * (kPits + 1);
constexpr int kTotalSeeds = 2 * kPits * kStartSeeds;
constexpr uint8_t kNoHole = 0xFF;

enum class Outcome : uint8_t { Running, Side0Wins, Side1Wins, Draw };

// What the last move did, for the status line: a seed in the store means
// another go; a capture took seeds from across.
enum class Event : uint8_t { None, Again, Capture };

enum class Level : uint8_t { Easy = 0, Normal = 1, Hard = 2 };

struct Game {
  uint8_t holes[kHoles] = {};
  uint8_t turn = 0;
  Outcome outcome = Outcome::Running;
  // The hole the last seed of the last move landed in, or kNoHole.
  uint8_t lastHole = kNoHole;
  uint8_t lastMover = 0;
  Event lastEvent = Event::None;
  // Seeds taken by the last move's capture, the capturing seed included.
  uint8_t lastTaken = 0;
  uint16_t moves = 0;
};

// The game and the player's choices, which is everything the save holds.
struct State {
  Game game;
  bool twoPlayers = false;
  // The side the player has in the game being played.
  uint8_t human = 0;
  // The side the player takes in the next new game: 0 goes first.
  uint8_t nextHuman = 0;
  Level level = Level::Normal;
};

constexpr uint8_t other(const uint8_t side) { return side == 0 ? 1 : 0; }
constexpr int storeOf(const uint8_t side) { return side * (kPits + 1) + kPits; }
constexpr int pitOf(const uint8_t side, const int i) { return side * (kPits + 1) + i; }
constexpr bool isStore(const int hole) { return hole == kPits || hole == kHoles - 1; }
constexpr uint8_t sideOf(const int hole) { return hole <= kPits ? 0 : 1; }
constexpr int across(const int pit) { return 2 * kPits - pit; }

inline bool over(const Game& game) { return game.outcome != Outcome::Running; }

inline void start(Game& game) {
  game = Game{};
  for (uint8_t side = 0; side < 2; ++side) {
    for (int i = 0; i < kPits; ++i) game.holes[pitOf(side, i)] = kStartSeeds;
  }
}

inline int seedsOnSide(const Game& game, const uint8_t side) {
  int n = 0;
  for (int i = 0; i < kPits; ++i) n += game.holes[pitOf(side, i)];
  return n;
}

// Whether `pit` is a move for the side to play.
inline bool legal(const Game& game, const int pit) {
  if (over(game) || pit < 0 || pit >= kHoles || isStore(pit)) return false;
  return sideOf(pit) == game.turn && game.holes[pit] > 0;
}

// The pits the side to play may pick, nearest its store first. Returns how many.
inline int legalMoves(const Game& game, uint8_t out[kPits]) {
  int n = 0;
  if (over(game)) return 0;
  for (int i = kPits - 1; i >= 0; --i) {
    const int pit = pitOf(game.turn, i);
    if (game.holes[pit] > 0) out[n++] = static_cast<uint8_t>(pit);
  }
  return n;
}

// Settles the game if either side's pits are empty: what is left on the other
// side goes to that side's store.
inline void settleIfDone(Game& game) {
  if (seedsOnSide(game, 0) != 0 && seedsOnSide(game, 1) != 0) return;
  for (uint8_t side = 0; side < 2; ++side) {
    for (int i = 0; i < kPits; ++i) {
      const int pit = pitOf(side, i);
      game.holes[storeOf(side)] = static_cast<uint8_t>(game.holes[storeOf(side)] + game.holes[pit]);
      game.holes[pit] = 0;
    }
  }
  const int a = game.holes[storeOf(0)];
  const int b = game.holes[storeOf(1)];
  game.outcome = a > b ? Outcome::Side0Wins : (b > a ? Outcome::Side1Wins : Outcome::Draw);
}

// Plays `pit` for the side to move. Returns false, changing nothing, if it is
// not a legal move.
inline bool play(Game& game, const int pit) {
  if (!legal(game, pit)) return false;
  const uint8_t mover = game.turn;
  const int theirStore = storeOf(other(mover));
  int seeds = game.holes[pit];
  game.holes[pit] = 0;
  int hole = pit;
  while (seeds > 0) {
    hole = (hole + 1) % kHoles;
    if (hole == theirStore) continue;
    ++game.holes[hole];
    --seeds;
  }
  game.lastHole = static_cast<uint8_t>(hole);
  game.lastMover = mover;
  game.lastEvent = Event::None;
  game.lastTaken = 0;
  ++game.moves;

  if (hole == storeOf(mover)) {
    game.lastEvent = Event::Again;
  } else {
    if (!isStore(hole) && sideOf(hole) == mover && game.holes[hole] == 1 && game.holes[across(hole)] > 0) {
      const int taken = game.holes[across(hole)] + 1;
      game.holes[storeOf(mover)] = static_cast<uint8_t>(game.holes[storeOf(mover)] + taken);
      game.holes[across(hole)] = 0;
      game.holes[hole] = 0;
      game.lastEvent = Event::Capture;
      game.lastTaken = static_cast<uint8_t>(taken);
    }
    game.turn = other(mover);
  }
  settleIfDone(game);
  return true;
}

inline bool inProgress(const State& state) { return !over(state.game) && state.game.moves > 0; }

// Whether a game could have come from real play: the seeds all accounted for,
// and the outcome agreeing with the board. What a save is measured against.
inline bool plausible(const Game& game) {
  int total = 0;
  for (int h = 0; h < kHoles; ++h) total += game.holes[h];
  if (total != kTotalSeeds || game.turn > 1 || game.lastMover > 1) return false;
  if (game.lastHole != kNoHole && game.lastHole >= kHoles) return false;
  if (static_cast<uint8_t>(game.lastEvent) > static_cast<uint8_t>(Event::Capture)) return false;
  const bool emptySide = seedsOnSide(game, 0) == 0 || seedsOnSide(game, 1) == 0;
  const int a = game.holes[storeOf(0)];
  const int b = game.holes[storeOf(1)];
  switch (game.outcome) {
    case Outcome::Running:
      return !emptySide;
    case Outcome::Side0Wins:
      return emptySide && a > b;
    case Outcome::Side1Wins:
      return emptySide && b > a;
    case Outcome::Draw:
      return emptySide && a == b;
  }
  return false;
}

// --- the save ---------------------------------------------------------------

// Magic and version, the holes, six bytes of the last move, two of the move
// count, and four of the player's choices.
constexpr size_t kSaveBytes = 4 + kHoles + 6 + 2 + 4;
constexpr uint8_t kSaveVersion = 1;

inline void encode(const State& state, uint8_t out[kSaveBytes]) {
  size_t at = 0;
  out[at++] = 'M';
  out[at++] = 'N';
  out[at++] = 'C';
  out[at++] = kSaveVersion;
  const Game& g = state.game;
  for (int h = 0; h < kHoles; ++h) out[at++] = g.holes[h];
  out[at++] = g.turn;
  out[at++] = static_cast<uint8_t>(g.outcome);
  out[at++] = g.lastHole;
  out[at++] = g.lastMover;
  out[at++] = static_cast<uint8_t>(g.lastEvent);
  out[at++] = g.lastTaken;
  out[at++] = static_cast<uint8_t>(g.moves & 0xFF);
  out[at++] = static_cast<uint8_t>(g.moves >> 8);
  out[at++] = state.twoPlayers ? 1 : 0;
  out[at++] = state.human;
  out[at++] = state.nextHuman;
  out[at++] = static_cast<uint8_t>(state.level);
}

// Reads a save. Returns false, leaving `state` untouched, for anything that
// could not have been written by encode() from real play.
inline bool decode(const uint8_t in[kSaveBytes], State& state) {
  if (in[0] != 'M' || in[1] != 'N' || in[2] != 'C' || in[3] != kSaveVersion) return false;
  State s;
  size_t at = 4;
  for (int h = 0; h < kHoles; ++h) s.game.holes[h] = in[at++];
  s.game.turn = in[at++];
  const uint8_t outcome = in[at++];
  s.game.lastHole = in[at++];
  s.game.lastMover = in[at++];
  const uint8_t event = in[at++];
  s.game.lastTaken = in[at++];
  s.game.moves = static_cast<uint16_t>(in[at] | (in[at + 1] << 8));
  at += 2;
  const uint8_t two = in[at++];
  s.human = in[at++];
  s.nextHuman = in[at++];
  const uint8_t level = in[at++];
  if (outcome > static_cast<uint8_t>(Outcome::Draw) || event > static_cast<uint8_t>(Event::Capture)) return false;
  if (two > 1 || s.human > 1 || s.nextHuman > 1 || level > static_cast<uint8_t>(Level::Hard)) return false;
  s.game.outcome = static_cast<Outcome>(outcome);
  s.game.lastEvent = static_cast<Event>(event);
  s.twoPlayers = two != 0;
  s.level = static_cast<Level>(level);
  if (!plausible(s.game)) return false;
  state = s;
  return true;
}

}  // namespace mancala
