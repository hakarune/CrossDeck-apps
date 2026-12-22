#pragma once

// From CrossRetro's BallerburgCore.h. GPL-3.0-or-later.
// Ballerburg-lite, a turn-based castle artillery duel.
//
// The rules and physics are freestanding C++17 so host tests can run whole
// games without a renderer or a device. World coordinates are the 800x286
// battlefield: x grows right, y grows down, and the flat ground sits at
// kGroundY. A mountain between the castles blocks low flat shots, so shots
// must arc over it. Castles have separate destructible parts: the king wins
// the game when hit, the powder magazine explodes for an immediate win, and
// losing every cannon is a loss.

#include <cstdint>

namespace ballerburg {

constexpr int kWorldWidth = 800;
constexpr int kWorldHeight = 286;
constexpr int kGroundY = 270;

constexpr int kCastleWidth = 124;
constexpr int kCastleHeight = 100;
constexpr int kCastleTop = kGroundY - kCastleHeight;

constexpr int kLeftCastleX = 24;
constexpr int kRightCastleX = kWorldWidth - 24 - kCastleWidth;

constexpr int kCastleEdgeMin = 8;
constexpr int kCastleEdgeMax = 100;
constexpr int kMountainClearance = 40;
constexpr int kMountainMinHeight = 130;
constexpr int kMountainMaxHeight = 165;
constexpr int kMountainMinHalfWidth = 70;

constexpr int kWallHp = 6;
constexpr int kCannonCount = 2;

constexpr int kMinAngle = 0;
constexpr int kMaxAngle = 180;
constexpr int kAngleStep = 2;
constexpr int kDefaultAngle = 30;

constexpr int kMinPowder = 5;
constexpr int kMaxPowder = 20;
constexpr int kPowderStep = 1;
constexpr int kDefaultPowder = 10;

constexpr int kMaxWind = 8;

constexpr int kMaxTrails = 10;
constexpr int kMaxTrailPoints = 128;
constexpr int kMaxShotSteps = 700;

enum class Mode : uint8_t { Solo = 0, TwoPlayer = 1 };
enum class Difficulty : uint8_t { Easy = 0, Normal = 1, Hard = 2 };
enum class CastleLayout : uint8_t { Keep = 0, TwinTowers = 1, WideFort = 2, Count = 3 };
enum class Side : uint8_t { Left = 0, Right = 1 };
enum class PartKind : uint8_t { King = 0, CannonA = 1, CannonB = 2, Powder = 3, BallMagazine = 4, Treasure = 5, Vane = 6, Count = 7 };
enum class ShotResult : uint8_t {
  None = 0,
  MissGround,
  MissOut,
  WallHit,
  KingHit,
  CannonHit,
  PowderHit,
  BallHit,
  TreasureHit,
  VaneHit,
  MagazineExploded,
  CannonsDestroyed,
};
enum class EndReason : uint8_t { None = 0, KingHit, MagazineExploded, CannonsDestroyed };

constexpr int sideIndex(const Side side) { return side == Side::Left ? 0 : 1; }
constexpr Side otherSide(const Side side) { return side == Side::Left ? Side::Right : Side::Left; }
constexpr PartKind cannonPart(const int index) { return index == 0 ? PartKind::CannonA : PartKind::CannonB; }

struct Rect {
  int16_t x = 0;
  int16_t y = 0;
  int16_t w = 0;
  int16_t h = 0;
};

struct Point {
  int16_t x = 0;
  int16_t y = 0;
};

struct Trail {
  uint16_t count = 0;
  uint8_t side = 0;
  uint8_t reserved = 0;
  Point points[kMaxTrailPoints] = {};
};

struct Field {
  int16_t castleLeft[2] = {kLeftCastleX, kRightCastleX};
  int16_t mountainX = kWorldWidth / 2;
  int16_t mountainHalfWidth = 110;
  int16_t mountainHeight = 130;
};

struct ShotInfo {
  bool hitCastle = false;
  bool hitPart = false;
  bool offField = false;
  Side castleSide = Side::Left;
  PartKind part = PartKind::King;
  int16_t impactX = 0;
  int16_t impactY = 0;
  uint16_t steps = 0;
};

struct Game {
  Mode mode = Mode::Solo;
  Difficulty difficulty = Difficulty::Normal;
  CastleLayout layout = CastleLayout::Keep;
  Side turn = Side::Left;
  Side lastShooter = Side::Left;
  Side lastHitOwner = Side::Left;
  Side winner = Side::Left;
  EndReason endReason = EndReason::None;
  ShotResult lastShot = ShotResult::None;
  bool over = false;
  bool windChanged = false;
  int8_t wind = 0;
  uint8_t angle[2] = {kDefaultAngle, kDefaultAngle};
  int8_t powder[2] = {kDefaultPowder, kDefaultPowder};
  uint8_t activeCannon[2] = {0, 0};
  uint8_t alive[2][static_cast<int>(PartKind::Count)] = {};
  uint8_t wallHp[2] = {kWallHp, kWallHp};
  uint16_t shots[2] = {0, 0};
  uint16_t hits[2] = {0, 0};
  uint32_t rng = 0;
  Field field;
  uint8_t trailCount = 0;
  uint8_t trailNext = 0;
  Trail trails[kMaxTrails] = {};
};

constexpr int castleX(const Game& game, const Side owner) { return game.field.castleLeft[sideIndex(owner)]; }

float mountainRise(const Field& field, float x);
int groundY(const Field& field, int x);

Rect partRect(const Game& game, Side owner, PartKind part);
Rect castleRect(const Game& game, Side owner);
Point muzzlePoint(const Game& game, Side owner, int cannonIndex);

void classicField(Game& game);
void rollField(Game& game);

const Trail* trailAt(const Game& game, int index);

void start(Game& game, Mode mode, Difficulty difficulty, CastleLayout layout, uint32_t seed);

bool isCpuTurn(const Game& game);
bool canAct(const Game& game);
bool partAlive(const Game& game, Side owner, PartKind part);
bool cannonAlive(const Game& game, Side owner, int cannonIndex);
int aliveCannons(const Game& game, Side owner);
int activeCannon(const Game& game, Side owner);

bool adjustAngle(Game& game, int steps);
bool adjustPowder(Game& game, int steps);
bool cycleCannon(Game& game);
bool selectCannon(Game& game, int cannonIndex);

ShotInfo simulate(const Game& game, Side shooter, int cannonIndex, int angle, int powder, Trail* trail);

bool fire(Game& game);
bool takeCpuShot(Game& game);

uint32_t nextRandom(uint32_t& state);

}  // namespace ballerburg
