#pragma once

// From CrossRetro's InterceptCore.h. GPL-3.0-or-later.
// The Intercept's story graph and save codec, freestanding: no Arduino, no
// renderer, no storage, so host-tests/intercept can walk every branch.
//
// The Intercept is Copyright (c) 2016 inkle Ltd., MIT; the 46-node adaptation
// played here is CrossNext's (MIT). The nodes themselves are generated into
// InterceptStory.cpp by tools_local/intercept/build_story.py.

#include <cstddef>
#include <cstdint>

namespace intercept {

// What the player has done so far, as bits a choice can require, forbid, set
// or clear. Six of them, so the whole history is one byte.
enum Flag : uint8_t { Component = 1, Cooperative = 2, Lied = 4, BrokenWindow = 8, Proof = 16, Returned = 32 };
constexpr uint8_t kAllFlags = 63;

enum class Ending : uint8_t { None, Free, Suspicion, Captured, Escape, Betrayed };

struct Choice {
  const char* label;
  uint8_t next, require, forbid, set, clear;
};

struct Node {
  const char* title;
  const char* text;
  Choice choices[3];
  uint8_t count;
  Ending ending;
};

extern const Node kNodes[];
extern const uint8_t kNodeCount;

constexpr int kMaxChoices = 3;

struct State {
  uint8_t node = 0;
  uint8_t flags = 0;
  uint16_t choices = 0;
};

inline const Node& node(const State& state) { return kNodes[state.node < kNodeCount ? state.node : 0]; }
inline bool ended(const State& state) { return node(state).ending != Ending::None; }
// Whether the player's history allows a choice. A disallowed choice is not
// shown at all, as in the original, rather than shown and refused.
bool allowed(const State& state, unsigned choice);
// The allowed choices in order, written into `out` as indices; returns how many.
int visibleChoices(const State& state, uint8_t out[kMaxChoices]);
bool choose(State& state, unsigned choice);
// How far into the story a state is, for the menu: the choices made so far.
inline bool started(const State& state) { return state.node != 0 || state.choices != 0; }

const char* endingLabel(Ending ending);

constexpr size_t kSaveBytes = 16;
void encode(const State& state, uint8_t* out);
bool decode(const uint8_t* in, State& state);

}  // namespace intercept
