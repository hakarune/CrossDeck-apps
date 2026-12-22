#pragma once

// From CrossRetro's GoEngine.h. GPL-3.0-or-later.
// The opponent, and who is dead at the end. Freestanding C++17: no renderer, no
// heap, no exceptions.
//
// Both are answered by playing the position out to the end many times. For the
// dead stones the question is who OWNS each point, not who has a stone on it:
// a group captured during a playout leaves its points empty.
//
// CrossRetro plays with michi-c2 here, which needs hundreds of kilobytes. This
// is a one-ply search over the best looking moves with the same playouts: about
// as strong as a careful beginner.

#include <cstdint>

#include "GoCore.h"
#include "GoFlow.h"

namespace goengine {

struct Settings {
  // Playouts a move on nine by nine; the larger boards get fewer, because each
  // one is longer.
  uint16_t playouts;
  // How many of the best looking moves share them.
  uint8_t candidates;
  // Per mille of the moves it does not notice this turn.
  uint16_t blindPerMille;
};

Settings settingsFor(go::Level level);

// A point or go::kPass, always legal in `game`. Passes once the other side has
// passed and what is left cannot change who wins.
int chooseMove(const go::Game& game, go::Level level, uint32_t& seed);

// Exposed for the tests: one random playout from `game`, returning the area
// score difference in half points from Black's point of view.
int playoutOnce(const go::Game& game, uint32_t& seed, bool policy);

// Whether passing right now would win for `colour`, counted on the board exactly
// as it stands with every stone alive.
//
// This is the Leela Zero pass rule, and it is what stops the two behaviours that
// make a Go program look broken to a human. It never passes while passing would
// lose, so it does not hand over a won game; and it passes the moment passing
// wins, so it does not fill every neutral point first. Filling them is not
// stupid -- under area scoring a neutral point is worth one -- but a human reads
// it as the machine not knowing the game is over.
bool passingWins(const go::Game& game, uint8_t colour);

// Exposed for ONE test, and it is the test that makes the second board safe.
//
// The search does not use `go::Game`: it plays on a smaller board with no
// history, no dead marks and no tallies, because the game's own board copies
// the whole board to answer one question, and a search asks that question
// times. Two implementations of one rulebook is exactly the shape that drifts,
// so `host-tests/go` plays hundreds of thousands of random positions through
// BOTH and asserts the boards are identical point for point. This is how it
// reaches the second one.
//
// Applies `point` to the fast board built from `game` and writes the resulting
// position back into `game.point`. Returns what the fast board said about
// legality. Nothing but the test calls it.
bool fastPlayForTest(go::Game& game, int point);

// Which stones are probably dead, as a bit a point in the shape of Game::dead.
//
// The counting screen's opening offer, and nothing more than that: the players
// may flip any group it got wrong, and the machine's opinion is a starting
// point rather than a verdict. It plays the position out two hundred times and
// takes the verdict for the GROUP, because a group lives or dies together and
// marking half a dragon dead draws one live stone beside one ghost.
void estimateDead(const go::Game& game, uint32_t& seed, uint8_t out[go::kMaskBytes]);

// The engine's OPINION about which stones are dead: estimateDead seeded from the
// position itself, so the same board always gets the same answer.
//
// That reproducibility is the whole point. The counting screen offers this as a
// starting position and, against the machine, only accepts a marking that still
// matches it -- so an answer that drifted between two askings would refuse the
// very count it had just offered, and bounce the player back to the board for
// agreeing with it.
void opinionOnDead(const go::Game& game, uint8_t out[go::kMaskBytes]);

}  // namespace goengine
