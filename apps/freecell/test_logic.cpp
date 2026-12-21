// FREECELL's rules: the Windows deals, moves, undo and the save.

#include <cstdio>
#include <cstring>

#include "FreeCellCore.h"

using namespace freecell;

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

// "JD" style, as the published deal listings write cards; T is ten.
uint8_t card(const char* text) {
  static const char kRanks[] = "A23456789TJQK";
  const int rank = static_cast<int>(std::strchr(kRanks, text[0]) - kRanks);
  cards::Suit suit = cards::Suit::Clubs;
  if (text[1] == 'D') suit = cards::Suit::Diamonds;
  if (text[1] == 'H') suit = cards::Suit::Hearts;
  if (text[1] == 'S') suit = cards::Suit::Spades;
  return cards::makeCard(suit, rank);
}

int cardsOnBoard(const Board& b) {
  int n = 0;
  for (const uint8_t h : b.heights) n += h;
  for (const uint8_t c : b.cells) n += c != cards::kNoCard;
  for (const uint8_t f : b.foundations) n += f;
  return n;
}

bool sameLayout(const Board& a, const Board& b) {
  if (std::memcmp(a.heights, b.heights, sizeof(a.heights)) != 0) return false;
  if (std::memcmp(a.cells, b.cells, sizeof(a.cells)) != 0) return false;
  if (std::memcmp(a.foundations, b.foundations, sizeof(a.foundations)) != 0) return false;
  for (int c = 0; c < kCascades; ++c) {
    if (std::memcmp(a.columns[c], b.columns[c], a.heights[c]) != 0) return false;
  }
  return true;
}

// Deal 1 as Windows lays it out, row by row across the eight cascades.
void testWindowsDealOne() {
  static const char* const kDeal1[] = {"JD", "2D", "9H", "JC", "5D", "7H", "7C", "5H", "KD", "KC", "9S", "5S", "AD",
                                       "QC", "KH", "3H", "2S", "KS", "9D", "QD", "JS", "AS", "AH", "3C", "4C", "5C",
                                       "TS", "QH", "4H", "AC", "4D", "7S", "3S", "TD", "4S", "TH", "8H", "2C", "JH",
                                       "7D", "6D", "8S", "8D", "QS", "6C", "3D", "8C", "TC", "6S", "9C", "2H", "6H"};
  Board b;
  deal(b, 1);
  for (int i = 0; i < 52; ++i) CHECK(b.columns[i % 8][i / 8] == card(kDeal1[i]));
  CHECK(b.heights[0] == 7 && b.heights[3] == 7 && b.heights[4] == 6 && b.heights[7] == 6);
  // Deal 617's first row, another the listings print.
  deal(b, 617);
  static const char* const kRow617[] = {"7D", "AD", "5C", "3S", "5S", "8C", "2D", "AH"};
  for (int i = 0; i < 8; ++i) CHECK(b.columns[i][0] == card(kRow617[i]));
}

void testRules() {
  Board b;
  deal(b, 1);
  // Deal 1's tops: 6S 9C 2H 6H, then 6C 3D 8C TC where the last row stops.
  CHECK(topOf(b, 0) == card("6S"));
  CHECK(topOf(b, 4) == card("6C"));
  CHECK(topOf(b, 7) == card("TC"));
  // 6S on TC or on 6H: not. With the 3D moved to a cell, 2C's... keep it
  // simple: 9C may not go on TC (same colour), and 2H nowhere but a cell.
  CHECK(!canMove(b, 0, 7, 1));
  CHECK(!canMove(b, 0, 3, 1));
  CHECK(!canMove(b, 1, 7, 1));
  // Two cards when only one is a run: refused.
  CHECK(runLength(b, 0) == 1);
  CHECK(!canMove(b, 0, 7, 2));
  // To a cell, and not to a full one.
  CHECK(canMove(b, 0, kFirstCell, 1));
  CHECK(move(b, 0, kFirstCell, 1));
  CHECK(!canMove(b, 1, kFirstCell, 1));
  CHECK(canMove(b, 1, kFirstCell + 1, 1));
  // Nothing comes back off a foundation.
  CHECK(!canMove(b, kFirstFoundation, 0, 1));
  // Carrying: free cells and empty cascades double the run that may move.
  Board e;
  CHECK(maxCarry(e, 0) == (4 + 1) << 7);
  deal(e, 1);
  CHECK(maxCarry(e, 0) == 5);
  e.cells[0] = card("KS");
  CHECK(maxCarry(e, 0) == 4);
}

// A board of a run waiting to be carried: K Q J 10 9 alternating on cascade
// 0, and an empty-ish table, to check the carry limit decides.
void testCarryLimit() {
  Board b;
  b.deal = 5;
  const char* const run[] = {"KS", "QH", "JS", "TH", "9S"};
  for (int i = 0; i < 5; ++i) b.columns[0][b.heights[0]++] = card(run[i]);
  // Fill every other cascade with one card so none is empty, and the rest of
  // the deck onto the foundations is irrelevant to the carry rule.
  const char* const singles[] = {"2C", "3C", "4C", "5C", "6C", "7C", "8C"};
  for (int c = 1; c < 8; ++c) b.columns[c][b.heights[c]++] = card(singles[c - 1]);
  CHECK(runLength(b, 0) == 5);
  // Four free cells: five may move, onto nothing that takes a K though; check
  // the limit itself as cells fill.
  CHECK(maxCarry(b, 1) == 5);
  b.cells[0] = card("AD");
  b.cells[1] = card("2D");
  CHECK(maxCarry(b, 1) == 3);
  // 9S onto a red ten in another cascade takes one card: allowed.
  b.columns[1][b.heights[1]++] = card("TD");
  CHECK(canMove(b, 0, 1, 1));
  CHECK(!canMove(b, 0, 1, 2));  // TH on TD: wrong rank
}

void testSafeAutoPlay() {
  Board b;
  b.deal = 2;
  b.columns[0][b.heights[0]++] = card("AS");
  b.columns[1][b.heights[1]++] = card("3H");
  b.columns[2][b.heights[2]++] = card("2S");
  b.columns[2][b.heights[2]++] = card("KC");
  b.foundations[static_cast<int>(cards::Suit::Hearts)] = 2;  // AH 2H up
  // The ace always goes; the 3H only when both black twos are up.
  CHECK(autoPlay(b) == 1);
  CHECK(b.foundations[static_cast<int>(cards::Suit::Spades)] == 1);
  CHECK(b.heights[1] == 1);
  b.foundations[static_cast<int>(cards::Suit::Clubs)] = 2;
  b.foundations[static_cast<int>(cards::Suit::Spades)] = 2;
  CHECK(autoPlay(b) == 1);
  CHECK(b.heights[1] == 0);
}

// Random legal moves on many deals: no card is lost or made, undo brings the
// board back exactly, and the save round-trips.
void testRandomPlay() {
  uint32_t rng = 12345;
  auto next = [&]() {
    rng ^= rng << 13;
    rng ^= rng >> 17;
    rng ^= rng << 5;
    return rng;
  };
  int movesMade = 0;
  int wins = 0;
  for (uint32_t d = 1; d <= 300; ++d) {
    Board b;
    deal(b, d * 97);
    for (int step = 0; step < 200 && anyMove(b); ++step) {
      // A random legal move, found by trying random ones.
      bool moved = false;
      for (int tries = 0; tries < 400 && !moved; ++tries) {
        const int from = static_cast<int>(next() % kFirstFoundation);
        const int to = static_cast<int>(next() % kPlaces);
        const int count = 1 + static_cast<int>(next() % 4);
        if (!canMove(b, from, to, count)) continue;
        const Board before = b;
        CHECK(move(b, from, to, count));
        CHECK(cardsOnBoard(b) == 52);
        ++movesMade;
        moved = true;
        if (next() % 5 == 0) {
          CHECK(undo(b));
          CHECK(sameLayout(b, before));
          CHECK(b.moves == before.moves);
        }
      }
      if (!moved) break;
    }
    if (won(b)) ++wins;
    uint8_t bytes[kSaveBytes];
    encode(b, bytes);
    Board back;
    CHECK(decode(bytes, back));
    CHECK(sameLayout(back, b));
    CHECK(back.deal == b.deal && back.moves == b.moves && back.historyCount == b.historyCount);
    // Undo still works after a reload, all the way down the kept history.
    while (undo(back)) CHECK(cardsOnBoard(back) == 52);
    bytes[0] = 'X';
    CHECK(!decode(bytes, back));
  }
  std::printf("  %d random moves over 300 deals, %d won by chance\n", movesMade, wins);
  CHECK(movesMade > 3000);
}

void testSaveRefusesADuplicatedCard() {
  Board b;
  deal(b, 4);
  uint8_t bytes[kSaveBytes];
  encode(b, bytes);
  Board back;
  CHECK(decode(bytes, back));
  bytes[8] = bytes[9];  // two of one card, none of another
  CHECK(!decode(bytes, back));
}

void testWinningEnds() {
  Board b;
  b.deal = 3;
  for (int s = 0; s < 4; ++s) b.foundations[s] = 12;
  b.columns[0][b.heights[0]++] = card("KC");
  b.columns[0][b.heights[0]++] = card("KD");
  b.cells[0] = card("KH");
  b.columns[5][b.heights[5]++] = card("KS");
  CHECK(!won(b));
  // Moving KD to its foundation sends the rest up by themselves.
  CHECK(move(b, 0, kFirstFoundation + static_cast<int>(cards::Suit::Diamonds), 1));
  CHECK(won(b));
  CHECK(!inProgress(b));
  CHECK(bestTarget(b, 0, 1) == -1);
}

void testBestTarget() {
  Board b;
  deal(b, 1);
  // 6S has no cascade to go to: a free cell.
  CHECK(bestTarget(b, 0, 1) == kFirstCell);
  // Moving the TC to a cell bares the 7D, which takes the 6S.
  CHECK(move(b, 7, kFirstCell, 1));
  CHECK(topOf(b, 7) == card("7D"));
  CHECK(bestTarget(b, 0, 1) == 7);
  b = Board{};
  b.deal = 9;
  b.columns[0][b.heights[0]++] = card("AC");
  CHECK(bestTarget(b, 0, 1) == kFirstFoundation + static_cast<int>(cards::Suit::Clubs));
}

}  // namespace

int main() {
  testWindowsDealOne();
  testRules();
  testCarryLimit();
  testSafeAutoPlay();
  testWinningEnds();
  testBestTarget();
  testSaveRefusesADuplicatedCard();
  testRandomPlay();
  std::printf("freecell: %d checks, %d failed\n", checks, failures);
  return failures ? 1 : 0;
}
