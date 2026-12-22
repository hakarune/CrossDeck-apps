// From CrossRetro's host tests. GPL-3.0-or-later.
// The Intercept's story graph, walked exhaustively. The graph is generated from
// story.json, so these are the checks that the generator and the hand-edited
// JSON cannot quietly break: every state the player can reach has a way on,
// every ending is reachable, and nothing ever points off the end of the table.

#include <cstdio>
#include <cstring>

#include "InterceptCore.h"

using namespace intercept;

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

void testTheTableIsWellFormed() {
  CHECK(kNodeCount == 46);
  for (int n = 0; n < kNodeCount; ++n) {
    const Node& node = kNodes[n];
    CHECK(node.title != nullptr && node.title[0] != '\0');
    CHECK(node.text != nullptr && std::strlen(node.text) > 20);
    CHECK(node.count <= kMaxChoices);
    // An ending has no choices and every other node has at least one.
    CHECK((node.ending == Ending::None) == (node.count > 0));
    for (int c = 0; c < node.count; ++c) {
      CHECK(node.choices[c].label != nullptr && node.choices[c].label[0] != '\0');
      CHECK(node.choices[c].next < kNodeCount);
    }
  }
}

// Breadth-first over (node, flags), the whole of what the story remembers.
void testEveryReachableStateHasAWayOnAndEveryEndingIsReached() {
  static bool seen[256][64];
  std::memset(seen, 0, sizeof(seen));
  uint8_t queueNode[256 * 64];
  uint8_t queueFlags[256 * 64];
  int head = 0;
  int tail = 0;
  queueNode[tail] = 0;
  queueFlags[tail++] = 0;
  seen[0][0] = true;
  bool endingReached[6] = {};
  bool nodeReached[256] = {};
  while (head < tail) {
    State s;
    s.node = queueNode[head];
    s.flags = queueFlags[head++];
    nodeReached[s.node] = true;
    if (ended(s)) {
      endingReached[static_cast<int>(node(s).ending)] = true;
      continue;
    }
    uint8_t visible[kMaxChoices];
    const int count = visibleChoices(s, visible);
    CHECK(count > 0);
    for (int i = 0; i < count; ++i) {
      State next = s;
      CHECK(choose(next, visible[i]));
      CHECK(next.node < kNodeCount);
      CHECK((next.flags & ~kAllFlags) == 0);
      if (!seen[next.node][next.flags]) {
        seen[next.node][next.flags] = true;
        queueNode[tail] = next.node;
        queueFlags[tail++] = next.flags;
      }
    }
  }
  for (int e = 1; e < 6; ++e) CHECK(endingReached[e]);
  // CrossNext's adaptation leaves three scenes with no choice leading to them:
  // ANOTHER VISITOR (11), A WARNING (12) and THE WRONG TARGET (26), reachable
  // only from 12. They ship as CrossNext shipped them. Pinned here so a new
  // orphan from an edit to story.json fails rather than joining them quietly.
  for (int n = 0; n < kNodeCount; ++n) {
    const bool orphan = n == 11 || n == 12 || n == 26;
    CHECK(nodeReached[n] != orphan);
  }
}

void testADisallowedChoiceIsRefused() {
  State s;
  CHECK(!choose(s, 3));
  CHECK(s.node == 0 && s.choices == 0);
  // Find a choice with a requirement and try it without the flag.
  for (int n = 0; n < kNodeCount; ++n) {
    for (int c = 0; c < kNodes[n].count; ++c) {
      if (kNodes[n].choices[c].require == 0) continue;
      State t;
      t.node = static_cast<uint8_t>(n);
      t.flags = 0;
      CHECK(!allowed(t, static_cast<unsigned>(c)));
      CHECK(!choose(t, static_cast<unsigned>(c)));
      CHECK(t.node == n);
    }
  }
}

void testTheCodecRoundTripsAndRefusesDamage() {
  State s;
  s.node = 17;
  s.flags = Lied | Proof;
  s.choices = 300;
  uint8_t bytes[kSaveBytes];
  encode(s, bytes);
  State back;
  CHECK(decode(bytes, back));
  CHECK(back.node == 17 && back.flags == (Lied | Proof) && back.choices == 300);
  for (size_t n = 0; n < kSaveBytes; ++n) {
    uint8_t damaged[kSaveBytes];
    std::memcpy(damaged, bytes, kSaveBytes);
    damaged[n] ^= 0x01;
    CHECK(!decode(damaged, back));
  }
}

}  // namespace

int main() {
  testTheTableIsWellFormed();
  testEveryReachableStateHasAWayOnAndEveryEndingIsReached();
  testADisallowedChoiceIsRefused();
  testTheCodecRoundTripsAndRefusesDamage();
  std::printf("%d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
