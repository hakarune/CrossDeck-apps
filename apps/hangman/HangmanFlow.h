#pragma once

// Hangman's navigation and its session record. Freestanding.

#include <cstdint>

#include "HangmanCore.h"

namespace hangman {

enum class Screen : uint8_t {
  // The front door IS the category picker, which is what "picked at start"
  // means: the app opens on the list of categories and a tap starts a game, so
  // playing is two taps from Home like everything else on the shelf. A menu
  // whose only rows were PLAY and HOW TO PLAY would add a tap and tell the
  // player nothing they could not already see.
  Categories,
  HowTo,
  Board,
  Result,
};

// Where Back goes from `screen`.
//
// Exhaustive switch, no default, so a new screen without a decided Back fails
// the build rather than falling through to something plausible.
constexpr Screen back(const Screen screen) {
  switch (screen) {
    case Screen::Categories:
      // The caller leaves the app; returning Categories keeps this total
      // without inventing a state for "gone".
      return Screen::Categories;
    case Screen::HowTo:
      return Screen::Categories;
    case Screen::Board:
      // Abandoning a word returns to the picker, not out of the app: the first
      // Back means stop playing, the second means leave. Four in a Row and
      // Checkers already work this way, and Back meaning two different things
      // depending on depth is how players get lost.
      return Screen::Categories;
    case Screen::Result:
      return Screen::Categories;
  }
  return Screen::Categories;
}

constexpr bool leavesApp(const Screen screen) { return screen == Screen::Categories; }

// The screen a game's own state implies, so the activity never decides it twice.
inline Screen screenFor(const Game& game) { return over(game) ? Screen::Result : Screen::Board; }

// The session's record. Not written to the card: a run of words is a sitting,
// and Checkers and Knucklebones already set the precedent that a game with no
// position worth restoring comes back on its own front door.
struct Record {
  uint16_t won = 0;
  uint16_t lost = 0;
};

constexpr int played(const Record& record) { return record.won + record.lost; }

// Add a settled game. A running game is not a result, so a caller may hand this
// every board it sees without first asking whether it ended.
constexpr void record(Record& out, const Outcome outcome) {
  switch (outcome) {
    case Outcome::Running:
      return;
    case Outcome::Won:
      ++out.won;
      return;
    case Outcome::Lost:
      ++out.lost;
      return;
  }
}

// What the result screen says. Freestanding and returning a literal, so the one
// place the wording is decided is also the place a test can ask about it.
constexpr const char* headline(const Outcome outcome) {
  return outcome == Outcome::Won ? "YOU GOT IT" : "OUT OF LIVES";
}

}  // namespace hangman
