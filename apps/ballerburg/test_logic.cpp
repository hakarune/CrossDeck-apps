// From CrossRetro's host tests. GPL-3.0-or-later.
// Ballerburg-lite's rules, physics, parts, and CPU aim.
//
// The core is deterministic given a seed, cannon, angle, and powder, so every
// property here is exact: which part a shot hits, how wind moves a shot, when a
// king or powder magazine ends the game, and when the last cannon falls.

#include <cstdio>
#include <cstdlib>
#include <initializer_list>

#include "BallerburgCore.h"

using namespace ballerburg;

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

struct FoundShot {
  bool found = false;
  int angle = 0;
  int powder = 0;
};

FoundShot findPartShot(const Game& game, const Side shooter, const Side owner, const PartKind part) {
  const int cannon = activeCannon(game, shooter);
  if (cannon < 0) return {};
  for (int angle = 0; angle <= 90; angle += kAngleStep) {
    for (int powder = kMinPowder; powder <= kMaxPowder; powder += kPowderStep) {
      const ShotInfo info = simulate(game, shooter, cannon, angle, powder, nullptr);
      if (info.hitPart && info.castleSide == owner && info.part == part) return {true, angle, powder};
    }
  }
  return {};
}

FoundShot findCastleShot(const Game& game, const Side shooter) {
  const int cannon = activeCannon(game, shooter);
  if (cannon < 0) return {};
  for (int angle = 0; angle <= 90; angle += kAngleStep) {
    for (int powder = kMinPowder; powder <= kMaxPowder; powder += kPowderStep) {
      const ShotInfo info = simulate(game, shooter, cannon, angle, powder, nullptr);
      if (info.hitCastle && info.castleSide == otherSide(shooter)) return {true, angle, powder};
    }
  }
  return {};
}

FoundShot findWallShot(const Game& game, const Side shooter) {
  const int cannon = activeCannon(game, shooter);
  if (cannon < 0) return {};
  for (int angle = 0; angle <= 90; angle += kAngleStep) {
    for (int powder = kMinPowder; powder <= kMaxPowder; powder += kPowderStep) {
      const ShotInfo info = simulate(game, shooter, cannon, angle, powder, nullptr);
      if (info.hitCastle && !info.hitPart && info.castleSide == otherSide(shooter)) return {true, angle, powder};
    }
  }
  return {};
}

void testOpeningPosition() {
  Game game{};
  start(game, Mode::Solo, Difficulty::Normal, CastleLayout::Keep, 12345);
  CHECK(game.mode == Mode::Solo);
  CHECK(game.difficulty == Difficulty::Normal);
  CHECK(game.layout == CastleLayout::Keep);
  CHECK(game.turn == Side::Left);
  CHECK(!game.over);
  CHECK(!isCpuTurn(game));
  CHECK(canAct(game));
  CHECK(game.angle[0] == kDefaultAngle && game.angle[1] == kDefaultAngle);
  CHECK(game.powder[0] == kDefaultPowder && game.powder[1] == kDefaultPowder);
  CHECK(game.wind >= -kMaxWind && game.wind <= kMaxWind);
  CHECK(game.shots[0] == 0 && game.shots[1] == 0);
  CHECK(game.hits[0] == 0 && game.hits[1] == 0);
  CHECK(game.wallHp[0] == kWallHp && game.wallHp[1] == kWallHp);
  CHECK(game.trailCount == 0);
  CHECK(trailAt(game, 0) == nullptr);
  CHECK(aliveCannons(game, Side::Left) == kCannonCount);
  CHECK(aliveCannons(game, Side::Right) == kCannonCount);
  for (int side = 0; side < 2; ++side) {
    for (int part = 0; part < static_cast<int>(PartKind::Count); ++part) {
      CHECK(game.alive[side][part] == 1);
    }
  }

  Game two{};
  start(two, Mode::TwoPlayer, Difficulty::Easy, CastleLayout::WideFort, 1);
  CHECK(two.mode == Mode::TwoPlayer);
  CHECK(two.layout == CastleLayout::WideFort);
  CHECK(two.turn == Side::Left);
  CHECK(!isCpuTurn(two));
  CHECK(canAct(two));

  Game same{};
  start(same, Mode::Solo, Difficulty::Normal, CastleLayout::Keep, 12345);
  CHECK(same.wind == game.wind);
  CHECK(same.field.mountainX == game.field.mountainX);
  CHECK(same.field.mountainHeight == game.field.mountainHeight);
  uint32_t a = game.rng;
  uint32_t b = same.rng;
  CHECK(nextRandom(a) == nextRandom(b));
}

void testCastleLayouts() {
  Game game{};
  start(game, Mode::TwoPlayer, Difficulty::Normal, CastleLayout::Keep, 3);
  classicField(game);
  for (int l = 0; l < static_cast<int>(CastleLayout::Count); ++l) {
    game.layout = static_cast<CastleLayout>(l);
    for (int s = 0; s < 2; ++s) {
      const Side owner = s == 0 ? Side::Left : Side::Right;
      const Rect castle = castleRect(game, owner);
      for (int k = 0; k < static_cast<int>(PartKind::Count); ++k) {
        const PartKind part = static_cast<PartKind>(k);
        const Rect r = partRect(game, owner, part);
        CHECK(r.w > 0 && r.h > 0);
        if (part == PartKind::Vane) {
          CHECK(r.y < castle.y);
          CHECK(r.x >= castle.x && r.x + r.w <= castle.x + castle.w);
        } else {
          CHECK(r.x >= castle.x && r.y >= castle.y);
          CHECK(r.x + r.w <= castle.x + castle.w);
          CHECK(r.y + r.h <= castle.y + castle.h);
        }
      }
      const Point m = muzzlePoint(game, owner, 0);
      CHECK(m.x >= castle.x && m.x <= castle.x + castle.w);
      CHECK(m.y < castle.y);
    }
  }
  // Layouts actually move parts around.
  game.layout = CastleLayout::Keep;
  const Rect keepKing = partRect(game, Side::Left, PartKind::King);
  game.layout = CastleLayout::TwinTowers;
  const Rect towerKing = partRect(game, Side::Left, PartKind::King);
  CHECK(keepKing.x != towerKing.x || keepKing.y != towerKing.y || keepKing.w != towerKing.w);
  // The right side is the mirror image of the left side inside its castle.
  const int leftY = partRect(game, Side::Left, PartKind::CannonA).y;
  const int rightY = partRect(game, Side::Right, PartKind::CannonA).y;
  CHECK(leftY == rightY);
}

void testAdjustClampsAndCannonSelection() {
  Game game{};
  start(game, Mode::TwoPlayer, Difficulty::Normal, CastleLayout::Keep, 7);
  CHECK(game.angle[0] == kDefaultAngle && game.angle[1] == kDefaultAngle);
  CHECK(adjustAngle(game, 2));
  CHECK(game.angle[0] == kDefaultAngle + 2 * kAngleStep);
  CHECK(game.angle[1] == kDefaultAngle);
  CHECK(adjustAngle(game, 1000));
  CHECK(game.angle[0] == kMaxAngle);
  CHECK(!adjustAngle(game, 1));
  CHECK(adjustAngle(game, -1000));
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

  CHECK(activeCannon(game, Side::Left) == 0);
  CHECK(cycleCannon(game));
  CHECK(activeCannon(game, Side::Left) == 1);
  CHECK(cycleCannon(game));
  CHECK(activeCannon(game, Side::Left) == 0);
  CHECK(!selectCannon(game, 0));
  CHECK(selectCannon(game, 1));
  CHECK(!selectCannon(game, 1));
  CHECK(!selectCannon(game, 2));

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
  const uint8_t beforeAngle = game.angle[1];
  const int8_t beforePowder = game.powder[1];
  const int beforeCannon = activeCannon(game, Side::Right);
  CHECK(!adjustAngle(game, 1));
  CHECK(!adjustPowder(game, 1));
  CHECK(!cycleCannon(game));
  CHECK(!selectCannon(game, 0));
  CHECK(game.angle[1] == beforeAngle);
  CHECK(game.powder[1] == beforePowder);
  CHECK(activeCannon(game, Side::Right) == beforeCannon);
}

void testMountainBlocksStraightShots() {
  Game game{};
  start(game, Mode::TwoPlayer, Difficulty::Normal, CastleLayout::Keep, 9);
  classicField(game);
  game.wind = 0;

  for (int side = 0; side < 2; ++side) {
    const Side shooter = side == 0 ? Side::Left : Side::Right;
    for (int powder = kMinPowder; powder <= kMaxPowder; powder += 5) {
      const ShotInfo info = simulate(game, shooter, 0, 0, powder, nullptr);
      CHECK(!info.hitCastle);
      CHECK(!info.offField);
      CHECK(info.impactY <= kGroundY);
      CHECK(info.impactX > 200 && info.impactX < 600);
    }
  }

  // An arcing shot can still reach the enemy castle.
  const FoundShot hit = findCastleShot(game, Side::Left);
  CHECK(hit.found);

  // The mountain stays clear of both castles.
  const int leftEdge = game.field.mountainX - game.field.mountainHalfWidth;
  const int rightEdge = game.field.mountainX + game.field.mountainHalfWidth;
  CHECK(leftEdge > castleRect(game, Side::Left).x + castleRect(game, Side::Left).w);
  CHECK(rightEdge < castleRect(game, Side::Right).x);
  // Its top is higher than the muzzle, so it genuinely blocks horizontal fire.
  CHECK(groundY(game.field, game.field.mountainX) < muzzlePoint(game, Side::Left, 0).y);
}

void testPhysicsAndWind() {
  Game game{};
  start(game, Mode::TwoPlayer, Difficulty::Normal, CastleLayout::Keep, 3);
  classicField(game);
  game.wind = 0;

  // More powder carries farther, and the trail starts at the muzzle and ends at
  // the impact point.
  Trail trail{};
  const ShotInfo weak = simulate(game, Side::Left, 0, 35, kMinPowder, nullptr);
  const ShotInfo strong = simulate(game, Side::Left, 0, 35, kMaxPowder, nullptr);
  CHECK(strong.impactX > weak.impactX);
  const Point muzzle = muzzlePoint(game, Side::Left, 0);
  const ShotInfo withTrail = simulate(game, Side::Left, 0, 55, 15, &trail);
  CHECK(trail.count > 2);
  CHECK(trail.count <= kMaxTrailPoints);
  CHECK(trail.side == static_cast<uint8_t>(Side::Left));
  CHECK(trail.points[0].x == muzzle.x && trail.points[0].y == muzzle.y);
  CHECK(trail.points[trail.count - 1].x == withTrail.impactX);
  CHECK(trail.points[trail.count - 1].y == withTrail.impactY);

  // Wind is signed: positive blows right, negative left.
  game.wind = kMaxWind;
  const ShotInfo pushed = simulate(game, Side::Left, 0, 35, kMinPowder, nullptr);
  game.wind = -kMaxWind;
  const ShotInfo held = simulate(game, Side::Left, 0, 35, kMinPowder, nullptr);
  CHECK(pushed.impactX > held.impactX);
  game.wind = 0;
  const ShotInfo calm = simulate(game, Side::Left, 0, 35, kMinPowder, nullptr);
  CHECK(calm.impactX > held.impactX && pushed.impactX > calm.impactX);

  // A right-side shot has mirrored ground behavior.
  game.wind = kMaxWind;
  const ShotInfo rightPushed = simulate(game, Side::Right, 0, 35, kMinPowder, nullptr);
  game.wind = -kMaxWind;
  const ShotInfo rightHeld = simulate(game, Side::Right, 0, 35, kMinPowder, nullptr);
  CHECK(rightPushed.impactX > rightHeld.impactX);

  // Steep shots leave the top of the world and come back down; they must not
  // report a hit while above the castle.
  game.wind = 0;
  const ShotInfo high = simulate(game, Side::Left, 0, 85, kMaxPowder, nullptr);
  CHECK(!high.hitCastle || high.castleSide == Side::Right);
}

void testEveryPartCanBeHit() {
  Game game{};
  start(game, Mode::TwoPlayer, Difficulty::Normal, CastleLayout::Keep, 11);
  classicField(game);
  game.wind = 0;
  for (int l = 0; l < static_cast<int>(CastleLayout::Count); ++l) {
    game.layout = static_cast<CastleLayout>(l);
    for (int s = 0; s < 2; ++s) {
      const Side shooter = s == 0 ? Side::Left : Side::Right;
      const Side target = otherSide(shooter);
      for (int k = 0; k < static_cast<int>(PartKind::Count); ++k) {
        const PartKind part = static_cast<PartKind>(k);
        const FoundShot shot = findPartShot(game, shooter, target, part);
        if (!shot.found) {
          std::printf("no shot from %s to %s part %d in layout %d\n", shooter == Side::Left ? "left" : "right",
                      target == Side::Left ? "left" : "right", k, l);
        }
        CHECK(shot.found);
      }
    }
  }
}

void testHitResolution() {
  // King hit ends the game immediately for the shooter.
  {
    Game game{};
    start(game, Mode::TwoPlayer, Difficulty::Normal, CastleLayout::Keep, 21);
    classicField(game);
    game.wind = 0;
    const FoundShot shot = findPartShot(game, Side::Left, Side::Right, PartKind::King);
    CHECK(shot.found);
    game.angle[0] = static_cast<uint8_t>(shot.angle);
    game.powder[0] = static_cast<uint8_t>(shot.powder);
    CHECK(fire(game));
    CHECK(game.over);
    CHECK(game.winner == Side::Left);
    CHECK(game.endReason == EndReason::KingHit);
    CHECK(game.lastShot == ShotResult::KingHit);
    CHECK(game.lastHitOwner == Side::Right);
    CHECK(!partAlive(game, Side::Right, PartKind::King));
    CHECK(game.hits[0] == 1);
  }

  // Powder magazine hit explodes and ends the game.
  {
    Game game{};
    start(game, Mode::TwoPlayer, Difficulty::Normal, CastleLayout::Keep, 22);
    classicField(game);
    game.wind = 0;
    const FoundShot shot = findPartShot(game, Side::Left, Side::Right, PartKind::Powder);
    CHECK(shot.found);
    game.angle[0] = static_cast<uint8_t>(shot.angle);
    game.powder[0] = static_cast<uint8_t>(shot.powder);
    CHECK(fire(game));
    CHECK(game.over);
    CHECK(game.winner == Side::Left);
    CHECK(game.endReason == EndReason::MagazineExploded);
    CHECK(game.lastShot == ShotResult::MagazineExploded);
    CHECK(!partAlive(game, Side::Right, PartKind::Powder));
  }

  // Destroying one cannon switches the active cannon; destroying the second
  // ends the game.
  {
    Game game{};
    start(game, Mode::TwoPlayer, Difficulty::Normal, CastleLayout::Keep, 23);
    classicField(game);
    game.wind = 0;
    const FoundShot shotA = findPartShot(game, Side::Left, Side::Right, PartKind::CannonA);
    CHECK(shotA.found);
    game.angle[0] = static_cast<int8_t>(shotA.angle);
    game.powder[0] = static_cast<int8_t>(shotA.powder);
    CHECK(fire(game));
    CHECK(!game.over);
    CHECK(game.lastShot == ShotResult::CannonHit);
    CHECK(game.lastHitOwner == Side::Right);
    CHECK(!partAlive(game, Side::Right, PartKind::CannonA));
    CHECK(aliveCannons(game, Side::Right) == 1);
    CHECK(activeCannon(game, Side::Right) == 1);
    CHECK(game.turn == Side::Right);

    // Give the left side the turn again without a real right shot, then hit
    // the remaining cannon.
    game.turn = Side::Left;
    game.wind = 0;
    const FoundShot shotB = findPartShot(game, Side::Left, Side::Right, PartKind::CannonB);
    CHECK(shotB.found);
    game.angle[0] = static_cast<int8_t>(shotB.angle);
    game.powder[0] = static_cast<int8_t>(shotB.powder);
    CHECK(fire(game));
    CHECK(game.over);
    CHECK(game.winner == Side::Left);
    CHECK(game.endReason == EndReason::CannonsDestroyed);
    CHECK(game.lastShot == ShotResult::CannonsDestroyed);
    CHECK(!partAlive(game, Side::Right, PartKind::CannonB));
    CHECK(aliveCannons(game, Side::Right) == 0);
  }

  // Hitting a non-winning part does not end the game, and its part is marked
  // dead so a second hit cannot hit it again.
  {
    Game game{};
    start(game, Mode::TwoPlayer, Difficulty::Normal, CastleLayout::Keep, 24);
    classicField(game);
    game.wind = 0;
    const FoundShot shot = findPartShot(game, Side::Left, Side::Right, PartKind::Treasure);
    CHECK(shot.found);
    game.angle[0] = static_cast<uint8_t>(shot.angle);
    game.powder[0] = static_cast<uint8_t>(shot.powder);
    CHECK(fire(game));
    CHECK(!game.over);
    CHECK(game.lastShot == ShotResult::TreasureHit);
    CHECK(!partAlive(game, Side::Right, PartKind::Treasure));
    CHECK(game.turn == Side::Right);
    const ShotInfo info = simulate(game, Side::Left, 0, shot.angle, shot.powder, nullptr);
    CHECK(!(info.hitPart && info.part == PartKind::Treasure));
  }

  // A wall hit costs one wall point and does not end the game.
  {
    Game game{};
    start(game, Mode::TwoPlayer, Difficulty::Normal, CastleLayout::Keep, 25);
    classicField(game);
    game.wind = 0;
    const FoundShot shot = findWallShot(game, Side::Left);
    CHECK(shot.found);
    game.angle[0] = static_cast<uint8_t>(shot.angle);
    game.powder[0] = static_cast<uint8_t>(shot.powder);
    CHECK(fire(game));
    CHECK(!game.over);
    CHECK(game.lastShot == ShotResult::WallHit);
    CHECK(game.wallHp[1] == kWallHp - 1);
    CHECK(game.hits[0] == 1);
    CHECK(game.turn == Side::Right);
  }

  // A finished game changes nothing further.
  {
    Game game{};
    start(game, Mode::Solo, Difficulty::Easy, CastleLayout::Keep, 123);
    game.over = true;
    game.winner = Side::Right;
    const uint8_t trails = game.trailCount;
    CHECK(!fire(game));
    CHECK(!adjustAngle(game, 1));
    CHECK(!adjustPowder(game, 1));
    CHECK(!cycleCannon(game));
    CHECK(!takeCpuShot(game));
    CHECK(game.trailCount == trails);
    CHECK(game.winner == Side::Right);
  }
}

void testTurnAndWindChange() {
  Game game{};
  start(game, Mode::Solo, Difficulty::Easy, CastleLayout::Keep, 555);
  game.wind = 0;
  game.angle[0] = 20;
  game.powder[0] = 6;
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

  Game two{};
  start(two, Mode::TwoPlayer, Difficulty::Normal, CastleLayout::Keep, 2026);
  classicField(two);
  for (int shot = 0; shot < 60; ++shot) {
    for (int s = 0; s < 2; ++s) {
      for (int p = 0; p < static_cast<int>(PartKind::Count); ++p) two.alive[s][p] = 1;
      two.wallHp[s] = kWallHp;
    }
    two.wind = 0;
    two.angle[0] = 35;
    two.powder[0] = 6;
    two.angle[1] = 35;
    two.powder[1] = 6;
    const Side shooter = two.turn;
    const int beforeWind = two.wind;
    CHECK(fire(two));
    CHECK(!two.over);
    CHECK(two.turn != shooter);
    CHECK(two.wind >= -kMaxWind && two.wind <= kMaxWind);
    if (two.windChanged) CHECK(two.wind != beforeWind);
  }
}

void testCpuShot() {
  Game game{};
  start(game, Mode::Solo, Difficulty::Hard, CastleLayout::Keep, 777);
  classicField(game);
  game.turn = Side::Right;
  CHECK(isCpuTurn(game));
  const int beforeShots = game.shots[1];
  CHECK(takeCpuShot(game));
  CHECK(game.shots[1] == beforeShots + 1);
  CHECK(game.angle[1] >= kMinAngle && game.angle[1] <= kMaxAngle);
  CHECK(game.powder[1] >= kMinPowder && game.powder[1] <= kMaxPowder);
  CHECK(game.lastShot != ShotResult::None);
  CHECK(!isCpuTurn(game));

  // Easy and Normal both choose valid shots; Hard should hit the castle on
  // the fixed classic field rather than wasting the turn.
  start(game, Mode::Solo, Difficulty::Hard, CastleLayout::Keep, 778);
  classicField(game);
  game.turn = Side::Right;
  CHECK(takeCpuShot(game));
  CHECK(game.lastShot != ShotResult::MissGround);
  CHECK(game.lastShot != ShotResult::MissOut);

  // Same seed and position produce the same CPU decision.
  Game a{};
  Game b{};
  start(a, Mode::Solo, Difficulty::Normal, CastleLayout::Keep, 4242);
  classicField(a);
  a.turn = Side::Right;
  a.rng = 999;
  start(b, Mode::Solo, Difficulty::Normal, CastleLayout::Keep, 4242);
  classicField(b);
  b.turn = Side::Right;
  b.rng = 999;
  CHECK(takeCpuShot(a));
  CHECK(takeCpuShot(b));
  CHECK(a.angle[1] == b.angle[1]);
  CHECK(a.powder[1] == b.powder[1]);
  CHECK(a.lastShot == b.lastShot);
}

void testFieldsAreClearAndPlayable() {
  for (uint32_t seed = 1; seed <= 8; ++seed) {
    Game game{};
    start(game, Mode::TwoPlayer, Difficulty::Normal, static_cast<CastleLayout>(seed % 3), seed * 1234u);
    const Field& f = game.field;
    const int leftCastle = castleX(game, Side::Left);
    const int rightCastle = castleX(game, Side::Right);
    CHECK(leftCastle >= kCastleEdgeMin && leftCastle <= kCastleEdgeMax);
    const int rightFromEdge = kWorldWidth - kCastleWidth - rightCastle;
    CHECK(rightFromEdge >= kCastleEdgeMin && rightFromEdge <= kCastleEdgeMax);
    CHECK(leftCastle + kCastleWidth < rightCastle);
    CHECK(f.mountainHeight >= kMountainMinHeight && f.mountainHeight <= kMountainMaxHeight);
    CHECK(f.mountainHalfWidth >= kMountainMinHalfWidth);
    const int leftEdge = f.mountainX - f.mountainHalfWidth;
    const int rightEdge = f.mountainX + f.mountainHalfWidth;
    CHECK(leftEdge > leftCastle + kCastleWidth);
    CHECK(rightEdge < rightCastle);
    // Straight shots hit the mountain or ground, never the enemy castle.
    game.wind = 0;
    for (int s = 0; s < 2; ++s) {
      const Side shooter = s == 0 ? Side::Left : Side::Right;
      const ShotInfo straight = simulate(game, shooter, 0, 0, 12, nullptr);
      CHECK(!straight.hitCastle);
    }
    // Each side has at least one shot that reaches the enemy at calm wind.
    CHECK(findCastleShot(game, Side::Left).found);
    CHECK(findCastleShot(game, Side::Right).found);
  }
}

}  // namespace

int main() {
  testOpeningPosition();
  testCastleLayouts();
  testAdjustClampsAndCannonSelection();
  testMountainBlocksStraightShots();
  testPhysicsAndWind();
  testEveryPartCanBeHit();
  testHitResolution();
  testTurnAndWindChange();
  testCpuShot();
  testFieldsAreClearAndPlayable();
  std::printf("%d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
