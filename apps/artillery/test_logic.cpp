// From CrossRetro's host tests. GPL-3.0-or-later.
// Artillery's rules and physics, its CPU aim and its screen geometry.
//
// The core is deterministic given a seed and the chosen angles and powder, so
// every property here is exact rather than statistical except the difficulty
// ordering, which samples enough shots for a stable separation.

#include <cstdio>
#include <cstdlib>
#include <initializer_list>

#include "ArtilleryCore.h"

using namespace artillery;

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

bool insideCastle(const Game& game, const Side owner, const int x, const int y) {
  const int left = castleX(game, owner);
  return x >= left && x <= left + kCastleWidth && y >= kCastleTop && y <= kGroundY;
}

void testOpeningPosition() {
  Game game{};
  start(game, Mode::Solo, Difficulty::Normal, 12345);
  CHECK(game.mode == Mode::Solo);
  CHECK(game.difficulty == Difficulty::Normal);
  CHECK(game.turn == Side::Left);
  CHECK(!game.over);
  CHECK(!isCpuTurn(game));
  CHECK(canAct(game));
  CHECK(game.hp[0] == kCastleHp);
  CHECK(game.hp[1] == kCastleHp);
  CHECK(game.angle[0] == kDefaultAngle);
  CHECK(game.angle[1] == kDefaultAngle);
  CHECK(game.powder[0] == kDefaultPowder);
  CHECK(game.powder[1] == kDefaultPowder);
  CHECK(game.wind >= -kMaxWind && game.wind <= kMaxWind);
  CHECK(game.shots[0] == 0 && game.shots[1] == 0);
  CHECK(game.hits[0] == 0 && game.hits[1] == 0);
  CHECK(game.trailCount == 0);
  CHECK(trailAt(game, 0) == nullptr);

  Game two{};
  start(two, Mode::TwoPlayer, Difficulty::Easy, 1);
  CHECK(two.mode == Mode::TwoPlayer);
  CHECK(two.turn == Side::Left);
  CHECK(!isCpuTurn(two));
  CHECK(canAct(two));

  // Same seed gives the same opening wind and generator.
  Game same{};
  start(same, Mode::Solo, Difficulty::Normal, 12345);
  CHECK(same.wind == game.wind);
  uint32_t a = game.rng;
  uint32_t b = same.rng;
  CHECK(nextRandom(a) == nextRandom(b));
}

void testAdjustClampsAndBelongsToCurrentSide() {
  Game game{};
  start(game, Mode::TwoPlayer, Difficulty::Normal, 7);
  CHECK(game.angle[0] == kDefaultAngle);
  CHECK(game.angle[1] == kDefaultAngle);

  CHECK(adjustAngle(game, 2));
  CHECK(game.angle[0] == kDefaultAngle + 2 * kAngleStep);
  CHECK(game.angle[1] == kDefaultAngle);
  CHECK(adjustAngle(game, 100));
  CHECK(game.angle[0] == kMaxAngle);
  CHECK(!adjustAngle(game, 1));
  CHECK(adjustAngle(game, -100));
  CHECK(game.angle[0] == kMinAngle);
  CHECK(!adjustAngle(game, -1));
  CHECK(!adjustAngle(game, 0));

  CHECK(adjustPowder(game, -1));
  CHECK(game.powder[0] == kDefaultPowder - kPowderStep);
  CHECK(adjustPowder(game, -100));
  CHECK(game.powder[0] == kMinPowder);
  CHECK(!adjustPowder(game, -1));
  CHECK(adjustPowder(game, 100));
  CHECK(game.powder[0] == kMaxPowder);
  CHECK(!adjustPowder(game, 1));
  CHECK(!adjustPowder(game, 0));

  // Swapping the turn swaps which side the controls write.
  game.turn = Side::Right;
  CHECK(adjustAngle(game, -1));
  CHECK(game.angle[0] == kMinAngle);
  CHECK(game.angle[1] == kDefaultAngle - kAngleStep);

  // On the computer's turn the human controls refuse to move anything.
  game.mode = Mode::Solo;
  game.turn = Side::Right;
  CHECK(isCpuTurn(game));
  CHECK(!canAct(game));
  const int8_t before = game.angle[1];
  CHECK(!adjustAngle(game, 1));
  CHECK(!adjustPowder(game, 1));
  CHECK(game.angle[1] == before);
  CHECK(!takeCpuShot(game) || !isCpuTurn(game));
}

void testPhysicsAndWind() {
  Game game{};
  start(game, Mode::TwoPlayer, Difficulty::Normal, 3);
  classicField(game);  // fixed geometry: the shots below are tuned to it
  game.wind = 0;

  // The default 45 degrees and 60 powder is an exact hit with no wind, from
  // both sides, so the opening controls teach the right thing before wind.
  const ShotInfo left = simulate(game, Side::Left, kDefaultAngle, kDefaultPowder, nullptr);
  CHECK(left.hit);
  CHECK(insideCastle(game, Side::Right, left.impactX, left.impactY));
  const ShotInfo right = simulate(game, Side::Right, kDefaultAngle, kDefaultPowder, nullptr);
  CHECK(right.hit);
  CHECK(insideCastle(game, Side::Left, right.impactX, right.impactY));

  // More powder reaches farther, and the shot leaves the muzzle at the start
  // of its trail.
  Trail trail{};
  const ShotInfo weak = simulate(game, Side::Left, 45, 20, nullptr);
  const ShotInfo strong = simulate(game, Side::Left, 45, 80, nullptr);
  CHECK(!weak.hit);
  CHECK(strong.impactX > weak.impactX);
  const ShotInfo withTrail = simulate(game, Side::Left, 45, 60, &trail);
  CHECK(withTrail.hit);
  CHECK(trail.count > 2);
  CHECK(trail.count <= kMaxTrailPoints);
  CHECK(trail.side == static_cast<uint8_t>(Side::Left));
  CHECK(trail.points[0].x == kLeftMuzzleX);
  CHECK(trail.points[0].y == kMuzzleY);
  CHECK(trail.points[trail.count - 1].x == withTrail.impactX);
  CHECK(trail.points[trail.count - 1].y == withTrail.impactY);

  // Wind is signed: positive blows right, negative left. Measure a shot that
  // lands on the ground short of the castle so the displacement is visible.
  game.wind = kMaxWind;
  const ShotInfo pushed = simulate(game, Side::Left, 45, 20, nullptr);
  game.wind = -kMaxWind;
  const ShotInfo held = simulate(game, Side::Left, 45, 20, nullptr);
  CHECK(pushed.impactX > held.impactX);
  game.wind = 0;
  const ShotInfo calm = simulate(game, Side::Left, 45, 20, nullptr);
  CHECK(calm.impactX > held.impactX && pushed.impactX > calm.impactX);

  // A right-side shot is the mirror image.
  game.wind = kMaxWind;
  const ShotInfo rightPushed = simulate(game, Side::Right, 45, 20, nullptr);
  game.wind = -kMaxWind;
  const ShotInfo rightHeld = simulate(game, Side::Right, 45, 20, nullptr);
  CHECK(rightPushed.impactX > rightHeld.impactX);

  // Steep shots can leave the top of the field and still come back down; they
  // must not be reported as a hit while they are above the castle.
  game.wind = 0;
  const ShotInfo high = simulate(game, Side::Left, 85, 100, nullptr);
  CHECK(!high.hit || insideCastle(game, Side::Right, high.impactX, high.impactY));
}

void testCastleTakesThreeHits() {
  Game game{};
  start(game, Mode::TwoPlayer, Difficulty::Normal, 99);
  classicField(game);
  game.wind = 0;
  game.angle[0] = 45;
  game.powder[0] = 60;
  game.angle[1] = 45;
  game.powder[1] = 60;

  game.wind = 0;
  CHECK(fire(game));
  CHECK(game.lastShot == ShotResult::CastleHit);
  CHECK(game.hp[1] == kCastleHp - 1);
  CHECK(game.hp[0] == kCastleHp);
  CHECK(game.turn == Side::Right);
  CHECK(!game.over);
  CHECK(game.hits[0] == 1 && game.shots[0] == 1);

  game.wind = 0;
  CHECK(fire(game));
  CHECK(game.hp[0] == kCastleHp - 1);
  CHECK(game.turn == Side::Left);

  game.wind = 0;
  CHECK(fire(game));
  CHECK(game.hp[1] == 1);
  CHECK(!game.over);

  game.wind = 0;
  CHECK(fire(game));
  CHECK(game.hp[0] == 1);
  CHECK(!game.over);

  game.wind = 0;
  CHECK(fire(game));
  CHECK(game.hp[1] == 0);
  CHECK(game.over);
  CHECK(game.winner == Side::Left);
  CHECK(game.lastShot == ShotResult::CastleDestroyed);
  CHECK(game.hits[0] == 3);
  CHECK(game.shots[0] == 3);

  // A finished game changes nothing further.
  const int hpLeft = game.hp[0];
  const uint8_t trails = game.trailCount;
  CHECK(!fire(game));
  CHECK(!adjustAngle(game, 1));
  CHECK(!adjustPowder(game, 1));
  CHECK(game.hp[0] == hpLeft);
  CHECK(game.trailCount == trails);
}

void testTurnAndWindChange() {
  Game game{};
  start(game, Mode::Solo, Difficulty::Easy, 555);
  game.wind = 0;
  game.angle[0] = 20;
  game.powder[0] = 25;
  CHECK(fire(game));
  CHECK(game.turn == Side::Right);
  CHECK(isCpuTurn(game));
  CHECK(!canAct(game));
  CHECK(game.shots[0] == 1);
  CHECK(game.trailCount == 1);
  const Trail* trail = trailAt(game, 0);
  CHECK(trail != nullptr);
  CHECK(trail->count > 2);
  CHECK(!game.over);

  // Wind either stays put or changes once for the new turn; never in between.
  // Run a long two-player sequence and check every transition.
  Game two{};
  start(two, Mode::TwoPlayer, Difficulty::Normal, 2026);
  two.hp[0] = 100;
  two.hp[1] = 100;
  for (int shot = 0; shot < 60; ++shot) {
    const int beforeWind = two.wind;
    two.angle[0] = 15 + (shot % 5) * 15;
    two.angle[1] = 20 + (shot % 4) * 15;
    two.powder[0] = 10 + (shot % 6) * 10;
    two.powder[1] = 15 + (shot % 5) * 10;
    const Side shooter = two.turn;
    CHECK(fire(two));
    CHECK(!two.over);
    CHECK(two.turn != shooter);
    CHECK(two.wind >= -kMaxWind && two.wind <= kMaxWind);
    if (two.windChanged) {
      CHECK(two.wind != beforeWind);
    } else {
      CHECK(two.wind == beforeWind);
    }
  }
}

void testTrailRingKeepsTheMostRecentShots() {
  Game game{};
  start(game, Mode::TwoPlayer, Difficulty::Normal, 4);
  game.hp[0] = 100;
  game.hp[1] = 100;
  for (int i = 0; i < kMaxTrails + 5; ++i) {
    game.angle[0] = 10;
    game.angle[1] = 10;
    game.powder[0] = 15;
    game.powder[1] = 15;
    CHECK(fire(game));
    CHECK(game.trailCount <= kMaxTrails);
    CHECK(trailAt(game, 0) != nullptr);
    CHECK(trailAt(game, game.trailCount - 1) != nullptr);
    CHECK(trailAt(game, game.trailCount) == nullptr);
    CHECK(trailAt(game, -1) == nullptr);
  }
  CHECK(game.trailCount == kMaxTrails);
  CHECK(game.shots[0] + game.shots[1] == kMaxTrails + 5);
}

void testDifficultyOrdering() {
  const int trials = 300;
  int easyHits = 0;
  int normalHits = 0;
  int hardHits = 0;
  for (int difficulty = 0; difficulty < 3; ++difficulty) {
    const Difficulty level = static_cast<Difficulty>(difficulty);
    int hits = 0;
    for (int i = 0; i < trials; ++i) {
      Game game{};
      start(game, Mode::Solo, level, 1000u + static_cast<uint32_t>(i * 37));
      game.mode = Mode::Solo;
      game.turn = Side::Right;
      game.hp[0] = 50;
      game.hp[1] = 50;
      game.wind = static_cast<int8_t>((i % (2 * kMaxWind + 1)) - kMaxWind);
      const uint16_t before = game.hits[1];
      CHECK(takeCpuShot(game));
      CHECK(game.hits[1] == before + (game.lastShot == ShotResult::CastleHit ||
                                             game.lastShot == ShotResult::CastleDestroyed
                                         ? 1
                                         : 0));
      if (game.hits[1] > before) ++hits;
    }
    if (level == Difficulty::Easy) easyHits = hits;
    if (level == Difficulty::Normal) normalHits = hits;
    if (level == Difficulty::Hard) hardHits = hits;
  }
  CHECK(hardHits == trials);
  CHECK(easyHits < normalHits);
  CHECK(normalHits < hardHits);

  // Same seed and level choose the same shot.
  Game a{};
  Game b{};
  start(a, Mode::Solo, Difficulty::Normal, 4242);
  start(b, Mode::Solo, Difficulty::Normal, 4242);
  a.turn = b.turn = Side::Right;
  a.hp[0] = b.hp[0] = 50;
  a.wind = b.wind = 3;
  CHECK(takeCpuShot(a));
  CHECK(takeCpuShot(b));
  CHECK(a.angle[1] == b.angle[1]);
  CHECK(a.powder[1] == b.powder[1]);
  CHECK(a.lastShot == b.lastShot);
  CHECK(a.wind == b.wind);

  // The CPU cannot be made to fire twice in one turn, or for the wrong side.
  Game turn{};
  start(turn, Mode::Solo, Difficulty::Hard, 11);
  CHECK(!takeCpuShot(turn));
  turn.turn = Side::Right;
  CHECK(takeCpuShot(turn));
  CHECK(turn.turn == Side::Left);
  CHECK(!takeCpuShot(turn));
}

void testOffFieldShotExistsAndScoresAMiss() {
  Game game{};
  start(game, Mode::TwoPlayer, Difficulty::Normal, 12);
  bool found = false;
  for (int wind = -kMaxWind; wind <= kMaxWind && !found; ++wind) {
    game.wind = static_cast<int8_t>(wind);
    for (int angle = kMinAngle; angle <= kMaxAngle && !found; angle += kAngleStep) {
      for (int powder = kMinPowder; powder <= kMaxPowder && !found; powder += kPowderStep) {
        const ShotInfo info = simulate(game, Side::Left, angle, powder, nullptr);
        if (info.offField) {
          found = true;
          CHECK(!info.hit);
          CHECK(info.impactX > kWorldWidth || info.impactX < 0);
        }
      }
    }
  }
  CHECK(found);

  game.hp[0] = 50;
  game.hp[1] = 50;
  if (found) {
    // Find and fire one of them.
    game.wind = -kMaxWind;
    game.angle[0] = 45;
    game.powder[0] = 100;
    bool firedOff = false;
    for (int angle = kMinAngle; angle <= kMaxAngle && !firedOff; angle += kAngleStep) {
      for (int powder = kMinPowder; powder <= kMaxPowder && !firedOff; powder += kPowderStep) {
        const ShotInfo info = simulate(game, Side::Left, angle, powder, nullptr);
        if (info.offField) {
          game.angle[0] = static_cast<int8_t>(angle);
          game.powder[0] = static_cast<int8_t>(powder);
          firedOff = true;
        }
      }
    }
    CHECK(firedOff);
    const uint16_t before = game.hits[0];
    CHECK(fire(game));
    CHECK(game.lastShot == ShotResult::MissOut);
    CHECK(game.hits[0] == before);
  }
}

}  // namespace

void testRolledFields() {
  // Every game rolls its own field: castles near their edges, a hill between
  // them clear of both, and a shot that can hit at no wind and full wind.
  int hills = 0;
  int distinctLeft = 0;
  int lastLeft = -1;
  for (uint32_t seed = 1; seed <= 60; ++seed) {
    Game game{};
    start(game, Mode::TwoPlayer, Difficulty::Normal, seed * 7919u);
    const Field& f = game.field;
    CHECK(f.castleLeft[0] >= kCastleEdgeMin && f.castleLeft[0] <= kCastleEdgeMax);
    CHECK(kWorldWidth - kCastleWidth - f.castleLeft[1] >= kCastleEdgeMin);
    CHECK(kWorldWidth - kCastleWidth - f.castleLeft[1] <= kCastleEdgeMax);
    if (f.castleLeft[0] != lastLeft) ++distinctLeft;
    lastLeft = f.castleLeft[0];
    if (f.hillHeight > 0) {
      ++hills;
      CHECK(f.hillHeight >= kHillMinHeight && f.hillHeight <= kHillMaxHeight);
      CHECK(f.hillX - f.hillHalfWidth >= f.castleLeft[0] + kCastleWidth + kHillClearance);
      CHECK(f.hillX + f.hillHalfWidth <= f.castleLeft[1] - kHillClearance);
      // Highest at its centre, flat at both castles.
      CHECK(groundY(f, f.hillX) == kGroundY - f.hillHeight);
      CHECK(groundY(f, f.castleLeft[0] + kCastleWidth) == kGroundY);
      CHECK(groundY(f, f.castleLeft[1]) == kGroundY);
    }
    CHECK(muzzleX(game, Side::Left) == f.castleLeft[0] + kCastleWidth / 2);
    // HARD always finds a hit on any field, at the strongest winds too.
    for (const int wind : {-kMaxWind, 0, kMaxWind}) {
      Game cpu = game;
      cpu.mode = Mode::Solo;
      cpu.difficulty = Difficulty::Hard;
      cpu.turn = Side::Right;
      cpu.wind = static_cast<int8_t>(wind);
      CHECK(takeCpuShot(cpu));
      CHECK(cpu.hits[1] == 1);
    }
  }
  CHECK(hills == 60);
  CHECK(distinctLeft > 30);

  // The hill is ground: a flat shot into it stops on its slope, short of the
  // far castle, where on the classic field the same shot flies on.
  Game game{};
  start(game, Mode::TwoPlayer, Difficulty::Normal, 3);
  classicField(game);
  game.wind = 0;
  const ShotInfo open = simulate(game, Side::Left, 20, 70, nullptr);
  game.field.hillX = kWorldWidth / 2;
  game.field.hillHalfWidth = 120;
  game.field.hillHeight = 140;
  const ShotInfo blocked = simulate(game, Side::Left, 20, 70, nullptr);
  CHECK(!blocked.hit);
  CHECK(blocked.impactX < open.impactX);
  CHECK(blocked.impactX > kWorldWidth / 2 - 120 && blocked.impactX < kWorldWidth / 2);
  CHECK(blocked.impactY < kGroundY);
}

int main() {
  testOpeningPosition();
  testAdjustClampsAndBelongsToCurrentSide();
  testPhysicsAndWind();
  testCastleTakesThreeHits();
  testTurnAndWindChange();
  testTrailRingKeepsTheMostRecentShots();
  testDifficultyOrdering();
  testOffFieldShotExistsAndScoresAMiss();
  testRolledFields();
  std::printf("%d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
