// From CrossRetro's ArtilleryCore.cpp. GPL-3.0-or-later.
#include "ArtilleryCore.h"

#include <cmath>

namespace artillery {
namespace {

constexpr float kGravity = 0.105f;
constexpr float kWindAccel = 0.0015f;
constexpr float kSpeedBase = 2.5f;
constexpr float kSpeedPerPowder = 0.095f;

int clampInt(const int value, const int low, const int high) {
  if (value < low) return low;
  if (value > high) return high;
  return value;
}

int rollWind(uint32_t& rng) {
  return static_cast<int>(nextRandom(rng) % static_cast<uint32_t>(2 * kMaxWind + 1)) - kMaxWind;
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
    f.x += f.vx;
    f.y += f.vy;
    f.vy += fixed(kGravity);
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
  if (forField[0] != field.hillX || forField[1] != field.hillHalfWidth || forField[2] != field.hillHeight) {
    forField[0] = field.hillX;
    forField[1] = field.hillHalfWidth;
    forField[2] = field.hillHeight;
    for (int16_t& v : known) v = -1;
  }
  if (known[x] < 0) known[x] = static_cast<int16_t>(groundY(field, x));
  return known[x];
}

bool chooseCpuShot(const Game& game, Side shooter, int& outAngle, int& outPowder, uint32_t& rng) {
  if (game.difficulty == Difficulty::Easy) {
    // A loose player: a middling angle and powder, chosen without looking at
    // wind or range. It can land a hit, but rarely.
    outAngle = 15 + kAngleStep * static_cast<int>(nextRandom(rng) % 12);
    outPowder = 20 + kPowderStep * static_cast<int>(nextRandom(rng) % 15);
    return true;
  }

  int bestHitAngle = kDefaultAngle;
  int bestHitPowder = kDefaultPowder;
  int bestHitDistance = 1000000;
  bool foundHit = false;

  int fallbackAngle = kDefaultAngle;
  int fallbackPowder = kDefaultPowder;
  int fallbackDistance = 1000000;

  const Side target = otherSide(shooter);
  const int targetCenter = castleX(game, target) + kCastleWidth / 2;
  for (int angle = kMinAngle; angle <= kMaxAngle; angle += kAngleStep) {
    for (int powder = kMinPowder; powder <= kMaxPowder; powder += kPowderStep) {
      const ShotInfo info = simulate(game, shooter, angle, powder, nullptr);
      int distance = static_cast<int>(info.impactX) - targetCenter;
      if (distance < 0) distance = -distance;
      if (info.hit) {
        if (!foundHit || distance < bestHitDistance) {
          foundHit = true;
          bestHitDistance = distance;
          bestHitAngle = angle;
          bestHitPowder = powder;
        }
      } else if (distance < fallbackDistance) {
        fallbackDistance = distance;
        fallbackAngle = angle;
        fallbackPowder = powder;
      }
    }
  }

  int chosenAngle = foundHit ? bestHitAngle : fallbackAngle;
  int chosenPowder = foundHit ? bestHitPowder : fallbackPowder;

  if (game.difficulty == Difficulty::Normal) {
    // Starts from the exact answer, then adds a visible error of up to two
    // steps either way. It lands somewhat less than half the time.
    const int angleOffset = (static_cast<int>(nextRandom(rng) % 5) - 2) * kAngleStep;
    const int powderOffset = (static_cast<int>(nextRandom(rng) % 5) - 2) * kPowderStep;
    chosenAngle = clampInt(chosenAngle + angleOffset, kMinAngle, kMaxAngle);
    chosenPowder = clampInt(chosenPowder + powderOffset, kMinPowder, kMaxPowder);
  }

  outAngle = chosenAngle;
  outPowder = chosenPowder;
  return true;
}

}  // namespace

uint32_t nextRandom(uint32_t& state) {
  if (state == 0) state = 0x9E3779B9u;
  state ^= state << 13;
  state ^= state >> 17;
  state ^= state << 5;
  return state;
}

const Trail* trailAt(const Game& game, int index) {
  if (index < 0 || index >= static_cast<int>(game.trailCount)) return nullptr;
  const int oldest = (static_cast<int>(game.trailNext) - static_cast<int>(game.trailCount) + kMaxTrails) % kMaxTrails;
  return &game.trails[(oldest + index) % kMaxTrails];
}

void start(Game& game, Mode mode, Difficulty difficulty, uint32_t seed) {
  // Set every live field rather than assigning Game{}: the trails make Game
  // about six kilobytes, and a temporary that size would land on the loop's
  // stack on the X4. Trail points beyond `count` are never read, so the ring
  // only needs its counters and side cleared.
  game.mode = mode;
  game.difficulty = difficulty;
  game.turn = Side::Left;
  game.lastShooter = Side::Left;
  game.winner = Side::Left;
  game.lastShot = ShotResult::None;
  game.over = false;
  game.windChanged = false;
  game.wind = 0;
  game.angle[0] = kDefaultAngle;
  game.angle[1] = kDefaultAngle;
  game.powder[0] = kDefaultPowder;
  game.powder[1] = kDefaultPowder;
  game.hp[0] = kCastleHp;
  game.hp[1] = kCastleHp;
  game.shots[0] = 0;
  game.shots[1] = 0;
  game.hits[0] = 0;
  game.hits[1] = 0;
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

float hillRise(const Field& field, const float x) {
  if (field.hillHeight <= 0 || field.hillHalfWidth <= 0) return 0.0f;
  const float d = (x - static_cast<float>(field.hillX)) / static_cast<float>(field.hillHalfWidth);
  if (d <= -1.0f || d >= 1.0f) return 0.0f;
  return static_cast<float>(field.hillHeight) * 0.5f * (1.0f + std::cos(d * 3.14159265358979323846f));
}

int groundY(const Field& field, const int x) {
  return kGroundY - static_cast<int>(hillRise(field, static_cast<float>(x)) + 0.5f);
}

void classicField(Game& game) { game.field = Field{}; }

namespace {

// True when `shooter` has some angle and powder that hits at this wind.
bool canHit(Game& game, const Side shooter, const int wind) {
  const int8_t saved = game.wind;
  game.wind = static_cast<int8_t>(wind);
  bool found = false;
  // High arcs first: they are the ones that clear a tall hill.
  for (int angle = kMaxAngle; angle >= kMinAngle && !found; angle -= kAngleStep) {
    for (int powder = kMinPowder; powder <= kMaxPowder && !found; powder += kPowderStep) {
      found = simulate(game, shooter, angle, powder, nullptr).hit;
    }
  }
  game.wind = saved;
  return found;
}

int rollBetween(uint32_t& rng, const int low, const int high) {
  if (high <= low) return low;
  return low + static_cast<int>(nextRandom(rng) % static_cast<uint32_t>(high - low + 1));
}

}  // namespace

void rollField(Game& game) {
  constexpr int kTries = 6;
  for (int attempt = 0; attempt < kTries; ++attempt) {
    Field& f = game.field;
    f.castleLeft[0] = static_cast<int16_t>(rollBetween(game.rng, kCastleEdgeMin, kCastleEdgeMax));
    f.castleLeft[1] =
        static_cast<int16_t>(kWorldWidth - kCastleWidth - rollBetween(game.rng, kCastleEdgeMin, kCastleEdgeMax));
    const int clearLeft = f.castleLeft[0] + kCastleWidth + kHillClearance;
    const int clearRight = f.castleLeft[1] - kHillClearance;
    const int maxHalf = (clearRight - clearLeft) / 2;
    const int half = rollBetween(game.rng, kHillMinHalfWidth, maxHalf);
    f.hillHalfWidth = static_cast<int16_t>(half);
    f.hillX = static_cast<int16_t>(rollBetween(game.rng, clearLeft + half, clearRight - half));
    // Later tries roll from a lower ceiling, so a run of unclimbable hills
    // still ends in a field that can be played.
    const int ceiling = kHillMaxHeight - attempt * (kHillMaxHeight - kHillMinHeight) / (kTries - 1);
    f.hillHeight = static_cast<int16_t>(rollBetween(game.rng, kHillMinHeight, ceiling));
    bool playable = true;
    const int winds[3] = {0, -kMaxWind, kMaxWind};
    for (const int wind : winds) {
      playable = playable && canHit(game, Side::Left, wind) && canHit(game, Side::Right, wind);
    }
    if (playable) return;
  }
  // Never reached in practice: a low hill always clears. Flat is the floor.
  game.field.hillHeight = 0;
}

bool isCpuTurn(const Game& game) { return !game.over && game.mode == Mode::Solo && game.turn == Side::Right; }

bool canAct(const Game& game) { return !game.over && !isCpuTurn(game); }

bool adjustAngle(Game& game, int steps) {
  if (!canAct(game) || steps == 0) return false;
  const int i = sideIndex(game.turn);
  const int next = clampInt(static_cast<int>(game.angle[i]) + steps * kAngleStep, kMinAngle, kMaxAngle);
  if (next == game.angle[i]) return false;
  game.angle[i] = static_cast<int8_t>(next);
  return true;
}

bool adjustPowder(Game& game, int steps) {
  if (!canAct(game) || steps == 0) return false;
  const int i = sideIndex(game.turn);
  const int next = clampInt(static_cast<int>(game.powder[i]) + steps * kPowderStep, kMinPowder, kMaxPowder);
  if (next == game.powder[i]) return false;
  game.powder[i] = static_cast<int8_t>(next);
  return true;
}

ShotInfo simulate(const Game& game, Side shooter, int angle, int powder, Trail* trail) {
  ShotInfo info;
  if (trail != nullptr) {
    trail->count = 0;
    trail->side = static_cast<uint8_t>(shooter);
    trail->reserved = 0;
  }

  const Side target = otherSide(shooter);
  const int enemyX = castleX(game, target);
  const int direction = shooter == Side::Left ? 1 : -1;

  const float speed = kSpeedBase + kSpeedPerPowder * static_cast<float>(powder);
  const Aim& aim = aimAt(angle);
  int vx = fixed(static_cast<float>(direction) * speed * aim.across);
  int vy = fixed(-speed * aim.up);
  int x = muzzleX(game, shooter) * kOne;
  int y = kMuzzleY * kOne;
  const int drift = game.wind * fixed(kWindAccel);
  const int hillTop = kGroundY - game.field.hillHeight - 1;
  addPoint(trail, muzzleX(game, shooter), kMuzzleY);

  const auto landed = [&](const int px, const int py) {
    info.impactX = static_cast<int16_t>(px);
    info.impactY = static_cast<int16_t>(py);
    addPoint(trail, px, py);
  };

  // Higher than this there is nothing to hit, for a shot that is only tried out.
  const int clearY = trail != nullptr ? INT32_MIN : (hillTop < kCastleTop ? hillTop : kCastleTop) * kOne;
  for (int step = 1; step <= kMaxShotSteps; ++step) {
    x += vx;
    y += vy;
    vy += fixed(kGravity);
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

    if (x >= enemyX * kOne && x <= (enemyX + kCastleWidth) * kOne && y >= kCastleTop * kOne) {
      info.hit = true;
      landed(px, py > kGroundY ? kGroundY : py);
      return info;
    }

    if (py >= hillTop) {
      const int ground = groundAt(game.field, px);
      if (py >= ground) {
        landed(px, ground);
        return info;
      }
    }

    if ((step & 1) == 0) addPoint(trail, px, py);

    if (px < -80 || px > kWorldWidth + 80) break;
  }

  info.offField = true;
  landed(x / kOne, y / kOne);
  return info;
}

bool fire(Game& game) {
  if (game.over) return false;

  const Side shooter = game.turn;
  const int i = sideIndex(shooter);
  const Side target = otherSide(shooter);
  const int targetIndex = sideIndex(target);

  Trail* trail = &game.trails[game.trailNext];
  const ShotInfo info = simulate(game, shooter, game.angle[i], game.powder[i], trail);
  game.trailNext = static_cast<uint8_t>((game.trailNext + 1) % kMaxTrails);
  if (game.trailCount < kMaxTrails) ++game.trailCount;

  ++game.shots[i];
  game.lastShooter = shooter;
  game.windChanged = false;

  if (info.hit) {
    ++game.hits[i];
    if (game.hp[targetIndex] > 0) --game.hp[targetIndex];
    if (game.hp[targetIndex] == 0) {
      game.over = true;
      game.winner = shooter;
      game.lastShot = ShotResult::CastleDestroyed;
      return true;
    }
    game.lastShot = ShotResult::CastleHit;
  } else {
    game.lastShot = info.offField ? ShotResult::MissOut : ShotResult::MissGround;
  }

  // Wind only moves at the start of a new turn. It never changes in flight and
  // never between the two players' settings within a turn.
  game.turn = target;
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
  game.angle[sideIndex(Side::Right)] = static_cast<int8_t>(angle);
  game.powder[sideIndex(Side::Right)] = static_cast<int8_t>(powder);
  return fire(game);
}

}  // namespace artillery
