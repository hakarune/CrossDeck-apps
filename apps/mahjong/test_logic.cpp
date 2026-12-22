// From CrossRetro's host tests. GPL-3.0-or-later.
// MAHJONG's rules: complete hands, shanten, scoring, the player's claims, the
// save, and whole hands played to the end by the device in every seat.

#include <chrono>
#include <cstdio>
#include <cstring>

#include "MahjongCore.h"

using namespace mj4;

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

// "123m" style: digits then a suit letter; p dots, s bamboo, m characters,
// z honours 1-7 (E S W N, red green white).
void parse(const char* text, uint8_t* counts) {
  std::memset(counts, 0, mahjong::kKinds);
  int pending[16];
  int n = 0;
  for (const char* c = text; *c; ++c) {
    if (*c >= '1' && *c <= '9') {
      pending[n++] = *c - '1';
      continue;
    }
    const int base = *c == 'p' ? 0 : *c == 's' ? 9 : *c == 'm' ? 18 : 27;
    for (int i = 0; i < n; ++i) ++counts[base + pending[i]];
    n = 0;
  }
}

void testCompleteHandsAndShanten() {
  uint8_t c[mahjong::kKinds];
  parse("123p456p789p123s55z", c);
  CHECK(isComplete(c, 0));
  CHECK(shanten(c, 0) == -1);
  parse("111p222p333p444p55p", c);
  CHECK(isComplete(c, 0));
  parse("123p456p789p123s5z6z", c);
  CHECK(!isComplete(c, 0));
  // Thirteen tiles one away from winning.
  parse("123p456p789p123s5z", c);
  CHECK(shanten(c, 0) == 0);
  parse("123p456p78p123s55z", c);
  CHECK(shanten(c, 0) == 0);
  // A hand of nothing: far from it, but finite.
  parse("19p19s19m1234567z", c);
  CHECK(shanten(c, 0) >= 5 && shanten(c, 0) <= 8);
  // With claimed sets the hand is shorter.
  parse("123p55z", c);
  CHECK(isComplete(c, 3));
  parse("55z", c);
  CHECK(isComplete(c, 4));
  parse("5z", c);
  CHECK(shanten(c, 4) == 0);
}

Game handOf(const char* text, const int melds = 0) {
  Game g;
  g.dealer = 0;
  parse(text, g.players[0].counts);
  g.players[0].meldCount = static_cast<uint8_t>(melds);
  return g;
}

void testScoring() {
  Game g = handOf("123p456p789p234p55p");
  Result r = score(g, 0, 4, true);
  CHECK(r.hands & FullFlush);
  CHECK(r.hands & SelfDrawn);
  CHECK(r.hands & AllChows);
  CHECK(r.faan == 1 + 7 + 1);
  CHECK(r.points == 64);

  g = handOf("111p999p555z777z22z");
  r = score(g, 0, 27, false);
  CHECK(r.hands & AllPungs);
  CHECK(r.hands & HalfFlush);
  CHECK(r.hands & Concealed);
  CHECK(r.dragonPungs == 2);
  CHECK(r.faan == 3 + 3 + 1 + 2);

  // East is the dealer's seat wind and the prevailing wind: two faan.
  g = handOf("111z123p456s789m55p");
  r = score(g, 0, 18, false);
  CHECK((r.hands & SeatWind) && (r.hands & PrevailingWind));
  CHECK(r.faan == 1 + 1 + 1);

  // A plain mixed hand on a claimed discard scores nothing and still wins.
  g = handOf("123p456s789m55p");
  g.players[0].meldCount = 1;
  g.players[0].melds[0].type = MeldType::Pung;
  g.players[0].melds[0].kind = 12;
  r = score(g, 0, 4, false);
  CHECK(r.faan == 0);
  CHECK(r.points == 1);
}

void testClaimOptions() {
  Game g = handOf("23p55p789s123m4567z");
  g.phase = Phase::PlayerClaim;
  g.discard = 0;    // 1 dots
  g.discarder = 3;  // the seat on the left
  Options o = claimOptions(g);
  CHECK(o.chowCount == 1 && o.chows[0] == 0);
  CHECK(!o.pung);
  g.discarder = 1;  // the right-hand seat: no chow
  o = claimOptions(g);
  CHECK(o.chowCount == 0);
  g.discard = 4;  // 5 dots, which the player holds two of
  o = claimOptions(g);
  CHECK(o.pung && !o.kong);
  // The player's own discard is never theirs to claim.
  g.discarder = 0;
  o = claimOptions(g);
  CHECK(!o.pung && !o.win);
}

// Hand sizes legal for the phase: 13 waiting, 14 acting, counting each claimed
// set as three tiles.
bool sizesLegal(const Game& g) {
  for (int s = 0; s < kSeats; ++s) {
    const int size = handSize(g.players[s]) + g.players[s].meldCount * 3;
    const bool acting = g.phase == Phase::Act && g.turn == s;
    if (g.phase == Phase::Over) continue;
    if (size != (acting ? 14 : 13)) return false;
  }
  return true;
}

void playAHand(Game& g, int& steps, const bool claimWhenAllowed) {
  steps = 0;
  while (g.phase != Phase::Over && steps < 2000) {
    ++steps;
    if (step(g)) {
      CHECK(sizesLegal(g));
      continue;
    }
    if (g.phase == Phase::Act && g.turn == 0) {
      if (canSelfDraw(g)) {
        CHECK(playerSelfDraw(g));
      } else {
        CHECK(playerDiscard(g, suggestDiscard(g, 0)));
      }
    } else if (g.phase == Phase::PlayerClaim) {
      const Options o = claimOptions(g);
      if (o.win) {
        CHECK(playerClaim(g, Claim::Win));
      } else if (claimWhenAllowed && o.pung) {
        CHECK(playerClaim(g, Claim::Pung));
      } else if (claimWhenAllowed && o.chowCount > 0) {
        CHECK(playerClaim(g, Claim::Chow, o.chows[0]));
      } else {
        CHECK(playerClaim(g, Claim::Pass));
      }
    }
    CHECK(sizesLegal(g));
    // The save's own audit: every tile in exactly one place.
    uint8_t bytes[kSaveBytes];
    encode(g, bytes);
    Game back;
    CHECK(decode(bytes, back));
  }
  CHECK(g.phase == Phase::Over);
}

void testWholeMatches() {
  int wins = 0;
  int draws = 0;
  int selfDrawn = 0;
  int playerWins = 0;
  int maxSteps = 0;
  const auto started = std::chrono::steady_clock::now();
  for (uint32_t seed = 1; seed <= 60; ++seed) {
    Game g;
    g.level = seed % 2 ? Level::Normal : Level::Easy;
    newMatch(g, seed * 2654435761u);
    for (int hand = 0; hand < 5; ++hand) {
      if (hand > 0) startHand(g);
      int steps = 0;
      playAHand(g, steps, seed % 3 == 0);
      if (steps > maxSteps) maxSteps = steps;
      if (g.result.winner == kNoSeat) {
        ++draws;
      } else {
        ++wins;
        if (g.result.payer == kNoSeat) ++selfDrawn;
        if (g.result.winner == 0) ++playerWins;
        // The winner's hand really is complete.
        CHECK(isComplete(g.players[g.result.winner].counts, g.players[g.result.winner].meldCount));
        CHECK(g.result.points >= 1 && g.result.points <= 64);
      }
      int sum = 0;
      for (const Player& p : g.players) sum += p.score;
      CHECK(sum == 0);
    }
    CHECK(g.hands == 5);
  }
  const auto ms =
      std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - started).count();
  std::printf("  300 hands: %d won (%d self-drawn, %d by seat 0), %d drawn, longest %d steps, %lld ms\n", wins,
              selfDrawn, playerWins, draws, maxSteps, static_cast<long long>(ms));
  CHECK(wins > 150);
  CHECK(selfDrawn > 0);
  CHECK(playerWins > 0);
}

void testIllegalMovesAreRefused() {
  Game g;
  newMatch(g, 99);
  // Not the player's turn to act yet: the dealer (seat 0) has not drawn.
  CHECK(!playerDiscard(g, 0));
  CHECK(step(g));  // the draw
  CHECK(g.phase == Phase::Act && g.turn == 0);
  int missing = -1;
  for (int k = 0; k < mahjong::kKinds; ++k) {
    if (g.players[0].counts[k] == 0) {
      missing = k;
      break;
    }
  }
  CHECK(missing >= 0 && !playerDiscard(g, static_cast<uint8_t>(missing)));
  CHECK(!playerClaim(g, Claim::Pung));
  CHECK(!step(g));  // the player's move: the device waits
  CHECK(playerDiscard(g, suggestDiscard(g, 0)));
  CHECK(g.phase == Phase::Claims);
  CHECK(!playerDiscard(g, 0));
}

void testTheSaveRefusesALostTile() {
  Game g;
  newMatch(g, 1234);
  for (int i = 0; i < 9; ++i) step(g);
  uint8_t bytes[kSaveBytes];
  encode(g, bytes);
  Game back;
  CHECK(decode(bytes, back));
  CHECK(back.wallPos == g.wallPos && back.turn == g.turn && back.phase == g.phase);
  CHECK(std::memcmp(back.players[1].counts, g.players[1].counts, mahjong::kKinds) == 0);
  bytes[0] = 'X';
  CHECK(!decode(bytes, back));
  encode(g, bytes);
  // Seat 0's first count is two bytes after the header fields; bump a count
  // by finding a held kind and adding one: the audit must catch it.
  Game tampered = g;
  for (int k = 0; k < mahjong::kKinds; ++k) {
    if (tampered.players[0].counts[k] > 0 && tampered.players[0].counts[k] < 4) {
      ++tampered.players[0].counts[k];
      break;
    }
  }
  encode(tampered, bytes);
  CHECK(!decode(bytes, back));
}

}  // namespace

int main() {
  testCompleteHandsAndShanten();
  testScoring();
  testClaimOptions();
  testIllegalMovesAreRefused();
  testTheSaveRefusesALostTile();
  testWholeMatches();
  std::printf("mahjong: %d checks, %d failed\n", checks, failures);
  return failures ? 1 : 0;
}
