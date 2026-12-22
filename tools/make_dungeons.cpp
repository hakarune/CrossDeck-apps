// Makes Dungeon Grid's levels: one 6x6 tutorial and 64 8x8 dungeons, each with
// exactly one solution, easiest first. GPL-3.0-or-later.
//
//   g++ -std=c++17 -O2 tools/make_dungeons.cpp -o make_dungeons
//   ./make_dungeons > apps/dungeongrid/DungeonPuzzles.h
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <random>
#include <string>
#include <vector>

namespace {

using Mask = uint64_t;
std::mt19937 rng(20261222);

int roll(const int n) { return static_cast<int>(rng() % static_cast<unsigned>(n)); }
Mask at(const int r, const int c) { return Mask{1} << (r * 8 + c); }
constexpr int kDr[4] = {1, -1, 0, 0};
constexpr int kDc[4] = {0, 0, 1, -1};

struct Level {
  int size = 8;
  Mask floor = 0, monsters = 0, chests = 0;
  int rows[8] = {}, cols[8] = {};
  long effort = 0;
  int rooms = 0;
  bool open(const Mask f, const int r, const int c) const {
    return r >= 0 && c >= 0 && r < size && c < size && (f & at(r, c));
  }
  int degree(const Mask f, const int r, const int c) const {
    int n = 0;
    for (int d = 0; d < 4; ++d) n += open(f, r + kDr[d], c + kDc[d]);
    return n;
  }
};

bool connected(const Level& l, const Mask f) {
  if (f == 0) return false;
  Mask seen = f & (~f + 1);
  for (;;) {
    Mask next = seen;
    for (int r = 0; r < l.size; ++r) {
      for (int c = 0; c < l.size; ++c) {
        if (!(f & at(r, c)) || (seen & at(r, c))) continue;
        if (l.degree(seen, r, c) > 0) next |= at(r, c);
      }
    }
    if (next == seen) return seen == f;
    seen = next;
  }
}

// Rules 3 and 4 on a finished board.
bool roomsHold(const Level& l, const Mask f) {
  Mask claimed = 0;
  for (int r = 0; r < l.size; ++r) {
    for (int c = 0; c < l.size; ++c) {
      if (!(l.chests & at(r, c))) continue;
      bool placed = false;
      for (int tr = r - 2; tr <= r && !placed; ++tr) {
        for (int tc = c - 2; tc <= c && !placed; ++tc) {
          if (tr < 0 || tc < 0 || tr + 2 >= l.size || tc + 2 >= l.size) continue;
          Mask room = 0;
          for (int i = 0; i < 9; ++i) room |= at(tr + i / 3, tc + i % 3);
          if ((room & f) != room || (room & l.monsters) || (room & claimed)) continue;
          if (__builtin_popcountll(room & l.chests) != 1) continue;
          int doors = 0;
          for (int i = 0; i < 9; ++i) {
            for (int d = 0; d < 4; ++d) {
              const int nr = tr + i / 3 + kDr[d], nc = tc + i % 3 + kDc[d];
              if (l.open(f, nr, nc) && !(room & at(nr, nc))) ++doors;
            }
          }
          if (doors != 1) continue;
          claimed |= room;
          placed = true;
        }
      }
      if (!placed) return false;
    }
  }
  for (int r = 0; r + 1 < l.size; ++r) {
    for (int c = 0; c + 1 < l.size; ++c) {
      const Mask block = at(r, c) | at(r, c + 1) | at(r + 1, c) | at(r + 1, c + 1);
      if ((block & f) == block && (block & claimed) != block) return false;
    }
  }
  return true;
}

// Counts solutions up to two, row by row.
struct Solver {
  const Level& l;
  int found = 0;
  long nodes = 0;
  int left[8];
  explicit Solver(const Level& level) : l(level) {
    for (int c = 0; c < 8; ++c) left[c] = l.cols[c];
  }
  bool rowSettled(const Mask f, const int r) const {
    for (int c = 0; c < l.size; ++c) {
      if (!(f & at(r, c))) continue;
      const int n = l.degree(f, r, c);
      if (n == 0 || (n == 1) != ((l.monsters & at(r, c)) != 0)) return false;
    }
    return true;
  }
  void place(const int r, const Mask f) {
    ++nodes;
    if (r == l.size) {
      if (rowSettled(f, r - 1) && connected(l, f) && roomsHold(l, f)) ++found;
      return;
    }
    const int things = static_cast<int>(((l.monsters | l.chests) >> (r * 8)) & 0xFF);
    for (int walls = 0; walls < (1 << l.size) && found < 2; ++walls) {
      if (__builtin_popcount(static_cast<unsigned>(walls)) != l.rows[r] || (walls & things)) continue;
      bool ok = true;
      for (int c = 0; c < l.size && ok; ++c) {
        const int rest = left[c] - ((walls >> c) & 1);
        ok = rest >= 0 && rest <= l.size - 1 - r;
      }
      if (!ok) continue;
      const Mask now = f | (static_cast<Mask>(~walls & ((1 << l.size) - 1)) << (r * 8));
      if (r > 0) {
        for (int c = 0; c + 1 < l.size && ok; ++c) {
          const Mask block = at(r - 1, c) | at(r - 1, c + 1) | at(r, c) | at(r, c + 1);
          if ((now & block) != block) continue;
          // Only a room can be this wide, and a room has a chest nearby.
          bool near = false;
          for (int cr = r - 2; cr <= r + 1; ++cr) {
            for (int cc = c - 1; cc <= c + 2; ++cc) {
              near |= cr >= 0 && cc >= 0 && cr < l.size && cc < l.size && (l.chests & at(cr, cc));
            }
          }
          ok = near;
        }
        if (ok) ok = rowSettled(now, r - 1);
      }
      if (!ok) continue;
      for (int c = 0; c < l.size; ++c) left[c] -= (walls >> c) & 1;
      place(r + 1, now);
      for (int c = 0; c < l.size; ++c) left[c] += (walls >> c) & 1;
    }
  }
};

// Rooms first, then corridors grown square by square.
bool build(Level& l, const int rooms) {
  l.rooms = rooms;
  std::vector<Mask> room;
  Mask roomed = 0;
  for (int k = 0; k < rooms; ++k) {
    const int tr = roll(l.size - 2), tc = roll(l.size - 2);
    Mask m = 0, halo = 0;
    for (int i = 0; i < 9; ++i) m |= at(tr + i / 3, tc + i % 3);
    for (int r = std::max(0, tr - 1); r <= std::min(l.size - 1, tr + 3); ++r) {
      for (int c = std::max(0, tc - 1); c <= std::min(l.size - 1, tc + 3); ++c) halo |= at(r, c);
    }
    if (halo & roomed) return false;
    roomed |= m;
    room.push_back(m);
    l.chests |= at(tr + roll(3), tc + roll(3));
  }
  std::vector<int> doors(room.size(), 0);
  l.floor = roomed;
  const int startR = roll(l.size), startC = roll(l.size);
  if (rooms == 0) l.floor |= at(startR, startC);
  const int loops = roll(4);
  int looped = 0;
  for (int tries = 0; tries < 900; ++tries) {
    const int r = roll(l.size), c = roll(l.size);
    if (l.floor & at(r, c)) continue;
    int touch = 0, enters = -1, halls = 0;
    bool ok = true;
    for (int d = 0; d < 4; ++d) {
      const int nr = r + kDr[d], nc = c + kDc[d];
      if (!l.open(l.floor, nr, nc)) continue;
      ++touch;
      bool inRoom = false;
      for (size_t k = 0; k < room.size(); ++k) {
        if (!(room[k] & at(nr, nc))) continue;
        inRoom = true;
        if (doors[k] > 0 || enters >= 0) ok = false;
        enters = static_cast<int>(k);
      }
      halls += !inRoom;
    }
    if (touch == 0 || !ok) continue;
    if (halls + (enters >= 0) > 1) {
      // Joins two parts together: needed between rooms, a loop otherwise.
      const Mask before = l.floor;
      if (connected(l, before) && looped >= loops) continue;
      ++looped;
    }
    const Mask with = l.floor | at(r, c);
    for (int br = r - 1; br <= r && ok; ++br) {
      for (int bc = c - 1; bc <= c && ok; ++bc) {
        if (br < 0 || bc < 0 || br + 1 >= l.size || bc + 1 >= l.size) continue;
        const Mask block = at(br, bc) | at(br, bc + 1) | at(br + 1, bc) | at(br + 1, bc + 1);
        ok = (with & block) != block;
      }
    }
    if (!ok) continue;
    l.floor = with;
    if (enters >= 0) ++doors[static_cast<size_t>(enters)];
  }
  if (!connected(l, l.floor)) return false;
  for (int r = 0; r < l.size; ++r) {
    for (int c = 0; c < l.size; ++c) {
      const bool open = l.floor & at(r, c);
      if (open && l.degree(l.floor, r, c) == 1) l.monsters |= at(r, c);
      if (!open) ++l.rows[r], ++l.cols[c];
    }
  }
  if (l.monsters & l.chests || !roomsHold(l, l.floor)) return false;
  Solver s(l);
  s.place(0, 0);
  l.effort = s.nodes;
  return s.found == 1;
}

const char* const kPlaces[] = {"CELLAR", "WARREN", "VAULT", "CISTERN", "CRYPT", "MINE", "GALLERY", "KEEP",
                               "BURROW", "SHRINE", "ARCHIVE", "FOUNDRY", "GRANARY", "LARDER", "TUNNELS", "OSSUARY"};
const char* const kOwners[] = {"THE SLEEPY OGRE", "TWO CANDLES",   "THE WET BOOT",  "NINE KEYS",
                               "THE LOST COOK",   "GREY MOSS",     "THE THIN KING", "COLD SOUP",
                               "THE OLD BELL",    "BENT SPOONS",   "THE DEAF BAT",  "RED CLAY",
                               "THE LAST MASON",  "EMPTY BARRELS", "THE TALL RAT",  "QUIET WATER"};

void print(const Level& l, const std::string& name, const int tier) {
  Mask walls = 0;
  for (int r = 0; r < l.size; ++r) {
    for (int c = 0; c < l.size; ++c) {
      if (!(l.floor & at(r, c))) walls |= at(r, c);
    }
  }
  std::printf("    {\"%s\",\n     %d,\n     %d,\n     {", name.c_str(), tier, l.size);
  for (int i = 0; i < 8; ++i) std::printf("%s%d", i ? ", " : "", l.rows[i]);
  std::printf("},\n     {");
  for (int i = 0; i < 8; ++i) std::printf("%s%d", i ? ", " : "", l.cols[i]);
  std::printf("},\n     0x%016llXULL,\n     0x%016llXULL,\n     0x%016llXULL},\n",
              static_cast<unsigned long long>(l.monsters), static_cast<unsigned long long>(l.chests),
              static_cast<unsigned long long>(walls));
}

}  // namespace

int main() {
  std::vector<Level> made;
  const int kWanted = 640;
  while (static_cast<int>(made.size()) < kWanted) {
    Level l;
    const int want = roll(10);
    if (!build(l, want < 2 ? 0 : want < 8 ? 1 : 2)) continue;
    const int floors = __builtin_popcountll(l.floor);
    if (floors < 28) continue;
    made.push_back(l);
  }
  std::stable_sort(made.begin(), made.end(), [](const Level& a, const Level& b) { return a.effort < b.effort; });
  Level tutorial;
  for (;;) {
    tutorial = Level{};
    tutorial.size = 6;
    if (build(tutorial, 1) && __builtin_popcountll(tutorial.monsters) >= 3 && tutorial.rows[0] == 3) break;
  }
  std::printf(
      "#pragma once\n\n"
      "// Dungeon Grid's levels. Written by tools/make_dungeons.cpp, which keeps only\n"
      "// boards with exactly one solution. GPL-3.0-or-later.\n"
      "//\n"
      "// Bit r*8+c, row-major from the top-left, for every mask; the 6x6 tutorial\n"
      "// leaves the right and bottom bits clear.\n\n"
      "#include <cstdint>\n\nnamespace dungeon {\n\n"
      "struct Puzzle {\n  const char* name;\n  // 1 to 8 for the campaign, easiest first; 0 for the tutorial.\n"
      "  uint8_t tier;\n  uint8_t size;\n  uint8_t rowClues[8];\n  uint8_t colClues[8];\n  uint64_t monsters;\n"
      "  uint64_t chests;\n  // The one solution.\n  uint64_t walls;\n};\n\nconstexpr Puzzle kPuzzles[] = {\n");
  print(tutorial, "THE FIRST CELLAR", 0);
  size_t longest = 0;
  std::vector<int> pairs(256);
  for (int i = 0; i < 256; ++i) pairs[static_cast<size_t>(i)] = i;
  std::shuffle(pairs.begin(), pairs.end(), rng);
  for (int i = 0; i < 64; ++i) {
    const int p = pairs[static_cast<size_t>(i)];
    const std::string name = std::string(kPlaces[p % 16]) + " OF " + kOwners[p / 16];
    longest = std::max(longest, name.size());
    print(made[static_cast<size_t>(i * (kWanted - 1) / 63)], name, i / 8 + 1);
  }
  std::printf("};\n\nconstexpr int kPuzzleCount = static_cast<int>(sizeof(kPuzzles) / sizeof(kPuzzles[0]));\n\n"
              "constexpr int kMaxNameLen = %d;\n\n}  // namespace dungeon\n", static_cast<int>(longest));
  std::fprintf(stderr, "effort %ld to %ld\n", made.front().effort, made.back().effort);
  for (int r = 0; r < 6; ++r) {
    for (int c = 0; c < 6; ++c) {
      std::fputc(!(tutorial.floor & at(r, c)) ? '#' : (tutorial.monsters & at(r, c)) ? 'M'
                 : (tutorial.chests & at(r, c)) ? 'C' : 'o', stderr);
    }
    std::fputc('\n', stderr);
  }
}
