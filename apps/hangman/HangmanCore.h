#pragma once

// Hangman, the rules. Freestanding: no renderer, no Activity, no storage.
//
// A word, a set of letters already asked for, and a count of the wrong ones.
// Twelve wrong guesses is a complete figure and the end of the game, so the
// drawing has exactly as many stages as the rules have lives and neither can
// drift from the other: `kMaxWrong` is both numbers.
//
// Letters are stored and compared as UPPERCASE A-Z, and that is the whole
// character set. Everything that reaches this module has been through
// `hangman::parseWordList`, which rejects anything else, so the rules never
// have to decide what a lowercase or accented letter means.

#include <cstdint>

namespace hangman {

// Twelve wrong guesses, which is a complete figure: head, body, two arms, two
// legs, two hands, two feet and two eyes. It was six (no hands, feet or eyes),
// and a six-year-old's game was over before it got going. The drawing reads its
// stage count from here rather than keeping its own, because a stage nobody can
// reach and a last one that ends the game a guess early are both silent.
constexpr int kMaxWrong = 12;

// The longest word the blanks row can hold on a 480px panel. Words longer than
// this are refused by the parser rather than drawn off the edge.
constexpr int kMaxWordLength = 18;
constexpr int kMinWordLength = 3;

constexpr int kAlphabet = 26;

enum class Outcome : uint8_t {
  Running,
  Won,
  Lost,
};

// What a guess did. `Rejected` is its own answer rather than a bool, because the
// screen has to tell "that letter is not in the word" (a life) from "you have
// already asked for that letter" (nothing at all), and a caller that cannot
// tell them apart either spends a life twice or repaints for nothing.
enum class Guess : uint8_t {
  Rejected,
  Hit,
  Miss,
};

struct Game {
  // Uppercase A-Z, null-terminated.
  char word[kMaxWordLength + 1];
  uint8_t length;
  // One bit per letter, bit 0 = A. Every letter ASKED for, hit or miss.
  uint32_t asked;
  uint8_t wrong;
  Outcome outcome;
};

constexpr bool isLetter(const char c) { return c >= 'A' && c <= 'Z'; }

constexpr uint32_t bitFor(const char letter) { return 1u << static_cast<uint32_t>(letter - 'A'); }

inline bool asked(const Game& game, const char letter) {
  if (!isLetter(letter)) return false;
  return (game.asked & bitFor(letter)) != 0;
}

inline bool over(const Game& game) { return game.outcome != Outcome::Running; }

inline int livesLeft(const Game& game) { return kMaxWrong - static_cast<int>(game.wrong); }

// Whether the letter at `index` has been revealed. On a LOST game every letter
// reads as revealed, because the result screen shows the word -- which is the
// one thing the player wants at that moment and the plan asks for by name.
inline bool revealed(const Game& game, const int index) {
  if (index < 0 || index >= static_cast<int>(game.length)) return false;
  if (game.outcome == Outcome::Lost) return true;
  return asked(game, game.word[index]);
}

// Whether every letter of the word has been asked for. The win condition, and
// the only place it is computed.
inline bool allRevealed(const Game& game) {
  for (int i = 0; i < static_cast<int>(game.length); ++i) {
    if (!asked(game, game.word[i])) return false;
  }
  return true;
}

inline bool inWord(const Game& game, const char letter) {
  for (int i = 0; i < static_cast<int>(game.length); ++i) {
    if (game.word[i] == letter) return true;
  }
  return false;
}

// Start a game on `word`, which must already be uppercase A-Z of a length the
// parser allows. Returns false and leaves the game unstarted otherwise, so a
// corrupt card cannot put an unplayable word on the screen.
inline bool start(Game& game, const char* word) {
  game.word[0] = '\0';
  game.length = 0;
  game.asked = 0;
  game.wrong = 0;
  game.outcome = Outcome::Running;
  if (word == nullptr) return false;

  int length = 0;
  while (word[length] != '\0') {
    if (length >= kMaxWordLength) return false;
    if (!isLetter(word[length])) return false;
    ++length;
  }
  if (length < kMinWordLength) return false;

  for (int i = 0; i < length; ++i) game.word[i] = word[i];
  game.word[length] = '\0';
  game.length = static_cast<uint8_t>(length);
  return true;
}

// Ask for a letter.
//
// A letter already asked for changes NOTHING and reports Rejected: a repeated
// guess costing a life is the oldest bug in this game, and it is the one the
// plan names. So is a guess after the game is settled.
inline Guess guess(Game& game, const char letter) {
  if (over(game)) return Guess::Rejected;
  if (!isLetter(letter)) return Guess::Rejected;
  if (asked(game, letter)) return Guess::Rejected;

  game.asked |= bitFor(letter);
  if (inWord(game, letter)) {
    // Settled before returning, so `turn`-shaped state cannot be read between
    // the last hit and the win.
    if (allRevealed(game)) game.outcome = Outcome::Won;
    return Guess::Hit;
  }
  ++game.wrong;
  if (game.wrong >= kMaxWrong) game.outcome = Outcome::Lost;
  return Guess::Miss;
}

// The letters asked for that are NOT in the word, in alphabetical order, written
// into `out` as a null-terminated string. `out` must hold kAlphabet + 1 bytes.
// Returns how many there were, which is always the wrong-guess count.
inline int wrongLetters(const Game& game, char* out) {
  int count = 0;
  for (int i = 0; i < kAlphabet; ++i) {
    const char letter = static_cast<char>('A' + i);
    if (!asked(game, letter) || inWord(game, letter)) continue;
    out[count++] = letter;
  }
  out[count] = '\0';
  return count;
}

// Whether a state could have come from real play. The invariant the tests hold
// the rules to, and what a word arriving from the card is measured against.
inline bool plausible(const Game& game) {
  if (game.length < kMinWordLength || game.length > kMaxWordLength) return false;
  if (game.word[game.length] != '\0') return false;
  for (int i = 0; i < static_cast<int>(game.length); ++i) {
    if (!isLetter(game.word[i])) return false;
  }
  if ((game.asked >> kAlphabet) != 0) return false;
  if (game.wrong > kMaxWrong) return false;

  // The wrong count has to BE the number of wrong letters asked for, not a
  // tally kept beside them: those are two facts that must agree, and the
  // gallows is drawn from one while the keyboard is drawn from the other.
  int misses = 0;
  for (int i = 0; i < kAlphabet; ++i) {
    const char letter = static_cast<char>('A' + i);
    if (asked(game, letter) && !inWord(game, letter)) ++misses;
  }
  if (misses != static_cast<int>(game.wrong)) return false;

  switch (game.outcome) {
    case Outcome::Running:
      // A running game has lives left and letters still hidden.
      if (game.wrong >= kMaxWrong) return false;
      if (allRevealed(game)) return false;
      break;
    case Outcome::Won:
      if (!allRevealed(game)) return false;
      // You cannot win on your last life being spent; the miss that spends it
      // ends the game.
      if (game.wrong >= kMaxWrong) return false;
      break;
    case Outcome::Lost:
      if (game.wrong != kMaxWrong) return false;
      break;
  }
  return true;
}

}  // namespace hangman
