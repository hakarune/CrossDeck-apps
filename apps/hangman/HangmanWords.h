#pragma once

// Where Hangman's words come from, and the one place a line of a file becomes a
// word. Freestanding: no storage, no renderer, so the parsing is host-testable
// and the card-reading stays in the Activity.
//
// A category is one file in `/Games/hangman/`, one word per line. The parse
// FAILS OPEN in the same sense the shelf's hidden-items file does: anything it
// cannot use is dropped quietly and the rest of the file still plays. A card
// written by hand is the normal case here, so a file with a blank line, a
// trailing CR, a lowercase word and an accented one in it has to yield the four
// words it can rather than nothing at all.

#include <cstddef>
#include <cstdint>

#include "HangmanCore.h"

namespace hangman {

// Per category. A bound rather than a growing allocation, because this is read
// on a device with one framebuffer and the list is only ever drawn from.
constexpr int kMaxWords = 96;
// The longest category name a header band can hold, which is also the longest a
// filename stem is allowed to be.
constexpr int kMaxCategoryName = 20;
constexpr int kMaxCategories = 12;

struct WordList {
  char words[kMaxWords][kMaxWordLength + 1];
  int count = 0;
};

struct Category {
  char name[kMaxCategoryName + 1];
  // The file this came from, so the Activity can re-read it without rebuilding
  // the name. Empty for the built-in list.
  char path[64];
  // How many words the file yielded when it was scanned. Kept rather than the
  // words themselves: twelve parsed lists would be about 21KB held for a picker
  // that only draws counts, and the file is re-read at play time anyway because
  // the card can change under us.
  int words = 0;
  bool builtIn = false;
};

// What a single line yields, uppercased, or false when the line is not a word
// this game can use.
//
// The rules, each of which the plan names or a hand-written card produces:
//   * leading and trailing whitespace, a trailing CR from a CRLF file, and
//     blank lines are not words;
//   * `a-z` is folded to `A-Z`, because a card written in lowercase is the
//     normal case and refusing it would look like the file was ignored;
//   * ANY other byte rejects the whole line. That covers UTF-8 (every byte of a
//     multi-byte sequence is >= 0x80), digits, hyphens and apostrophes. It is a
//     rejection rather than a strip: stripping turns "CAFÉ" into "CAF", which is
//     a different word presented as if it were the one in the file, and the
//     player would be guessing a word that is not on the card.
//   * a word shorter than kMinWordLength or longer than kMaxWordLength is
//     rejected, the long one because the blanks row cannot draw it.
bool wordFromLine(const char* line, size_t length, char* out);

// Parse a whole file. Appends to `out` up to kMaxWords and returns how many
// words it ADDED, so a caller can tell an empty file from a full list.
//
// Duplicates are dropped: a hand-kept card acquires them, and the same word
// twice in a row of play reads as the game being broken.
int parseWordList(const char* text, size_t length, WordList& out);

// The built-in list, for an empty or missing `/Games/hangman/`. Deliberately
// short and deliberately dull: it exists so the game is never unplayable, not
// to be a word pack. Family-friendly, which the plan asks for by name.
void builtInWords(WordList& out);
const char* builtInCategoryName();

// A category name from a filename. `GAMES/hangman/Animals.txt` becomes
// "ANIMALS": the stem, uppercased, truncated to kMaxCategoryName. Returns false
// when there is no usable stem, which is what keeps a dotfile or a bare ".txt"
// off the picker.
bool categoryNameFromPath(const char* path, char* out);

// The word to play, given a list and a die. Pure in its arguments and advancing
// `state` exactly once, for the reason TicTacToeBrain gives: a game that cannot
// be replayed from a seed cannot be photographed twice.
//
// `avoid` is the index last played, or -1. It is skipped when the list has more
// than one word, so the same word never comes up twice running -- which on a
// short hand-written card is otherwise common enough to look like a bug.
int pickWord(const WordList& list, uint32_t& state, int avoid);

}  // namespace hangman
