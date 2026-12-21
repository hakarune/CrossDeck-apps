// Hangman's rules, its word-file parsing and its navigation.
//
// The parsing half carries the weight here, because it is the half fed by a
// file a person wrote by hand on a card. Every case PLAN.md names is below --
// CRLF, blank lines, mixed case, UTF-8 -- plus the ones a real card produces
// anyway: no trailing newline, duplicates, a word too long to draw, a file of
// nothing but junk, and an empty file.

#include <cstdio>
#include <cstring>
#include <string>

#include "HangmanCore.h"
#include "HangmanFlow.h"
#include "HangmanWords.h"

using namespace hangman;

namespace {

int checks = 0;
int failures = 0;

#define CHECK(cond)                                               \
  do {                                                            \
    ++checks;                                                     \
    if (!(cond)) {                                                \
      ++failures;                                                 \
      std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); \
    }                                                             \
  } while (0)

// Parse a C string as a file, which is what every case below is.
int parse(const char* text, WordList& out) { return parseWordList(text, std::strlen(text), out); }

bool holds(const WordList& list, const char* word) {
  for (int i = 0; i < list.count; ++i) {
    if (std::string(list.words[i]) == word) return true;
  }
  return false;
}

// The one place a literal belongs in this suite.
//
// Every other test reads kMaxWrong symbolically, which is right -- and it means
// none of them can see the constant CHANGE: a mutation to 5 moves the code and
// the expectations together and the whole suite stays green. Twelve is not an
// internal choice, though. It is the figure's stage count (PLAN.md asked for 6;
// it went to 12 on 2026-12-17 with hands, feet and eyes, because six ended a
// young player's game too soon), and the drawing takes its stage count from
// this constant, so the two cannot drift. So it is pinned here, once.
void testTwelveLivesIsTheNumberTheGallowsHasStagesFor() {
  CHECK(kMaxWrong == 12);
  // And the bounds the blanks row and the parser share, for the same reason:
  // a silent change to either drops words from every card.
  CHECK(kMinWordLength == 3);
  CHECK(kMaxWordLength == 18);
  CHECK(kAlphabet == 26);
}

void testAFreshGameHidesEverythingAndHasEveryLife() {
  Game game{};
  CHECK(start(game, "PENCIL"));
  CHECK(std::string(game.word) == "PENCIL");
  CHECK(game.length == 6);
  CHECK(game.asked == 0);
  CHECK(game.wrong == 0);
  CHECK(!over(game));
  CHECK(game.outcome == Outcome::Running);
  CHECK(livesLeft(game) == kMaxWrong);
  CHECK(plausible(game));
  for (int i = 0; i < game.length; ++i) CHECK(!revealed(game, i));
  // Out of range is not revealed, because the blanks row loops to the width it
  // was told and a stray index must not read off the word.
  CHECK(!revealed(game, -1));
  CHECK(!revealed(game, game.length));
  CHECK(!allRevealed(game));
}

void testStartRefusesAWordTheRulesCannotPlay() {
  Game game{};
  CHECK(!start(game, nullptr));
  CHECK(game.length == 0);
  CHECK(!start(game, ""));
  CHECK(!start(game, "AT"));                     // shorter than kMinWordLength
  CHECK(!start(game, "pencil"));                 // lowercase never reaches the rules
  CHECK(!start(game, "TWO WORDS"));              // a space is not a letter
  CHECK(!start(game, "CAF\xC3\x89"));            // UTF-8
  CHECK(!start(game, "ABCDEFGHIJKLMNOPQRSTU"));  // longer than the blanks row holds
  // And a refusal leaves the game unstarted rather than half-built, so a
  // corrupt card cannot put an unplayable word on the screen.
  CHECK(game.length == 0);
  CHECK(game.word[0] == '\0');
  CHECK(start(game, "CAT"));  // exactly kMinWordLength is fine
  CHECK(start(game, "ABCDEFGHIJKLMNOPQR"));
  CHECK(game.length == kMaxWordLength);
}

void testAHitRevealsEveryCopyOfTheLetter() {
  Game game{};
  CHECK(start(game, "BANANA"));
  CHECK(guess(game, 'A') == Guess::Hit);
  // Three A's, all revealed by one guess. A game that revealed only the first
  // would still look like it was working.
  CHECK(revealed(game, 1));
  CHECK(revealed(game, 3));
  CHECK(revealed(game, 5));
  CHECK(!revealed(game, 0));
  CHECK(!revealed(game, 2));
  CHECK(game.wrong == 0);
  CHECK(plausible(game));
}

void testARepeatedGuessCostsNothingAndChangesNothing() {
  Game game{};
  CHECK(start(game, "PENCIL"));
  CHECK(guess(game, 'Z') == Guess::Miss);
  CHECK(game.wrong == 1);
  const Game afterMiss = game;
  // The oldest bug in this game, and the one PLAN.md names: asking twice must
  // not spend a second life.
  CHECK(guess(game, 'Z') == Guess::Rejected);
  CHECK(game.wrong == 1);
  CHECK(std::memcmp(&game, &afterMiss, sizeof(Game)) == 0);

  CHECK(guess(game, 'P') == Guess::Hit);
  const Game afterHit = game;
  CHECK(guess(game, 'P') == Guess::Rejected);
  CHECK(std::memcmp(&game, &afterHit, sizeof(Game)) == 0);

  // A non-letter is rejected without touching anything either.
  CHECK(guess(game, 'a') == Guess::Rejected);
  CHECK(guess(game, '1') == Guess::Rejected);
  CHECK(guess(game, ' ') == Guess::Rejected);
  CHECK(std::memcmp(&game, &afterHit, sizeof(Game)) == 0);
}

void testTwelveWrongGuessesEndsItAndShowsTheWord() {
  Game game{};
  CHECK(start(game, "PENCIL"));
  const char* misses = "ZQWRTYUOABDF";  // none of them in PENCIL
  for (int i = 0; i < kMaxWrong; ++i) {
    CHECK(!over(game));
    CHECK(livesLeft(game) == kMaxWrong - i);
    CHECK(guess(game, misses[i]) == Guess::Miss);
  }
  CHECK(over(game));
  CHECK(game.outcome == Outcome::Lost);
  CHECK(game.wrong == kMaxWrong);
  CHECK(livesLeft(game) == 0);
  CHECK(plausible(game));
  // The word is shown on a loss, which is what the player wants at that moment
  // and what PLAN.md asks for by name.
  for (int i = 0; i < game.length; ++i) CHECK(revealed(game, i));
  // And another guess does nothing at all.
  CHECK(guess(game, 'P') == Guess::Rejected);
  CHECK(game.wrong == kMaxWrong);
}

void testTheLastLetterWins() {
  Game game{};
  CHECK(start(game, "CAT"));
  CHECK(guess(game, 'C') == Guess::Hit);
  CHECK(guess(game, 'A') == Guess::Hit);
  CHECK(!over(game));
  CHECK(guess(game, 'T') == Guess::Hit);
  CHECK(over(game));
  CHECK(game.outcome == Outcome::Won);
  CHECK(allRevealed(game));
  CHECK(game.wrong == 0);
  CHECK(plausible(game));
}

// A win on the last life is a WIN. Both terminal conditions are in play on that
// guess and only one of them is true, which is the kind of ordering that gets
// written the wrong way round.
void testAWinOnTheLastLifeIsAWin() {
  Game game{};
  CHECK(start(game, "CAT"));
  const char* misses = "ZQWRTYUOBDFG";
  for (int i = 0; i < kMaxWrong - 1; ++i) {
    // 'T' is in CAT, so walk the misses that are not.
    const char letter = misses[i] == 'T' ? 'X' : misses[i];
    CHECK(guess(game, letter) == Guess::Miss);
  }
  CHECK(game.wrong == kMaxWrong - 1);
  CHECK(!over(game));
  CHECK(guess(game, 'C') == Guess::Hit);
  CHECK(guess(game, 'A') == Guess::Hit);
  CHECK(guess(game, 'T') == Guess::Hit);
  CHECK(game.outcome == Outcome::Won);
  CHECK(game.wrong == kMaxWrong - 1);
  CHECK(plausible(game));
}

void testTheWrongLettersAreTheMissesInOrder() {
  Game game{};
  CHECK(start(game, "PENCIL"));
  char out[kAlphabet + 1];
  CHECK(wrongLetters(game, out) == 0);
  CHECK(std::string(out).empty());

  CHECK(guess(game, 'Z') == Guess::Miss);
  CHECK(guess(game, 'P') == Guess::Hit);
  CHECK(guess(game, 'B') == Guess::Miss);
  CHECK(wrongLetters(game, out) == 2);
  // Alphabetical, and hits are not in it: the row is "letters that cost you a
  // life", so a hit appearing there would read as a life spent.
  CHECK(std::string(out) == "BZ");
  CHECK(wrongLetters(game, out) == static_cast<int>(game.wrong));
}

void testPlausibleRejectsWhatPlayCannotProduce() {
  Game good{};
  CHECK(start(good, "PENCIL"));
  CHECK(guess(good, 'Z') == Guess::Miss);
  CHECK(plausible(good));

  {  // A wrong count that disagrees with the letters asked for.
    Game bad = good;
    bad.wrong = 3;
    CHECK(!plausible(bad));
  }
  {  // More wrong than there are lives.
    Game bad = good;
    bad.wrong = kMaxWrong + 1;
    CHECK(!plausible(bad));
  }
  {  // A word with a byte that is not a letter.
    Game bad = good;
    bad.word[2] = '!';
    CHECK(!plausible(bad));
  }
  {  // A length that does not match the terminator.
    Game bad = good;
    bad.length = 3;
    CHECK(!plausible(bad));
  }
  {  // Bits set above the alphabet.
    Game bad = good;
    bad.asked |= 1u << 26;
    CHECK(!plausible(bad));
  }
  {  // Running with no lives left: the wedge the outcome check exists for.
    Game bad{};
    CHECK(start(bad, "PENCIL"));
    const char* misses = "ZQWRTYUOABDF";
    for (int i = 0; i < kMaxWrong; ++i) guess(bad, misses[i]);
    bad.outcome = Outcome::Running;
    CHECK(!plausible(bad));
  }
  {  // Running with the whole word revealed.
    Game bad{};
    CHECK(start(bad, "CAT"));
    guess(bad, 'C');
    guess(bad, 'A');
    guess(bad, 'T');
    bad.outcome = Outcome::Running;
    CHECK(!plausible(bad));
  }
  {  // Won without the word being revealed.
    Game bad = good;
    bad.outcome = Outcome::Won;
    CHECK(!plausible(bad));
  }
  {  // Lost without the lives being spent.
    Game bad = good;
    bad.outcome = Outcome::Lost;
    CHECK(!plausible(bad));
  }
}

// Every state random play reaches holds the invariant, and every game ends.
void testEveryRandomGameEndsAndStaysPlausible() {
  uint32_t state = 777u;
  WordList list;
  builtInWords(list);
  CHECK(list.count > 0);
  int won = 0;
  int lost = 0;
  for (int i = 0; i < 2000; ++i) {
    Game game{};
    const int which = pickWord(list, state, -1);
    CHECK(which >= 0);
    CHECK(start(game, list.words[which]));
    // Two guessers, alternating, because one of them can only ever reach one
    // terminal state. A blind alphabet walk loses almost every hangman game --
    // most words hold five or six distinct letters out of twenty-six -- so a
    // soak built on it alone would never once exercise the win path and would
    // still look thorough.
    const bool knowsTheWord = (i % 2) == 0;
    int guesses = 0;
    while (!over(game)) {
      char letter = '\0';
      if (knowsTheWord) {
        // Ask for the word's own letters, skipping any already in: always a
        // win, which is the path the blind walk cannot reach. Walking the word
        // by index alone is not enough -- a repeated letter (BOTTLE's second T)
        // comes round before the distinct ones are all asked.
        for (int c = 0; c < game.length; ++c) {
          if (!asked(game, game.word[c])) {
            letter = game.word[c];
            break;
          }
        }
        // No letter left to ask for means the word is fully revealed, so the
        // win must already have landed.
        if (letter == '\0') {
          CHECK(over(game));
          CHECK(game.outcome == Outcome::Won);
          break;
        }
      } else {
        letter = static_cast<char>('A' + ((i + guesses * 7) % kAlphabet));
      }
      const Guess result = guess(game, letter);
      if (result != Guess::Rejected) CHECK(plausible(game));
      ++guesses;
      CHECK(guesses < 200);  // the walk must terminate
    }
    CHECK(plausible(game));
    if (game.outcome == Outcome::Won) ++won;
    if (game.outcome == Outcome::Lost) ++lost;
  }
  CHECK(won + lost == 2000);
  // Both outcomes have to actually occur, or the soak is only testing one half.
  CHECK(won > 0);
  CHECK(lost > 0);
}

// --- the word file ---------------------------------------------------------

void testAPlainFileYieldsItsWords() {
  WordList list;
  CHECK(parse("PENCIL\nCANDLE\nMARBLE\n", list) == 3);
  CHECK(list.count == 3);
  CHECK(std::string(list.words[0]) == "PENCIL");
  CHECK(std::string(list.words[2]) == "MARBLE");
}

// The case PLAN.md names first, and the one a card written on Windows produces.
void testCrlfLineEndingsDoNotBecomePartOfTheWord() {
  WordList list;
  CHECK(parse("PENCIL\r\nCANDLE\r\n", list) == 2);
  CHECK(std::string(list.words[0]) == "PENCIL");
  CHECK(std::string(list.words[1]) == "CANDLE");
  // A lone CR would otherwise be a sixth "letter" that no key can guess, so the
  // word would be unwinnable with nothing on screen saying why.
  for (int i = 0; i < list.count; ++i) {
    CHECK(std::strchr(list.words[i], '\r') == nullptr);
    Game game{};
    CHECK(start(game, list.words[i]));
  }
}

void testBlankLinesAndWhitespaceAreNotWords() {
  WordList list;
  CHECK(parse("\n\nPENCIL\n   \n\t\n  CANDLE  \n\r\n", list) == 2);
  CHECK(std::string(list.words[0]) == "PENCIL");
  // Leading and trailing spaces are trimmed rather than rejecting the line: a
  // hand-written card acquires them and the word is plainly there.
  CHECK(std::string(list.words[1]) == "CANDLE");
}

void testMixedCaseIsFoldedUp() {
  WordList list;
  CHECK(parse("pencil\nCandle\nMaRbLe\n", list) == 3);
  CHECK(std::string(list.words[0]) == "PENCIL");
  CHECK(std::string(list.words[1]) == "CANDLE");
  CHECK(std::string(list.words[2]) == "MARBLE");
  // And they can all be played, which is the point of folding rather than
  // refusing: a lowercase card would otherwise look like it was ignored.
  for (int i = 0; i < list.count; ++i) {
    Game game{};
    CHECK(start(game, list.words[i]));
  }
}

// PLAN.md allows "skipped or rejected cleanly". This rejects the whole line, and
// the test says why that is the right half of the choice.
void testNonAsciiLinesAreRejectedWholeRatherThanStripped() {
  WordList list;
  // The second literal is split so the hex escape cannot swallow the 'C' after
  // it ("\x9CC" is one out-of-range escape, not U+00DC followed by a letter).
  CHECK(parse("PENCIL\nCAF\xC3\x89\nR\xC3\x9C"
              "CKEN\nCANDLE\n",
              list) == 2);
  CHECK(list.count == 2);
  CHECK(holds(list, "PENCIL"));
  CHECK(holds(list, "CANDLE"));
  // Not "CAF". Stripping would present a different word as though it were the
  // one on the card, and the player would be guessing something that is not
  // there.
  CHECK(!holds(list, "CAF"));
  CHECK(!holds(list, "RCKEN"));
  // Digits, hyphens and apostrophes go the same way: no key on the board can
  // guess them.
  WordList other;
  CHECK(parse("AB3DEF\nTWO WORDS\nIT'S\nWELL-MET\nPENCIL\n", other) == 1);
  CHECK(std::string(other.words[0]) == "PENCIL");
}

void testWordsTheBoardCannotPlayAreRefused() {
  WordList list;
  // Too short, too long, then one that fits.
  CHECK(parse("AT\nA\nABCDEFGHIJKLMNOPQRSTUVWXYZ\nPENCIL\n", list) == 1);
  CHECK(std::string(list.words[0]) == "PENCIL");
  // Exactly the bounds are accepted, because an off-by-one here silently drops
  // every three-letter word or every longest one.
  WordList edges;
  CHECK(parse("CAT\nABCDEFGHIJKLMNOPQR\n", edges) == 2);
  CHECK(static_cast<int>(std::strlen(edges.words[0])) == kMinWordLength);
  CHECK(static_cast<int>(std::strlen(edges.words[1])) == kMaxWordLength);
  // One letter longer is refused, which is the blanks row's limit.
  WordList over;
  CHECK(parse("ABCDEFGHIJKLMNOPQRS\n", over) == 0);
}

void testTheLastLineCountsWithoutATrailingNewline() {
  WordList list;
  CHECK(parse("PENCIL\nCANDLE", list) == 2);
  CHECK(std::string(list.words[1]) == "CANDLE");
}

void testDuplicatesAreDroppedHoweverTheyAreSpelled() {
  WordList list;
  CHECK(parse("PENCIL\npencil\nPENCIL\r\nCANDLE\n", list) == 2);
  CHECK(list.count == 2);
  CHECK(holds(list, "PENCIL"));
  CHECK(holds(list, "CANDLE"));
}

void testAFileOfNothingUsableYieldsNothingAndDoesNotCrash() {
  WordList list;
  CHECK(parse("", list) == 0);
  CHECK(parse("\n\n\n", list) == 0);
  CHECK(parse("\xC3\xA9\xC3\xA9\xC3\xA9\n123\n!!\n", list) == 0);
  CHECK(list.count == 0);
  // The whole point of the fallback: an unusable file is an empty list, and the
  // caller then plays the built-in one rather than a word of nothing.
  uint32_t state = 1u;
  CHECK(pickWord(list, state, -1) == -1);
}

void testTheListIsBoundedAndTheBoundIsNotAnError() {
  WordList list;
  std::string text;
  // More words than the list can hold, each distinct.
  for (int i = 0; i < kMaxWords + 40; ++i) {
    text += "WORD";
    text += static_cast<char>('A' + (i / 26) % 26);
    text += static_cast<char>('A' + i % 26);
    text += "\n";
  }
  const int added = parse(text.c_str(), list);
  CHECK(added == kMaxWords);
  CHECK(list.count == kMaxWords);
  // Still a playable list rather than a refusal.
  for (int i = 0; i < list.count; ++i) {
    Game game{};
    CHECK(start(game, list.words[i]));
  }
}

void testParseAppendsSoTwoFilesCanShareAList() {
  WordList list;
  CHECK(parse("PENCIL\n", list) == 1);
  CHECK(parse("CANDLE\n", list) == 1);
  CHECK(list.count == 2);
  // And the duplicate rule spans the appends.
  CHECK(parse("PENCIL\nMARBLE\n", list) == 1);
  CHECK(list.count == 3);
}

void testTheBuiltInListIsPlayableAndFamilyFriendly() {
  WordList list;
  builtInWords(list);
  CHECK(list.count > 20);
  CHECK(list.count <= kMaxWords);
  CHECK(std::string(builtInCategoryName()).size() > 0);
  for (int i = 0; i < list.count; ++i) {
    Game game{};
    // Every built-in word goes through the rules' own gate, so the list that
    // exists to keep the game playable cannot hold a word that is not.
    CHECK(start(game, list.words[i]));
    const int length = static_cast<int>(std::strlen(list.words[i]));
    CHECK(length >= kMinWordLength && length <= kMaxWordLength);
    for (int c = 0; c < length; ++c) CHECK(isLetter(list.words[i][c]));
  }
  // No duplicates, which a hand-kept list acquires.
  for (int i = 0; i < list.count; ++i) {
    for (int j = i + 1; j < list.count; ++j) {
      CHECK(std::string(list.words[i]) != std::string(list.words[j]));
    }
  }
}

void testACategoryNameComesFromTheFilenameStem() {
  char name[kMaxCategoryName + 1];
  CHECK(categoryNameFromPath("/Games/hangman/Animals.txt", name));
  CHECK(std::string(name) == "ANIMALS");
  CHECK(categoryNameFromPath("animals.txt", name));
  CHECK(std::string(name) == "ANIMALS");
  // Separators inside the stem become spaces, so a break is not lost.
  CHECK(categoryNameFromPath("/Games/hangman/sea-creatures.txt", name));
  CHECK(std::string(name) == "SEA CREATURES");
  CHECK(categoryNameFromPath("/Games/hangman/my_words.txt", name));
  CHECK(std::string(name) == "MY WORDS");
  // Runs of separators collapse rather than printing a gap in a header band.
  CHECK(categoryNameFromPath("/Games/hangman/a--b.txt", name));
  CHECK(std::string(name) == "A B");
  // Non-ASCII in a filename is dropped, because a Jersey header cut cannot draw
  // it at all (docs/building-apps.md on the cuts).
  CHECK(categoryNameFromPath("/Games/hangman/caf\xC3\xA9.txt", name));
  CHECK(std::string(name) == "CAF");
  // No usable stem.
  CHECK(!categoryNameFromPath("/Games/hangman/.txt", name));
  CHECK(!categoryNameFromPath(".txt", name));
  CHECK(!categoryNameFromPath(nullptr, name));
  CHECK(!categoryNameFromPath("/Games/hangman/---.txt", name));
  // A long stem is truncated to what a band can hold, not refused.
  CHECK(categoryNameFromPath("/Games/hangman/averyverylongcategoryname.txt", name));
  CHECK(static_cast<int>(std::strlen(name)) == kMaxCategoryName);
}

void testPickingIsReplayableAndNeverRepeatsTheLastWord() {
  WordList list;
  CHECK(parse("PENCIL\nCANDLE\nMARBLE\nRIBBON\n", list) == 4);

  // Same seed, same sequence: what lets a screenshot recipe replay a game.
  const auto run = [&list](uint32_t seed, int* out, const int n) {
    int avoid = -1;
    for (int i = 0; i < n; ++i) {
      out[i] = pickWord(list, seed, avoid);
      avoid = out[i];
    }
  };
  int a[12];
  int b[12];
  run(42u, a, 12);
  run(42u, b, 12);
  for (int i = 0; i < 12; ++i) CHECK(a[i] == b[i]);

  // Never the same word twice running, which on a four-word card is otherwise
  // common enough to look like a bug.
  for (int i = 1; i < 12; ++i) CHECK(a[i] != a[i - 1]);
  for (int i = 0; i < 12; ++i) CHECK(a[i] >= 0 && a[i] < list.count);

  // Every word is reachable: a draw that excluded one would make part of the
  // card dead and nothing would say so.
  bool seen[4] = {};
  uint32_t state = 7u;
  int avoid = -1;
  for (int i = 0; i < 400; ++i) {
    const int which = pickWord(list, state, avoid);
    seen[which] = true;
    avoid = which;
  }
  for (const bool s : seen) CHECK(s);

  // A one-word list is allowed to repeat, because there is nothing else to play,
  // and it must not loop forever looking for an alternative.
  WordList one;
  CHECK(parse("PENCIL\n", one) == 1);
  CHECK(pickWord(one, state, 0) == 0);
  CHECK(pickWord(one, state, -1) == 0);
  // And an avoid index that is out of range is ignored rather than trusted.
  CHECK(pickWord(list, state, 99) >= 0);
}

// --- navigation ------------------------------------------------------------

void testBackIsTotalAndAlwaysReachesTheFrontDoor() {
  const Screen all[] = {Screen::Categories, Screen::HowTo, Screen::Board, Screen::Result};
  for (const Screen screen : all) {
    Screen at = screen;
    for (int step = 0; step < 8; ++step) at = back(at);
    CHECK(at == Screen::Categories);
  }
  CHECK(back(Screen::Board) == Screen::Categories);
  CHECK(back(Screen::Result) == Screen::Categories);
  CHECK(back(Screen::HowTo) == Screen::Categories);
  int leaves = 0;
  for (const Screen screen : all) {
    if (leavesApp(screen)) ++leaves;
  }
  CHECK(leaves == 1);
  CHECK(leavesApp(Screen::Categories));
  CHECK(!leavesApp(Screen::Board));
}

void testTheScreenIsDerivedFromTheGame() {
  Game game{};
  CHECK(start(game, "CAT"));
  CHECK(screenFor(game) == Screen::Board);
  guess(game, 'C');
  guess(game, 'A');
  CHECK(screenFor(game) == Screen::Board);
  guess(game, 'T');
  CHECK(screenFor(game) == Screen::Result);
}

void testTheRecordCountsSettledGamesOnly() {
  Record rec;
  CHECK(played(rec) == 0);
  record(rec, Outcome::Running);
  CHECK(played(rec) == 0);
  record(rec, Outcome::Won);
  record(rec, Outcome::Won);
  record(rec, Outcome::Lost);
  CHECK(rec.won == 2);
  CHECK(rec.lost == 1);
  CHECK(played(rec) == 3);
  CHECK(std::string(headline(Outcome::Won)) == "YOU GOT IT");
  CHECK(std::string(headline(Outcome::Lost)) == "OUT OF LIVES");
  CHECK(std::string(headline(Outcome::Won)) != std::string(headline(Outcome::Lost)));
}

}  // namespace

int main() {
  testTwelveLivesIsTheNumberTheGallowsHasStagesFor();
  testAFreshGameHidesEverythingAndHasEveryLife();
  testStartRefusesAWordTheRulesCannotPlay();
  testAHitRevealsEveryCopyOfTheLetter();
  testARepeatedGuessCostsNothingAndChangesNothing();
  testTwelveWrongGuessesEndsItAndShowsTheWord();
  testTheLastLetterWins();
  testAWinOnTheLastLifeIsAWin();
  testTheWrongLettersAreTheMissesInOrder();
  testPlausibleRejectsWhatPlayCannotProduce();
  testEveryRandomGameEndsAndStaysPlausible();

  testAPlainFileYieldsItsWords();
  testCrlfLineEndingsDoNotBecomePartOfTheWord();
  testBlankLinesAndWhitespaceAreNotWords();
  testMixedCaseIsFoldedUp();
  testNonAsciiLinesAreRejectedWholeRatherThanStripped();
  testWordsTheBoardCannotPlayAreRefused();
  testTheLastLineCountsWithoutATrailingNewline();
  testDuplicatesAreDroppedHoweverTheyAreSpelled();
  testAFileOfNothingUsableYieldsNothingAndDoesNotCrash();
  testTheListIsBoundedAndTheBoundIsNotAnError();
  testParseAppendsSoTwoFilesCanShareAList();
  testTheBuiltInListIsPlayableAndFamilyFriendly();
  testACategoryNameComesFromTheFilenameStem();
  testPickingIsReplayableAndNeverRepeatsTheLastWord();

  testBackIsTotalAndAlwaysReachesTheFrontDoor();
  testTheScreenIsDerivedFromTheGame();
  testTheRecordCountsSettledGamesOnly();

  if (failures != 0) {
    std::printf("hangman: %d failures\n", failures);
    return 1;
  }
  std::printf("hangman logic: ok\n");
  return 0;
}
