#pragma once

// From CrossRetro's ArtilleryCore.h. GPL-3.0-or-later.
// Artillery, a clean-room turn-based cannon duel.
//
// The rules and physics are freestanding C++17 so host tests can run whole
// games without a renderer or a device. World coordinates are the 800x286
// battlefield: x grows right, y grows down, and the flat ground sits at
// kGroundY. Every game rolls a new field: each castle somewhere near its own
// edge, and a hill of its own width and height between them (see Field).
// The screen scales that field to fit whatever panel it is given.

#include <cstdint>

namespace artillery {

constexpr int kWorldWidth = 800;
constexpr int kWorldHeight = 286;
constexpr int kGroundY = 270;

constexpr int kCastleWidth = 112;
constexpr int kCastleHeight = 86;
constexpr int kCastleTop = kGroundY - kCastleHeight;
// The classic field, which classicField() restores: castles 24 in from
// either edge and no hill.
constexpr int kLeftCastleX = 24;
constexpr int kRightCastleX = kWorldWidth - 24 - kCastleWidth;
constexpr int kCastleHp = 3;

// Where a rolled castle may stand: its left edge this far from its own side.
constexpr int kCastleEdgeMin = 8;
constexpr int kCastleEdgeMax = 100;
// The hill keeps this clear of each castle's inner wall (the powder barrels
// stand there), and its height is between these.
constexpr int kHillClearance = 80;
constexpr int kHillMinHeight = 40;
constexpr int kHillMaxHeight = 150;
constexpr int kHillMinHalfWidth = 60;

constexpr int kMuzzleAboveCastle = 8;
constexpr int kLeftMuzzleX = kLeftCastleX + kCastleWidth / 2;
constexpr int kRightMuzzleX = kRightCastleX + kCastleWidth / 2;
constexpr int kMuzzleY = kCastleTop - kMuzzleAboveCastle;

constexpr int kMinAngle = 5;
constexpr int kMaxAngle = 85;
constexpr int kAngleStep = 5;
constexpr int kDefaultAngle = 45;

constexpr int kMinPowder = 5;
constexpr int kMaxPowder = 100;
constexpr int kPowderStep = 5;
constexpr int kDefaultPowder = 60;

// Signed wind, negative blowing left and positive blowing right. The number
// shown beside the arrow is the magnitude.
constexpr int kMaxWind = 8;

// Arcs are kept per shot. The ring holds the most recent shots so the field
// never becomes an unreadable pile of every shot in a long game.
constexpr int kMaxTrails = 12;
// Two simulation ticks per recording, plus the muzzle and impact points. The
// longest flight is about 235 ticks, so 128 points covers it with room left.
constexpr int kMaxTrailPoints = 128;
constexpr int kMaxShotSteps = 600;

enum class Mode : uint8_t { Solo = 0, TwoPlayer = 1 };
enum class Difficulty : uint8_t { Easy = 0, Normal = 1, Hard = 2 };
enum class Side : uint8_t { Left = 0, Right = 1 };
enum class ShotResult : uint8_t { None, MissGround, MissOut, CastleHit, CastleDestroyed };

constexpr int sideIndex(const Side side) { return side == Side::Left ? 0 : 1; }
constexpr Side otherSide(const Side side) { return side == Side::Left ? Side::Right : Side::Left; }

struct Point {
  int16_t x = 0;
  int16_t y = 0;
};

struct Trail {
  uint16_t count = 0;
  uint8_t side = 0;  // Side
  uint8_t reserved = 0;
  Point points[kMaxTrailPoints] = {};
};

struct ShotInfo {
  bool hit = false;
  bool offField = false;
  int16_t impactX = 0;
  int16_t impactY = 0;
  uint16_t steps = 0;
};

// The ground of one game: where the castles stand and the hill between them.
// The hill is a smooth hump (a raised cosine) centred on hillX, hillHalfWidth
// either side, hillHeight at the top; height 0 is a flat field.
struct Field {
  int16_t castleLeft[2] = {kLeftCastleX, kRightCastleX};
  int16_t hillX = kWorldWidth / 2;
  int16_t hillHalfWidth = 0;
  int16_t hillHeight = 0;
};

struct Game {
  Mode mode = Mode::Solo;
  Difficulty difficulty = Difficulty::Normal;
  Side turn = Side::Left;
  Side lastShooter = Side::Left;
  Side winner = Side::Left;
  ShotResult lastShot = ShotResult::None;
  bool over = false;
  bool windChanged = false;
  int8_t wind = 0;
  int8_t angle[2] = {kDefaultAngle, kDefaultAngle};
  int8_t powder[2] = {kDefaultPowder, kDefaultPowder};
  int8_t hp[2] = {kCastleHp, kCastleHp};
  uint16_t shots[2] = {0, 0};
  uint16_t hits[2] = {0, 0};
  uint32_t rng = 0;
  Field field;
  uint8_t trailCount = 0;
  uint8_t trailNext = 0;
  Trail trails[kMaxTrails] = {};
};

constexpr int castleX(const Game& game, const Side owner) { return game.field.castleLeft[sideIndex(owner)]; }

constexpr int muzzleX(const Game& game, const Side shooter) { return castleX(game, shooter) + kCastleWidth / 2; }

// How far the hill lifts the ground at x (0 off the hill), and the ground's y.
float hillRise(const Field& field, float x);
int groundY(const Field& field, int x);

// Puts the castles back 24 in from the edges and takes the hill away.
void classicField(Game& game);

// Rolls a new field from the game's generator: castle spots, then a hill
// that a shot can still get over. Every field it keeps lets each side hit
// the other at no wind and at the strongest wind either way; one that does
// not is rolled again, and after a few tries the hill is made lower.
void rollField(Game& game);

// Oldest first, newest last. Returns nullptr outside the live range.
const Trail* trailAt(const Game& game, int index);

void start(Game& game, Mode mode, Difficulty difficulty, uint32_t seed);

bool isCpuTurn(const Game& game);
bool canAct(const Game& game);

// Both return true only when the value really moved.
bool adjustAngle(Game& game, int steps);
bool adjustPowder(Game& game, int steps);

// Simulates a shot from `shooter` with the game's current wind. It does not
// touch the game or its castles. `trail` may be null.
ShotInfo simulate(const Game& game, Side shooter, int angle, int powder, Trail* trail);

// Fires for whichever side owns the current turn. Returns false only when the
// game is already over.
bool fire(Game& game);

// Takes the computer's turn when it is the computer's turn. Returns true if a
// shot was fired.
bool takeCpuShot(Game& game);

// Exposed for tests that want to drive the same generator the game uses.
uint32_t nextRandom(uint32_t& state);

}  // namespace artillery
