// Host test of Quillwild's rules, played with the pack it ships.
// GPL-3.0-or-later.
#include "logic.h"

#include <cstdio>
#include <cstring>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>

using namespace quill;

static int failures = 0;
static int checks = 0;
static void check(const bool ok, const char* what) {
  ++checks;
  if (!ok && ++failures <= 20) std::printf("  FAIL: %s\n", what);
}

static std::string texts[5];
static std::unique_ptr<Pack> load() {
  const char* names[] = {"types", "moves", "creatures", "places", "people"};
  auto pack = std::make_unique<Pack>();
  for (int i = 0; i < 5; ++i) {
    std::ifstream f(std::string("apps/quillwild/files/pack/") + names[i] + ".txt", std::ios::binary);
    std::stringstream s;
    s << f.rdbuf();
    texts[i] = s.str();
  }
  readTypes(*pack, texts[0].data());
  readMoves(*pack, texts[1].data());
  readCreatures(*pack, texts[2].data());
  readPlaces(*pack, texts[3].data());
  readPeople(*pack, texts[4].data());
  return pack;
}

static void testPack(const Pack& p) {
  check(complete(p), "the pack is complete");
  check(p.types == 13 && p.species == 59 && p.places == 9 && p.people == 16, "everything in it was read");
  bool got[kMaxSpecies + 1] = {};
  for (int i = 0; i < 3; ++i) got[starter(p, i)] = true;
  for (int i = 0; i < p.places; ++i) {
    const Place& a = p.place[i];
    check(a.wilds > 0 && a.foes > 0 && a.words[0] != '\0' && a.about[0] != '\0', "a place has all its parts");
    for (int k = 0; k < a.wilds; ++k) got[a.wild[k].id] = true;
    if (i > 0) check(a.low >= p.place[i - 1].low, "places get harder");
  }
  for (int n = 0; n < 3; ++n) {
    for (int i = 1; i <= p.species; ++i) {
      if (got[i] && p.of(i).into != 0) got[p.of(i).into] = true;
    }
  }
  for (int i = 1; i <= p.species; ++i) {
    const Species& s = p.of(i);
    check(s.name != nullptr && s.about[0] != '\0' && s.learns >= 2 && s.ease > 0, "a creature has all its parts");
    if (!got[i]) std::printf("  cannot be had: %s\n", s.name);
    check(got[i], "every creature can be had");
    bool hits = false;
    for (int k = 0; k < s.learns; ++k) hits |= s.learn[k].level <= 5 && p.mv(s.learn[k].move).power > 0;
    check(hits, "it can hit from the start");
  }
  check(std::strcmp(p.of(starter(p, 0)).name, "Agnite") == 0 && std::strcmp(p.of(starter(p, 2)).name, "Anoleaf") == 0,
        "the three to start with");
  const int fire = read::typeOf(p, "Fire"), wood = read::typeOf(p, "Wood");
  Species wooden;
  wooden.type[0] = static_cast<uint8_t>(wood);
  wooden.type[1] = kNoType;
  check(effectiveness(p, fire, wooden) == 200, "fire burns wood");
}

static void testBadPack() {
  // Nothing a pack says may break the game.
  char types[] = "A|B|A\nB\n\n# x\nC|A B C|";
  char moves[] = "0|x\n1|Hit|A|strike|40|100|-|0\n999|y|A|strike|1|1|-|0\n2|Odd|nothing|what|900|0|what|900\n3";
  char creatures[] = "1|One|A|-|50 50 50 50 50|100|2|5|1:1 1:77 2:2|hello\n2|Two|B|C|1|0|99|1|x|\n3|Three|||||||1:2|";
  char places[] = "P|0|9-2|W|A|1:5 9:9|2:3|about|words\nEmpty|3|1-2|W|A||||\n";
  auto p = std::make_unique<Pack>();
  readTypes(*p, types);
  readMoves(*p, moves);
  readCreatures(*p, creatures);
  readPlaces(*p, places);
  check(p->types == 3 && p->type[2].strong == 7, "types");
  check(p->mv(2).power == 200 && p->mv(2).accuracy == 1, "numbers are kept in bounds");
  check(p->of(1).learns == 2 && p->of(2).into == 0, "missing moves and creatures are left out");
  check(p->places == 1 && p->place[0].wilds == 1 && p->place[0].high >= p->place[0].low, "a place without creatures is left out");
  Rng rng{7};
  for (int i = 0; i < 300; ++i) {
    auto g = std::make_unique<Game>();
    g->rng = rng;
    begin(*g, *p, 1);
    Battle b;
    startBattle(*p, *g, b, Event{Meet::Wild, static_cast<uint8_t>(1 + i % 3), 9, 0});
    for (int t = 0; t < 60 && b.outcome == Outcome::Going; ++t) playMove(*p, *g, b, rng.below(kSlots));
    rng = g->rng;
    check(b.say.n < static_cast<int>(sizeof b.say.buf), "the text fits");
  }
}

static void testLog() {
  const std::string log = "{\"doc\":\"1\",\"start\":5,\"secs\":900,\"tz\":0}\n{\"secs\": 60}\nbroken\n{\"secs\":7";
  uint32_t secs = 0;
  const int n = readLog(log.data(), static_cast<int>(log.size()), secs);
  check(secs == 960, "seconds of whole lines");
  check(n == static_cast<int>(log.rfind('\n')) + 1, "the last line waits until it is whole");
}

static void testCreature(const Pack& p) {
  Rng rng{5};
  Creature c = make(p, 1, 5, rng);
  check(c.hearts == maxHearts(p, c) && c.level == 5, "made whole");
  check(offer(p, c) == 0, "nothing to learn yet");
  gain(p, c, xpAt(10) - c.xp);
  check(c.level == 10, "level 10");
  int learned = 0;
  while (const int m = offer(p, c)) {
    learnIn(p, c, m, freeSlot(c) >= 0 ? freeSlot(c) : 0);
    check(++learned < 10, "offers end");
  }
  check(learned == 1, "the move of level 10");
  gain(p, c, xpAt(13) - c.xp);
  const int m = offer(p, c);
  check(m != 0, "one more");
  skipOffer(p, c, m);
  check(offer(p, c) == 0, "not offered again");
  gain(p, c, xpAt(24) - c.xp);
  check(readyToGrow(p, c), "ready to grow");
  grow(p, c);
  check(c.species == 2 && c.hearts <= maxHearts(p, c), "grown");
  gain(p, c, 100000000);
  check(c.level == kTopLevel && gain(p, c, 5) == 0, "the top level");
  c.hearts = 0;
  check(canUse(p, c, kLantern) && !canUse(p, c, kTea), "a lantern wakes, tea does not");
  use(p, c, kLantern);
  check(c.hearts == (maxHearts(p, c) + 1) / 2, "half its hearts");
}

static void testPages(const Pack& p) {
  Rng rng{99};
  auto rate = [&](const int species, const int page, const int part, const Ailment a) {
    int n = 0;
    for (int i = 0; i < 4000; ++i) {
      Creature c = make(p, species, 10, rng);
      c.hearts = static_cast<uint16_t>(maxHearts(p, c) * part / 100 + 1);
      c.ailment = static_cast<uint8_t>(a);
      n += offerWorks(p, c, page, rng) ? 1 : 0;
    }
    return n / 40;
  };
  const int whole = rate(42, kPlainPage, 99, Ailment::None), weak = rate(42, kPlainPage, 20, Ailment::None);
  std::printf("  a common creature: whole %d%%, weak %d%%, weak and asleep %d%%, fine page %d%%; a grown one, weak: %d%%, gilt %d%%\n",
              whole, weak, rate(42, kPlainPage, 20, Ailment::Sleep), rate(42, kFinePage, 20, Ailment::None),
              rate(3, kPlainPage, 20, Ailment::None), rate(3, kGiltPage, 20, Ailment::None));
  check(whole < weak && whole > 10 && weak > 50, "weaker is easier");
}

static void testMend(const Pack& p) {
  auto g = std::make_unique<Game>();
  begin(*g, p, 1);
  g->mine[0].species = 79;  // not in the pack
  g->mine[kTeam + 3] = make(p, 9, 12, g->rng);
  g->mine[kTeam + 3].moves[0] = 159;
  g->mine[kTeam + 3].hearts = 60000;
  g->event[g->events++] = Event{Meet::Reader, 200, 9, 0};
  g->event[g->events++] = Event{Meet::Wild, 9, 9, 50};
  g->place = 77;
  g->at = 99;
  check(mend(*g, p), "someone is left");
  check(g->mine[0].species == 9 && g->mine[0].moves[0] != 159 && g->mine[0].hearts == maxHearts(p, g->mine[0]), "mended");
  check(g->events == 1 && g->place == p.places - 1 && g->at == g->place, "events and place");
  g->mine[0] = Creature{};
  check(!mend(*g, p), "nobody left");
}

static int bestMove(const Pack& p, Game& g, Battle& b) {
  int best = 0, most = -1;
  for (int i = 0; i < kSlots; ++i) {
    const int v = g.mine[b.out].moves[i] == 0 ? -1 : expected(p, sideOf(g, b, true), sideOf(g, b, false), g.mine[b.out].moves[i]);
    if (v > most) most = v, best = i;
  }
  return best;
}
static int bestOut(const Pack& p, Game& g, Battle& b) {
  int best = -1, most = -100000;
  for (int i = 0; i < kTeam; ++i) {
    if (g.mine[i].species == 0 || g.mine[i].hearts == 0) continue;
    const Species& foe = p.of(b.team[b.foe].species);
    const int v = g.mine[i].level * 4 + effectiveness(p, p.of(g.mine[i].species).type[0], foe) / 5 -
                  effectiveness(p, foe.type[0], p.of(g.mine[i].species)) / 5;
    if (v > most) most = v, best = i;
  }
  return best;
}

static void invariants(const Pack& p, const Game& g) {
  bool gap = false;
  for (int i = 0; i < kTeam; ++i) {
    const Creature& c = g.mine[i];
    if (c.species == 0) {
      gap = true;
      continue;
    }
    check(!gap, "the team has no gaps");
    check(c.hearts <= maxHearts(p, c), "no more hearts than it has");
    check(p.of(c.species).name != nullptr && c.level >= 1 && c.level <= kTopLevel, "a real creature");
  }
  check(g.events <= kMaxEvents && g.place < p.places && g.at <= g.place, "a place and events");
}

struct Report {
  int minutes[kMaxPlaces] = {};  // read when each warden was beaten
  int level[kMaxPlaces] = {};
  int tries[kMaxPlaces] = {};
  int turns = 0, battles = 0, lost = 0;
  bool done = false;
};

// Plays the island the way a reader might: reads for a while, takes what comes,
// asks creatures to join, tries the warden when there.
static Report play(const Pack& p, const uint32_t seed, const int first, const int session, const bool fights) {
  Report r;
  auto g = std::make_unique<Game>();
  g->rng.state = seed;
  begin(*g, p, starter(p, first));
  auto battle = [&](Battle& b) {
    ++r.battles;
    int t = 0;
    for (; t < 400 && b.outcome == Outcome::Going; ++t) {
      if (b.choose) {
        playSwap(p, *g, b, bestOut(p, *g, b));
        continue;
      }
      Creature& foe = b.team[b.foe];
      Creature& me = g->mine[b.out];
      if (b.kind == Foe::Wild && !bit(g->have, foe.species) && foe.hearts * 2 < maxHearts(p, foe) && g->bag[kPlainPage] > 0) {
        playPage(p, *g, b, kPlainPage);
        continue;
      }
      if (b.kind == Foe::Warden && me.hearts * 3 < maxHearts(p, me)) {
        const int item = g->bag[kStrongTea] > 0 ? kStrongTea : g->bag[kTea] > 0 && maxHearts(p, me) < 100 ? kTea : -1;
        if (item >= 0) {
          playItem(p, *g, b, item, b.out);
          continue;
        }
      }
      playMove(p, *g, b, bestMove(p, *g, b));
    }
    check(t < 400, "a battle ends");
    r.turns += t;
    r.lost += b.outcome == Outcome::Lost ? 1 : 0;
    uint8_t won[kItems];
    afterBattle(p, *g, b, won);
    invariants(p, *g);
  };
  for (int visit = 0; visit < 600 && !finished(*g, p); ++visit) {
    Walk w;
    readFor(*g, p, session, w);
    invariants(p, *g);
    while (g->events > 0) {
      const Event e = g->event[0];
      dropEvent(*g);
      if (!fights) continue;
      Battle b;
      startBattle(p, *g, b, e);
      battle(b);
    }
    for (int i = 0; i < kTeam; ++i) {
      Creature& c = g->mine[i];
      if (c.species == 0) continue;
      while (const int m = offer(p, c)) {
        int slot = freeSlot(c), least = 1000;
        for (int k = 0; slot < 0 && k < kSlots; ++k) least = p.mv(c.moves[k]).power < least ? p.mv(c.moves[k]).power : least;
        for (int k = 0; slot < 0 && k < kSlots; ++k) slot = p.mv(c.moves[k]).power == least ? k : -1;
        if (p.mv(m).power > least || freeSlot(c) >= 0) learnIn(p, c, m, slot);
        else skipOffer(p, c, m);
      }
      while (readyToGrow(p, c)) grow(p, c);
    }
    if (wardenWaits(*g, p) && firstAwake(*g) >= 0) {
      const int at = g->place;
      ++r.tries[at];
      Battle b;
      startWarden(p, *g, b);
      battle(b);
      if (g->sealed > at) {
        r.minutes[at] = static_cast<int>(g->minutes);
        r.level[at] = g->mine[0].level;
      }
    }
  }
  r.done = finished(*g, p);
  g->check = checksum(*g);
  check(sound(*g), "saved and read back");
  g->bag[0] ^= 1;
  check(!sound(*g), "a damaged save is noticed");
  return r;
}

static void testIsland(const Pack& p) {
  for (const bool fights : {true, false}) {
    Report sum;
    const int n = 60;
    int done = 0;
    for (int i = 0; i < n; ++i) {
      const Report r = play(p, 1000 + static_cast<uint32_t>(i) * 77, i % 3, i % 2 == 0 ? 20 : 45, fights);
      done += r.done ? 1 : 0;
      for (int k = 0; k < p.places; ++k) {
        sum.minutes[k] += r.minutes[k];
        sum.level[k] += r.level[k];
        sum.tries[k] += r.tries[k];
      }
      sum.turns += r.turns;
      sum.battles += r.battles;
      sum.lost += r.lost;
    }
    std::printf("  %s: %d of %d finish; %.1f turns a battle, %d%% lost\n", fights ? "plays everything" : "only reads", done, n,
                1.0 * sum.turns / (sum.battles + 1), sum.lost * 100 / (sum.battles + 1));
    for (int k = 0; k < p.places; ++k) {
      std::printf("    %-18s %4d min  level %2d  %.1f tries\n", p.place[k].name, sum.minutes[k] / n, sum.level[k] / n, 1.0 * sum.tries[k] / n);
    }
    check(done == n, "every island can be finished");
  }
}

int main() {
  const auto pack = load();
  testPack(*pack);
  testBadPack();
  testLog();
  testCreature(*pack);
  testPages(*pack);
  testMend(*pack);
  testIsland(*pack);
  std::printf("quillwild: %d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
