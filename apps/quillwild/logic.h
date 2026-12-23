// Quillwild's rules: the pack on the card, the creatures, the walk across the
// island and the battles. No drawing and no SDK calls, so test_logic.cpp plays
// it on a computer. GPL-3.0-or-later.
//
// The battle (damage, stages, ailments, catching, running away, how an
// opponent chooses) is adapted from PokemonBattle.cpp in
// https://github.com/thebitsworld/xteink-pokemon-game by Vu Truong, MIT
// licence (THIRD-PARTY-NOTICES.md), with the numbers taken from the pack.
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace quill {

constexpr int kMaxTypes = 16;
constexpr int kMaxMoves = 160;
constexpr int kMaxSpecies = 80;
constexpr int kMaxPlaces = 12;
constexpr int kMaxPeople = 24;
constexpr int kMaxLearn = 10;
constexpr int kMaxWild = 8;
constexpr int kMaxFoes = 6;
constexpr int kTeam = 6;
constexpr int kKept = 48;  // the team and the rest
constexpr int kSlots = 4;  // moves a creature knows at once
constexpr int kMaxEvents = 10;
constexpr int kTopLevel = 60;

// ---- Small things -----------------------------------------------------------

struct Rng {
  uint32_t state = 1;
  uint32_t next() {
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state;
  }
  int below(const int n) { return n <= 1 ? 0 : static_cast<int>((next() >> 8) % static_cast<uint32_t>(n)); }
  bool chance(const int percent) { return below(100) < percent; }
};

inline int clamp(const int v, const int lo, const int hi) { return v < lo ? lo : v > hi ? hi : v; }

// What happened, as sentences. What does not fit is left out.
struct Text {
  char buf[640] = {};
  int n = 0;
  void clear() {
    n = 0;
    buf[0] = '\0';
  }
  Text& add(const char* s) {
    while (*s != '\0' && n + 1 < static_cast<int>(sizeof buf)) buf[n++] = *s++;
    buf[n] = '\0';
    return *this;
  }
  Text& add(int v) {
    char d[12];
    int k = 0;
    if (v < 0) {
      add("-");
      v = -v;
    }
    do d[k++] = static_cast<char>('0' + v % 10);
    while ((v /= 10) > 0);
    char one[2] = {};
    while (k > 0) {
      one[0] = d[--k];
      add(one);
    }
    return *this;
  }
  Text& line() { return n > 0 ? add("\n") : *this; }
};

// ---- The pack -----------------------------------------------------------------

enum class Kind : uint8_t { Strike, Spirit, Aid };
enum class Ailment : uint8_t { None, Poison, Burn, Sleep, Snare, Muddle };
enum Stat : uint8_t { kHeart, kStrike, kGuard, kSpirit, kSpeed, kStats };
enum class Effect : uint8_t {
  None,
  Poison,
  Burn,
  Sleep,
  Snare,
  Muddle,
  Heal,
  Drain,
  OwnStrike,
  OwnGuard,
  OwnSpirit,
  OwnSpeed,
  FoeStrike,
  FoeGuard,
  FoeSpirit,
  FoeSpeed
};

struct Type {
  const char* name = "";
  uint16_t strong = 0;  // bits of the types it is strong or weak against
  uint16_t weak = 0;
};

struct Move {
  const char* name = nullptr;
  uint8_t type = 0;
  Kind kind = Kind::Strike;
  uint8_t power = 0;
  uint8_t accuracy = 100;
  Effect effect = Effect::None;
  uint8_t chance = 0;
};

struct Learn {
  uint8_t level;
  uint8_t move;
};

struct Species {
  const char* name = nullptr;
  const char* about = "";
  uint8_t type[2] = {};  // the second is kNoType for a creature with one
  uint8_t base[kStats] = {};
  uint8_t ease = 0;
  uint8_t into = 0;
  uint8_t intoLevel = 0;
  uint8_t learns = 0;
  Learn learn[kMaxLearn] = {};
};
constexpr uint8_t kNoType = 255;

struct Pair {
  uint8_t id;
  uint8_t n;
};

struct Place {
  const char* name = "";
  const char* warden = "";
  const char* about = "";
  const char* words = "";
  uint16_t minutes = 0;
  uint8_t low = 1;
  uint8_t high = 1;
  uint8_t type = 0;
  uint8_t wilds = 0;
  uint8_t foes = 0;
  Pair wild[kMaxWild] = {};  // species and how common
  Pair foe[kMaxFoes] = {};   // species and level
};

struct Pack {
  int types = 0;
  int species = 0;  // the highest number; they count from 1
  int places = 0;
  int people = 0;
  Type type[kMaxTypes];
  Move move[kMaxMoves + 1];
  Species one[kMaxSpecies + 1];
  Place place[kMaxPlaces];
  const char* person[kMaxPeople] = {};

  const Species& of(const int id) const { return one[id >= 1 && id <= kMaxSpecies ? id : 0]; }
  const Move& mv(const int id) const { return move[id >= 1 && id <= kMaxMoves ? id : 0]; }
};

namespace read {

inline bool same(const char* a, const char* b) {
  while (*a != '\0' && *a == *b) {
    ++a;
    ++b;
  }
  return *a == *b;
}

// The next line that is not empty or a comment, ended with a NUL in place.
inline char* line(char*& p) {
  while (*p != '\0') {
    char* s = p;
    while (*p != '\0' && *p != '\n') ++p;
    if (*p == '\n') *p++ = '\0';
    for (char* c = s; *c != '\0'; ++c) {
      if (*c == '\r') *c = '\0';
    }
    while (*s == ' ' || *s == '\t') ++s;
    if (*s != '\0' && *s != '#') return s;
  }
  return nullptr;
}

// The next part between bars, without the spaces around it. "" after the last.
inline const char* field(char*& p) {
  while (*p == ' ' || *p == '\t') ++p;
  char* s = p;
  while (*p != '\0' && *p != '|') ++p;
  char* end = p;
  if (*p == '|') *p++ = '\0';
  while (end > s && (end[-1] == ' ' || end[-1] == '\t')) *--end = '\0';
  return s;
}

inline int number(const char*& s) {
  while (*s != '\0' && (*s < '0' || *s > '9')) ++s;
  int v = 0;
  while (*s >= '0' && *s <= '9') v = v < 100000 ? v * 10 + (*s++ - '0') : (++s, v);
  return v;
}
inline int number(char*& p, const int hi) {
  const char* s = field(p);
  return clamp(number(s), 0, hi);
}

inline int typeOf(const Pack& pack, const char* s) {
  for (int i = 0; i < pack.types; ++i) {
    if (same(pack.type[i].name, s)) return i;
  }
  return -1;
}

inline Effect effect(const char* s) {
  static const char* const kNames[] = {"-",         "poison",     "burn",      "sleep",      "snare",     "muddle",
                                       "heal",      "drain",      "own-might", "own-guard", "own-spirit", "own-speed",
                                       "foe-might", "foe-guard", "foe-spirit", "foe-speed"};
  for (int i = 0; i < 16; ++i) {
    if (same(kNames[i], s)) return static_cast<Effect>(i);
  }
  return Effect::None;
}

// "3:40 7:12": number and number. Pairs past the limit are left out.
inline int pairs(const char* s, Pair* out, const int cap) {
  int n = 0;
  while (*s != '\0' && n < cap) {
    const int a = number(s);
    if (*s != ':') break;
    const int b = number(s);
    out[n++] = Pair{static_cast<uint8_t>(clamp(a, 0, 255)), static_cast<uint8_t>(clamp(b, 0, 255))};
  }
  return n;
}

}  // namespace read

// Each reads one file of the pack from text it may change and that has to stay:
// the names point into it. In this order, since each uses the ones before.
inline void readTypes(Pack& pack, char* text) {
  char* p = text;
  const char* strong[kMaxTypes];
  const char* weak[kMaxTypes];
  while (char* s = read::line(p)) {
    if (pack.types >= kMaxTypes) break;
    pack.type[pack.types].name = read::field(s);
    strong[pack.types] = read::field(s);
    weak[pack.types] = read::field(s);
    ++pack.types;
  }
  auto bits = [&](const char* list) {
    uint16_t out = 0;
    while (*list != '\0') {
      while (*list == ' ') ++list;
      for (int i = 0; i < pack.types; ++i) {
        const char* a = pack.type[i].name;
        const char* b = list;
        while (*a != '\0' && *a == *b) {
          ++a;
          ++b;
        }
        if (*a == '\0' && (*b == ' ' || *b == '\0')) out |= static_cast<uint16_t>(1U << i);
      }
      while (*list != '\0' && *list != ' ') ++list;
    }
    return out;
  };
  for (int i = 0; i < pack.types; ++i) {
    pack.type[i].strong = bits(strong[i]);
    pack.type[i].weak = bits(weak[i]);
  }
}

inline void readMoves(Pack& pack, char* text) {
  char* p = text;
  while (char* s = read::line(p)) {
    const int id = read::number(s, 255);
    if (id < 1 || id > kMaxMoves) continue;
    Move& m = pack.move[id];
    m.name = read::field(s);
    const int type = read::typeOf(pack, read::field(s));
    m.type = static_cast<uint8_t>(type < 0 ? 0 : type);
    const char* kind = read::field(s);
    m.kind = read::same(kind, "aid") ? Kind::Aid : read::same(kind, "spirit") ? Kind::Spirit : Kind::Strike;
    m.power = static_cast<uint8_t>(read::number(s, 200));
    m.accuracy = static_cast<uint8_t>(clamp(read::number(s, 100), 1, 100));
    m.effect = read::effect(read::field(s));
    m.chance = static_cast<uint8_t>(read::number(s, 100));
    if (m.power == 0) m.kind = Kind::Aid;
  }
}

inline void readCreatures(Pack& pack, char* text) {
  char* p = text;
  while (char* s = read::line(p)) {
    const int id = read::number(s, 255);
    if (id < 1 || id > kMaxSpecies) continue;
    Species& c = pack.one[id];
    c.name = read::field(s);
    const int a = read::typeOf(pack, read::field(s));
    const int b = read::typeOf(pack, read::field(s));
    c.type[0] = static_cast<uint8_t>(a < 0 ? 0 : a);
    c.type[1] = b < 0 ? kNoType : static_cast<uint8_t>(b);
    const char* stats = read::field(s);
    for (uint8_t& v : c.base) v = static_cast<uint8_t>(clamp(read::number(stats), 1, 200));
    c.ease = static_cast<uint8_t>(read::number(s, 255));
    c.into = static_cast<uint8_t>(read::number(s, kMaxSpecies));
    c.intoLevel = static_cast<uint8_t>(read::number(s, 255));
    Pair learn[kMaxLearn];
    const int n = read::pairs(read::field(s), learn, kMaxLearn);
    c.learns = 0;
    for (int i = 0; i < n; ++i) {
      if (pack.mv(learn[i].n).name != nullptr) c.learn[c.learns++] = Learn{learn[i].id, learn[i].n};
    }
    c.about = read::field(s);
    if (id > pack.species) pack.species = id;
  }
  for (int i = 1; i <= pack.species; ++i) {
    if (pack.one[i].into != 0 && pack.of(pack.one[i].into).name == nullptr) pack.one[i].into = 0;
  }
}

inline void readPlaces(Pack& pack, char* text) {
  char* p = text;
  while (char* s = read::line(p)) {
    if (pack.places >= kMaxPlaces) break;
    Place& c = pack.place[pack.places];
    c.name = read::field(s);
    c.minutes = static_cast<uint16_t>(clamp(read::number(s, 6000), 1, 6000));
    const char* levels = read::field(s);
    c.low = static_cast<uint8_t>(clamp(read::number(levels), 1, kTopLevel));
    c.high = static_cast<uint8_t>(clamp(read::number(levels), c.low, kTopLevel));
    c.warden = read::field(s);
    const int type = read::typeOf(pack, read::field(s));
    c.type = static_cast<uint8_t>(type < 0 ? 0 : type);
    c.wilds = static_cast<uint8_t>(read::pairs(read::field(s), c.wild, kMaxWild));
    c.foes = static_cast<uint8_t>(read::pairs(read::field(s), c.foe, kMaxFoes));
    c.about = read::field(s);
    c.words = read::field(s);
    // Only creatures the pack has.
    auto keep = [&](Pair* list, uint8_t& n) {
      int k = 0;
      for (int i = 0; i < n; ++i) {
        if (pack.of(list[i].id).name != nullptr) list[k++] = list[i];
      }
      n = static_cast<uint8_t>(k);
    };
    keep(c.wild, c.wilds);
    keep(c.foe, c.foes);
    if (c.wilds > 0 && c.foes > 0) ++pack.places;
  }
}

inline void readPeople(Pack& pack, char* text) {
  char* p = text;
  while (char* s = read::line(p)) {
    if (pack.people >= kMaxPeople) break;
    pack.person[pack.people++] = s;
  }
}

// Enough to play with.
inline bool complete(const Pack& pack) {
  return pack.types > 0 && pack.species >= 3 && pack.places > 0 && pack.of(1).learns > 0 && pack.of(1).name != nullptr;
}

// How hard a type hits a creature, in hundredths.
inline int effectiveness(const Pack& pack, const int type, const Species& target) {
  int e = 100;
  for (const uint8_t t : target.type) {
    if (t == kNoType) continue;
    if ((pack.type[type].strong >> t & 1) != 0) e *= 2;
    if ((pack.type[type].weak >> t & 1) != 0) e /= 2;
  }
  return e;
}

// ---- A creature -----------------------------------------------------------------

struct Creature {
  uint8_t species = 0;  // 0: nobody
  uint8_t level = 1;
  uint8_t ailment = 0;
  uint8_t turns = 0;  // of sleep or muddle left
  uint16_t hearts = 0;
  uint8_t offered = 0;  // moves up to this level were offered
  uint8_t stays = 0;    // told not to grow into the next
  uint32_t gifts = 0;   // four bits for each stat: no two are quite alike
  uint32_t xp = 0;
  uint8_t moves[kSlots] = {};
};
static_assert(sizeof(Creature) == 20, "saved as it is");

inline uint32_t xpAt(const int level) { return static_cast<uint32_t>(level * level * level); }

inline int statOf(const Pack& pack, const Creature& c, const int stat) {
  const int base = pack.of(c.species).base[stat] + static_cast<int>(c.gifts >> (stat * 4) & 15);
  return stat == kHeart ? 2 * base * c.level / 100 + c.level + 10 : 2 * base * c.level / 100 + 5;
}
inline int maxHearts(const Pack& pack, const Creature& c) { return statOf(pack, c, kHeart); }

inline bool knows(const Creature& c, const int move) {
  for (const uint8_t m : c.moves) {
    if (m == move) return true;
  }
  return false;
}

inline Creature make(const Pack& pack, const int species, const int level, Rng& rng) {
  Creature c;
  c.species = static_cast<uint8_t>(species);
  c.level = static_cast<uint8_t>(clamp(level, 1, kTopLevel));
  c.xp = xpAt(c.level);
  c.gifts = rng.next() & 0xFFFFF;
  c.hearts = static_cast<uint16_t>(maxHearts(pack, c));
  c.offered = c.level;
  // The last four it could have learned, with something to hit with among them.
  const Species& s = pack.of(species);
  int n = 0;
  for (int i = 0; i < s.learns; ++i) {
    if (s.learn[i].level > c.level || knows(c, s.learn[i].move)) continue;
    if (n < kSlots) {
      c.moves[n++] = s.learn[i].move;
      continue;
    }
    int out = 0;
    int hits = 0;
    for (const uint8_t m : c.moves) hits += pack.mv(m).power > 0 ? 1 : 0;
    if (hits == 1 && pack.mv(c.moves[0]).power > 0 && pack.mv(s.learn[i].move).power == 0) out = 1;
    for (int k = out; k + 1 < kSlots; ++k) c.moves[k] = c.moves[k + 1];
    c.moves[kSlots - 1] = s.learn[i].move;
  }
  if (n == 0 && s.learns > 0) c.moves[0] = s.learn[0].move;
  return c;
}

// Adds experience; answers how many levels it rose.
inline int gain(const Pack& pack, Creature& c, const uint32_t xp) {
  if (c.level >= kTopLevel) return 0;
  c.xp += xp;
  int rose = 0;
  while (c.level < kTopLevel && c.xp >= xpAt(c.level + 1)) {
    const int before = maxHearts(pack, c);
    ++c.level;
    ++rose;
    if (c.hearts > 0) c.hearts = static_cast<uint16_t>(c.hearts + maxHearts(pack, c) - before);
  }
  return rose;
}

// The next move it is ready to learn, or 0. The first free place takes it by
// itself; answer it with learnIn() or skipOffer() when there is none.
inline int offer(const Pack& pack, const Creature& c) {
  const Species& s = pack.of(c.species);
  for (int i = 0; i < s.learns; ++i) {
    if (s.learn[i].level > c.offered && s.learn[i].level <= c.level && !knows(c, s.learn[i].move)) return s.learn[i].move;
  }
  return 0;
}
inline int offerLevel(const Pack& pack, const Creature& c, const int move) {
  const Species& s = pack.of(c.species);
  for (int i = 0; i < s.learns; ++i) {
    if (s.learn[i].move == move && s.learn[i].level > c.offered) return s.learn[i].level;
  }
  return c.level;
}
inline int freeSlot(const Creature& c) {
  for (int i = 0; i < kSlots; ++i) {
    if (c.moves[i] == 0) return i;
  }
  return -1;
}
// Two moves may come at one level, so a level is behind it only when it has
// none left to offer.
inline void settle(const Pack& pack, Creature& c, const int level) {
  const uint8_t was = c.offered;
  c.offered = static_cast<uint8_t>(level - 1);
  if (c.offered < was) c.offered = was;
  const Species& s = pack.of(c.species);
  for (int i = 0; i < s.learns; ++i) {
    if (s.learn[i].level == level && !knows(c, s.learn[i].move)) return;
  }
  c.offered = static_cast<uint8_t>(level);
}
inline void learnIn(const Pack& pack, Creature& c, const int move, const int slot) {
  const int level = offerLevel(pack, c, move);
  c.moves[slot] = static_cast<uint8_t>(move);
  settle(pack, c, level);
}
inline void skipOffer(const Pack& pack, Creature& c, const int move) {
  c.offered = static_cast<uint8_t>(offerLevel(pack, c, move));
}

inline bool readyToGrow(const Pack& pack, const Creature& c) {
  const Species& s = pack.of(c.species);
  return c.species != 0 && s.into != 0 && c.level >= s.intoLevel && c.stays == 0;
}
inline void grow(const Pack& pack, Creature& c) {
  const int before = maxHearts(pack, c);
  c.species = pack.of(c.species).into;
  if (c.hearts > 0) c.hearts = static_cast<uint16_t>(clamp(c.hearts + maxHearts(pack, c) - before, 1, maxHearts(pack, c)));
}

// ---- The bag ----------------------------------------------------------------------

enum Item : uint8_t { kPlainPage, kFinePage, kGiltPage, kTea, kStrongTea, kSalts, kLantern, kLostChapter, kItems };
struct ItemInfo {
  const char* name;
  const char* many;
  const char* about;
  uint8_t weight;  // how often it is found
};
inline constexpr ItemInfo kItem[kItems] = {
    {"Plain Page", "Plain Pages", "A wild creature may join you for it.", 34},
    {"Fine Page", "Fine Pages", "Smoother paper. Creatures like it better.", 14},
    {"Gilt Page", "Gilt Pages", "Gold at the edges. Few can resist it.", 5},
    {"Tea", "Tea", "Gives back 40 hearts.", 24},
    {"Strong Tea", "Strong Tea", "Gives back all hearts.", 8},
    {"Smelling Salts", "Smelling Salts", "Cures whatever ails a creature.", 9},
    {"Lantern", "Lanterns", "Wakes a creature that has fainted.", 8},
    {"Lost Chapter", "Lost Chapters", "A creature that hears it rises one level.", 3},
};
inline bool isPage(const int item) { return item <= kGiltPage; }

// ---- The game that is saved ---------------------------------------------------------

enum class Meet : uint8_t { None, Wild, Reader };
struct Event {
  Meet kind = Meet::None;
  uint8_t who = 0;    // species, or person
  uint8_t level = 0;
  uint8_t place = 0;
};

constexpr uint32_t kMagic = 0x31574C51;  // "QLW1"

struct Game {
  uint32_t magic = kMagic;
  uint32_t sequence = 0;
  uint32_t logAt = 0;      // how far the reader's log was read
  uint32_t spare = 0;      // seconds not yet a minute
  uint32_t minutes = 0;    // read since the start
  Rng rng;
  uint8_t started = 0;     // has a first creature
  uint8_t place = 0;       // the furthest place reached
  uint8_t at = 0;          // where you wander
  uint8_t sealed = 0;      // wardens beaten
  uint16_t walked = 0;     // minutes of the furthest place
  uint8_t sinceEvent = 0;  // minutes
  uint8_t events = 0;
  Event event[kMaxEvents];
  uint8_t bag[kItems] = {};
  uint16_t wins = 0;
  uint16_t caught = 0;
  uint8_t seen[(kMaxSpecies + 8) / 8] = {};
  uint8_t have[(kMaxSpecies + 8) / 8] = {};
  Creature mine[kKept];  // the first kTeam are the team, without gaps
  uint32_t check = 0;
};

inline uint32_t checksum(const Game& g) {
  uint32_t h = 2166136261U;
  const uint8_t* p = reinterpret_cast<const uint8_t*>(&g);
  for (size_t i = 0; i < offsetof(Game, check); ++i) h = (h ^ p[i]) * 16777619U;
  return h;
}
inline bool sound(const Game& g) { return g.magic == kMagic && g.check == checksum(g); }

inline bool bit(const uint8_t* bits, const int i) { return (bits[i / 8] >> (i % 8) & 1) != 0; }
inline void mark(uint8_t* bits, const int i) { bits[i / 8] |= static_cast<uint8_t>(1U << (i % 8)); }
inline int countBits(const uint8_t* bits, const int last) {
  int n = 0;
  for (int i = 1; i <= last; ++i) n += bit(bits, i) ? 1 : 0;
  return n;
}

inline int teamSize(const Game& g) {
  int n = 0;
  while (n < kTeam && g.mine[n].species != 0) ++n;
  return n;
}
inline int firstAwake(const Game& g) {
  for (int i = 0; i < kTeam; ++i) {
    if (g.mine[i].species != 0 && g.mine[i].hearts > 0) return i;
  }
  return -1;
}
inline int stored(const Game& g) {
  int n = 0;
  for (int i = kTeam; i < kKept; ++i) n += g.mine[i].species != 0 ? 1 : 0;
  return n;
}

// Puts a creature in the team or, when that is full, with the rest. -1: no room.
inline int take(Game& g, const Creature& c) {
  const int n = teamSize(g);
  int at = n < kTeam ? n : -1;
  for (int i = kTeam; at < 0 && i < kKept; ++i) {
    if (g.mine[i].species == 0) at = i;
  }
  if (at < 0) return -1;
  g.mine[at] = c;
  mark(g.seen, c.species);
  mark(g.have, c.species);
  return at;
}

inline void closeGaps(Game& g) {
  auto close = [&](const int from, const int to) {
    int k = from;
    for (int i = from; i < to; ++i) {
      if (g.mine[i].species == 0) continue;
      const Creature c = g.mine[i];
      g.mine[i] = Creature{};
      g.mine[k++] = c;
    }
  };
  close(0, kTeam);
  close(kTeam, kKept);
}

inline void swap(Game& g, const int a, const int b) {
  const Creature c = g.mine[a];
  g.mine[a] = g.mine[b];
  g.mine[b] = c;
}

inline void begin(Game& g, const Pack& pack, const int species) {
  g.started = 1;
  take(g, make(pack, species, 5, g.rng));
  g.bag[kPlainPage] = 8;
  g.bag[kTea] = 3;
  // Something to do at once, before the first page is read.
  g.event[0] = Event{Meet::Wild, pack.place[0].wild[0].id, 3, 0};
  g.events = 1;
}

// The three to start with: the first of each line the pack begins with.
inline int starter(const Pack& pack, const int n) {
  int found = 0;
  for (int i = 1; i <= pack.species; ++i) {
    if (pack.of(i).name == nullptr) continue;
    bool grown = false;
    for (int k = 1; k <= pack.species; ++k) grown |= pack.of(k).into == i;
    if (!grown && found++ == n) return i;
  }
  return 1;
}

inline int findItem(Rng& rng) {
  int all = 0;
  for (const ItemInfo& i : kItem) all += i.weight;
  int at = rng.below(all);
  for (int i = 0; i < kItems; ++i) {
    at -= kItem[i].weight;
    if (at < 0) return i;
  }
  return kPlainPage;
}
inline void put(Game& g, const int item, const int n = 1) {
  g.bag[item] = static_cast<uint8_t>(clamp(g.bag[item] + n, 0, 99));
}

inline int wildSpecies(const Place& p, Rng& rng) {
  int all = 0;
  for (int i = 0; i < p.wilds; ++i) all += p.wild[i].n;
  int at = rng.below(all);
  for (int i = 0; i < p.wilds; ++i) {
    at -= p.wild[i].n;
    if (at < 0) return p.wild[i].id;
  }
  return p.wild[0].id;
}

// What a stretch of reading did.
struct Walk {
  int minutes = 0;
  int walked = 0;
  bool arrived = false;  // the warden came in sight
  int met = 0;
  uint8_t found[kItems] = {};
  int from[kTeam] = {};  // levels before
};

constexpr int kEventMinutes = 5;
constexpr int kLongest = 24 * 60;  // of one visit

inline void readFor(Game& g, const Pack& pack, const int minutes, Walk& w) {
  for (int i = 0; i < kTeam; ++i) w.from[i] = g.mine[i].species != 0 ? g.mine[i].level : 0;
  w.minutes = clamp(minutes, 0, kLongest);
  g.minutes += static_cast<uint32_t>(w.minutes);
  for (int m = 0; m < w.minutes; ++m) {
    const Place& end = pack.place[g.place];
    if (g.at == g.place && g.sealed <= g.place && g.walked < end.minutes) {
      ++g.walked;
      ++w.walked;
      if (g.walked == end.minutes) w.arrived = true;
    }
    for (int i = 0; i < kTeam; ++i) {
      Creature& c = g.mine[i];
      if (c.species == 0) continue;
      // The one in front learns the most.
      gain(pack, c, static_cast<uint32_t>(i == 0 ? 2 * c.level : 5 * c.level / 4));
      const int most = maxHearts(pack, c);
      c.hearts = static_cast<uint16_t>(clamp(c.hearts + (most + 9) / 10, 0, most));
      if (m % 5 == 4) c.ailment = c.turns = 0;
    }
    if (++g.sinceEvent < kEventMinutes) continue;
    g.sinceEvent = 0;
    const Place& here = pack.place[g.at];
    const int level = here.low + g.rng.below(here.high - here.low + 1);
    const int roll = g.rng.below(100);
    if (roll < 25) {
      const int item = findItem(g.rng);
      put(g, item);
      ++w.found[item];
    } else if (g.events < kMaxEvents && (roll < 82 || pack.people > 0)) {
      Event& e = g.event[g.events++];
      e.place = g.at;
      e.level = static_cast<uint8_t>(level);
      e.kind = roll < 82 ? Meet::Wild : Meet::Reader;
      e.who = static_cast<uint8_t>(roll < 82 ? wildSpecies(here, g.rng) : g.rng.below(pack.people));
      ++w.met;
    }
  }
}

inline void dropEvent(Game& g) {
  for (int i = 0; i + 1 < g.events; ++i) g.event[i] = g.event[i + 1];
  if (g.events > 0) --g.events;
}

inline bool wardenWaits(const Game& g, const Pack& pack) {
  return g.sealed <= g.place && g.walked >= pack.place[g.place].minutes;
}
inline bool finished(const Game& g, const Pack& pack) { return g.sealed >= pack.places; }

// Seconds of reading in new lines of the reader's log ("secs":123). Answers how
// many bytes were whole lines.
inline int readLog(const char* text, const int size, uint32_t& seconds) {
  static const char kKey[] = "\"secs\":";
  int done = 0;
  for (int i = 0; i < size; ++i) {
    if (text[i] == '\n') {
      for (int k = done; k + 7 < i; ++k) {
        int n = 0;
        while (n < 7 && text[k + n] == kKey[n]) ++n;
        if (n < 7) continue;
        uint32_t v = 0;
        for (k += 7; k < i && (text[k] == ' ' || (text[k] >= '0' && text[k] <= '9')); ++k) {
          if (text[k] != ' ' && v < 1000000) v = v * 10 + static_cast<uint32_t>(text[k] - '0');
        }
        seconds += v < 86400 ? v : 86400;
        break;
      }
      done = i + 1;
    }
  }
  return done;
}

// A saved game may name what the pack no longer has: another pack was put on the
// card. Leaves those out. False when no creature is left to play with.
inline bool mend(Game& g, const Pack& pack) {
  g.sealed = static_cast<uint8_t>(clamp(g.sealed, 0, pack.places));
  g.place = static_cast<uint8_t>(clamp(g.place, 0, pack.places - 1));
  g.at = static_cast<uint8_t>(clamp(g.at, 0, g.place));
  // More places were added after the last one was won.
  if (g.sealed > g.place && g.place + 1 < pack.places) {
    ++g.place;
    g.walked = 0;
  }
  for (Creature& c : g.mine) {
    if (c.species == 0) continue;
    if (pack.of(c.species).name == nullptr) {
      c = Creature{};
      continue;
    }
    c.level = static_cast<uint8_t>(clamp(c.level, 1, kTopLevel));
    c.hearts = static_cast<uint16_t>(clamp(c.hearts, 0, maxHearts(pack, c)));
    int n = 0;
    for (uint8_t& m : c.moves) {
      if (m != 0 && pack.mv(m).name == nullptr) m = 0;
      n += m != 0 ? 1 : 0;
    }
    if (n == 0) c.moves[0] = pack.of(c.species).learns > 0 ? pack.of(c.species).learn[0].move : 0;
  }
  closeGaps(g);
  while (teamSize(g) < kTeam && stored(g) > 0) {
    swap(g, teamSize(g), kTeam);
    closeGaps(g);
  }
  int n = 0;
  for (int i = 0; i < g.events && i < kMaxEvents; ++i) {
    const Event e = g.event[i];
    if (e.place >= pack.places || e.level < 1 || e.level > kTopLevel) continue;
    if (e.kind == Meet::Wild ? pack.of(e.who).name != nullptr : e.kind == Meet::Reader && e.who < pack.people) g.event[n++] = e;
  }
  g.events = static_cast<uint8_t>(n);
  return teamSize(g) > 0;
}

// ---- Items used outside or inside a battle ---------------------------------------------

inline bool canUse(const Pack& pack, const Creature& c, const int item) {
  const int most = maxHearts(pack, c);
  switch (item) {
    case kTea:
    case kStrongTea:
      return c.hearts > 0 && c.hearts < most;
    case kSalts:
      return c.hearts > 0 && c.ailment != 0;
    case kLantern:
      return c.hearts == 0;
    case kLostChapter:
      return c.level < kTopLevel;
    default:
      return false;
  }
}
inline void use(const Pack& pack, Creature& c, const int item) {
  const int most = maxHearts(pack, c);
  if (item == kTea) c.hearts = static_cast<uint16_t>(clamp(c.hearts + 40, 0, most));
  if (item == kStrongTea) c.hearts = static_cast<uint16_t>(most);
  if (item == kSalts) c.ailment = c.turns = 0;
  if (item == kLantern) {
    c.hearts = static_cast<uint16_t>((most + 1) / 2);
    c.ailment = c.turns = 0;
  }
  if (item == kLostChapter) gain(pack, c, xpAt(c.level + 1) - c.xp);
}

// ---- Battles -----------------------------------------------------------------------------

enum class Foe : uint8_t { Wild, Reader, Warden };
enum class Outcome : uint8_t { Going, Won, Lost, Caught, Ran };

struct Battle {
  Foe kind = Foe::Wild;
  uint8_t place = 0;
  uint8_t person = 0;
  int foes = 0;
  int foe = 0;  // which of them is out
  Creature team[kMaxFoes];
  int out = 0;  // which of yours
  int8_t mineStage[kStats] = {};
  int8_t foeStage[kStats] = {};
  uint8_t fought = 0;  // bits of yours that were out against this foe
  int tries = 0;       // to run away
  Outcome outcome = Outcome::Going;
  bool choose = false;  // yours fainted: send another
  Text say;
};

inline int staged(const int value, const int stage) {
  return stage >= 0 ? value * (2 + stage) / 2 : value * 2 / (2 - stage);
}

struct Side {
  Creature* c;
  int8_t* stage;
  bool mine;
};

inline Side sideOf(Game& g, Battle& b, const bool mine) {
  return mine ? Side{&g.mine[b.out], b.mineStage, true} : Side{&b.team[b.foe], b.foeStage, false};
}

inline Text& name(const Pack& pack, Battle& b, const Side& s) {
  if (!s.mine) b.say.add(b.kind == Foe::Wild ? "The wild " : "Their ");
  return b.say.add(pack.of(s.c->species).name);
}

inline int speedOf(const Pack& pack, const Side& s) {
  const int v = staged(statOf(pack, *s.c, kSpeed), s.stage[kSpeed]);
  return s.c->ailment == static_cast<uint8_t>(Ailment::Snare) ? v / 2 : v;
}

// The damage of a blow, before chance: `percent` is 85 to 100.
inline int damage(const Pack& pack, const Side& from, const Side& to, const int type, const int power, const Kind kind,
                  const bool critical, const int percent) {
  const int a = kind == Kind::Strike ? kStrike : kSpirit;
  const int d = kind == Kind::Strike ? kGuard : kSpirit;
  int attack = statOf(pack, *from.c, a);
  if (kind == Kind::Strike && from.c->ailment == static_cast<uint8_t>(Ailment::Burn)) attack = attack > 1 ? attack / 2 : 1;
  const int guard = statOf(pack, *to.c, d);
  int up = staged(attack, from.stage[a]);
  int down = staged(guard, to.stage[d]);
  // A lucky hit does not mind stages that would weaken it.
  if (critical && up < attack) up = attack;
  if (critical && down > guard) down = guard;
  if (down < 1) down = 1;
  int v = (2 * from.c->level / 5 + 2) * power * up / (50 * down) + 2;
  if (critical) v *= 2;
  const Species& s = pack.of(from.c->species);
  if (type >= 0) {
    if (s.type[0] == type || s.type[1] == type) v = v * 3 / 2;
    v = v * effectiveness(pack, type, pack.of(to.c->species)) / 100;
  }
  v = v * percent / 100;
  return v < 1 ? 1 : v;
}

inline void hurt(Creature& c, const int v) { c.hearts = static_cast<uint16_t>(c.hearts > v ? c.hearts - v : 0); }

inline const char* ailmentSaid(const Ailment a) {
  switch (a) {
    case Ailment::Poison: return " is poisoned.";
    case Ailment::Burn: return " is burned.";
    case Ailment::Sleep: return " falls asleep.";
    case Ailment::Snare: return " is snared and slow.";
    case Ailment::Muddle: return " is muddled.";
    default: return "";
  }
}

// A wild creature's muddled or sleeping turns are few: each costs the reader a
// whole drawing of the screen.
inline bool ail(const Pack& pack, Game& g, Battle& b, const Side& to, const Ailment a) {
  if (to.c->ailment != 0 || to.c->hearts == 0) return false;
  to.c->ailment = static_cast<uint8_t>(a);
  to.c->turns = static_cast<uint8_t>(a == Ailment::Sleep ? 1 + g.rng.below(3) : a == Ailment::Muddle ? 2 + g.rng.below(3) : 0);
  b.say.line();
  name(pack, b, to).add(ailmentSaid(a));
  return true;
}

inline bool shift(const Pack& pack, Battle& b, const Side& to, const int stat, const int by) {
  static const char* const kWords[kStats] = {"hearts", "might", "guard", "spirit", "speed"};
  const int8_t was = to.stage[stat];
  to.stage[stat] = static_cast<int8_t>(clamp(was + by, -6, 6));
  if (to.stage[stat] == was) return false;
  b.say.line();
  name(pack, b, to).add("'s ").add(kWords[stat]).add(by > 0 ? " rises." : " falls.");
  return true;
}

// Whether the ailment lets it act at all.
inline bool acts(const Pack& pack, Game& g, Battle& b, const Side& s) {
  Creature& c = *s.c;
  switch (static_cast<Ailment>(c.ailment)) {
    case Ailment::Sleep:
      b.say.line();
      if (c.turns > 0) {
        --c.turns;
        name(pack, b, s).add(" is asleep.");
        return false;
      }
      c.ailment = 0;
      name(pack, b, s).add(" wakes up.");
      return true;
    case Ailment::Snare:
      if (!g.rng.chance(25)) return true;
      b.say.line();
      name(pack, b, s).add(" is caught and cannot move.");
      return false;
    case Ailment::Muddle:
      if (c.turns > 0) --c.turns;
      if (c.turns == 0) {
        c.ailment = 0;
        b.say.line();
        name(pack, b, s).add(" thinks clearly again.");
        return true;
      }
      if (!g.rng.chance(33)) return true;
      b.say.line();
      name(pack, b, s).add(" is muddled and hurts itself.");
      hurt(c, damage(pack, s, s, -1, 40, Kind::Strike, false, 100));
      return false;
    default:
      return true;
  }
}

inline void fainted(const Pack& pack, Battle& b, const Side& s) {
  s.c->ailment = s.c->turns = 0;
  b.say.line();
  name(pack, b, s).add(" faints.");
}

inline void act(const Pack& pack, Game& g, Battle& b, const Side& from, const Side& to, const int move) {
  if (from.c->hearts == 0 || to.c->hearts == 0) return;
  if (!acts(pack, g, b, from)) {
    if (from.c->hearts == 0) fainted(pack, b, from);
    return;
  }
  // A creature whose pack gives it no move at all still scuffles.
  static const Move kScuffle = {"Scuffle", 0, Kind::Strike, 35, 100, Effect::None, 0};
  const Move& m = pack.mv(move).name != nullptr ? pack.mv(move) : kScuffle;
  b.say.line();
  name(pack, b, from).add(" uses ").add(m.name).add(".");
  if (!g.rng.chance(m.accuracy)) {
    b.say.add(" It misses.");
    return;
  }
  if (m.power > 0) {
    // Fast creatures are lucky more often.
    const bool critical = g.rng.below(512) < pack.of(from.c->species).base[kSpeed];
    const int before = to.c->hearts;
    hurt(*to.c, damage(pack, from, to, m.type, m.power, m.kind, critical, 85 + g.rng.below(16)));
    const int e = effectiveness(pack, m.type, pack.of(to.c->species));
    if (critical) b.say.add(" A lucky hit!");
    if (e > 100) b.say.add(" It hits hard!");
    if (e < 100) b.say.add(" It does little.");
    if (m.effect == Effect::Drain) {
      const int most = maxHearts(pack, *from.c);
      from.c->hearts = static_cast<uint16_t>(clamp(from.c->hearts + (before - to.c->hearts + 1) / 3, 0, most));
    }
    if (to.c->hearts == 0) {
      fainted(pack, b, to);
      return;
    }
    if (!g.rng.chance(m.chance)) return;
  }
  bool did = true;
  // An aid move is a whole turn, so it shifts a stat twice as far.
  const int by = m.power > 0 ? 1 : 2;
  switch (m.effect) {
    case Effect::Poison: did = ail(pack, g, b, to, Ailment::Poison); break;
    case Effect::Burn: did = ail(pack, g, b, to, Ailment::Burn); break;
    case Effect::Sleep: did = ail(pack, g, b, to, Ailment::Sleep); break;
    case Effect::Snare: did = ail(pack, g, b, to, Ailment::Snare); break;
    case Effect::Muddle: did = ail(pack, g, b, to, Ailment::Muddle); break;
    case Effect::Heal: {
      const int most = maxHearts(pack, *from.c);
      did = from.c->hearts < most;
      from.c->hearts = static_cast<uint16_t>(clamp(from.c->hearts + most * 2 / 5, 0, most));
      if (did) b.say.add(" It feels better.");
      break;
    }
    case Effect::OwnStrike: did = shift(pack, b, from, kStrike, by); break;
    case Effect::OwnGuard: did = shift(pack, b, from, kGuard, by); break;
    case Effect::OwnSpirit: did = shift(pack, b, from, kSpirit, by); break;
    case Effect::OwnSpeed: did = shift(pack, b, from, kSpeed, by); break;
    case Effect::FoeStrike: did = shift(pack, b, to, kStrike, -by); break;
    case Effect::FoeGuard: did = shift(pack, b, to, kGuard, -by); break;
    case Effect::FoeSpirit: did = shift(pack, b, to, kSpirit, -by); break;
    case Effect::FoeSpeed: did = shift(pack, b, to, kSpeed, -by); break;
    default: break;
  }
  if (!did && m.power == 0) b.say.add(" Nothing happens.");
}

inline int expected(const Pack& pack, const Side& from, const Side& to, const int move) {
  const Move& m = pack.mv(move);
  if (m.name == nullptr || m.power == 0) return 0;
  return damage(pack, from, to, m.type, m.power, m.kind, false, 92) * m.accuracy / 100;
}

// Wild creatures take what suits the type best, and now and then anything.
// Readers and wardens weigh the damage, and open with an aid move sometimes.
inline int chooseMove(const Pack& pack, Game& g, Battle& b) {
  const Side foe = sideOf(g, b, false);
  const Side me = sideOf(g, b, true);
  int usable[kSlots];
  int n = 0;
  int best = -1;
  int most = -1;
  int aid = 0;
  for (const uint8_t move : foe.c->moves) {
    const Move& m = pack.mv(move);
    if (m.name == nullptr) continue;
    usable[n++] = move;
    if (m.power == 0) {
      const bool heals = m.effect == Effect::Heal;
      const bool ails = m.effect >= Effect::Poison && m.effect <= Effect::Muddle;
      if (heals ? foe.c->hearts * 3 < maxHearts(pack, *foe.c) : ails ? me.c->ailment == 0 : foe.stage[kStrike] == 0) aid = move;
    }
    const int worth = b.kind == Foe::Wild ? (m.power == 0 ? 0 : effectiveness(pack, m.type, pack.of(me.c->species)) + g.rng.below(40))
                                          : expected(pack, foe, me, move);
    if (worth > most) {
      most = worth;
      best = move;
    }
  }
  if (n == 0) return 0;
  if (b.kind == Foe::Wild) return g.rng.chance(25) ? usable[g.rng.below(n)] : best;
  if (aid != 0 && most < me.c->hearts && g.rng.chance(b.kind == Foe::Warden ? 30 : 20)) return aid;
  return best;
}

inline int battleXp(const int foeLevel, const int level) {
  const int up = 2 * foeLevel + 10;
  const int down = foeLevel + level + 10;
  const int v = foeLevel * foeLevel * up / down * up / down * 2 / 3;
  return v < 1 ? 1 : v;
}

inline void sendOut(Game& g, Battle& b, const int which) {
  b.out = which;
  b.choose = false;
  for (int8_t& s : b.mineStage) s = 0;
  b.fought |= static_cast<uint8_t>(1U << which);
  Creature& c = g.mine[which];
  if (c.ailment == static_cast<uint8_t>(Ailment::Muddle)) c.ailment = c.turns = 0;
}

inline void nextFoe(const Pack& pack, Game& g, Battle& b) {
  for (int8_t& s : b.foeStage) s = 0;
  b.fought = static_cast<uint8_t>(1U << b.out);
  mark(g.seen, b.team[b.foe].species);
  if (b.kind != Foe::Wild) b.say.line().add("Out comes ").add(pack.of(b.team[b.foe].species).name).add(".");
}

inline void startBattle(const Pack& pack, Game& g, Battle& b, const Event& e) {
  b = Battle{};
  b.place = e.place;
  const Place& p = pack.place[e.place];
  const int out = firstAwake(g);
  if (e.kind == Meet::Wild) {
    b.kind = Foe::Wild;
    b.foes = 1;
    b.team[0] = make(pack, e.who, e.level, g.rng);
    b.say.add("A wild ").add(pack.of(e.who).name).add(" looks up.");
  } else {
    b.kind = Foe::Reader;
    b.person = e.who;
    b.foes = 1 + g.rng.below(e.place == 0 ? 1 : e.place < 4 ? 2 : 3);
    for (int i = 0; i < b.foes; ++i) b.team[i] = make(pack, wildSpecies(p, g.rng), e.level + 1, g.rng);
    b.say.add(pack.person[e.who]).add(" would like a battle.");
  }
  sendOut(g, b, out < 0 ? 0 : out);
  nextFoe(pack, g, b);
}

inline void startWarden(const Pack& pack, Game& g, Battle& b) {
  b = Battle{};
  b.kind = Foe::Warden;
  b.place = g.place;
  const Place& p = pack.place[g.place];
  b.foes = p.foes;
  for (int i = 0; i < b.foes; ++i) b.team[i] = make(pack, p.foe[i].id, p.foe[i].n, g.rng);
  const int out = firstAwake(g);
  sendOut(g, b, out < 0 ? 0 : out);
  nextFoe(pack, g, b);
}

// After every turn: poison and burns, who fainted, what was won.
inline void endTurn(const Pack& pack, Game& g, Battle& b) {
  for (int side = 0; side < 2; ++side) {
    const Side s = sideOf(g, b, side == 0);
    const auto a = static_cast<Ailment>(s.c->ailment);
    if (s.c->hearts == 0 || (a != Ailment::Poison && a != Ailment::Burn)) continue;
    const int most = maxHearts(pack, *s.c);
    hurt(*s.c, most / 10 > 0 ? most / 10 : 1);
    b.say.line();
    name(pack, b, s).add(a == Ailment::Poison ? " suffers from the poison." : " suffers from the burn.");
    if (s.c->hearts == 0) fainted(pack, b, s);
  }
  if (b.team[b.foe].hearts == 0) {
    const Creature& foe = b.team[b.foe];
    for (int i = 0; i < kTeam; ++i) {
      Creature& c = g.mine[i];
      if (c.species == 0 || c.hearts == 0) continue;
      int xp = battleXp(foe.level, c.level);
      if (b.kind != Foe::Wild) xp = xp * 3 / 2;
      if ((b.fought >> i & 1) == 0) xp /= 3;
      const int rose = gain(pack, c, static_cast<uint32_t>(xp));
      if (rose > 0) b.say.line().add(pack.of(c.species).name).add(" is now level ").add(c.level).add(".");
    }
    if (b.foe + 1 < b.foes) {
      ++b.foe;
      nextFoe(pack, g, b);
    } else {
      b.outcome = Outcome::Won;
      ++g.wins;
      if (g.mine[b.out].hearts == 0) b.choose = false;
      return;
    }
  }
  if (g.mine[b.out].hearts == 0) {
    if (firstAwake(g) < 0) {
      b.outcome = Outcome::Lost;
    } else {
      b.choose = true;
    }
  }
}

inline void foeActs(const Pack& pack, Game& g, Battle& b) {
  act(pack, g, b, sideOf(g, b, false), sideOf(g, b, true), chooseMove(pack, g, b));
}

inline void playMove(const Pack& pack, Game& g, Battle& b, const int slot) {
  b.say.clear();
  const int theirs = chooseMove(pack, g, b);
  const Side me = sideOf(g, b, true);
  const Side foe = sideOf(g, b, false);
  const int a = speedOf(pack, me);
  const int c = speedOf(pack, foe);
  const bool first = a > c || (a == c && g.rng.chance(50));
  const int mine = me.c->moves[slot];
  if (first) act(pack, g, b, me, foe, mine);
  act(pack, g, b, foe, me, theirs);
  if (!first) act(pack, g, b, me, foe, mine);
  endTurn(pack, g, b);
}

inline void playSwap(const Pack& pack, Game& g, Battle& b, const int which) {
  const bool freely = b.choose;
  b.say.clear();
  sendOut(g, b, which);
  b.say.add("Go, ").add(pack.of(g.mine[which].species).name).add("!");
  if (freely) return;
  foeActs(pack, g, b);
  endTurn(pack, g, b);
}

inline void playItem(const Pack& pack, Game& g, Battle& b, const int item, const int which) {
  b.say.clear();
  --g.bag[item];
  use(pack, g.mine[which], item);
  b.say.add(pack.of(g.mine[which].species).name).add(" has the ").add(kItem[item].name).add(".");
  foeActs(pack, g, b);
  endTurn(pack, g, b);
}

// How likely a page is to work, in 100: for the choice of page, and for tests.
inline bool offerWorks(const Pack& pack, const Creature& c, const int page, Rng& rng) {
  const int range = page == kGiltPage ? 120 : page == kFinePage ? 180 : 256;
  const auto a = static_cast<Ailment>(c.ailment);
  const int help = a == Ailment::Sleep ? 40 : a == Ailment::None ? 0 : 20;
  const int first = rng.below(range) - help;
  if (first < 0) return true;
  if (pack.of(c.species).ease < first) return false;
  // Weaker is easier.
  const int most = maxHearts(pack, c);
  const int left = c.hearts / 4 > 0 ? c.hearts / 4 : 1;
  const int second = most * 255 / (page == kPlainPage ? 10 : 7) / left;
  return rng.below(256) <= (second > 255 ? 255 : second);
}

// -1: no room for it anywhere (ask before the page is used); otherwise where it went.
inline int playPage(const Pack& pack, Game& g, Battle& b, const int page) {
  b.say.clear();
  Creature& c = b.team[b.foe];
  const char* who = pack.of(c.species).name;
  --g.bag[page];
  b.say.add("You hold out a ").add(kItem[page].name).add(".");
  if (offerWorks(pack, c, page, g.rng)) {
    c.ailment = c.turns = 0;
    const int at = take(g, c);
    b.outcome = Outcome::Caught;
    ++g.caught;
    b.say.line().add(who).add(" steps onto it. It is yours!");
    return at;
  }
  b.say.line().add(who).add(" sniffs at it and turns away.");
  foeActs(pack, g, b);
  endTurn(pack, g, b);
  return 0;
}

inline void playRun(const Pack& pack, Game& g, Battle& b) {
  b.say.clear();
  const int a = speedOf(pack, sideOf(g, b, true));
  const int c = speedOf(pack, sideOf(g, b, false)) / 4;
  const int f = a * 32 / (c > 0 ? c : 1) + b.tries++ * 40;
  if (g.rng.below(256) < f) {
    b.say.add("You get away.");
    b.outcome = Outcome::Ran;
    return;
  }
  b.say.add("You cannot get away.");
  foeActs(pack, g, b);
  endTurn(pack, g, b);
}

// What a won or lost battle leaves. A lost one costs nothing but the hearts:
// the team rests a little, so there is always a next try.
inline void afterBattle(const Pack& pack, Game& g, const Battle& b, uint8_t won[kItems]) {
  for (int i = 0; i < kItems; ++i) won[i] = 0;
  for (int i = 0; i < kTeam; ++i) {
    Creature& c = g.mine[i];
    if (c.ailment == static_cast<uint8_t>(Ailment::Muddle)) c.ailment = c.turns = 0;
  }
  if (b.outcome == Outcome::Lost) {
    for (int i = 0; i < kTeam; ++i) {
      Creature& c = g.mine[i];
      if (c.species == 0) continue;
      c.hearts = static_cast<uint16_t>((maxHearts(pack, c) + 1) / 2);
      c.ailment = c.turns = 0;
    }
  }
  if (b.outcome == Outcome::Won && b.kind == Foe::Reader) ++won[findItem(g.rng)];
  if (b.outcome == Outcome::Won && b.kind == Foe::Warden) {
    won[kFinePage] = 3;
    won[kStrongTea] = 1;
    won[kLantern] = 1;
    won[kLostChapter] = 1;
    g.sealed = static_cast<uint8_t>(b.place + 1);
    if (b.place + 1 < pack.places) {
      g.place = static_cast<uint8_t>(b.place + 1);
      g.at = g.place;
      g.walked = 0;
    }
    for (int i = 0; i < kTeam; ++i) {
      if (g.mine[i].species != 0) g.mine[i].hearts = static_cast<uint16_t>(maxHearts(pack, g.mine[i]));
    }
  }
  for (int i = 0; i < kItems; ++i) put(g, i, won[i]);
}

}  // namespace quill
