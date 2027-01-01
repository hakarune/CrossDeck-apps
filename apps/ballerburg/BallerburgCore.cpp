// From CrossRetro's BallerburgCore.cpp. GPL-3.0-or-later.
#include "BallerburgCore.h"

#include <cmath>

namespace ballerburg {
namespace {

constexpr int kStepsPerTick = 4;
constexpr int kTrailEverySteps = 32;
constexpr float kGravity = 0.20f;
constexpr float kWindAccel = 0.003f;
constexpr float kSpeedBase = 8.5f;
constexpr float kSpeedPerPowder = 0.30f;
constexpr int kMuzzleAboveTop = 14;

int clampInt(const int value, const int low, const int high) {
  if (value < low) return low;
  if (value > high) return high;
  return value;
}

int rollWind(uint32_t& rng) {
  return static_cast<int>(nextRandom(rng) % static_cast<uint32_t>(2 * kMaxWind + 1)) - kMaxWind;
}

int rollBetween(uint32_t& rng, const int low, const int high) {
  if (high <= low) return low;
  return low + static_cast<int>(nextRandom(rng) % static_cast<uint32_t>(high - low + 1));
}

bool pointInRect(const int x, const int y, const Rect& r) {
  return x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h;
}

struct RelRect {
  int16_t x;
  int16_t y;
  int16_t w;
  int16_t h;
};

// Every part sits along the castle's skyline so an arcing shot can land on it
// from above. Their columns do not overlap, which keeps every target reachable
// in one hit instead of needing the castle chipped away first.
RelRect relativePartRect(const CastleLayout layout, const PartKind part) {
  switch (layout) {
    case CastleLayout::TwinTowers:
      switch (part) {
        case PartKind::King:
          return {42, 0, 28, 30};
        case PartKind::CannonA:
          return {0, 0, 24, 22};
        case PartKind::CannonB:
          return {100, 0, 24, 22};
        case PartKind::Powder:
          return {24, 0, 18, 26};
        case PartKind::BallMagazine:
          return {70, 0, 16, 26};
        case PartKind::Treasure:
          return {86, 0, 14, 18};
        case PartKind::Vane:
          return {53, -32, 8, 16};
        case PartKind::Count:
          return {0, 0, 0, 0};
      }
      break;
    case CastleLayout::WideFort:
      switch (part) {
        case PartKind::King:
          return {42, 0, 30, 30};
        case PartKind::CannonA:
          return {0, 0, 24, 20};
        case PartKind::CannonB:
          return {102, 0, 22, 20};
        case PartKind::Powder:
          return {24, 0, 18, 24};
        case PartKind::BallMagazine:
          return {72, 0, 16, 24};
        case PartKind::Treasure:
          return {88, 0, 14, 18};
        case PartKind::Vane:
          return {53, -32, 8, 16};
        case PartKind::Count:
          return {0, 0, 0, 0};
      }
      break;
    case CastleLayout::Keep:
    case CastleLayout::Count:
    default:
      switch (part) {
        case PartKind::King:
          return {42, 0, 30, 30};
        case PartKind::CannonA:
          return {0, 0, 22, 24};
        case PartKind::CannonB:
          return {104, 0, 20, 24};
        case PartKind::Powder:
          return {22, 0, 20, 26};
        case PartKind::BallMagazine:
          return {72, 0, 16, 26};
        case PartKind::Treasure:
          return {88, 0, 16, 18};
        case PartKind::Vane:
          return {53, -32, 8, 16};
        case PartKind::Count:
          return {0, 0, 0, 0};
      }
      break;
  }
  return {0, 0, 0, 0};
}

Rect relativeToWorld(const Game& game, const Side owner, const RelRect rel) {
  int16_t x = rel.x;
  if (owner == Side::Right) x = static_cast<int16_t>(kCastleWidth - (rel.x + rel.w));
  return Rect{static_cast<int16_t>(castleX(game, owner) + x), static_cast<int16_t>(kCastleTop + rel.y), rel.w, rel.h};
}

void addPoint(Trail* trail, const int x, const int y) {
  if (trail == nullptr) return;
  const int16_t px = static_cast<int16_t>(x);
  const int16_t py = static_cast<int16_t>(y);
  if (trail->count > 0) {
    const Point& last = trail->points[trail->count - 1];
    if (last.x == px && last.y == py) return;
  }
  if (trail->count < kMaxTrailPoints) {
    trail->points[trail->count++] = Point{px, py};
  } else {
    trail->points[kMaxTrailPoints - 1] = Point{px, py};
  }
}

// The shot flies in 16.16 fixed point: the reader has no floating-point unit,
// and its computer player flies hundreds of shots to choose one.
constexpr int kOne = 1 << 16;
constexpr int fixed(const float v) { return static_cast<int>(v * kOne + (v < 0 ? -0.5f : 0.5f)); }

// The direction of an angle. A player looking for a shot tries every powder at
// one angle before the next, so the last one is kept.
struct Aim {
  float across;
  float up;
};

const Aim& aimAt(const int angle) {
  static int known = -1;
  static Aim aim;
  if (known != angle) {
    const float radians = static_cast<float>(angle) * 3.14159265358979323846f / 180.0f;
    aim = Aim{std::cos(radians), std::sin(radians)};
    known = angle;
  }
  return aim;
}

struct Flight {
  int x;
  int y;
  int vx;
  int vy;
  int step;
};

// Flies on while there is nothing to hit: above clearY and between the sides.
// On its own, so that the whole loop stays in registers.
__attribute__((noinline)) Flight flyClear(Flight f, const int drift, const int clearY) {
  constexpr int kPastLeft = -81 * kOne;
  constexpr int kPastRight = (kWorldWidth + 81) * kOne;
  while (f.y < clearY && f.step < kMaxShotSteps && f.x > kPastLeft && f.x < kPastRight) {
    f.x += f.vx / kStepsPerTick;
    f.y += f.vy / kStepsPerTick;
    f.vy += fixed(kGravity / kStepsPerTick);
    f.vx += drift;
    ++f.step;
  }
  return f;
}

// Ground heights by column, worked out once for each field.
int groundAt(const Field& field, const int x) {
  static int16_t known[kWorldWidth];
  static int16_t forField[3] = {-1, -1, -1};
  if (x < 0 || x >= kWorldWidth) return groundY(field, x);
  if (forField[0] != field.mountainX || forField[1] != field.mountainHalfWidth || forField[2] != field.mountainHeight) {
    forField[0] = field.mountainX;
    forField[1] = field.mountainHalfWidth;
    forField[2] = field.mountainHeight;
    for (int16_t& v : known) v = -1;
  }
  if (known[x] < 0) known[x] = static_cast<int16_t>(groundY(field, x));
  return known[x];
}

int partValue(const PartKind part) {
  switch (part) {
    case PartKind::King:
      return 5000;
    case PartKind::Powder:
      return 4000;
    case PartKind::CannonA:
    case PartKind::CannonB:
      return 1200;
    case PartKind::BallMagazine:
      return 300;
    case PartKind::Treasure:
      return 300;
    case PartKind::Vane:
      return 200;
    case PartKind::Count:
      return 0;
  }
  return 0;
}

bool canHitEnemyCastle(Game& game, const Side shooter, const int wind) {
  const int8_t savedWind = game.wind;
  game.wind = static_cast<int8_t>(wind);
  const Side target = otherSide(shooter);
  bool found = false;
  for (int angle = 20; angle <= 80 && !found; angle += 5) {
    for (int powder = kMinPowder; powder <= kMaxPowder && !found; powder += kPowderStep) {
      const ShotInfo info = simulate(game, shooter, 0, angle, powder, nullptr);
      found = info.hitCastle && info.castleSide == target;
    }
  }
  game.wind = savedWind;
  return found;
}

bool fieldPlayable(Game& game) {
  // Into the wind first: that is where a field that cannot be played fails.
  return canHitEnemyCastle(game, Side::Left, -kMaxWind) && canHitEnemyCastle(game, Side::Right, kMaxWind) &&
         canHitEnemyCastle(game, Side::Left, 0) && canHitEnemyCastle(game, Side::Right, 0) &&
         canHitEnemyCastle(game, Side::Left, kMaxWind) && canHitEnemyCastle(game, Side::Right, -kMaxWind);
}

void chooseCpuShot(const Game& game, const Side shooter, int& outAngle, int& outPowder, uint32_t& rng) {
  if (game.difficulty == Difficulty::Easy) {
    outAngle = 15 + kAngleStep * static_cast<int>(nextRandom(rng) % 30);
    outPowder = kMinPowder + static_cast<int>(nextRandom(rng) % (kMaxPowder - kMinPowder + 1));
    return;
  }

  const Side target = otherSide(shooter);
  const int cannon = activeCannon(game, shooter);
  int bestAngle = kDefaultAngle;
  int bestPowder = kDefaultPowder;
  int bestScore = -1000000;
  int bestDistance = 1000000;
  int fallbackAngle = kDefaultAngle;
  int fallbackPowder = kDefaultPowder;
  int fallbackDistance = 1000000;
  const int targetCenter = castleX(game, target) + kCastleWidth / 2;

  for (int angle = 5; angle <= 85; angle += kAngleStep) {
    for (int powder = kMinPowder; powder <= kMaxPowder; powder += kPowderStep) {
      const ShotInfo info = simulate(game, shooter, cannon, angle, powder, nullptr);
      int distance = static_cast<int>(info.impactX) - targetCenter;
      if (distance < 0) distance = -distance;
      if (info.hitPart && info.castleSide == target) {
        const int score = partValue(info.part);
        if (score > bestScore || (score == bestScore && distance < bestDistance)) {
          bestScore = score;
          bestDistance = distance;
          bestAngle = angle;
          bestPowder = powder;
        }
      } else if (info.hitCastle && info.castleSide == target) {
        if (100 > bestScore) {
          bestScore = 100;
          bestDistance = distance;
          bestAngle = angle;
          bestPowder = powder;
        }
      }
      if (!info.hitCastle && distance < fallbackDistance) {
        fallbackDistance = distance;
        fallbackAngle = angle;
        fallbackPowder = powder;
      }
    }
  }

  int chosenAngle = bestScore > 0 ? bestAngle : fallbackAngle;
  int chosenPowder = bestScore > 0 ? bestPowder : fallbackPowder;
  if (game.difficulty == Difficulty::Normal) {
    const int angleOffset = (static_cast<int>(nextRandom(rng) % 3) - 1) * kAngleStep;
    const int powderOffset = static_cast<int>(nextRandom(rng) % 3) - 1;
    chosenAngle = clampInt(chosenAngle + angleOffset, kMinAngle, kMaxAngle);
    chosenPowder = clampInt(chosenPowder + powderOffset, kMinPowder, kMaxPowder);
  }
  outAngle = chosenAngle;
  outPowder = chosenPowder;
}

}  // namespace

uint32_t nextRandom(uint32_t& state) {
  if (state == 0) state = 0x9E3779B9u;
  state ^= state << 13;
  state ^= state >> 17;
  state ^= state << 5;
  return state;
}

float mountainRise(const Field& field, const float x) {
  if (field.mountainHeight <= 0 || field.mountainHalfWidth <= 0) return 0.0f;
  const float d = (x - static_cast<float>(field.mountainX)) / static_cast<float>(field.mountainHalfWidth);
  if (d <= -1.0f || d >= 1.0f) return 0.0f;
  return static_cast<float>(field.mountainHeight) * 0.5f * (1.0f + std::cos(d * 3.14159265358979323846f));
}

int groundY(const Field& field, const int x) {
  return kGroundY - static_cast<int>(mountainRise(field, static_cast<float>(x)) + 0.5f);
}

Rect partRect(const Game& game, const Side owner, const PartKind part) {
  return relativeToWorld(game, owner, relativePartRect(game.layout, part));
}

Rect castleRect(const Game& game, const Side owner) {
  return Rect{static_cast<int16_t>(castleX(game, owner)), static_cast<int16_t>(kCastleTop),
              static_cast<int16_t>(kCastleWidth), static_cast<int16_t>(kCastleHeight)};
}

Point muzzlePoint(const Game& game, const Side owner, const int cannonIndex) {
  const Rect r = partRect(game, owner, cannonPart(cannonIndex));
  return Point{static_cast<int16_t>(r.x + r.w / 2), static_cast<int16_t>(kCastleTop - kMuzzleAboveTop)};
}

void classicField(Game& game) {
  game.field.castleLeft[0] = kLeftCastleX;
  game.field.castleLeft[1] = kRightCastleX;
  game.field.mountainX = kWorldWidth / 2;
  game.field.mountainHalfWidth = 110;
  game.field.mountainHeight = 130;
}

void rollField(Game& game) {
  constexpr int kTries = 8;
  for (int attempt = 0; attempt < kTries; ++attempt) {
    Field& f = game.field;
    f.castleLeft[0] = static_cast<int16_t>(rollBetween(game.rng, kCastleEdgeMin, kCastleEdgeMax));
    f.castleLeft[1] = static_cast<int16_t>(kWorldWidth - kCastleWidth -
                                           rollBetween(game.rng, kCastleEdgeMin, kCastleEdgeMax));
    const int clearLeft = f.castleLeft[0] + kCastleWidth + kMountainClearance;
    const int clearRight = f.castleLeft[1] - kMountainClearance;
    const int maxHalf = (clearRight - clearLeft) / 2;
    int half = rollBetween(game.rng, kMountainMinHalfWidth, maxHalf);
    if (half < 1) half = 1;
    f.mountainHalfWidth = static_cast<int16_t>(half);
    f.mountainX = static_cast<int16_t>(rollBetween(game.rng, clearLeft + half, clearRight - half));
    const int ceiling = kMountainMaxHeight - attempt * (kMountainMaxHeight - kMountainMinHeight) / (kTries - 1);
    f.mountainHeight = static_cast<int16_t>(rollBetween(game.rng, kMountainMinHeight, ceiling));
    if (fieldPlayable(game)) return;
  }
  classicField(game);
}

const Trail* trailAt(const Game& game, const int index) {
  if (index < 0 || index >= static_cast<int>(game.trailCount)) return nullptr;
  const int oldest = (static_cast<int>(game.trailNext) - static_cast<int>(game.trailCount) + kMaxTrails) % kMaxTrails;
  return &game.trails[(oldest + index) % kMaxTrails];
}

void start(Game& game, const Mode mode, const Difficulty difficulty, const CastleLayout layout, uint32_t seed) {
  game.mode = mode;
  game.difficulty = difficulty;
  game.layout = layout;
  game.turn = Side::Left;
  game.lastShooter = Side::Left;
  game.lastHitOwner = Side::Left;
  game.winner = Side::Left;
  game.endReason = EndReason::None;
  game.lastShot = ShotResult::None;
  game.over = false;
  game.windChanged = false;
  game.wind = 0;
  game.angle[0] = kDefaultAngle;
  game.angle[1] = kDefaultAngle;
  game.powder[0] = kDefaultPowder;
  game.powder[1] = kDefaultPowder;
  game.activeCannon[0] = 0;
  game.activeCannon[1] = 0;
  for (int side = 0; side < 2; ++side) {
    for (int part = 0; part < static_cast<int>(PartKind::Count); ++part) game.alive[side][part] = 1;
    game.wallHp[side] = kWallHp;
    game.shots[side] = 0;
    game.hits[side] = 0;
  }
  game.rng = seed != 0 ? seed : 0x9E3779B9u;
  game.trailCount = 0;
  game.trailNext = 0;
  for (int i = 0; i < kMaxTrails; ++i) {
    game.trails[i].count = 0;
    game.trails[i].side = 0;
    game.trails[i].reserved = 0;
  }
  game.wind = static_cast<int8_t>(rollWind(game.rng));
  rollField(game);
}

bool partAlive(const Game& game, const Side owner, const PartKind part) {
  return game.alive[sideIndex(owner)][static_cast<int>(part)] != 0;
}

bool cannonAlive(const Game& game, const Side owner, const int cannonIndex) {
  if (cannonIndex < 0 || cannonIndex >= kCannonCount) return false;
  return partAlive(game, owner, cannonPart(cannonIndex));
}

int aliveCannons(const Game& game, const Side owner) {
  int count = 0;
  for (int i = 0; i < kCannonCount; ++i) {
    if (cannonAlive(game, owner, i)) ++count;
  }
  return count;
}

int activeCannon(const Game& game, const Side owner) {
  const int i = sideIndex(owner);
  if (cannonAlive(game, owner, game.activeCannon[i])) return game.activeCannon[i];
  for (int c = 0; c < kCannonCount; ++c) {
    if (cannonAlive(game, owner, c)) return c;
  }
  return -1;
}

bool isCpuTurn(const Game& game) { return !game.over && game.mode == Mode::Solo && game.turn == Side::Right; }

bool canAct(const Game& game) { return !game.over && !isCpuTurn(game); }

bool adjustAngle(Game& game, const int steps) {
  if (!canAct(game) || steps == 0) return false;
  const int i = sideIndex(game.turn);
  const int next = clampInt(static_cast<int>(game.angle[i]) + steps * kAngleStep, kMinAngle, kMaxAngle);
  if (next == game.angle[i]) return false;
  game.angle[i] = static_cast<uint8_t>(next);
  return true;
}

bool adjustPowder(Game& game, const int steps) {
  if (!canAct(game) || steps == 0) return false;
  const int i = sideIndex(game.turn);
  const int next = clampInt(static_cast<int>(game.powder[i]) + steps * kPowderStep, kMinPowder, kMaxPowder);
  if (next == game.powder[i]) return false;
  game.powder[i] = static_cast<int8_t>(next);
  return true;
}

bool selectCannon(Game& game, const int cannonIndex) {
  if (!canAct(game) || cannonIndex < 0 || cannonIndex >= kCannonCount) return false;
  if (!cannonAlive(game, game.turn, cannonIndex)) return false;
  const int i = sideIndex(game.turn);
  if (game.activeCannon[i] == cannonIndex) return false;
  game.activeCannon[i] = static_cast<uint8_t>(cannonIndex);
  return true;
}

bool cycleCannon(Game& game) {
  if (!canAct(game)) return false;
  if (aliveCannons(game, game.turn) < 2) return false;
  const int i = sideIndex(game.turn);
  const int current = activeCannon(game, game.turn);
  for (int step = 1; step <= kCannonCount; ++step) {
    const int next = (current + step) % kCannonCount;
    if (cannonAlive(game, game.turn, next)) {
      if (next == current) return false;
      game.activeCannon[i] = static_cast<uint8_t>(next);
      return true;
    }
  }
  return false;
}

ShotInfo simulate(const Game& game, const Side shooter, const int cannonIndex, const int angle, const int powder,
                  Trail* trail) {
  ShotInfo info;
  if (trail != nullptr) {
    trail->count = 0;
    trail->side = static_cast<uint8_t>(shooter);
    trail->reserved = 0;
  }
  int cannon = cannonIndex;
  if (cannon < 0 || cannon >= kCannonCount || !cannonAlive(game, shooter, cannon)) {
    cannon = activeCannon(game, shooter);
  }
  if (cannon < 0) return info;

  const Point muzzle = muzzlePoint(game, shooter, cannon);
  const int direction = shooter == Side::Left ? 1 : -1;
  const float speed = kSpeedBase + kSpeedPerPowder * static_cast<float>(powder);
  const Aim& aim = aimAt(angle);
  int vx = fixed(static_cast<float>(direction) * speed * aim.across);
  int vy = fixed(-speed * aim.up);
  int x = muzzle.x * kOne;
  int y = muzzle.y * kOne;
  constexpr int kFall = fixed(kGravity / kStepsPerTick);
  const int drift = game.wind * fixed(kWindAccel / kStepsPerTick);
  addPoint(trail, muzzle.x, muzzle.y);

  // A shot flies over its own castle: only the opposing castle and the terrain
  // can stop it. This keeps a low shot from clipping its own weather vane or
  // battlements just after leaving the muzzle.
  const Side target = otherSide(shooter);
  const Rect enemyCastle = castleRect(game, target);
  Rect parts[static_cast<int>(PartKind::Count)];
  int partsTop = enemyCastle.y;
  for (int kind = 0; kind < static_cast<int>(PartKind::Count); ++kind) {
    parts[kind] = partRect(game, target, static_cast<PartKind>(kind));
    if (parts[kind].y < partsTop) partsTop = parts[kind].y;
  }
  const int mountainTop = kGroundY - game.field.mountainHeight - 1;

  const auto landed = [&](const int px, const int py) {
    info.impactX = static_cast<int16_t>(px);
    info.impactY = static_cast<int16_t>(py);
    addPoint(trail, px, py);
  };

  // Higher than this there is nothing to hit, for a shot that is only tried out.
  const int clearY = trail != nullptr ? INT32_MIN : (mountainTop < partsTop ? mountainTop : partsTop) * kOne;
  for (int step = 1; step <= kMaxShotSteps; ++step) {
    x += vx / kStepsPerTick;
    y += vy / kStepsPerTick;
    vy += kFall;
    vx += drift;
    info.steps = static_cast<uint16_t>(step);
    if (y < clearY) {
      const Flight f = flyClear(Flight{x, y, vx, vy, step}, drift, clearY);
      x = f.x;
      y = f.y;
      vx = f.vx;
      vy = f.vy;
      step = f.step;
      info.steps = static_cast<uint16_t>(step);
      if (y < clearY) break;
    }
    const int px = x / kOne;
    const int py = y / kOne;

    if (py >= partsTop && px >= enemyCastle.x && px < enemyCastle.x + enemyCastle.w) {
      for (int kind = 0; kind < static_cast<int>(PartKind::Count); ++kind) {
        if (!game.alive[sideIndex(target)][kind] || !pointInRect(px, py, parts[kind])) continue;
        info.hitCastle = true;
        info.hitPart = true;
        info.castleSide = target;
        info.part = static_cast<PartKind>(kind);
        landed(px, py);
        return info;
      }
      if (pointInRect(px, py, enemyCastle)) {
        info.hitCastle = true;
        info.castleSide = target;
        landed(px, py);
        return info;
      }
    }

    if (py >= mountainTop) {
      const int ground = groundAt(game.field, px);
      if (py >= ground) {
        landed(px, ground);
        return info;
      }
    }

    if (step % kTrailEverySteps == 0) addPoint(trail, px, py);

    if (px < -80 || px > kWorldWidth + 80) break;
  }

  info.offField = true;
  landed(x / kOne, y / kOne);
  return info;
}

bool fire(Game& game) {
  if (game.over) return false;
  const Side shooter = game.turn;
  const int cannon = activeCannon(game, shooter);
  if (cannon < 0) {
    game.over = true;
    game.winner = otherSide(shooter);
    game.endReason = EndReason::CannonsDestroyed;
    game.lastShot = ShotResult::CannonsDestroyed;
    game.lastShooter = shooter;
    return true;
  }

  Trail* trail = &game.trails[game.trailNext];
  const ShotInfo info = simulate(game, shooter, cannon, game.angle[sideIndex(shooter)],
                                 game.powder[sideIndex(shooter)], trail);
  game.trailNext = static_cast<uint8_t>((game.trailNext + 1) % kMaxTrails);
  if (game.trailCount < kMaxTrails) ++game.trailCount;

  ++game.shots[sideIndex(shooter)];
  game.lastShooter = shooter;
  game.windChanged = false;
  game.lastShot = ShotResult::None;
  game.lastHitOwner = shooter;

  if (info.hitCastle) {
    const Side owner = info.castleSide;
    game.lastHitOwner = owner;
    ++game.hits[sideIndex(shooter)];
    if (info.hitPart) {
      const PartKind part = info.part;
      game.alive[sideIndex(owner)][static_cast<int>(part)] = 0;
      switch (part) {
        case PartKind::King:
          game.lastShot = ShotResult::KingHit;
          game.over = true;
          game.winner = otherSide(owner);
          game.endReason = EndReason::KingHit;
          return true;
        case PartKind::Powder:
          game.lastShot = ShotResult::MagazineExploded;
          game.over = true;
          game.winner = otherSide(owner);
          game.endReason = EndReason::MagazineExploded;
          return true;
        case PartKind::CannonA:
        case PartKind::CannonB:
          if (aliveCannons(game, owner) == 0) {
            game.lastShot = ShotResult::CannonsDestroyed;
            game.over = true;
            game.winner = otherSide(owner);
            game.endReason = EndReason::CannonsDestroyed;
            return true;
          }
          game.lastShot = ShotResult::CannonHit;
          if (owner == shooter) {
            // The shooter's active cannon may have been knocked out by a
            // self-hit; leave the next selection valid.
            game.activeCannon[sideIndex(owner)] = static_cast<uint8_t>(activeCannon(game, owner));
          }
          break;
        case PartKind::BallMagazine:
          game.lastShot = ShotResult::BallHit;
          break;
        case PartKind::Treasure:
          game.lastShot = ShotResult::TreasureHit;
          break;
        case PartKind::Vane:
          game.lastShot = ShotResult::VaneHit;
          break;
        case PartKind::Count:
          break;
      }
    } else {
      if (game.wallHp[sideIndex(owner)] > 0) --game.wallHp[sideIndex(owner)];
      game.lastShot = ShotResult::WallHit;
    }
  } else {
    game.lastShot = info.offField ? ShotResult::MissOut : ShotResult::MissGround;
  }

  game.turn = otherSide(shooter);
  if (nextRandom(game.rng) % 4 == 0) {
    const int nextWind = rollWind(game.rng);
    if (nextWind != game.wind) {
      game.wind = static_cast<int8_t>(nextWind);
      game.windChanged = true;
    }
  }
  return true;
}

bool takeCpuShot(Game& game) {
  if (!isCpuTurn(game)) return false;
  int angle = game.angle[sideIndex(Side::Right)];
  int powder = game.powder[sideIndex(Side::Right)];
  chooseCpuShot(game, Side::Right, angle, powder, game.rng);
  game.angle[sideIndex(Side::Right)] = static_cast<uint8_t>(angle);
  game.powder[sideIndex(Side::Right)] = static_cast<int8_t>(powder);
  return fire(game);
}

}  // namespace ballerburg
