// Hex rules, opponent and save codec for CrossDeck: CrossRetro's HexCore,
// HexBrain, HexFlow and HexSave. GPL-3.0-or-later.
#pragma once

#include "HexBrain.h"
#include "HexCore.h"
#include "HexFlow.h"
#include "HexSave.h"

namespace hexapp {

// The search tree the app has room for on every reader.
constexpr uint32_t kPoolNodes = 1024;

// CrossRetro's levels, with HARD at what the runtime can search in a wait a
// player will sit through: it interprets the app, and has no FPU and no clock
// finer than a second to stop the search with.
inline hexbrain::Settings settingsFor(const hex::Level level) {
  hexbrain::Settings s = hexbrain::settingsFor(level);
  if (level == hex::Level::Hard) {
    s.simulations = 1500;
    s.budgetMs = 0;
  }
  return s;
}

}  // namespace hexapp
