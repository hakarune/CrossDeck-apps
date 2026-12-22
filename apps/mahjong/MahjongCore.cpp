// From CrossRetro's MahjongCore.cpp. GPL-3.0-or-later.
#include "MahjongCore.h"

#include <cstring>

namespace mj4 {

namespace {

constexpr int K = mahjong::kKinds;

uint32_t nextRandom(uint32_t& state) {
  uint32_t x = state ? state : 0x9E3779B9u;
  x ^= x << 13;
  x ^= x >> 17;
  x ^= x << 5;
  state = x;
  return x;
}

bool chowStart(const int k) { return k < 27 && k % 9 <= 6; }

// --- complete hands ----------------------------------------------------------

// Whether `c` splits into exactly `need` sets of the allowed shapes.
bool formSets(uint8_t* c, const int need, const bool pungs, const bool chows) {
  int i = 0;
  while (i < K && c[i] == 0) ++i;
  if (i == K) return need == 0;
  if (need == 0) return false;
  if (pungs && c[i] >= 3) {
    c[i] = static_cast<uint8_t>(c[i] - 3);
    const bool ok = formSets(c, need - 1, pungs, chows);
    c[i] = static_cast<uint8_t>(c[i] + 3);
    if (ok) return true;
  }
  if (chows && chowStart(i) && c[i + 1] > 0 && c[i + 2] > 0) {
    --c[i];
    --c[i + 1];
    --c[i + 2];
    const bool ok = formSets(c, need - 1, pungs, chows);
    ++c[i];
    ++c[i + 1];
    ++c[i + 2];
    if (ok) return true;
  }
  return false;
}

bool completeWith(const uint8_t* counts, const int melds, const bool pungs, const bool chows) {
  uint8_t c[K];
  std::memcpy(c, counts, K);
  int total = 0;
  for (int i = 0; i < K; ++i) total += c[i];
  if (melds < 0 || melds > kMaxMelds || total != (kMaxMelds - melds) * 3 + 2) return false;
  for (int p = 0; p < K; ++p) {
    if (c[p] < 2) continue;
    c[p] = static_cast<uint8_t>(c[p] - 2);
    const bool ok = formSets(c, kMaxMelds - melds, pungs, chows);
    c[p] = static_cast<uint8_t>(c[p] + 2);
    if (ok) return true;
  }
  return false;
}

// --- shanten -----------------------------------------------------------------

// The usual count: 2 per missing set, less one per partial set (a pair or two
// tiles a step apart) and one for a pair kept as the eyes. Every way of
// reading the hand is tried; the best is kept, and a reading that
// cannot beat it with the `left` tiles still to come is dropped.
void scan(uint8_t* c, int i, const int sets, const int partials, const int pair, const int maxSets,
          const int left, int& best) {
  if (2 * maxSets - 2 * sets - partials - pair - left / 3 * 2 - (left % 3 == 2) >= best) return;
  while (i < K && c[i] == 0) ++i;
  if (i == K) {
    int t = partials;
    if (sets + t > maxSets) t = maxSets - sets;
    const int value = 2 * maxSets - 2 * sets - t - pair;
    if (value < best) best = value;
    return;
  }
  if (c[i] >= 3) {
    c[i] = static_cast<uint8_t>(c[i] - 3);
    scan(c, i, sets + 1, partials, pair, maxSets, left - 3, best);
    c[i] = static_cast<uint8_t>(c[i] + 3);
  }
  if (chowStart(i) && c[i + 1] > 0 && c[i + 2] > 0) {
    --c[i];
    --c[i + 1];
    --c[i + 2];
    scan(c, i, sets + 1, partials, pair, maxSets, left - 3, best);
    ++c[i];
    ++c[i + 1];
    ++c[i + 2];
  }
  if (!pair && c[i] >= 2) {
    c[i] = static_cast<uint8_t>(c[i] - 2);
    scan(c, i, sets, partials, 1, maxSets, left - 2, best);
    c[i] = static_cast<uint8_t>(c[i] + 2);
  }
  if (sets + partials < maxSets) {
    if (c[i] >= 2) {
      c[i] = static_cast<uint8_t>(c[i] - 2);
      scan(c, i, sets, partials + 1, pair, maxSets, left - 2, best);
      c[i] = static_cast<uint8_t>(c[i] + 2);
    }
    if (i < 27 && i % 9 <= 7 && c[i + 1] > 0) {
      --c[i];
      --c[i + 1];
      scan(c, i, sets, partials + 1, pair, maxSets, left - 2, best);
      ++c[i];
      ++c[i + 1];
    }
    if (chowStart(i) && c[i + 2] > 0) {
      --c[i];
      --c[i + 2];
      scan(c, i, sets, partials + 1, pair, maxSets, left - 2, best);
      ++c[i];
      ++c[i + 2];
    }
  }
  // Or this tile is left on its own.
  --c[i];
  scan(c, i, sets, partials, pair, maxSets, left - 1, best);
  ++c[i];
}

// --- the table ---------------------------------------------------------------

void drawTile(Game& game, const int seat, const bool fromBack) {
  const uint8_t kind = fromBack ? game.wall[--game.wallEnd] : game.wall[game.wallPos++];
  ++game.players[seat].counts[kind];
  game.drawn = kind;
}

void endInDraw(Game& game) {
  game.result = Result{};
  game.phase = Phase::Over;
  ++game.hands;
}

void finishWin(Game& game, const int seat, const int payer, const uint8_t tile) {
  game.result = score(game, seat, tile, payer == kNoSeat);
  game.result.payer = static_cast<uint8_t>(payer);
  const int16_t points = game.result.points;
  if (payer == kNoSeat) {
    for (int s = 0; s < kSeats; ++s) {
      if (s == seat) continue;
      game.players[s].score = static_cast<int16_t>(game.players[s].score - points);
      game.players[seat].score = static_cast<int16_t>(game.players[seat].score + points);
    }
  } else {
    game.players[payer].score = static_cast<int16_t>(game.players[payer].score - points * 3);
    game.players[seat].score = static_cast<int16_t>(game.players[seat].score + points * 3);
  }
  game.phase = Phase::Over;
  ++game.hands;
  if (seat != game.dealer) game.dealer = static_cast<uint8_t>((game.dealer + 1) % kSeats);
}

void doDiscard(Game& game, const int seat, const uint8_t kind) {
  Player& p = game.players[seat];
  --p.counts[kind];
  if (p.discardCount < kMaxDiscards) p.discards[p.discardCount++] = kind;
  game.discard = kind;
  game.discarder = static_cast<uint8_t>(seat);
  game.drawn = mahjong::kNoKind;
  game.phase = Phase::Claims;
  game.asking = kNoSeat;
  for (uint8_t& a : game.answer) a = kUnasked;
}

// A kong (claimed or concealed) draws its replacement from the back.
void replace(Game& game, const int seat) {
  if (wallLeft(game) == 0) {
    endInDraw(game);
    return;
  }
  drawTile(game, seat, true);
  game.phase = Phase::Act;
}

void takeDiscard(Game& game, const int seat, const MeldType type, const uint8_t base) {
  const uint8_t t = game.discard;
  Player& from = game.players[game.discarder];
  if (from.discardCount > 0) --from.discardCount;  // the claimed tile leaves the pool
  Player& p = game.players[seat];
  Meld meld;
  meld.type = type;
  meld.kind = type == MeldType::Chow ? base : t;
  if (type == MeldType::Pung) {
    p.counts[t] = static_cast<uint8_t>(p.counts[t] - 2);
  } else if (type == MeldType::Kong) {
    p.counts[t] = static_cast<uint8_t>(p.counts[t] - 3);
  } else {
    for (int k = base; k < base + 3; ++k) {
      if (k != t) --p.counts[k];
    }
  }
  if (p.meldCount < kMaxMelds) p.melds[p.meldCount++] = meld;
  game.turn = static_cast<uint8_t>(seat);
  game.discard = mahjong::kNoKind;
  game.drawn = mahjong::kNoKind;
  game.phase = Phase::Act;
  if (type == MeldType::Kong) replace(game, seat);
}

// --- the device players ------------------------------------------------------

// Tiles a seat cannot see anywhere: four of each, less its own hand and every
// claimed set and discard on the table.
void unseen(const Game& game, const int seat, uint8_t* out) {
  for (int k = 0; k < K; ++k) out[k] = 4;
  auto take = [&](const int k, const int n) { out[k] = static_cast<uint8_t>(out[k] > n ? out[k] - n : 0); };
  for (int k = 0; k < K; ++k) take(k, game.players[seat].counts[k]);
  for (int s = 0; s < kSeats; ++s) {
    const Player& p = game.players[s];
    for (int d = 0; d < p.discardCount; ++d) take(p.discards[d], 1);
    for (int m = 0; m < p.meldCount; ++m) {
      const Meld& meld = p.melds[m];
      if (meld.type == MeldType::Chow) {
        for (int k = meld.kind; k < meld.kind + 3; ++k) take(k, 1);
      } else {
        take(meld.kind, meld.type == MeldType::Pung ? 3 : 4);
      }
    }
  }
}

// Whether tile j could join anything in the hand: another of it, or a tile of
// its suit within two steps.
bool touches(const uint8_t* c, const int j) {
  if (c[j] > 0) return true;
  if (j >= 27) return false;
  for (int d = -2; d <= 2; ++d) {
    const int k = j + d;
    if (k >= 0 && k < 27 && k / 9 == j / 9 && c[k] > 0) return true;
  }
  return false;
}

// The discard that leaves the hand closest to winning. Normal also counts how
// many unseen tiles would then help, and keeps the hand with more of them.
uint8_t chooseDiscard(const Game& game, const int seat) {
  const Player& p = game.players[seat];
  uint8_t c[K];
  std::memcpy(c, p.counts, K);
  uint8_t pool[K];
  unseen(game, seat, pool);
  int away[K];
  int bestShanten = 99;
  for (int k = 0; k < K; ++k) {
    if (c[k] == 0) continue;
    --c[k];
    away[k] = shanten(c, p.meldCount);
    ++c[k];
    if (away[k] < bestShanten) bestShanten = away[k];
  }
  int bestWait = -1;
  int bestTie = -1;
  uint8_t best = mahjong::kNoKind;
  // Mixed with the seat's WIND, not its number: a nearby match plays the same
  // hand on two devices turned two seats apart, and both must break ties alike.
  uint32_t rng = game.rng ^ (static_cast<uint32_t>(seatWind(game, seat)) * 2654435761u) ^ game.wallPos;
  for (int k = 0; k < K; ++k) {
    if (c[k] == 0) continue;
    const int roll = static_cast<int>(nextRandom(rng) % 8);
    if (away[k] != bestShanten) continue;
    int wait = 0;
    if (game.level == Level::Normal && bestShanten <= 3) {
      --c[k];
      for (int j = 0; j < K; ++j) {
        if (pool[j] == 0 || c[j] >= 4 || !touches(c, j)) continue;
        ++c[j];
        if (shanten(c, p.meldCount) < bestShanten) wait += pool[j];
        --c[j];
      }
      ++c[k];
    }
    // Ties go to the tile least likely to matter: a lone honour, then a lone
    // terminal, then whatever the random draw says.
    int tie = roll;
    if (c[k] == 1 && mahjong::isHonour(static_cast<uint8_t>(k))) tie += 32;
    if (c[k] == 1 && mahjong::isTerminal(static_cast<uint8_t>(k))) tie += 16;
    if (wait > bestWait || (wait == bestWait && tie > bestTie)) {
      bestWait = wait;
      bestTie = tie;
      best = static_cast<uint8_t>(k);
    }
  }
  return best;
}

// The best the hand can be after a claim: the claimed set made, then the best
// discard. Lower is better, as for shanten.
int afterClaim(uint8_t* c, const int meldsAfter) {
  int best = 99;
  for (int k = 0; k < K; ++k) {
    if (c[k] == 0) continue;
    --c[k];
    const int sh = shanten(c, meldsAfter);
    ++c[k];
    if (sh < best) best = sh;
  }
  return best;
}

bool valuable(const Game& game, const int seat, const uint8_t kind) {
  return kind >= 31 || kind == 27 || kind == 27 + seatWind(game, seat);
}

bool aiWantsSet(const Game& game, const int seat, const MeldType type) {
  const Player& p = game.players[seat];
  const uint8_t t = game.discard;
  if (p.meldCount >= kMaxMelds) return false;
  const int have = p.counts[t];
  if (type == MeldType::Pung && have < 2) return false;
  if (type == MeldType::Kong && (have < 3 || wallLeft(game) == 0)) return false;
  if (valuable(game, seat, t)) return true;
  if (game.level == Level::Easy) return false;
  uint8_t c[K];
  std::memcpy(c, p.counts, K);
  const int now = shanten(c, p.meldCount);
  c[t] = static_cast<uint8_t>(c[t] - (type == MeldType::Pung ? 2 : 3));
  if (type == MeldType::Kong) return shanten(c, p.meldCount + 1) <= now;
  return afterClaim(c, p.meldCount + 1) < now;
}

int aiWantsChow(const Game& game, const int seat) {
  const Player& p = game.players[seat];
  const uint8_t t = game.discard;
  if (game.level == Level::Easy || p.meldCount >= kMaxMelds || t >= 27) return -1;
  uint8_t c[K];
  std::memcpy(c, p.counts, K);
  const int now = shanten(c, p.meldCount);
  int best = -1;
  int bestValue = now;
  for (int base = t - 2; base <= t; ++base) {
    if (base < 0 || !chowStart(base) || base / 9 != t / 9) continue;
    bool ok = true;
    for (int k = base; k < base + 3; ++k) {
      if (k != t && c[k] == 0) ok = false;
    }
    if (!ok) continue;
    for (int k = base; k < base + 3; ++k) {
      if (k != t) --c[k];
    }
    const int value = afterClaim(c, p.meldCount + 1);
    for (int k = base; k < base + 3; ++k) {
      if (k != t) ++c[k];
    }
    if (value < bestValue) {
      bestValue = value;
      best = base;
    }
  }
  return best;
}

bool completesWith(const Player& p, const uint8_t t) {
  if (t >= K || p.counts[t] >= 4) return false;
  uint8_t c[K];
  std::memcpy(c, p.counts, K);
  ++c[t];
  return completeWith(c, p.meldCount, true, true);
}

// Everyone's answer to the discard, the player's included, in priority order.
// Settles the discard on the table from the device players' wishes and the
// people's answers (Game::answer), by the rules' priority: the nearest win, then
// a kong or pung, then the next seat's chow.
void resolveClaims(Game& game) {
  const int d = game.discarder;
  const uint8_t t = game.discard;
  const auto said = [&](const int s, const Claim c) { return game.answer[s] == static_cast<uint8_t>(c); };
  for (int i = 1; i < kSeats; ++i) {
    const int s = (d + i) % kSeats;
    const bool wants = isHuman(game, s) ? said(s, Claim::Win) : completesWith(game.players[s], t);
    if (wants && completesWith(game.players[s], t)) {
      Player& from = game.players[d];
      if (from.discardCount > 0) --from.discardCount;
      ++game.players[s].counts[t];
      game.turn = static_cast<uint8_t>(s);
      finishWin(game, s, d, t);
      return;
    }
  }
  for (int i = 1; i < kSeats; ++i) {
    const int s = (d + i) % kSeats;
    if (isHuman(game, s)) {
      if (said(s, Claim::Kong) && game.players[s].counts[t] >= 3 && wallLeft(game) > 0) {
        takeDiscard(game, s, MeldType::Kong, t);
        return;
      }
      if (said(s, Claim::Pung) && game.players[s].counts[t] >= 2) {
        takeDiscard(game, s, MeldType::Pung, t);
        return;
      }
      continue;
    }
    if (aiWantsSet(game, s, MeldType::Kong)) {
      takeDiscard(game, s, MeldType::Kong, t);
      return;
    }
    if (aiWantsSet(game, s, MeldType::Pung)) {
      takeDiscard(game, s, MeldType::Pung, t);
      return;
    }
  }
  const int nextSeat = (d + 1) % kSeats;
  if (isHuman(game, nextSeat)) {
    if (said(nextSeat, Claim::Chow)) {
      takeDiscard(game, nextSeat, MeldType::Chow, game.answerBase[nextSeat]);
      return;
    }
  } else {
    const int base = aiWantsChow(game, nextSeat);
    if (base >= 0) {
      takeDiscard(game, nextSeat, MeldType::Chow, static_cast<uint8_t>(base));
      return;
    }
  }
  game.discard = mahjong::kNoKind;
  game.turn = static_cast<uint8_t>(nextSeat);
  game.phase = Phase::Draw;
}

Options optionsFor(const Game& game, int seat);

// Asks the next person who has a claim and has not answered, in turn order
// from the discarder; settles the discard once there is nobody left to ask.
void advanceClaims(Game& game) {
  const int d = game.discarder;
  for (int i = 1; i < kSeats; ++i) {
    const int s = (d + i) % kSeats;
    if (!isHuman(game, s) || game.answer[s] != kUnasked) continue;
    const Options o = optionsFor(game, s);
    if (o.win || o.pung || o.kong || o.chowCount > 0) {
      game.asking = static_cast<uint8_t>(s);
      game.phase = Phase::PlayerClaim;
      return;
    }
    game.answer[s] = static_cast<uint8_t>(Claim::Pass);
  }
  game.asking = kNoSeat;
  resolveClaims(game);
}

bool hasPung(const Player& p, const uint8_t kind) {
  for (int m = 0; m < p.meldCount; ++m) {
    if (p.melds[m].type != MeldType::Chow && p.melds[m].kind == kind) return true;
  }
  return p.counts[kind] >= 3;
}

}  // namespace

// --- analysis ------------------------------------------------------------------

bool isComplete(const uint8_t* counts, const int melds) { return completeWith(counts, melds, true, true); }

int shanten(const uint8_t* counts, const int melds) {
  uint8_t c[K];
  std::memcpy(c, counts, K);
  int tiles = 0;
  for (int k = 0; k < K; ++k) tiles += c[k];
  int best = 8;
  scan(c, 0, 0, 0, 0, kMaxMelds - melds, tiles, best);
  return best;
}

Result score(const Game& game, const int seat, const uint8_t winTile, const bool selfDrawn) {
  const Player& p = game.players[seat];
  Result r;
  r.winner = static_cast<uint8_t>(seat);
  r.tile = winTile;
  int faan = 0;
  if (selfDrawn) {
    r.hands |= SelfDrawn;
    faan += 1;
  }
  bool concealed = true;
  bool allPungMelds = true;
  bool allChowMelds = true;
  bool suits[3] = {false, false, false};
  bool honours = false;
  for (int m = 0; m < p.meldCount; ++m) {
    const Meld& meld = p.melds[m];
    if (meld.type != MeldType::ConcealedKong) concealed = false;
    if (meld.type == MeldType::Chow) allPungMelds = false;
    if (meld.type != MeldType::Chow) allChowMelds = false;
    if (meld.kind < 27) {
      suits[meld.kind / 9] = true;
    } else {
      honours = true;
    }
  }
  for (int k = 0; k < K; ++k) {
    if (p.counts[k] == 0) continue;
    if (k < 27) {
      suits[k / 9] = true;
    } else {
      honours = true;
    }
  }
  if (concealed && !selfDrawn) {
    r.hands |= Concealed;
    faan += 1;
  }
  const int suitCount = suits[0] + suits[1] + suits[2];
  if (suitCount == 0) {
    r.hands |= AllHonours;
    faan += 10;
  } else if (suitCount == 1 && !honours) {
    r.hands |= FullFlush;
    faan += 7;
  } else if (suitCount == 1) {
    r.hands |= HalfFlush;
    faan += 3;
  }
  if (allPungMelds && completeWith(p.counts, p.meldCount, true, false)) {
    r.hands |= AllPungs;
    faan += 3;
  } else if (allChowMelds && completeWith(p.counts, p.meldCount, false, true)) {
    r.hands |= AllChows;
    faan += 1;
  }
  for (uint8_t k = 31; k < 34; ++k) {
    if (hasPung(p, k)) {
      r.hands |= DragonPung;
      ++r.dragonPungs;
      faan += 1;
    }
  }
  if (hasPung(p, static_cast<uint8_t>(27 + seatWind(game, seat)))) {
    r.hands |= SeatWind;
    faan += 1;
  }
  if (hasPung(p, 27)) {
    r.hands |= PrevailingWind;
    faan += 1;
  }
  r.faan = static_cast<uint8_t>(faan);
  r.points = static_cast<int16_t>(1 << (faan > 6 ? 6 : faan));
  return r;
}

// --- the match -----------------------------------------------------------------

void newMatch(Game& game, const uint32_t seed) {
  const Level level = game.level;
  game = Game{};
  game.level = level;
  game.rng = seed ? seed : 1u;
  game.started = true;
  startHand(game);
}

void startHand(Game& game) {
  for (int k = 0; k < K; ++k) {
    for (int n = 0; n < 4; ++n) game.wall[k * 4 + n] = static_cast<uint8_t>(k);
  }
  for (int i = kWallTiles - 1; i > 0; --i) {
    const int j = static_cast<int>(nextRandom(game.rng) % static_cast<uint32_t>(i + 1));
    const uint8_t t = game.wall[i];
    game.wall[i] = game.wall[j];
    game.wall[j] = t;
  }
  for (Player& p : game.players) {
    const int16_t keep = p.score;
    p = Player{};
    p.score = keep;
  }
  game.wallPos = 0;
  game.wallEnd = kWallTiles;
  for (int round = 0; round < 13; ++round) {
    for (int s = 0; s < kSeats; ++s) drawTile(game, (game.dealer + s) % kSeats, false);
  }
  game.drawn = mahjong::kNoKind;
  game.turn = game.dealer;
  game.phase = Phase::Draw;
  game.discard = mahjong::kNoKind;
  game.discarder = kNoSeat;
  game.result = Result{};
  game.started = true;
}

namespace {

Options optionsFor(const Game& game, const int seat) {
  Options o;
  if (game.discarder == seat || game.discard >= K || seat < 0 || seat >= kSeats) return o;
  const Player& p = game.players[seat];
  const uint8_t t = game.discard;
  o.win = completesWith(p, t);
  if (p.meldCount < kMaxMelds) {
    o.pung = p.counts[t] >= 2;
    o.kong = p.counts[t] >= 3 && wallLeft(game) > 0;
    if ((game.discarder + 1) % kSeats == seat && t < 27) {
      for (int base = t - 2; base <= t; ++base) {
        if (base < 0 || !chowStart(base) || base / 9 != t / 9) continue;
        bool ok = true;
        for (int k = base; k < base + 3; ++k) {
          if (k != t && p.counts[k] == 0) ok = false;
        }
        if (ok && o.chowCount < 3) o.chows[o.chowCount++] = static_cast<uint8_t>(base);
      }
    }
  }
  return o;
}

}  // namespace

Options claimOptions(const Game& game, const int seat) {
  if (game.phase != Phase::Claims && game.phase != Phase::PlayerClaim) return Options{};
  return optionsFor(game, seat);
}

bool canSelfDraw(const Game& game, const int seat) {
  if (game.phase != Phase::Act || game.turn != seat || !isHuman(game, seat) || game.drawn >= K) return false;
  return isComplete(game.players[seat].counts, game.players[seat].meldCount);
}

int concealedKongs(const Game& game, uint8_t* kinds, const int seat) {
  if (game.phase != Phase::Act || game.turn != seat || !isHuman(game, seat) || wallLeft(game) == 0) return 0;
  const Player& p = game.players[seat];
  if (p.meldCount >= kMaxMelds) return 0;
  int n = 0;
  for (int k = 0; k < K && n < 4; ++k) {
    if (p.counts[k] == 4) kinds[n++] = static_cast<uint8_t>(k);
  }
  return n;
}

bool step(Game& game) {
  switch (game.phase) {
    case Phase::Over:
    case Phase::PlayerClaim:
      return false;
    case Phase::Draw:
      if (wallLeft(game) == 0) {
        endInDraw(game);
        return true;
      }
      drawTile(game, game.turn, false);
      game.phase = Phase::Act;
      return true;
    case Phase::Act: {
      if (isHuman(game, game.turn)) return false;
      const int seat = game.turn;
      Player& p = game.players[seat];
      if (game.drawn < K && isComplete(p.counts, p.meldCount)) {
        finishWin(game, seat, kNoSeat, game.drawn);
        return true;
      }
      if (p.meldCount < kMaxMelds && wallLeft(game) > 0) {
        for (int k = 0; k < K; ++k) {
          if (p.counts[k] != 4) continue;
          uint8_t c[K];
          std::memcpy(c, p.counts, K);
          const int now = shanten(c, p.meldCount);
          c[k] = 0;
          if (shanten(c, p.meldCount + 1) <= now) {
            p.counts[k] = 0;
            Meld meld;
            meld.type = MeldType::ConcealedKong;
            meld.kind = static_cast<uint8_t>(k);
            p.melds[p.meldCount++] = meld;
            replace(game, seat);
            return true;
          }
        }
      }
      const uint8_t kind = chooseDiscard(game, seat);
      if (kind >= K) return false;
      doDiscard(game, seat, kind);
      return true;
    }
    case Phase::Claims:
      advanceClaims(game);
      return true;
  }
  return false;
}

bool playerDiscard(Game& game, const uint8_t kind, const int seat) {
  if (game.phase != Phase::Act || game.turn != seat || !isHuman(game, seat) || kind >= K ||
      game.players[seat].counts[kind] == 0) {
    return false;
  }
  doDiscard(game, seat, kind);
  return true;
}

bool playerSelfDraw(Game& game, const int seat) {
  if (!canSelfDraw(game, seat)) return false;
  finishWin(game, seat, kNoSeat, game.drawn);
  return true;
}

bool playerKong(Game& game, const uint8_t kind, const int seat) {
  uint8_t kinds[4];
  const int n = concealedKongs(game, kinds, seat);
  for (int i = 0; i < n; ++i) {
    if (kinds[i] != kind) continue;
    Player& p = game.players[seat];
    p.counts[kind] = 0;
    Meld meld;
    meld.type = MeldType::ConcealedKong;
    meld.kind = kind;
    p.melds[p.meldCount++] = meld;
    replace(game, seat);
    return true;
  }
  return false;
}

bool playerClaim(Game& game, const Claim claim, const uint8_t chowBase) {
  if (game.phase != Phase::PlayerClaim || !isHuman(game, game.asking)) return false;
  const int seat = game.asking;
  const Options o = claimOptions(game, seat);
  bool allowed = claim == Claim::Pass;
  if (claim == Claim::Win) allowed = o.win;
  if (claim == Claim::Pung) allowed = o.pung;
  if (claim == Claim::Kong) allowed = o.kong;
  if (claim == Claim::Chow) {
    for (int n = 0; n < o.chowCount; ++n) allowed = allowed || o.chows[n] == chowBase;
  }
  if (!allowed) return false;
  game.answer[seat] = static_cast<uint8_t>(claim);
  game.answerBase[seat] = chowBase;
  game.phase = Phase::Claims;
  advanceClaims(game);
  return true;
}

uint8_t suggestDiscard(const Game& game, const int seat) { return chooseDiscard(game, seat); }

// --- save --------------------------------------------------------------------

namespace {

struct Writer {
  uint8_t* out;
  size_t at = 0;
  void u8(const uint8_t v) {
    if (at < kSaveBytes) out[at] = v;
    ++at;
  }
  void u16(const uint16_t v) {
    u8(static_cast<uint8_t>(v & 0xFF));
    u8(static_cast<uint8_t>(v >> 8));
  }
  void u32(const uint32_t v) {
    u16(static_cast<uint16_t>(v & 0xFFFF));
    u16(static_cast<uint16_t>(v >> 16));
  }
};

struct Reader {
  const uint8_t* in;
  size_t at = 0;
  uint8_t u8() { return at < kSaveBytes ? in[at++] : 0; }
  uint16_t u16() {
    const uint16_t lo = u8();
    return static_cast<uint16_t>(lo | (u8() << 8));
  }
  uint32_t u32() {
    const uint32_t lo = u16();
    return lo | (static_cast<uint32_t>(u16()) << 16);
  }
};

}  // namespace

void encode(const Game& game, uint8_t* out) {
  std::memset(out, 0, kSaveBytes);
  Writer w{out};
  w.u8('J');
  w.u8(1);
  for (const uint8_t t : game.wall) w.u8(t);
  w.u8(game.wallPos);
  w.u8(game.wallEnd);
  w.u8(game.dealer);
  w.u8(game.turn);
  w.u8(static_cast<uint8_t>(game.phase));
  w.u8(game.discard);
  w.u8(game.discarder);
  w.u8(game.drawn);
  w.u8(static_cast<uint8_t>(game.level));
  w.u16(game.hands);
  w.u8(game.started ? 1 : 0);
  w.u32(game.rng);
  w.u8(game.result.winner);
  w.u8(game.result.payer);
  w.u8(game.result.tile);
  w.u8(game.result.faan);
  w.u16(game.result.hands);
  w.u8(game.result.dragonPungs);
  w.u16(static_cast<uint16_t>(game.result.points));
  for (const Player& p : game.players) {
    for (const uint8_t c : p.counts) w.u8(c);
    w.u8(p.meldCount);
    for (const Meld& m : p.melds) {
      w.u8(static_cast<uint8_t>(m.type));
      w.u8(m.kind);
    }
    w.u8(p.discardCount);
    for (const uint8_t d : p.discards) w.u8(d);
    w.u16(static_cast<uint16_t>(p.score));
  }
}

bool decode(const uint8_t* in, Game& game) {
  Reader r{in};
  if (r.u8() != 'J' || r.u8() != 1) return false;
  Game g;
  for (uint8_t& t : g.wall) t = r.u8();
  g.wallPos = r.u8();
  g.wallEnd = r.u8();
  g.dealer = r.u8();
  g.turn = r.u8();
  const uint8_t phase = r.u8();
  g.discard = r.u8();
  g.discarder = r.u8();
  g.drawn = r.u8();
  const uint8_t level = r.u8();
  g.hands = r.u16();
  g.started = r.u8() != 0;
  g.rng = r.u32();
  g.result.winner = r.u8();
  g.result.payer = r.u8();
  g.result.tile = r.u8();
  g.result.faan = r.u8();
  g.result.hands = r.u16();
  g.result.dragonPungs = r.u8();
  g.result.points = static_cast<int16_t>(r.u16());
  if (phase > static_cast<uint8_t>(Phase::Over) || level > 1 || g.dealer >= kSeats || g.turn >= kSeats ||
      g.wallPos > g.wallEnd || g.wallEnd > kWallTiles) {
    return false;
  }
  g.phase = static_cast<Phase>(phase);
  g.level = static_cast<Level>(level);
  // Every tile accounted for: what has left the wall is in a hand, a set or a
  // discard pool, kind by kind. A save that loses or invents a tile is refused.
  int drawnFromWall[K] = {};
  int wallTotal[K] = {};
  for (int i = 0; i < kWallTiles; ++i) {
    if (g.wall[i] >= K) return false;
    ++wallTotal[g.wall[i]];
    if (i < g.wallPos || i >= g.wallEnd) ++drawnFromWall[g.wall[i]];
  }
  for (int k = 0; k < K; ++k) {
    if (wallTotal[k] != 4) return false;
  }
  int held[K] = {};
  for (Player& p : g.players) {
    for (uint8_t& c : p.counts) c = r.u8();
    p.meldCount = r.u8();
    for (Meld& m : p.melds) {
      const uint8_t type = r.u8();
      m.kind = r.u8();
      if (type > static_cast<uint8_t>(MeldType::ConcealedKong)) return false;
      m.type = static_cast<MeldType>(type);
    }
    p.discardCount = r.u8();
    for (uint8_t& d : p.discards) d = r.u8();
    p.score = static_cast<int16_t>(r.u16());
    if (p.meldCount > kMaxMelds || p.discardCount > kMaxDiscards) return false;
    for (int k = 0; k < K; ++k) {
      if (p.counts[k] > 4) return false;
      held[k] += p.counts[k];
    }
    for (int m = 0; m < p.meldCount; ++m) {
      const Meld& meld = p.melds[m];
      if (meld.kind >= K) return false;
      if (meld.type == MeldType::Chow) {
        if (!chowStart(meld.kind)) return false;
        for (int k = meld.kind; k < meld.kind + 3; ++k) ++held[k];
      } else {
        held[meld.kind] += meld.type == MeldType::Pung ? 3 : 4;
      }
    }
    for (int d = 0; d < p.discardCount; ++d) {
      if (p.discards[d] >= K) return false;
      ++held[p.discards[d]];
    }
  }
  for (int k = 0; k < K; ++k) {
    if (held[k] != drawnFromWall[k]) return false;
  }
  game = g;
  return true;
}

}  // namespace mj4
