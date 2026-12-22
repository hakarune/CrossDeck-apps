// From CrossRetro's host tests. GPL-3.0-or-later.
// MAHJONG SOLITAIRE's rules: the layouts, the always-solvable deal, what a tap
// does, undo, shuffle and the save codec. Deals are checked by playing them:
// a search clears every board it is given, which is the promise the deal makes.

#include <cstdio>
#include <cstring>

#include "MahjongSolitaireCore.h"

using namespace mjsol;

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

int kindCount(const Board& b, const int kind) {
  const Layout& l = layout(b.layoutIndex);
  int n = 0;
  for (int i = 0; i < l.count; ++i) n += isPresent(b, i) && b.kinds[i] == kind;
  return n;
}

// Plays a recorded clearing line through tap(), the same door the player uses:
// each pair must be free and matching at its turn, and the board must end
// empty. This is the deal's promise checked move by move, not searched for.
bool replays(Board b, const uint8_t* order, const int pairs) {
  for (int p = 0; p < pairs; ++p) {
    b.selected = kNone;
    if (tap(b, order[p * 2]) != Tap::Picked) return false;
    if (tap(b, order[p * 2 + 1]) != Tap::Matched) return false;
  }
  return cleared(b);
}

void testLayoutsAreEvenAndFitTheSave() {
  CHECK(layoutCount() >= 3);
  for (int i = 0; i < layoutCount(); ++i) {
    const Layout& l = layout(i);
    CHECK(l.count > 40);
    CHECK(l.count % 2 == 0);
    CHECK(l.count <= kMaxTiles);
    CHECK(l.name != nullptr && l.name[0] != '\0');
    // No two tiles stand in the same place.
    for (int a = 0; a < l.count; ++a) {
      for (int b = a + 1; b < l.count; ++b) {
        const Spot& p = l.spots[a];
        const Spot& q = l.spots[b];
        const bool overlap =
            p.z == q.z && (p.x > q.x ? p.x - q.x : q.x - p.x) < 2 && (p.y > q.y ? p.y - q.y : q.y - p.y) < 2;
        CHECK(!overlap);
      }
    }
  }
}

void testEveryDealIsPairedAndSolvable() {
  for (int li = 0; li < layoutCount(); ++li) {
    for (uint32_t seed = 1; seed <= 300; ++seed) {
      Board b;
      uint8_t order[kMaxTiles];
      deal(b, li, seed * 7919u, order);
      CHECK(remaining(b) == layout(li).count);
      for (int k = 0; k < mahjong::kKinds; ++k) CHECK(kindCount(b, k) % 2 == 0 && kindCount(b, k) <= 4);
      int a = 0;
      int c = 0;
      CHECK(findPair(b, a, c));
      const bool solved = replays(b, order, layout(li).count / 2);
      CHECK(solved);
      if (!solved) std::printf("  layout %d seed %u did not clear\n", li, static_cast<unsigned>(seed));
    }
  }
  // The same seed deals the same board.
  Board x;
  Board y;
  deal(x, 0, 42);
  deal(y, 0, 42);
  CHECK(std::memcmp(x.kinds, y.kinds, sizeof(x.kinds)) == 0);
}

void testATapPicksMatchesAndRefuses() {
  Board b;
  deal(b, 0, 5);
  // A buried tile cannot be picked.
  int buried = kNone;
  for (int i = 0; i < layout(0).count; ++i) {
    if (!isFree(b, i)) {
      buried = i;
      break;
    }
  }
  CHECK(buried != kNone);
  CHECK(tap(b, buried) == Tap::Blocked);
  CHECK(b.selected == kNone);
  CHECK(tap(b, -1) == Tap::Ignored);
  CHECK(tap(b, 999) == Tap::Ignored);

  int a = 0;
  int c = 0;
  CHECK(findPair(b, a, c));
  CHECK(tap(b, a) == Tap::Picked);
  CHECK(tap(b, a) == Tap::Dropped);
  CHECK(tap(b, a) == Tap::Picked);
  // A free tile of another face moves the selection rather than matching.
  int other = kNone;
  for (int i = 0; i < layout(0).count; ++i) {
    if (isFree(b, i) && b.kinds[i] != b.kinds[a]) {
      other = i;
      break;
    }
  }
  if (other != kNone) {
    CHECK(tap(b, other) == Tap::Mismatch);
    CHECK(b.selected == other);
    tap(b, a);
  }
  const int before = remaining(b);
  CHECK(tap(b, c) == Tap::Matched);
  CHECK(remaining(b) == before - 2);
  CHECK(!isPresent(b, a) && !isPresent(b, c));
  CHECK(b.selected == kNone);
  CHECK(tap(b, a) == Tap::Ignored);

  CHECK(undo(b));
  CHECK(remaining(b) == before);
  CHECK(isPresent(b, a) && isPresent(b, c));
  CHECK(!undo(b));
}

void testShuffleKeepsTheTilesAndLeavesAMove() {
  for (uint32_t seed = 1; seed <= 20; ++seed) {
    Board b;
    deal(b, static_cast<int>(seed % layoutCount()), seed);
    // Play a few pairs, then shuffle what is left.
    for (int n = 0; n < 6; ++n) {
      int a = 0;
      int c = 0;
      if (!findPair(b, a, c)) break;
      tap(b, a);
      tap(b, c);
    }
    int counts[mahjong::kKinds];
    for (int k = 0; k < mahjong::kKinds; ++k) counts[k] = kindCount(b, k);
    const int left = remaining(b);
    uint8_t order[kMaxTiles];
    shuffle(b, seed * 31u, order);
    CHECK(remaining(b) == left);
    for (int k = 0; k < mahjong::kKinds; ++k) CHECK(kindCount(b, k) == counts[k]);
    CHECK(b.historyCount == 0);
    CHECK(b.shuffles == 1);
    CHECK(replays(b, order, left / 2));
  }
}

void testTheSaveRoundTripsAndRefusesGarbage() {
  Board b;
  b.nextLayout = 1;
  deal(b, 2, 77);
  CHECK(b.nextLayout == 1);
  CHECK(inProgress(b));
  int a = 0;
  int c = 0;
  findPair(b, a, c);
  tap(b, a);
  tap(b, c);
  uint8_t bytes[kSaveBytes];
  encode(b, bytes);
  Board back;
  CHECK(decode(bytes, back));
  CHECK(back.layoutIndex == b.layoutIndex);
  CHECK(back.historyCount == 2);
  CHECK(std::memcmp(back.kinds, b.kinds, sizeof(b.kinds)) == 0);
  CHECK(std::memcmp(back.present, b.present, sizeof(b.present)) == 0);
  CHECK(remaining(back) == remaining(b));
  CHECK(back.nextLayout == 1);
  CHECK(!inProgress(Board{}));

  uint8_t bad[kSaveBytes];
  std::memcpy(bad, bytes, sizeof(bad));
  bad[0] = 'X';
  CHECK(!decode(bad, back));
  std::memcpy(bad, bytes, sizeof(bad));
  bad[2] = 200;
  CHECK(!decode(bad, back));
  std::memcpy(bad, bytes, sizeof(bad));
  bad[3] = 3;
  CHECK(!decode(bad, back));
  std::memcpy(bad, bytes, sizeof(bad));
  bad[4] = 99;  // a face that does not exist, on a standing tile
  CHECK(!decode(bad, back));
}

void testTileKinds() {
  CHECK(mahjong::suitOf(0) == mahjong::Suit::Dots && mahjong::rankOf(0) == 1);
  CHECK(mahjong::suitOf(17) == mahjong::Suit::Bamboo && mahjong::rankOf(17) == 9);
  CHECK(mahjong::suitOf(22) == mahjong::Suit::Characters && mahjong::rankOf(22) == 5);
  CHECK(mahjong::suitOf(27) == mahjong::Suit::Wind && mahjong::rankOf(30) == 4);
  CHECK(mahjong::suitOf(33) == mahjong::Suit::Dragon && mahjong::rankOf(33) == 3);
  CHECK(mahjong::isTerminal(0) && mahjong::isTerminal(8) && !mahjong::isTerminal(4) && !mahjong::isTerminal(30));
  CHECK(mahjong::isHonour(27) && !mahjong::isHonour(26));
}

}  // namespace

int main() {
  testTileKinds();
  testLayoutsAreEvenAndFitTheSave();
  testEveryDealIsPairedAndSolvable();
  testATapPicksMatchesAndRefuses();
  testShuffleKeepsTheTilesAndLeavesAMove();
  testTheSaveRoundTripsAndRefusesGarbage();
  std::printf("mahjong solitaire: %d checks, %d failed\n", checks, failures);
  return failures ? 1 : 0;
}
