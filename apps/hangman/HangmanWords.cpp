#include "HangmanWords.h"

namespace hangman {

namespace {

constexpr bool isSpace(const char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }

constexpr char upper(const char c) { return (c >= 'a' && c <= 'z') ? static_cast<char>(c - 'a' + 'A') : c; }

bool sameWord(const char* a, const char* b) {
  int i = 0;
  while (a[i] != '\0' && b[i] != '\0') {
    if (a[i] != b[i]) return false;
    ++i;
  }
  return a[i] == b[i];
}

// xorshift32, the same generator the tic-tac-toe brain uses, for the same
// reason: a seeded replay has to reproduce the same game.
uint32_t nextRandom(uint32_t& state) {
  if (state == 0) state = 0x9E3779B9u;
  state ^= state << 13;
  state ^= state >> 17;
  state ^= state << 5;
  return state;
}

}  // namespace

bool wordFromLine(const char* line, const size_t length, char* out) {
  out[0] = '\0';
  if (line == nullptr) return false;

  size_t begin = 0;
  size_t end = length;
  while (begin < end && isSpace(line[begin])) ++begin;
  while (end > begin && isSpace(line[end - 1])) --end;
  const size_t span = end - begin;
  if (span < static_cast<size_t>(kMinWordLength)) return false;
  if (span > static_cast<size_t>(kMaxWordLength)) return false;

  for (size_t i = 0; i < span; ++i) {
    const char c = upper(line[begin + i]);
    // Any byte that is not a letter after folding rejects the whole line. See
    // the header for why this is a rejection and not a strip.
    if (!isLetter(c)) return false;
    out[i] = c;
  }
  out[span] = '\0';
  return true;
}

int parseWordList(const char* text, const size_t length, WordList& out) {
  if (text == nullptr) return 0;
  const int before = out.count;

  size_t at = 0;
  while (at < length && out.count < kMaxWords) {
    size_t lineEnd = at;
    while (lineEnd < length && text[lineEnd] != '\n') ++lineEnd;

    char word[kMaxWordLength + 1];
    if (wordFromLine(text + at, lineEnd - at, word)) {
      bool duplicate = false;
      for (int i = 0; i < out.count; ++i) {
        if (sameWord(out.words[i], word)) {
          duplicate = true;
          break;
        }
      }
      if (!duplicate) {
        int i = 0;
        while (word[i] != '\0') {
          out.words[out.count][i] = word[i];
          ++i;
        }
        out.words[out.count][i] = '\0';
        ++out.count;
      }
    }
    // Past the newline, or past the end on the last line (a file with no
    // trailing newline still yields its last word).
    at = lineEnd + 1;
  }
  return out.count - before;
}

const char* builtInCategoryName() { return "EVERYDAY"; }

void builtInWords(WordList& out) {
  // Short, dull and family-friendly on purpose: this is the list that keeps the
  // game playable when the card has nothing, not a word pack. Every word is
  // 3..18 letters of A-Z, so it goes through the same gate a card's words do.
  static const char* const kWords[] = {
      "ANCHOR",  "BICYCLE", "BLANKET", "BOTTLE",  "BRIDGE",  "BUTTON",   "CANDLE",  "CARPET", "CASTLE",   "COMPASS",
      "CRAYON",  "DIAMOND", "ENGINE",  "FEATHER", "GARDEN",  "GUITAR",   "HARBOUR", "ISLAND", "JACKET",   "KETTLE",
      "LADDER",  "LANTERN", "MARBLE",  "MEADOW",  "MIRROR",  "ORCHARD",  "PADDLE",  "PEBBLE", "PENCIL",   "PILLOW",
      "PLANET",  "POCKET",  "PUDDLE",  "RIBBON",  "SADDLE",  "SANDWICH", "SHADOW",  "SIGNAL", "SILVER",   "SPIRAL",
      "STATION", "SUMMIT",  "TEAPOT",  "THIMBLE", "THUNDER", "TICKET",   "TRAVEL",  "TUNNEL", "UMBRELLA", "VALLEY",
      "WAGON",   "WALNUT",  "WHISTLE", "WINDOW",  "YOGURT",  "ZEBRA",
  };
  out.count = 0;
  for (const char* word : kWords) {
    if (out.count >= kMaxWords) break;
    char accepted[kMaxWordLength + 1];
    size_t length = 0;
    while (word[length] != '\0') ++length;
    // Through the same gate a card's words go through, so the built-in list
    // cannot hold a word the rules would refuse to start on.
    if (!wordFromLine(word, length, accepted)) continue;
    int i = 0;
    while (accepted[i] != '\0') {
      out.words[out.count][i] = accepted[i];
      ++i;
    }
    out.words[out.count][i] = '\0';
    ++out.count;
  }
}

bool categoryNameFromPath(const char* path, char* out) {
  out[0] = '\0';
  if (path == nullptr) return false;

  size_t length = 0;
  while (path[length] != '\0') ++length;

  // The stem: after the last '/', before the last '.'.
  size_t begin = 0;
  for (size_t i = 0; i < length; ++i) {
    if (path[i] == '/') begin = i + 1;
  }
  size_t end = length;
  for (size_t i = begin; i < length; ++i) {
    if (path[i] == '.') end = i;
  }
  if (end <= begin) return false;  // a dotfile, or ".txt" with no stem

  int count = 0;
  for (size_t i = begin; i < end && count < kMaxCategoryName; ++i) {
    const char c = upper(path[i]);
    if (isLetter(c) || (c >= '0' && c <= '9')) {
      out[count++] = c;
      continue;
    }
    // A separator inside the stem becomes a space, so "sea-creatures.txt"
    // reads as "SEA CREATURES" rather than losing the break. Anything else is
    // dropped, which keeps a byte of UTF-8 out of a header band.
    if ((c == ' ' || c == '-' || c == '_') && count > 0 && out[count - 1] != ' ') out[count++] = ' ';
  }
  // A name is only separators, or ends on one.
  while (count > 0 && out[count - 1] == ' ') --count;
  out[count] = '\0';
  return count > 0;
}

int pickWord(const WordList& list, uint32_t& state, const int avoid) {
  if (list.count <= 0) return -1;
  if (list.count == 1) return 0;

  const uint32_t roll = nextRandom(state);
  if (avoid < 0 || avoid >= list.count) {
    return static_cast<int>(roll % static_cast<uint32_t>(list.count));
  }
  // Draw from the other words only, by indexing the list with `avoid` removed,
  // so the same word never comes up twice running and the distribution over the
  // rest stays flat.
  const int index = static_cast<int>(roll % static_cast<uint32_t>(list.count - 1));
  return index >= avoid ? index + 1 : index;
}

}  // namespace hangman
