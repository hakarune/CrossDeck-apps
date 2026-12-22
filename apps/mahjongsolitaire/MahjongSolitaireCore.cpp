// From CrossRetro's MahjongSolitaireCore.cpp. GPL-3.0-or-later.
#include "MahjongSolitaireCore.h"

#include <cstring>

namespace mjsol {

namespace {

// A layer: where it starts, in half-tile units, and its rows of '#'.
struct Layer {
  uint8_t dx;
  uint8_t dy;
  const char* const* rows;
  int rowCount;
};

struct Design {
  const char* name;
  const Layer* layers;
  int layerCount;
};

// Wider than tall, so the tiles stay big enough to tap on the short side of a
// landscape panel: an 8 by 8 square came out 32px wide there.
constexpr const char* kPyr0[] = {"##########", "##########", "##########", "##########", "##########", "##########"};
constexpr const char* kPyr1[] = {"########", "########", "########", "########"};
constexpr const char* kPyr2[] = {"######", "######"};
constexpr const char* kPyr3[] = {"##"};
constexpr Layer kPyramid[] = {{0, 0, kPyr0, 6}, {2, 2, kPyr1, 4}, {4, 4, kPyr2, 2}, {8, 5, kPyr3, 1}};

constexpr const char* kFort0[] = {"##.##.##", "########", "########", "########", "########", "##.##.##"};
constexpr const char* kFort1[] = {"######", "######", "######", "######"};
constexpr const char* kFort2[] = {"####", "####"};
constexpr const char* kFort3[] = {"##"};
constexpr Layer kFortress[] = {{0, 0, kFort0, 6}, {2, 2, kFort1, 4}, {4, 4, kFort2, 2}, {6, 5, kFort3, 1}};

// Each layer sits half a tile in from the one below, so the wings read as
// stepped rather than stacked.
constexpr const char* kFly0[] = {"###..###", "########", "########", "########", "###..###"};
constexpr const char* kFly1[] = {"##...##", "#######", "#######", "##...##"};
constexpr const char* kFly2[] = {"####", "####"};
constexpr const char* kFly3[] = {"##"};
constexpr Layer kButterfly[] = {{0, 0, kFly0, 5}, {1, 1, kFly1, 4}, {4, 3, kFly2, 2}, {6, 4, kFly3, 1}};

constexpr Design kDesigns[] = {
    {"PYRAMID", kPyramid, 4},
    {"FORTRESS", kFortress, 4},
    {"BUTTERFLY", kButterfly, 4},
};
constexpr int kDesignCount = static_cast<int>(sizeof(kDesigns) / sizeof(kDesigns[0]));

Layout gLayout;
int gBuiltIndex = -1;

void build(const int d) {
  if (gBuiltIndex == d) return;
  {
    Layout& out = gLayout;
    out.name = kDesigns[d].name;
    out.count = 0;
    out.width = 0;
    out.height = 0;
    for (int z = 0; z < kDesigns[d].layerCount; ++z) {
      const Layer& layer = kDesigns[d].layers[z];
      for (int r = 0; r < layer.rowCount; ++r) {
        for (int c = 0; layer.rows[r][c] != '\0'; ++c) {
          if (layer.rows[r][c] != '#' || out.count >= kMaxTiles) continue;
          Spot& s = out.spots[out.count++];
          s.x = static_cast<uint8_t>(layer.dx + c * 2);
          s.y = static_cast<uint8_t>(layer.dy + r * 2);
          s.z = static_cast<uint8_t>(z);
          if (s.x + 2 > out.width) out.width = s.x + 2;
          if (s.y + 2 > out.height) out.height = s.y + 2;
        }
      }
    }
  }
  gBuiltIndex = d;
}

uint32_t next(uint32_t& state) {
  uint32_t x = state ? state : 0x9E3779B9u;
  x ^= x << 13;
  x ^= x >> 17;
  x ^= x << 5;
  state = x;
  return x;
}

void setBit(uint8_t* bits, const int n, const bool on) {
  if (on) {
    bits[n / 8] = static_cast<uint8_t>(bits[n / 8] | (1u << (n % 8)));
  } else {
    bits[n / 8] = static_cast<uint8_t>(bits[n / 8] & ~(1u << (n % 8)));
  }
}
bool bit(const uint8_t* bits, const int n) { return (bits[n / 8] >> (n % 8)) & 1u; }

int absDiff(const int a, const int b) { return a > b ? a - b : b - a; }

// Free against an arbitrary set of standing tiles, so the deal can ask the same
// question of a board that only exists in its head.
bool freeIn(const Layout& layout, const uint8_t* standing, const int n) {
  const Spot& t = layout.spots[n];
  bool left = false;
  bool right = false;
  for (int i = 0; i < layout.count; ++i) {
    if (i == n || !bit(standing, i)) continue;
    const Spot& u = layout.spots[i];
    if (absDiff(u.y, t.y) >= 2) continue;
    if (u.z == t.z + 1 && absDiff(u.x, t.x) < 2) return false;
    if (u.z == t.z) {
      if (u.x + 2 == t.x) left = true;
      if (t.x + 2 == u.x) right = true;
    }
  }
  return !(left && right);
}

// Gives every standing tile a face so that the board can be cleared, drawing
// pairs from `pool` (pool[i] is the face of pair i). Returns false when the
// random removal order trapped itself, so the caller tries another seed.
bool assign(const Layout& layout, const uint8_t* standing, const uint8_t* pool, const int pairs, uint32_t& rng,
            uint8_t* kinds, uint8_t* order) {
  uint8_t left[kMaxTiles / 8];
  std::memcpy(left, standing, sizeof(left));
  int16_t candidates[kMaxTiles];
  for (int p = 0; p < pairs; ++p) {
    int count = 0;
    for (int i = 0; i < layout.count; ++i) {
      if (bit(left, i) && freeIn(layout, left, i)) candidates[count++] = static_cast<int16_t>(i);
    }
    if (count < 2) return false;
    const int a = static_cast<int>(next(rng) % static_cast<uint32_t>(count));
    int b = static_cast<int>(next(rng) % static_cast<uint32_t>(count - 1));
    if (b >= a) ++b;
    kinds[candidates[a]] = pool[p];
    kinds[candidates[b]] = pool[p];
    if (order != nullptr) {
      order[p * 2] = static_cast<uint8_t>(candidates[a]);
      order[p * 2 + 1] = static_cast<uint8_t>(candidates[b]);
    }
    setBit(left, candidates[a], false);
    setBit(left, candidates[b], false);
  }
  return true;
}

void shufflePool(uint8_t* pool, const int pairs, uint32_t& rng) {
  for (int i = pairs - 1; i > 0; --i) {
    const int j = static_cast<int>(next(rng) % static_cast<uint32_t>(i + 1));
    const uint8_t t = pool[i];
    pool[i] = pool[j];
    pool[j] = t;
  }
}

bool solvablyAssign(const Layout& layout, const uint8_t* standing, uint8_t* pool, const int pairs, uint32_t seed,
                    uint8_t* kinds, uint8_t* order) {
  uint32_t rng = seed ? seed : 1u;
  for (int attempt = 0; attempt < 400; ++attempt) {
    shufflePool(pool, pairs, rng);
    if (assign(layout, standing, pool, pairs, rng, kinds, order)) return true;
  }
  return false;
}

}  // namespace

int layoutCount() { return kDesignCount; }

const Layout& layout(const int index) {
  build(index >= 0 && index < kDesignCount ? index : 0);
  return gLayout;
}

const char* layoutName(const int index) { return kDesigns[index >= 0 && index < kDesignCount ? index : 0].name; }

int remaining(const Board& board) {
  const Layout& l = layout(board.layoutIndex);
  int n = 0;
  for (int i = 0; i < l.count; ++i) n += isPresent(board, i);
  return n;
}

bool cleared(const Board& board) { return remaining(board) == 0; }

bool inProgress(const Board& board) { return !cleared(board); }

bool isFree(const Board& board, const int n) {
  const Layout& l = layout(board.layoutIndex);
  if (n < 0 || n >= l.count || !isPresent(board, n)) return false;
  return freeIn(l, board.present, n);
}

void deal(Board& board, const int layoutIndex, const uint32_t seed, uint8_t* order) {
  const uint8_t keepNext = board.nextLayout;
  board = Board{};
  board.nextLayout = keepNext;
  board.layoutIndex = static_cast<uint8_t>(layoutIndex >= 0 && layoutIndex < kDesignCount ? layoutIndex : 0);
  const Layout& l = layout(board.layoutIndex);
  for (int i = 0; i < l.count; ++i) setBit(board.present, i, true);

  // Which faces: a random choice of kinds, four tiles (two pairs) of each,
  // and one more pair when the count needs it. 34 kinds cover 136 tiles.
  uint32_t rng = seed ? seed : 1u;
  uint8_t chosen[mahjong::kKinds];
  for (int k = 0; k < mahjong::kKinds; ++k) chosen[k] = static_cast<uint8_t>(k);
  shufflePool(chosen, mahjong::kKinds, rng);
  uint8_t pool[kMaxTiles / 2];
  const int pairs = l.count / 2;
  for (int p = 0; p < pairs; ++p) pool[p] = chosen[(p / 2) % mahjong::kKinds];

  // A layout this file defines always deals; the loop only gives up if a
  // future layout were impossible, and then the board is dealt unsolved
  // rather than not at all.
  uint32_t trySeed = seed;
  for (int round = 0; round < 8; ++round) {
    if (solvablyAssign(l, board.present, pool, pairs, trySeed, board.kinds, order)) return;
    trySeed = trySeed * 2654435761u + 1u;
  }
  for (int p = 0; p < pairs; ++p) board.kinds[p * 2] = board.kinds[p * 2 + 1] = pool[p];
}

bool findPair(const Board& board, int& a, int& b) {
  const Layout& l = layout(board.layoutIndex);
  int16_t freeTiles[kMaxTiles];
  int count = 0;
  for (int i = 0; i < l.count; ++i) {
    if (isPresent(board, i) && freeIn(l, board.present, i)) freeTiles[count++] = static_cast<int16_t>(i);
  }
  for (int i = 0; i < count; ++i) {
    for (int j = i + 1; j < count; ++j) {
      if (board.kinds[freeTiles[i]] == board.kinds[freeTiles[j]]) {
        a = freeTiles[i];
        b = freeTiles[j];
        return true;
      }
    }
  }
  return false;
}

bool stuck(const Board& board) {
  int a = 0;
  int b = 0;
  return !cleared(board) && !findPair(board, a, b);
}

Tap tap(Board& board, const int n) {
  const Layout& l = layout(board.layoutIndex);
  if (n < 0 || n >= l.count || !isPresent(board, n)) return Tap::Ignored;
  if (!freeIn(l, board.present, n)) return Tap::Blocked;
  if (board.selected == kNone) {
    board.selected = static_cast<int16_t>(n);
    return Tap::Picked;
  }
  if (board.selected == n) {
    board.selected = kNone;
    return Tap::Dropped;
  }
  const int other = board.selected;
  if (other < 0 || other >= l.count || !isPresent(board, other) || board.kinds[other] != board.kinds[n]) {
    board.selected = static_cast<int16_t>(n);
    return Tap::Mismatch;
  }
  setBit(board.present, other, false);
  setBit(board.present, n, false);
  if (board.historyCount + 2 <= kMaxTiles) {
    board.history[board.historyCount++] = static_cast<uint8_t>(other);
    board.history[board.historyCount++] = static_cast<uint8_t>(n);
  }
  board.selected = kNone;
  return Tap::Matched;
}

bool undo(Board& board) {
  if (board.historyCount < 2) return false;
  setBit(board.present, board.history[--board.historyCount], true);
  setBit(board.present, board.history[--board.historyCount], true);
  board.selected = kNone;
  return true;
}

void shuffle(Board& board, const uint32_t seed, uint8_t* order) {
  const Layout& l = layout(board.layoutIndex);
  int counts[mahjong::kKinds] = {};
  for (int i = 0; i < l.count; ++i) {
    if (isPresent(board, i) && board.kinds[i] < mahjong::kKinds) ++counts[board.kinds[i]];
  }
  uint8_t pool[kMaxTiles / 2];
  int pairs = 0;
  for (int k = 0; k < mahjong::kKinds; ++k) {
    for (int c = 0; c + 1 < counts[k]; c += 2) pool[pairs++] = static_cast<uint8_t>(k);
  }
  uint8_t kinds[kMaxTiles];
  std::memcpy(kinds, board.kinds, sizeof(kinds));
  if (solvablyAssign(l, board.present, pool, pairs, seed, kinds, order)) std::memcpy(board.kinds, kinds, sizeof(kinds));
  board.historyCount = 0;
  board.selected = kNone;
  ++board.shuffles;
}

void encode(const Board& board, uint8_t* out) {
  std::memset(out, 0, kSaveBytes);
  out[0] = 'M';
  out[1] = 1;  // format version
  out[2] = board.layoutIndex;
  out[3] = board.historyCount;
  std::memcpy(out + 4, board.kinds, kMaxTiles);
  std::memcpy(out + 4 + kMaxTiles, board.present, kMaxTiles / 8);
  std::memcpy(out + 4 + kMaxTiles + kMaxTiles / 8, board.history, kMaxTiles);
  const size_t tail = 4 + kMaxTiles + kMaxTiles / 8 + kMaxTiles;
  out[tail] = static_cast<uint8_t>(board.shuffles & 0xFF);
  out[tail + 1] = static_cast<uint8_t>(board.shuffles >> 8);
  out[tail + 2] = board.nextLayout;
}

bool decode(const uint8_t* in, Board& board) {
  if (in[0] != 'M' || in[1] != 1 || in[2] >= kDesignCount) return false;
  Board b;
  b.layoutIndex = in[2];
  b.historyCount = in[3];
  std::memcpy(b.kinds, in + 4, kMaxTiles);
  std::memcpy(b.present, in + 4 + kMaxTiles, kMaxTiles / 8);
  std::memcpy(b.history, in + 4 + kMaxTiles + kMaxTiles / 8, kMaxTiles);
  const size_t tail = 4 + kMaxTiles + kMaxTiles / 8 + kMaxTiles;
  b.shuffles = static_cast<uint16_t>(in[tail] | (in[tail + 1] << 8));
  b.nextLayout = in[tail + 2];
  if (b.nextLayout >= kDesignCount) return false;
  const Layout& l = layout(b.layoutIndex);
  if (b.historyCount % 2 != 0 || b.historyCount > l.count) return false;
  for (int i = 0; i < kMaxTiles; ++i) {
    if (i >= l.count && isPresent(b, i)) return false;
    if (i < l.count && b.kinds[i] >= mahjong::kKinds) return false;
  }
  for (int h = 0; h < b.historyCount; ++h) {
    if (b.history[h] >= l.count || isPresent(b, b.history[h])) return false;
    if (h % 2 == 1 && b.kinds[b.history[h]] != b.kinds[b.history[h - 1]]) return false;
  }
  board = b;
  return true;
}

}  // namespace mjsol
