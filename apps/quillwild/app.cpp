// Quillwild: a creature-collecting game that you play by reading. The minutes
// in the reader's own log are the steps you take across the island. Everything
// in it comes from text files and pictures on the card (see about.html), so it
// can be changed there. The rules are in logic.h. GPL-3.0-or-later.
#include "kit.h"
#include "logic.h"

namespace {

using namespace quill;

constexpr char kLog[] = "/.crosspoint/reading_sessions.jsonl";
constexpr int kArt = 192;  // a picture's side, in dots
constexpr int kArtBytes = kArt / 8 * kArt;

Pack pack;
Game game;
Battle battle;
char texts[34000];
char scratch[2 * kArtBytes + 64];

// ---- Files ----------------------------------------------------------------------

// A file of the pack: from mypack, which updates never touch, or else pack.
int loadPack(const char* name, void* out, const int cap) {
  ui::Str<64> p;
  p.add("mypack/").add(name);
  int n = store::load(p.c_str(), out, static_cast<unsigned>(cap));
  if (n > 0) return n;
  p.clear().add("pack/").add(name);
  n = store::load(p.c_str(), out, static_cast<unsigned>(cap));
  return n;
}

bool openPack() {
  static const char* const kNames[] = {"types.txt", "moves.txt", "creatures.txt", "places.txt", "people.txt"};
  void (*const kRead[])(Pack&, char*) = {readTypes, readMoves, readCreatures, readPlaces, readPeople};
  int at = 0;
  for (int i = 0; i < 5; ++i) {
    const int room = static_cast<int>(sizeof texts) - at - 1;
    const int n = loadPack(kNames[i], texts + at, room);
    if (n <= 0 || n >= room) return false;
    texts[at + n] = '\0';
    kRead[i](pack, texts + at);
    at += n + 1;
  }
  return complete(pack);
}

// A creature's picture: front or back, cut from its file of both.
struct Picture {
  int of = 0;
  bool good = false;
  uint8_t bits[kArtBytes];
};
Picture front;
Picture back;

void loadPicture(Picture& p, const int species, const bool behind) {
  if (p.of == species) return;
  p.of = species;
  p.good = false;
  ui::Str<32> name;
  name.add("art/").add(species).add(".pbm");
  const int n = loadPack(name.c_str(), scratch, sizeof scratch);
  static const char kHead[] = "P4\n384 192\n";
  constexpr int kHeadLen = sizeof kHead - 1;
  if (n != kHeadLen + 2 * kArtBytes) return;
  for (int i = 0; i < kHeadLen; ++i) {
    if (scratch[i] != kHead[i]) return;
  }
  constexpr int kRow = kArt / 8;
  for (int y = 0; y < kArt; ++y) {
    deck_memcpy(p.bits + y * kRow, scratch + kHeadLen + y * 2 * kRow + (behind ? kRow : 0), kRow);
  }
  p.good = true;
}

void picture(const int x, const int y, const int species, const bool behind = false) {
  Picture& p = behind ? back : front;
  loadPicture(p, species, behind);
  const ui::Rect r{x, y, kArt, kArt};
  if (p.good) {
    ui::picture(r, p.bits, kArt, kArt);
  } else {
    ui::frame(r, DSN_COLOR_BLACK, 2, 12);
    ui::text(r, pack.of(species).name, DSN_FONT_SMALL, DSN_ALIGN_CENTER, 2);
  }
}

// Two files in turn, so that one is whole whatever happens during a save.
void save() {
  ++game.sequence;
  game.check = checksum(game);
  store::save((game.sequence & 1) != 0 ? "quillwild.sav" : "quillwild2.sav", &game, sizeof game);
}

bool load() {
  static Game other;
  const auto whole = [](const char* name, Game& g) {
    return store::load(name, &g, sizeof g) == static_cast<int>(sizeof g) && sound(g);
  };
  const bool a = whole("quillwild.sav", game);
  const bool b = whole("quillwild2.sav", other);
  if (b && (!a || other.sequence > game.sequence)) game = other;
  if (!a && !b) game = Game{};
  return a || b;
}

int readLogAt(const uint32_t at, char* out, const int cap) {
  return dsn_fs_read_at(kLog, sizeof kLog - 1, at, out, static_cast<uint32_t>(cap));
}

uint32_t logEnd() {
  char c;
  uint32_t lo = 0;
  uint32_t step = 1U << 24;
  for (; step != 0; step >>= 1) {
    if (readLogAt(lo + step - 1, &c, 1) == 1) lo += step;
  }
  return lo;
}

// Seconds read since the last look.
uint32_t newSeconds() {
  char c;
  if (game.logAt > 0 && readLogAt(game.logAt - 1, &c, 1) != 1) {
    // The log was cleared or begun again.
    game.logAt = logEnd();
    return 0;
  }
  uint32_t seconds = 0;
  for (;;) {
    const int n = readLogAt(game.logAt, scratch, 4096);
    if (n <= 0) break;
    int used = readLog(scratch, n, seconds);
    if (used == 0) {
      if (n < 4096) break;  // a line still being written
      used = n;             // no line of the log is this long
    }
    game.logAt += static_cast<uint32_t>(used);
  }
  return seconds;
}

// ---- Pieces of screens ----------------------------------------------------------------

constexpr int kIdMove = 100;
constexpr int kIdItem = 200;
constexpr int kIdMine = 300;
constexpr int kIdSpecies = 400;
constexpr int kIdPlace = 500;
enum : int { kMeet = 1, kWarden, kTeamId, kBag, kGuide, kMap, kRun, kPage, kGo, kRest, kFirst, kAway, kFree, kGrowNow, kUse, kSkip };

Creature& lead() { return game.mine[0]; }
const char* speciesName(const Creature& c) { return pack.of(c.species).name; }

const char* typesOf(const Species& s) {
  static ui::Str<40> t;
  t.clear().add(pack.type[s.type[0]].name);
  if (s.type[1] != kNoType) t.add(", ").add(pack.type[s.type[1]].name);
  return t.c_str();
}

const char* ailmentName(const int a) {
  static const char* const kNames[] = {"", "poisoned", "burned", "asleep", "snared", "muddled"};
  return kNames[clamp(a, 0, 5)];
}

void bar(const ui::Rect& r, const int value, const int most) {
  ui::frame(r, DSN_COLOR_BLACK, 2, 4);
  int w = most > 0 ? (r.w - 8) * value / most : 0;
  if (value > 0 && w < 3) w = 3;
  if (w > 0) ui::fill(ui::Rect{r.x + 4, r.y + 4, w, r.h - 8}, DSN_COLOR_BLACK);
}

// Name, level, hearts and ailment in a box 124 high.
void status(const int x, const int y, const int w, const Creature& c) {
  ui::text(ui::Rect{x, y, w, 38}, speciesName(c), DSN_FONT_BODY, DSN_ALIGN_LEFT, 1, DSN_TEXT_BOLD);
  ui::Str<64> s;
  s.add("Level ").add(c.level);
  if (c.hearts == 0) {
    s.add(", fainted");
  } else if (c.ailment != 0) {
    s.add(", ").add(ailmentName(c.ailment));
  }
  ui::text(ui::Rect{x, y + 38, w, 30}, s.c_str(), DSN_FONT_SMALL, DSN_ALIGN_LEFT);
  const int most = maxHearts(pack, c);
  bar(ui::Rect{x, y + 72, w, 20}, c.hearts, most);
  s.clear().add(c.hearts).add(" / ").add(most).add(" hearts");
  ui::text(ui::Rect{x, y + 94, w, 30}, s.c_str(), DSN_FONT_SMALL, DSN_ALIGN_LEFT);
}

const char* effectSaid(const Move& m) {
  static ui::Str<96> s;
  s.clear();
  static const char* const kDoes[] = {"",
                                      "poisons",
                                      "burns",
                                      "sends to sleep",
                                      "snares",
                                      "muddles",
                                      "gives back hearts",
                                      "takes hearts for itself",
                                      "raises might",
                                      "raises guard",
                                      "raises spirit",
                                      "raises speed",
                                      "lowers their might",
                                      "lowers their guard",
                                      "lowers their spirit",
                                      "lowers their speed"};
  s.add(pack.type[m.type].name);
  if (m.power > 0) s.add(m.kind == Kind::Strike ? ", might " : ", spirit ").add(m.power);
  if (m.effect != Effect::None) {
    s.add(", ").add(kDoes[static_cast<int>(m.effect)]);
    if (m.power > 0 && m.chance < 100) s.add(" (").add(m.chance).add("%)");
  }
  return s.c_str();
}

// "2 Tea, a Lantern": what was found.
template <unsigned N>
bool addItems(ui::Str<N>& s, const uint8_t* n) {
  bool any = false;
  for (int i = 0; i < kItems; ++i) {
    if (n[i] == 0) continue;
    if (any) s.add(", ");
    any = true;
    s.add(n[i]).add(" ").add(n[i] == 1 ? kItem[i].name : kItem[i].many);
  }
  return any;
}

// ---- New moves and growing up ----------------------------------------------------------

int viewed = 0;  // which of game.mine
int newMove = 0;

void drawForget() {
  const Creature& c = game.mine[viewed];
  kit::begin("A NEW MOVE");
  ui::Str<160> s;
  s.add(speciesName(c)).add(" can learn ").add(pack.mv(newMove).name).add(", but it knows four moves. Which should it forget?");
  ui::text(ui::Rect{kit::kMargin, 84, kit::inner(), 120}, s.c_str(), DSN_FONT_BODY, DSN_ALIGN_LEFT, 4);
  ui::frame(ui::Rect{kit::kMargin, 212, kit::inner(), 80}, DSN_COLOR_BLACK, 2, 8);
  ui::text(ui::Rect{kit::kMargin + 12, 218, kit::inner() - 24, 36}, pack.mv(newMove).name, DSN_FONT_BODY, DSN_ALIGN_LEFT, 1, DSN_TEXT_BOLD);
  ui::text(ui::Rect{kit::kMargin + 12, 254, kit::inner() - 24, 32}, effectSaid(pack.mv(newMove)), DSN_FONT_SMALL, DSN_ALIGN_LEFT);
  for (int i = 0; i < kSlots; ++i) {
    const ui::Rect r{kit::kMargin, 312 + i * 84, kit::inner(), 80};
    const Move& m = pack.mv(c.moves[i]);
    ui::text(ui::Rect{r.x + 12, r.y + 6, r.w - 24, 36}, m.name, DSN_FONT_BODY, DSN_ALIGN_LEFT);
    ui::text(ui::Rect{r.x + 12, r.y + 42, r.w - 24, 32}, effectSaid(m), DSN_FONT_SMALL, DSN_ALIGN_LEFT);
    ui::fill(ui::Rect{r.x, r.y + r.h, r.w, 1}, DSN_COLOR_BLACK);
    kit::pick(r, kIdMove + i);
  }
  const kit::Choice c2[] = {{"Do not learn it", kSkip, false}};
  kit::footer(c2, 1);
}

const char* growTitle;
const char* growText;
int growPicture = 0;
const char* growYes;
const char* growNo;
void drawGrow() {
  kit::begin(growTitle);
  picture((ui::width() - kArt) / 2, 110, growPicture);
  const kit::Choice c[] = {{growYes, 0, true}, {growNo, 1, false}};
  const int y = kit::footer(c, growNo != nullptr ? 2 : 1);
  ui::text(ui::Rect{kit::kMargin, 320, kit::inner(), y - 340}, growText, DSN_FONT_BODY, DSN_ALIGN_CENTER, 9);
}
// tell() with a creature's picture.
int show(const int species, const char* title, const char* text, const char* yes = "OK", const char* no = nullptr) {
  growPicture = species;
  growTitle = title;
  growText = text;
  growYes = yes;
  growNo = no;
  kit::focus = 0;
  int a = kit::kNothing;
  while (a == kit::kNothing) a = kit::ask(drawGrow);
  kit::focus = 0;
  return a;
}

void growUp(const int which) {
  Creature& c = game.mine[which];
  ui::Str<320> s;
  const int into = pack.of(c.species).into;
  s.add(speciesName(c)).add(" is ready to grow into ").add(pack.of(into).name).add(". Shall it?");
  if (show(c.species, "SOMETHING STIRS", s.c_str(), "Yes", "Not now") != 0) {
    c.stays = 1;
    save();
    return;
  }
  s.clear().add(speciesName(c)).add(" has grown into ").add(pack.of(into).name).add("!\n\n").add(pack.of(into).about);
  grow(pack, c);
  mark(game.seen, c.species);
  mark(game.have, c.species);
  save();
  kit::finish = true;
  show(c.species, "IT HAS GROWN", s.c_str());
}

// Whatever levels brought: moves first, then growing up.
void settleTeam() {
  for (int i = 0; i < kTeam; ++i) {
    Creature& c = game.mine[i];
    if (c.species == 0) continue;
    while (const int m = offer(pack, c)) {
      if (const int slot = freeSlot(c); slot >= 0) {
        learnIn(pack, c, m, slot);
        save();
        ui::Str<160> s;
        s.add(speciesName(c)).add(" has learned ").add(pack.mv(m).name).add(".\n\n").add(effectSaid(pack.mv(m)));
        show(c.species, "A NEW MOVE", s.c_str());
        continue;
      }
      viewed = i;
      newMove = m;
      kit::focus = 0;
      const int a = kit::ask(drawForget);
      if (a >= kIdMove && a < kIdMove + kSlots) {
        learnIn(pack, c, m, a - kIdMove);
      } else if (a == kSkip || a == kit::kBack) {
        skipOffer(pack, c, m);
      } else {
        continue;
      }
      save();
      kit::focus = 0;
    }
    while (readyToGrow(pack, c)) growUp(i);
  }
}

// ---- The team and the rest --------------------------------------------------------------

const char* mineLine(const int i) {
  static ui::Str<40> s;
  const Creature& c = game.mine[i];
  s.clear().add("Lv ").add(c.level).add("  ");
  if (c.ailment != 0 && c.hearts > 0) {
    s.add(ailmentName(c.ailment));
  } else {
    s.add(c.hearts).add("/").add(maxHearts(pack, c));
  }
  return s.c_str();
}

const char* pickTitle;
const char* pickNote;
bool pickRest = false;
void drawTeam() {
  kit::begin(pickTitle);
  const int n = teamSize(game);
  const int step = 82;
  for (int i = 0; i < n; ++i) {
    const ui::Rect r{kit::kMargin, 84 + i * step, kit::inner(), step - 4};
    const Creature& c = game.mine[i];
    ui::text(ui::Rect{r.x + 8, r.y + 2, 210, 40}, speciesName(c), DSN_FONT_BODY, DSN_ALIGN_LEFT, 1, DSN_TEXT_BOLD);
    ui::text(ui::Rect{r.x + 8, r.y + 42, 210, 30}, typesOf(pack.of(c.species)), DSN_FONT_SMALL, DSN_ALIGN_LEFT);
    ui::text(ui::Rect{r.x + 222, r.y + 6, r.w - 230, 32}, c.hearts > 0 ? mineLine(i) : "Fainted", DSN_FONT_SMALL, DSN_ALIGN_RIGHT);
    bar(ui::Rect{r.x + 222, r.y + 46, r.w - 230, 18}, c.hearts, maxHearts(pack, c));
    ui::fill(ui::Rect{r.x, r.y + r.h, r.w, 1}, DSN_COLOR_BLACK);
    kit::pick(r, kIdMine + i);
  }
  int y = 84 + n * step + 8;
  if (pickRest && stored(game) > 0) {
    ui::Str<40> s;
    s.add("The others (").add(stored(game)).add(")");
    const kit::Choice c[] = {{s.c_str(), kRest, false}};
    kit::footer(c, 1);
  }
  if (pickNote != nullptr) {
    ui::text(ui::Rect{kit::kMargin, y, kit::inner(), 60}, pickNote, DSN_FONT_SMALL, DSN_ALIGN_CENTER, 2);
  }
}

// Picks one of the team; -1: none.
int pickMine(const char* title, const char* note) {
  pickTitle = title;
  pickNote = note;
  pickRest = false;
  kit::focus = 0;
  for (;;) {
    const int a = kit::ask(drawTeam);
    if (a >= kIdMine && a < kIdMine + kTeam) return a - kIdMine;
    if (a == kit::kBack) return -1;
  }
}

void drawDetail() {
  const Creature& c = game.mine[viewed];
  const Species& s = pack.of(c.species);
  kit::begin(s.name);
  picture(kit::kMargin, 80, c.species);
  const int x = 232;
  const int w = ui::width() - x - kit::kMargin;
  ui::Str<96> t;
  t.add("Level ").add(c.level);
  ui::text(ui::Rect{x, 80, w, 36}, t.c_str(), DSN_FONT_BODY, DSN_ALIGN_LEFT, 1, DSN_TEXT_BOLD);
  ui::text(ui::Rect{x, 116, w, 28}, typesOf(s), DSN_FONT_SMALL, DSN_ALIGN_LEFT);
  bar(ui::Rect{x, 150, w, 18}, c.hearts, maxHearts(pack, c));
  t.clear().add(c.hearts).add(" / ").add(maxHearts(pack, c)).add(c.ailment != 0 ? "" : " hearts");
  if (c.ailment != 0) t.add(", ").add(ailmentName(c.ailment));
  ui::text(ui::Rect{x, 170, w, 28}, t.c_str(), DSN_FONT_SMALL, DSN_ALIGN_LEFT);
  t.clear().add("Might ").add(statOf(pack, c, kStrike)).add("   Guard ").add(statOf(pack, c, kGuard));
  ui::text(ui::Rect{x, 200, w, 28}, t.c_str(), DSN_FONT_SMALL, DSN_ALIGN_LEFT);
  t.clear().add("Spirit ").add(statOf(pack, c, kSpirit)).add("   Speed ").add(statOf(pack, c, kSpeed));
  ui::text(ui::Rect{x, 228, w, 28}, t.c_str(), DSN_FONT_SMALL, DSN_ALIGN_LEFT);
  int y = 280;
  for (const uint8_t id : c.moves) {
    const Move& m = pack.mv(id);
    if (m.name == nullptr) continue;
    ui::text(ui::Rect{kit::kMargin, y, kit::inner(), 34}, m.name, DSN_FONT_BODY, DSN_ALIGN_LEFT);
    ui::text(ui::Rect{kit::kMargin, y + 34, kit::inner(), 28}, effectSaid(m), DSN_FONT_SMALL, DSN_ALIGN_LEFT);
    ui::fill(ui::Rect{kit::kMargin, y + 64, kit::inner(), 1}, DSN_COLOR_BLACK);
    y += 70;
  }
  const bool team = viewed < kTeam;
  kit::Choice b[4];
  int n = 0;
  if (s.into != 0 && c.level >= s.intoLevel) b[n++] = {"Grow", kGrowNow, false};
  if (team && viewed > 0) b[n++] = {"First", kFirst, true};
  if (!team || teamSize(game) > 1) b[n++] = {team ? "Put away" : "To team", kAway, false};
  if (!team || teamSize(game) > 1) b[n++] = {"Let go", kFree, false};
  const int top = n > 0 ? kit::footer(b, n) : kit::bottom();
  if (c.level < kTopLevel) {
    t.clear().add(static_cast<int>(xpAt(c.level + 1) - c.xp)).add(" experience to level ").add(c.level + 1);
    ui::text(ui::Rect{kit::kMargin, y + 4, kit::inner(), 28}, t.c_str(), DSN_FONT_SMALL, DSN_ALIGN_LEFT);
  }
  if (top - y - 40 > 30) {
    ui::text(ui::Rect{kit::kMargin, y + 34, kit::inner(), top - y - 42}, s.about, DSN_FONT_SMALL, DSN_ALIGN_LEFT, 4);
  }
}

// Answers when the creature moved or left, or on Back.
void detail(const int which) {
  viewed = which;
  kit::focus = 0;
  for (;;) {
    const int a = kit::ask(drawDetail);
    Creature& c = game.mine[viewed];
    if (a == kit::kBack) return;
    if (a == kGrowNow) {
      c.stays = 0;
      growUp(viewed);
      continue;
    }
    if (a == kFirst) {
      swap(game, 0, viewed);
      save();
      return;
    }
    if (a == kAway) {
      if (viewed < kTeam) {
        int to = -1;
        for (int i = kTeam; to < 0 && i < kKept; ++i) {
          if (game.mine[i].species == 0) to = i;
        }
        if (to < 0) {
          kit::tell("NO ROOM", "There is no room with the others. Let one go first.");
          continue;
        }
        swap(game, viewed, to);
      } else if (teamSize(game) < kTeam) {
        swap(game, viewed, teamSize(game));
      } else {
        const int out = pickMine("WHO STAYS BEHIND?", nullptr);
        if (out < 0) continue;
        swap(game, viewed, out);
      }
      closeGaps(game);
      save();
      return;
    }
    if (a == kFree) {
      ui::Str<120> s;
      s.add("Let ").add(speciesName(c)).add(" go? It will not come back.");
      if (show(c.species, "LET IT GO", s.c_str(), "Keep it", "Let it go") == 1) {
        c = Creature{};
        closeGaps(game);
        save();
        return;
      }
    }
  }
}

kit::List restList;
const char* restName(const int i) { return speciesName(game.mine[kTeam + i]); }
const char* restValue(const int i) { return mineLine(kTeam + i); }
void drawRest() {
  kit::begin("THE OTHERS");
  restList.count = stored(game);
  restList.draw(84, kit::bottom() - 8, restName, restValue, kIdMine + kTeam);
}

void teamScreen() {
  int focus = 0;
  for (;;) {
    pickTitle = "YOUR TEAM";
    pickNote = "The first one goes out first and learns the most as you read.";
    pickRest = true;
    kit::focus = focus;
    int a = kit::ask(drawTeam);
    focus = kit::focus;
    if (a == kit::kBack) return;
    if (a == kRest) {
      kit::focus = 0;
      while (stored(game) > 0 && (a = kit::ask(drawRest)) != kit::kBack) {
        if (restList.turn(a)) continue;
        if (a >= kIdMine + kTeam) {
          detail(a - kIdMine);
          kit::focus = 0;
        }
      }
      settleTeam();
    } else if (a >= kIdMine) {
      detail(a - kIdMine);
      settleTeam();
    }
  }
}

// ---- The bag -------------------------------------------------------------------------------

bool onlyPages = false;
bool inBattle = false;
void drawBag() {
  kit::begin(onlyPages ? "OFFER A PAGE" : "YOUR BAG");
  int y = 84;
  for (int i = 0; i < kItems; ++i) {
    if (game.bag[i] == 0 || (onlyPages && !isPage(i)) || (inBattle && !onlyPages && isPage(i))) continue;
    const ui::Rect r{kit::kMargin, y, kit::inner(), 80};
    ui::Str<16> n;
    n.add("x ").add(game.bag[i]);
    ui::text(ui::Rect{r.x + 8, r.y + 4, r.w - 100, 38}, kItem[i].name, DSN_FONT_BODY, DSN_ALIGN_LEFT);
    ui::text(ui::Rect{r.x + r.w - 88, r.y + 4, 80, 38}, n.c_str(), DSN_FONT_BODY, DSN_ALIGN_RIGHT);
    ui::text(ui::Rect{r.x + 8, r.y + 44, r.w - 16, 30}, kItem[i].about, DSN_FONT_SMALL, DSN_ALIGN_LEFT);
    ui::fill(ui::Rect{r.x, r.y + r.h, r.w, 1}, DSN_COLOR_BLACK);
    kit::pick(r, kIdItem + i);
    y += 84;
  }
  if (y == 84) {
    ui::text(ui::Rect{kit::kMargin, 120, kit::inner(), 200},
             onlyPages ? "You have no pages left. You find more as you read." : "Nothing here. You find things as you read.",
             DSN_FONT_BODY, DSN_ALIGN_CENTER, 4);
  }
}

// Which of the team takes an item, or -1.
int pickFor(const int item) {
  ui::Str<96> s;
  s.add(kItem[item].name).add(": ").add(kItem[item].about);
  for (;;) {
    const int who = pickMine("FOR WHOM?", s.c_str());
    if (who < 0) return -1;
    if (canUse(pack, game.mine[who], item)) return who;
    ui::Str<96> t;
    t.add(speciesName(game.mine[who])).add(" has no use for it now.");
    kit::tell("NOT NOW", t.c_str());
  }
}

void bagScreen() {
  onlyPages = inBattle = false;
  kit::focus = 0;
  for (;;) {
    const int a = kit::ask(drawBag);
    if (a == kit::kBack) return;
    if (a < kIdItem || a >= kIdItem + kItems) continue;
    const int item = a - kIdItem;
    if (isPage(item)) {
      kit::tell(kItem[item].name, "Offer it to a wild creature during a battle. It is more likely to come along when it is weak, "
                                  "asleep or unwell.");
      continue;
    }
    const int who = pickFor(item);
    if (who >= 0) {
      --game.bag[item];
      use(pack, game.mine[who], item);
      save();
      settleTeam();
    }
    kit::focus = 0;
  }
}

// ---- The guide ----------------------------------------------------------------------------------

kit::List guideList;
const char* guideName(const int i) {
  static ui::Str<48> s;
  s.clear().add(i + 1).add("  ").add(bit(game.seen, i + 1) && pack.of(i + 1).name != nullptr ? pack.of(i + 1).name : "?");
  return s.c_str();
}
const char* guideValue(const int i) { return bit(game.have, i + 1) ? "Yours" : bit(game.seen, i + 1) ? "Seen" : ""; }
void drawGuide() {
  ui::Str<24> s;
  s.add(countBits(game.have, pack.species)).add(" / ").add(pack.species);
  kit::begin("GUIDE", s.c_str());
  guideList.count = pack.species;
  guideList.draw(84, kit::bottom() - 8, guideName, guideValue, kIdSpecies + 1);
}
int shownSpecies = 0;
void drawSpecies() {
  const Species& s = pack.of(shownSpecies);
  kit::begin(s.name);
  picture(kit::kMargin, 84, shownSpecies);
  loadPicture(back, shownSpecies, true);
  picture(ui::width() - kit::kMargin - kArt, 84, shownSpecies, true);
  ui::Str<200> t;
  t.add(typesOf(s));
  ui::text(ui::Rect{kit::kMargin, 290, kit::inner(), 36}, t.c_str(), DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
  ui::text(ui::Rect{kit::kMargin, 336, kit::inner(), 150}, s.about, DSN_FONT_BODY, DSN_ALIGN_CENTER, 5);
  t.clear();
  for (int i = 0; i < pack.places && i <= game.place; ++i) {
    for (int k = 0; k < pack.place[i].wilds; ++k) {
      if (pack.place[i].wild[k].id == shownSpecies) t.add(t.n > 0 ? ", " : "Lives in ").add(pack.place[i].name);
    }
  }
  if (t.n > 0) t.add(".\n");
  if (s.into != 0) {
    t.add("Grows into ").add(bit(game.seen, s.into) ? pack.of(s.into).name : "something").add(" at level ").add(s.intoLevel).add(".\n");
  }
  if (bit(game.have, shownSpecies)) {
    t.add("Take care with ");
    int n = 0;
    for (int i = 0; i < pack.types; ++i) {
      if (effectiveness(pack, i, s) > 100) t.add(n++ > 0 ? ", " : "").add(pack.type[i].name);
    }
    t.add(n > 0 ? "." : "nothing much.");
  }
  ui::text(ui::Rect{kit::kMargin, 500, kit::inner(), kit::bottom() - 520}, t.c_str(), DSN_FONT_SMALL, DSN_ALIGN_CENTER, 7);
}
void guideScreen() {
  kit::focus = 0;
  for (;;) {
    const int a = kit::ask(drawGuide);
    if (a == kit::kBack) return;
    if (guideList.turn(a)) continue;
    if (a <= kIdSpecies || !bit(game.seen, a - kIdSpecies) || pack.of(a - kIdSpecies).name == nullptr) continue;
    shownSpecies = a - kIdSpecies;
    const int focus = kit::focus;
    while (kit::ask(drawSpecies) != kit::kBack) {
    }
    kit::focus = focus;
  }
}

// ---- The island -----------------------------------------------------------------------------------

void drawMap() {
  kit::begin("THE ISLAND");
  const int n = game.place + 1;
  const int h = clamp((kit::bottom() - 160) / pack.places, 40, 72);
  for (int i = 0; i < pack.places; ++i) {
    const ui::Rect r{kit::kMargin, 84 + i * h, kit::inner(), h - 4};
    const char* v = i == game.at ? "You are here" : i < game.sealed ? "Friend made" : "";
    if (i < n) {
      kit::row(r, pack.place[i].name, v, kIdPlace + i, i == game.at);
    } else {
      kit::row(r, "...", "", kit::kNothing);
    }
  }
  const int y = 84 + pack.places * h;
  ui::text(ui::Rect{kit::kMargin, y, kit::inner(), kit::bottom() - y - 6},
           "Go back to a place to meet what lives there. Only the furthest one leads on.", DSN_FONT_SMALL, DSN_ALIGN_CENTER, 2);
}
void mapScreen() {
  kit::focus = 0;
  for (;;) {
    const int a = kit::ask(drawMap);
    if (a == kit::kBack) return;
    if (a < kIdPlace) continue;
    game.at = static_cast<uint8_t>(a - kIdPlace);
    save();
    return;
  }
}

// ---- Battles ------------------------------------------------------------------------------------------

void drawBattle() {
  const bool going = battle.outcome == Outcome::Going && !battle.choose;
  const Creature& foe = battle.team[battle.foe];
  const Creature& me = game.mine[battle.out];
  ui::Str<64> s;
  const char* title = battle.kind == Foe::Wild     ? pack.place[battle.place].name
                      : battle.kind == Foe::Warden ? pack.place[battle.place].warden
                                                   : pack.person[battle.person];
  if (battle.foes > 1) s.add(battle.foe + 1).add(" of ").add(battle.foes);
  if (battle.kind == Foe::Wild && going && bit(game.have, foe.species)) s.add("In your guide");
  kit::begin(title, s.n > 0 ? s.c_str() : nullptr);
  const int side = ui::width() - kit::kMargin - kArt;
  status(kit::kMargin, 80, side - kit::kMargin - 16, foe);
  if (foe.hearts > 0 && battle.outcome != Outcome::Caught) picture(side, 78, foe.species);
  if (me.hearts > 0) picture(kit::kMargin, 206, me.species, true);
  status(kit::kMargin + kArt + 16, 268, ui::width() - 2 * kit::kMargin - kArt - 16, me);
  ui::fill(ui::Rect{kit::kMargin, 398, kit::inner(), 2}, DSN_COLOR_BLACK);
  const int foot = kit::footerTop();
  const int moveH = 62;
  const int moveTop = foot - 2 * moveH - 18;
  const int logEnd = going ? moveTop - 6 : foot - 8;
  ui::text(ui::Rect{kit::kMargin, 404, kit::inner(), logEnd - 404}, battle.say.buf, going ? DSN_FONT_SMALL : DSN_FONT_BODY,
           DSN_ALIGN_LEFT, 12);
  if (!going) {
    const kit::Choice c[] = {{battle.choose ? "Choose who goes next" : "Go on", kGo, true}};
    kit::footer(c, 1);
    return;
  }
  const int w = (kit::inner() - kit::kGap) / 2;
  for (int i = 0; i < kSlots; ++i) {
    const Move& m = pack.mv(me.moves[i]);
    if (m.name == nullptr) continue;
    const ui::Rect r{kit::kMargin + i % 2 * (w + kit::kGap), moveTop + i / 2 * (moveH + 8), w, moveH};
    ui::frame(r, DSN_COLOR_BLACK, 2, 10);
    ui::text(ui::Rect{r.x + 8, r.y + 3, r.w - 16, 32}, m.name, DSN_FONT_BODY, DSN_ALIGN_CENTER);
    s.clear().add(pack.type[m.type].name);
    if (m.power > 0) {
      const int e = effectiveness(pack, m.type, pack.of(foe.species));
      s.add(" ").add(m.power).add(e > 100 ? ", strong" : e < 100 ? ", weak" : "");
    } else {
      static const char* const kShort[] = {"", "poisons", "burns", "sends to sleep", "snares", "muddles", "heals", "", "might up",
                                           "guard up", "spirit up", "speed up", "their might down", "their guard down",
                                           "their spirit down", "their speed down"};
      s.clear().add(kShort[static_cast<int>(m.effect)]);
    }
    ui::text(ui::Rect{r.x + 3, r.y + 34, r.w - 6, 24}, s.c_str(), DSN_FONT_SMALL, DSN_ALIGN_CENTER);
    kit::pick(r, kIdMove + i);
  }
  if (battle.kind == Foe::Wild) {
    const kit::Choice c[] = {{"Page", kPage, true}, {"Bag", kBag, false}, {"Team", kTeamId, false}, {"Run", kRun, false}};
    kit::footer(c, 4);
  } else {
    const kit::Choice c[] = {{"Bag", kBag, false}, {"Team", kTeamId, false}, {"Give up", kRun, false}};
    kit::footer(c, 3);
  }
}

// Sends another of the team out; false: stay with this one.
bool swapTo() {
  for (;;) {
    const int who = pickMine("WHO GOES OUT?", battle.choose ? nullptr : "Changing takes a turn.");
    if (who < 0) return false;
    if (game.mine[who].hearts > 0 && (battle.choose || who != battle.out)) {
      playSwap(pack, game, battle, who);
      return true;
    }
    kit::tell("NOT NOW", game.mine[who].hearts == 0 ? "It has fainted. Reading, tea or a lantern will help it." : "It is out already.");
  }
}

void battleItem(const bool page) {
  onlyPages = page;
  inBattle = true;
  if (page && stored(game) >= kKept - kTeam && teamSize(game) >= kTeam) {
    kit::tell("NO ROOM", "You have no room for another creature. Let one go first.");
    return;
  }
  // One kind of page: no need to ask which.
  int kinds = 0;
  int only = 0;
  for (int i = kPlainPage; i <= kGiltPage; ++i) {
    if (game.bag[i] > 0) {
      ++kinds;
      only = i;
    }
  }
  if (page && kinds == 1) {
    playPage(pack, game, battle, only);
    return;
  }
  kit::focus = 0;
  for (;;) {
    const int a = kit::ask(drawBag);
    if (a == kit::kBack) return;
    if (a < kIdItem || a >= kIdItem + kItems) continue;
    const int item = a - kIdItem;
    if (page) {
      playPage(pack, game, battle, item);
      return;
    }
    const int who = pickFor(item);
    if (who < 0) continue;
    playItem(pack, game, battle, item, who);
    return;
  }
}

void ending() {
  ui::Str<400> s;
  s.add("The last page is no longer empty. It has your name on it, and those of everyone who walked with you.\n\nYou read ")
      .add(static_cast<int>(game.minutes / 60)).add(" hours and ").add(static_cast<int>(game.minutes % 60))
      .add(" minutes to get here.\n\nThe island stays open: wander where you like, and fill the guide.");
  kit::finish = true;
  show(lead().species, "THE END", s.c_str());
}

void fight() {
  kit::focus = 0;
  kit::finish = true;
  while (battle.outcome == Outcome::Going) {
    const int focus = kit::focus;
    const int a = kit::ask(drawBattle);
    if (battle.choose) {
      if (a == kGo || a == kit::kBack) {
        swapTo();
        kit::focus = 0;
      }
      continue;
    }
    if (a >= kIdMove && a < kIdMove + kSlots) {
      playMove(pack, game, battle, a - kIdMove);
    } else if (a == kPage || a == kBag) {
      battleItem(a == kPage);
      kit::focus = focus;
    } else if (a == kTeamId) {
      swapTo();
      kit::focus = 0;
    } else if (a == kRun && battle.kind == Foe::Wild) {
      playRun(pack, game, battle);
    } else if (a == kRun || a == kit::kBack) {
      if (kit::tell("LEAVE?", "The battle ends and nothing is won.", "Stay", "Leave") == 1) {
        battle.outcome = Outcome::Ran;
        battle.say.clear();
      }
      continue;
    } else {
      continue;
    }
    if (battle.outcome == Outcome::Going) save();
  }
}

void finishBattle(const bool event) {
  uint8_t won[kItems];
  afterBattle(pack, game, battle, won);
  if (event) dropEvent(game);
  save();
  if (battle.say.n > 0) {
    kit::focus = 0;
    for (int a = kit::kNothing; a != kGo && a != kit::kBack;) a = kit::ask(drawBattle);
  }
  ui::Str<400> s;
  const Place& p = pack.place[battle.place];
  if (battle.outcome == Outcome::Caught) {
    const int species = battle.team[battle.foe].species;
    bool inTeam = false;
    for (int i = 0; i < kTeam; ++i) inTeam |= game.mine[i].species == species;
    s.add(pack.of(species).about).add(inTeam ? "\n\nIt walks with you." : "\n\nYour team is full, so it waits with the others.");
    show(species, pack.of(species).name, s.c_str());
  } else if (battle.outcome == Outcome::Lost) {
    kit::tell("A REST", "Your team is worn out, so you sit down under a tree together. Nothing is lost. Read a little, and they will be "
                        "well again.");
  } else if (battle.outcome == Outcome::Won && battle.kind == Foe::Reader) {
    s.add(pack.person[battle.person]).add(" smiles and gives you ");
    addItems(s, won);
    s.add(".");
    kit::tell("WELL PLAYED", s.c_str());
  } else if (battle.outcome == Outcome::Won && battle.kind == Foe::Warden) {
    s.add(p.warden).add(" shakes your hand and gives you ");
    addItems(s, won);
    s.add(".");
    if (battle.place + 1 < pack.places) {
      const Place& next = pack.place[battle.place + 1];
      s.add("\n\nThe way to ").add(next.name).add(" is open. ").add(next.about);
    }
    kit::tell("WELL PLAYED", s.c_str());
    if (finished(game, pack) && battle.place + 1 == pack.places) ending();
  }
  kit::focus = 0;
}

void meet() {
  startBattle(pack, game, battle, game.event[0]);
  fight();
  finishBattle(true);
}

void warden() {
  const Place& p = pack.place[game.place];
  ui::Str<300> s;
  s.add("\"").add(p.words).add("\"\n\n").add(p.warden).add(" has ").add(p.foes).add(" creatures, the strongest at level ");
  int top = 0;
  for (int i = 0; i < p.foes; ++i) top = p.foe[i].n > top ? p.foe[i].n : top;
  s.add(top).add(". Their favourite type is ").add(pack.type[p.type].name).add(".");
  if (kit::tell(p.warden, s.c_str(), "Battle", "Later") != 0) return;
  startWarden(pack, game, battle);
  fight();
  finishBattle(false);
}

// ---- Home ---------------------------------------------------------------------------------------------------

void drawHome() {
  const Place& p = pack.place[game.at];
  kit::begin("QUILLWILD", "Help", kUse);
  ui::text(ui::Rect{kit::kMargin, 82, kit::inner(), 42}, p.name, DSN_FONT_TITLE, DSN_ALIGN_LEFT);
  ui::text(ui::Rect{kit::kMargin, 126, kit::inner(), 58}, p.about, DSN_FONT_SMALL, DSN_ALIGN_LEFT, 2);
  ui::Str<120> s;
  if (game.at < game.sealed) {
    s.add(p.warden).add(" is your friend here.");
  } else if (wardenWaits(game, pack)) {
    s.add(p.warden).add(" waits at the end of the path.");
  } else {
    bar(ui::Rect{kit::kMargin, 192, kit::inner(), 22}, game.walked, p.minutes);
    s.add(p.minutes - game.walked).add(" more minutes of reading to ").add(p.warden);
  }
  ui::text(ui::Rect{kit::kMargin, 216, kit::inner(), 28}, s.c_str(), DSN_FONT_SMALL, DSN_ALIGN_LEFT);
  picture(kit::kMargin, 252, lead().species);
  status(kit::kMargin + kArt + 16, 262, ui::width() - 2 * kit::kMargin - kArt - 16, lead());
  const int n = teamSize(game);
  s.clear();
  if (n > 1) {
    s.add("and ").add(n - 1).add(" more");
    int down = 0;
    for (int i = 1; i < n; ++i) down += game.mine[i].hearts == 0 ? 1 : 0;
    if (down > 0) s.add(", ").add(down).add(" fainted");
    if (down == 0) s.add(" with you");
  } else {
    s.add("walks with you");
  }
  ui::text(ui::Rect{kit::kMargin + kArt + 16, 392, ui::width() - 2 * kit::kMargin - kArt - 16, 28}, s.c_str(), DSN_FONT_SMALL,
           DSN_ALIGN_LEFT);
  int y = 458;
  const bool can = firstAwake(game) >= 0;
  if (game.events > 0 && can) {
    const Event& e = game.event[0];
    s.clear();
    if (e.kind == Meet::Wild) {
      s.add("A wild ").add(pack.of(e.who).name).add(", level ").add(e.level);
    } else {
      s.add(pack.person[e.who]);
    }
    kit::button(ui::Rect{kit::kMargin, y, kit::inner(), 72}, s.c_str(), kMeet, true);
    y += 76;
    if (game.events > 1) {
      s.clear().add("and ").add(game.events - 1).add(" more on the path");
      ui::text(ui::Rect{kit::kMargin, y, kit::inner(), 28}, s.c_str(), DSN_FONT_SMALL);
    }
    y += 34;
  }
  if (wardenWaits(game, pack) && can) {
    s.clear().add("Battle ").add(pack.place[game.place].warden);
    kit::button(ui::Rect{kit::kMargin, y, kit::inner(), 72}, s.c_str(), kWarden, game.events == 0);
    y += 84;
  }
  if (!can || (game.events == 0 && !wardenWaits(game, pack))) {
    ui::text(ui::Rect{kit::kMargin, y, kit::inner(), 90},
             can ? "The path is quiet. Read a book for a while, then come back and see who you met."
                 : "Your team is worn out. Read for a while and they will be well again, or look in your bag.",
             DSN_FONT_BODY, DSN_ALIGN_CENTER, 3);
  }
  const kit::Choice c[] = {{"Team", kTeamId, false}, {"Bag", kBag, false}, {"Guide", kGuide, false}, {"Map", kMap, false}};
  kit::footer(c, 4);
}

void help() {
  kit::tell("HOW IT WORKS",
            "Read books as you always do. Every minute you read is a step across the island: your team rests, learns, "
            "finds things and meets creatures. Open Quillwild now and then to see what happened.\n\n"
            "Weaken a wild creature and offer it a page, and it may join you.\n\n"
            "Every type is strong against some others: the buttons in a battle tell you.");
  kit::tell("THANKS TO",
            "The creatures, their moves and pictures come from Tuxemon, tuxemon.org, made by many artists under free "
            "licences. Each is named in CREDITS.txt in the app's pack folder and on Quillwild's page.\n\n"
            "The battles are adapted from Vu Truong's Xteink game.");
}

void drawStarters() {
  kit::begin("WHO COMES ALONG?");
  const int h = clamp((kit::bottom() - 84) / 3, kArt, 220);
  for (int i = 0; i < 3; ++i) {
    const int id = starter(pack, i);
    const ui::Rect r{kit::kMargin, 80 + i * h, kit::inner(), h - 6};
    picture(r.x, r.y + (r.h - kArt) / 2, id);
    front.of = 0;
    const int x = r.x + kArt + 16;
    const int w = r.w - kArt - 24;
    ui::text(ui::Rect{x, r.y + 8, w, 38}, pack.of(id).name, DSN_FONT_BODY, DSN_ALIGN_LEFT, 1, DSN_TEXT_BOLD);
    ui::text(ui::Rect{x, r.y + 46, w, 28}, typesOf(pack.of(id)), DSN_FONT_SMALL, DSN_ALIGN_LEFT);
    ui::text(ui::Rect{x, r.y + 78, w, r.h - 82}, pack.of(id).about, DSN_FONT_SMALL, DSN_ALIGN_LEFT, 5);
    if (i > 0) ui::fill(ui::Rect{r.x, r.y - 3, r.w, 1}, DSN_COLOR_BLACK);
    kit::pick(r, kIdSpecies + id);
  }
}

// False: the reader went back before choosing.
bool startGame() {
  if (kit::tell("QUILLWILD",
                "There is an island where stories go when nobody is reading them. Creatures live there, and paths that only "
                "open to somebody with a book.\n\nEvery minute you read, in any book, is a step you take across it.",
                "Set out") == kit::kBack) {
    return false;
  }
  for (;;) {
    const int a = kit::ask(drawStarters);
    if (a == kit::kBack) return false;
    if (a <= kIdSpecies) continue;
    const int id = a - kIdSpecies;
    ui::Str<200> s;
    s.add("Set out with ").add(pack.of(id).name).add("?");
    if (show(id, pack.of(id).name, s.c_str(), "Yes", "Choose again") != 0) continue;
    game = Game{};
    game.rng.state = dsn_random() | 1;
    game.logAt = logEnd();
    begin(game, pack, id);
    save();
    return true;
  }
}

// What happened while you read.
void walk() {
  const uint32_t seconds = newSeconds() + game.spare;
  game.spare = seconds % 60;
  const int minutes = static_cast<int>(seconds / 60 > static_cast<uint32_t>(kLongest) ? kLongest : seconds / 60);
  if (minutes == 0) return;
  Walk w;
  readFor(game, pack, minutes, w);
  save();
  ui::Str<600> s;
  s.add("You read for ").add(minutes).add(minutes == 1 ? " minute" : " minutes").add(" and walked on through ");
  s.add(pack.place[game.at].name).add(".");
  for (int i = 0; i < kTeam; ++i) {
    const Creature& c = game.mine[i];
    if (c.species != 0 && c.level > w.from[i]) s.add("\n").add(speciesName(c)).add(" is now level ").add(c.level).add(".");
  }
  ui::Str<200> f;
  if (addItems(f, w.found)) s.add("\n\nYou found ").add(f.c_str()).add(".");
  if (w.met > 0) s.add("\n\nYou met ").add(w.met).add(w.met == 1 ? " other on the path." : " others on the path.");
  if (w.arrived) s.add("\n\n").add(pack.place[game.place].warden).add(" is waiting for you.");
  kit::finish = true;
  if (!ui::textFits(s.c_str(), kit::inner(), 8, DSN_FONT_BODY, 0)) {
    kit::tell("WHILE YOU READ", s.c_str());
  } else {
    show(lead().species, "WHILE YOU READ", s.c_str());
  }
}

}  // namespace

int main() {
  if (!openPack()) {
    kit::tell("QUILLWILD", "The files with the creatures and places are missing or cannot be read. Install Quillwild again. If "
                           "you made your own in the mypack folder, check the last one you changed.");
    return 0;
  }
  const bool saved = load();
  if (!saved || game.started == 0 || !mend(game, pack)) {
    if (!startGame()) return 0;
  }
  walk();
  kit::focus = 0;
  for (;;) {
    settleTeam();
    const int a = kit::ask(drawHome);
    if (a == kit::kBack) return 0;
    if (a == kMeet) meet();
    if (a == kWarden) warden();
    if (a == kTeamId) teamScreen();
    if (a == kBag) bagScreen();
    if (a == kGuide) guideScreen();
    if (a == kMap) mapScreen();
    if (a == kUse) help();
    if (a != kit::kNothing) kit::focus = 0;
  }
}
