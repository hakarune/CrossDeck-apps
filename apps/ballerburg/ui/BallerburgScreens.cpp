// From CrossRetro's BallerburgScreens.cpp. GPL-3.0-or-later.
#include "BallerburgScreens.h"

#include "retro_emblem.h"

#include <cmath>
#include <cstdio>

#include "../ui/ToyboxFormat.h"

namespace ballerburgui {

namespace {

namespace bal = ballerburg;

void toyboxChrome(toybox::Screen& screen, const char* title, const char* rightLabel = nullptr) {
  fui::HeaderProps header;
  header.title = title;
  header.rightLabel = rightLabel;
  header.subtitleText = fui::TextStyle{};
  header.subtitleText.font = toybox::kUiFont;
  header.subtitleText.color = fui::Color::White;
  header.subtitleText.align = fui::TextAlign::Right;
  header.borderEdges = fui::EdgesNone;
  toybox::absoluteChrome(screen);
  toybox::headerBand(screen, header);
  screen.insetContent(fui::Insets{toybox::kGutter * 3, toybox::kMargin, toybox::kMargin, toybox::kMargin});
}

int16_t mapWorldX(const FieldGeometry& field, const int x) {
  return static_cast<int16_t>(field.left + (x * field.width) / bal::kWorldWidth);
}

int16_t mapWorldY(const FieldGeometry& field, const int y) {
  return static_cast<int16_t>(field.top + (y * field.height) / bal::kWorldHeight);
}

fui::Rect worldRect(const FieldGeometry& field, const bal::Rect r) {
  return fui::makeRect(mapWorldX(field, r.x), mapWorldY(field, r.y),
                       static_cast<int16_t>(mapWorldX(field, r.x + r.w) - mapWorldX(field, r.x)),
                       static_cast<int16_t>(mapWorldY(field, r.y + r.h) - mapWorldY(field, r.y)));
}

bool inWorld(const int x, const int y) { return x >= 0 && x <= bal::kWorldWidth && y >= 0 && y <= bal::kWorldHeight; }

const char* sideLabel(const bal::Game& game, const bal::Side side) {
  if (game.mode == bal::Mode::TwoPlayer) return side == bal::Side::Left ? "PLAYER 1" : "PLAYER 2";
  return side == bal::Side::Left ? "YOU" : "CPU";
}

const char* statusTurnLabel(const bal::Game& game) {
  if (game.mode == bal::Mode::TwoPlayer) return game.turn == bal::Side::Left ? "PLAYER 1" : "PLAYER 2";
  if (game.turn == bal::Side::Left) return "YOUR TURN";
  return "CPU TURN";
}

const char* resultHeadline(const bal::Game& game) {
  if (game.mode == bal::Mode::TwoPlayer) {
    return game.winner == bal::Side::Left ? "PLAYER 1 WINS" : "PLAYER 2 WINS";
  }
  return game.winner == bal::Side::Left ? "YOU WIN" : "CPU WINS";
}

const char* endReasonLabel(const bal::Game& game) {
  switch (game.endReason) {
    case bal::EndReason::KingHit:
      return "THE KING WAS HIT";
    case bal::EndReason::MagazineExploded:
      return "THE POWDER MAGAZINE EXPLODED";
    case bal::EndReason::CannonsDestroyed:
      return "ALL CANNONS WERE DESTROYED";
    case bal::EndReason::None:
      return "";
  }
  return "";
}

void drawGround(toybox::Screen& screen, const FieldGeometry& field, const bal::Game& game) {
  const int16_t groundY = mapWorldY(field, bal::kGroundY);
  const fui::Rect earthRect =
      fui::makeRect(field.left, groundY, field.width, static_cast<int16_t>(field.top + field.height - groundY));
  const fui::Paint earth = fui::Paint::dither(fui::Color::LightGray);
  const fui::Paint ink = fui::Paint::solid(fui::Color::Black);
  screen.target().fill(earthRect, earth);

  constexpr int16_t kColumn = 3;
  fui::Point previous{field.left, groundY};
  for (int16_t px = field.left; px <= field.left + field.width; px = static_cast<int16_t>(px + kColumn)) {
    const int worldX = ((px - field.left) * bal::kWorldWidth) / (field.width > 0 ? field.width : 1);
    const int16_t top = mapWorldY(field, bal::groundY(game.field, worldX));
    if (top < groundY) {
      screen.target().fill(fui::makeRect(px, top, kColumn, static_cast<int16_t>(groundY - top)), earth);
    }
    const fui::Point here{px, top};
    if (px != field.left) screen.target().line(previous, here, 3, ink);
    previous = here;
  }
  const fui::Point end{static_cast<int16_t>(field.left + field.width), groundY};
  if (previous.x != end.x) screen.target().line(previous, end, 3, ink);

  // A few rock ticks near the mountain make the obstacle read as terrain, not
  // just a filled hill.
  const int centerX = mapWorldX(field, game.field.mountainX);
  const int topY = mapWorldY(field, bal::groundY(game.field, game.field.mountainX));
  const int rockY = topY + static_cast<int16_t>((groundY - topY) / 3);
  if (rockY > topY && rockY < groundY) {
    const int16_t half = static_cast<int16_t>(mapWorldX(field, game.field.mountainHalfWidth));
    for (int i = -2; i <= 2; ++i) {
      const int16_t x = static_cast<int16_t>(centerX + i * half / 4);
      screen.target().line(fui::Point{x, static_cast<int16_t>(rockY + (i & 1) * 4)},
                           fui::Point{static_cast<int16_t>(x + 8), static_cast<int16_t>(rockY + 8 + (i & 1) * 4)}, 2,
                           ink);
    }
  }
}

void drawTrails(toybox::Screen& screen, const FieldGeometry& field, const bal::Game& game) {
  const fui::Paint ink = fui::Paint::solid(fui::Color::Black);
  for (int i = 0; i < static_cast<int>(game.trailCount); ++i) {
    const bal::Trail* trail = bal::trailAt(game, i);
    if (trail == nullptr || trail->count < 2) continue;
    const uint8_t weight = static_cast<uint8_t>(i == static_cast<int>(game.trailCount) - 1 ? 3 : 1);
    for (int p = 1; p < static_cast<int>(trail->count); ++p) {
      const bal::Point a = trail->points[p - 1];
      const bal::Point b = trail->points[p];
      if (!inWorld(a.x, a.y) || !inWorld(b.x, b.y)) continue;
      const fui::Point from{mapWorldX(field, a.x), mapWorldY(field, a.y)};
      const fui::Point to{mapWorldX(field, b.x), mapWorldY(field, b.y)};
      if (from.x == to.x && from.y == to.y) continue;
      screen.target().line(from, to, weight, ink);
    }
  }
}

void drawCastleBody(toybox::Screen& screen, const FieldGeometry& field, const bal::Game& game, const bal::Side owner) {
  const fui::Paint ink = fui::Paint::solid(fui::Color::Black);
  const fui::Paint paper = fui::Paint::solid(fui::Color::White);
  const int left = bal::castleX(game, owner);
  const int top = bal::kCastleTop;
  const bal::Rect world = bal::castleRect(game, owner);
  const int ground = world.y + world.h;

  auto fillRect = [&](const int x, const int y, const int w, const int h) {
    screen.target().fill(worldRect(field, bal::Rect{static_cast<int16_t>(x), static_cast<int16_t>(y),
                                                    static_cast<int16_t>(w), static_cast<int16_t>(h)}),
                         paper);
  };
  auto strokeRect = [&](const int x, const int y, const int w, const int h, const int thickness) {
    screen.target().stroke(worldRect(field, bal::Rect{static_cast<int16_t>(x), static_cast<int16_t>(y),
                                                      static_cast<int16_t>(w), static_cast<int16_t>(h)}),
                           ink, thickness);
  };
  auto fillInk = [&](const int x, const int y, const int w, const int h) {
    screen.target().fill(worldRect(field, bal::Rect{static_cast<int16_t>(x), static_cast<int16_t>(y),
                                                    static_cast<int16_t>(w), static_cast<int16_t>(h)}),
                         ink);
  };

  if (game.layout == bal::CastleLayout::TwinTowers) {
    fillRect(left + 4, top + 30, bal::kCastleWidth - 8, ground - top - 30);
    strokeRect(left + 4, top + 30, bal::kCastleWidth - 8, ground - top - 30, 4);
    fillRect(left + 2, top + 14, 34, ground - top - 14);
    strokeRect(left + 2, top + 14, 34, ground - top - 14, 4);
    fillRect(left + bal::kCastleWidth - 36, top + 14, 34, ground - top - 14);
    strokeRect(left + bal::kCastleWidth - 36, top + 14, 34, ground - top - 14, 4);
    for (int i = 0; i < 2; ++i) {
      fillInk(left + 8 + i * 14, top + 4, 8, 12);
      fillInk(left + bal::kCastleWidth - 30 + i * 14, top + 4, 8, 12);
    }
  } else if (game.layout == bal::CastleLayout::WideFort) {
    fillRect(left + 2, top + 26, bal::kCastleWidth - 4, ground - top - 26);
    strokeRect(left + 2, top + 26, bal::kCastleWidth - 4, ground - top - 26, 4);
    for (int i = 0; i < 6; ++i) fillInk(left + 8 + i * 20, top + 12, 12, 16);
  } else {
    fillRect(left + 4, top + 24, bal::kCastleWidth - 8, ground - top - 24);
    strokeRect(left + 4, top + 24, bal::kCastleWidth - 8, ground - top - 24, 4);
    for (int i = 0; i < 5; ++i) fillInk(left + 8 + i * 23, top + 10, 13, 16);
  }

  // A gate at the foot of the wall, behind the lower parts.
  const int gateW = 24;
  const int gateH = 26;
  const int gateLeft = left + bal::kCastleWidth / 2 - gateW / 2;
  screen.target().fill(worldRect(field, bal::Rect{static_cast<int16_t>(gateLeft), static_cast<int16_t>(ground - gateH),
                                                  static_cast<int16_t>(gateW), static_cast<int16_t>(gateH)}),
                       ink);

  // Wall damage: cracks for lost wall points.
  const int missing = bal::kWallHp - static_cast<int>(game.wallHp[bal::sideIndex(owner)]);
  const int crackX[bal::kWallHp] = {18, 104, 34, 88, 50, 74};
  const int crackY[bal::kWallHp] = {46, 70, 82, 44, 58, 88};
  for (int i = 0; i < missing && i < bal::kWallHp; ++i) {
    const int x = left + (owner == bal::Side::Right ? bal::kCastleWidth - crackX[i] : crackX[i]);
    const int y = top + crackY[i];
    screen.target().line(fui::Point{mapWorldX(field, x), mapWorldY(field, y)},
                         fui::Point{mapWorldX(field, x + 10), mapWorldY(field, y + 14)}, 3, ink);
    screen.target().line(fui::Point{mapWorldX(field, x + 10), mapWorldY(field, y + 14)},
                         fui::Point{mapWorldX(field, x + 3), mapWorldY(field, y + 28)}, 2, ink);
  }
}

void drawCannon(toybox::Screen& screen, const FieldGeometry& field, const bal::Game& game, const bal::Side owner,
                const int cannonIndex) {
  const bal::PartKind kind = bal::cannonPart(cannonIndex);
  if (!bal::partAlive(game, owner, kind)) return;
  const bal::Rect part = bal::partRect(game, owner, kind);
  const fui::Rect box = worldRect(field, part);
  const fui::Paint ink = fui::Paint::solid(fui::Color::Black);
  const fui::Paint paper = fui::Paint::solid(fui::Color::White);
  const bool isActive = bal::activeCannon(game, owner) == cannonIndex;
  screen.target().fill(box, paper);
  screen.target().stroke(box, ink, isActive ? 3 : 2);
  const int cx = mapWorldX(field, part.x + part.w / 2);
  const int cy = mapWorldY(field, part.y + part.h / 2);
  const int angle = game.angle[bal::sideIndex(owner)];
  const int dir = owner == bal::Side::Left ? 1 : -1;
  const float radians = static_cast<float>(angle) * 3.14159265358979323846f / 180.0f;
  const int tipX = cx + dir * static_cast<int>(22.0f * std::cos(radians));
  const int tipY = cy - static_cast<int>(22.0f * std::sin(radians));
  screen.target().line(fui::Point{static_cast<int16_t>(cx), static_cast<int16_t>(cy)},
                       fui::Point{static_cast<int16_t>(tipX), static_cast<int16_t>(tipY)}, 6, ink);
  toybox::disc(screen, static_cast<int16_t>(cx), static_cast<int16_t>(cy), 5, fui::Color::Black);
  toybox::disc(screen, static_cast<int16_t>(cx), static_cast<int16_t>(cy), 2, fui::Color::White);
  if (isActive) {
    toybox::disc(screen, static_cast<int16_t>(box.x + 4), static_cast<int16_t>(box.y + 4), 3, fui::Color::Black);
  }
}

void drawDestroyedMark(toybox::Screen& screen, const FieldGeometry& field, const bal::Rect part) {
  const fui::Rect r = worldRect(field, part);
  const fui::Paint ink = fui::Paint::solid(fui::Color::Black);
  screen.target().line(fui::Point{static_cast<int16_t>(r.x + 4), static_cast<int16_t>(r.y + 4)},
                       fui::Point{static_cast<int16_t>(r.x + r.width - 4), static_cast<int16_t>(r.y + r.height - 4)}, 3,
                       ink);
  screen.target().line(fui::Point{static_cast<int16_t>(r.x + r.width - 4), static_cast<int16_t>(r.y + 4)},
                       fui::Point{static_cast<int16_t>(r.x + 4), static_cast<int16_t>(r.y + r.height - 4)}, 3, ink);
}

void drawKing(toybox::Screen& screen, const FieldGeometry& field, const bal::Game& game, const bal::Side owner) {
  const bal::Rect part = bal::partRect(game, owner, bal::PartKind::King);
  if (!bal::partAlive(game, owner, bal::PartKind::King)) {
    drawDestroyedMark(screen, field, part);
    return;
  }
  const fui::Rect r = worldRect(field, part);
  const fui::Paint ink = fui::Paint::solid(fui::Color::Black);
  const fui::Paint paper = fui::Paint::solid(fui::Color::White);
  screen.target().fill(r, paper);
  screen.target().stroke(r, ink, 2);
  // A crown: three points on a band.
  const int cx = r.x + r.width / 2;
  const int baseY = r.y + static_cast<int16_t>(r.height - 5);
  const int topY = r.y + 5;
  screen.target().fill(fui::makeRect(static_cast<int16_t>(cx - 9), static_cast<int16_t>(baseY - 8), 18, 8), ink);
  screen.target().triangle(fui::Point{static_cast<int16_t>(cx - 10), static_cast<int16_t>(baseY - 8)},
                           fui::Point{static_cast<int16_t>(cx - 11), static_cast<int16_t>(topY)},
                           fui::Point{static_cast<int16_t>(cx - 3), static_cast<int16_t>(baseY - 8)}, ink);
  screen.target().triangle(fui::Point{static_cast<int16_t>(cx - 3), static_cast<int16_t>(baseY - 8)},
                           fui::Point{static_cast<int16_t>(cx), static_cast<int16_t>(topY)},
                           fui::Point{static_cast<int16_t>(cx + 3), static_cast<int16_t>(baseY - 8)}, ink);
  screen.target().triangle(fui::Point{static_cast<int16_t>(cx + 3), static_cast<int16_t>(baseY - 8)},
                           fui::Point{static_cast<int16_t>(cx + 11), static_cast<int16_t>(topY)},
                           fui::Point{static_cast<int16_t>(cx + 10), static_cast<int16_t>(baseY - 8)}, ink);
}

void drawPowder(toybox::Screen& screen, const FieldGeometry& field, const bal::Game& game, const bal::Side owner) {
  const bal::Rect part = bal::partRect(game, owner, bal::PartKind::Powder);
  if (!bal::partAlive(game, owner, bal::PartKind::Powder)) {
    drawDestroyedMark(screen, field, part);
    return;
  }
  const fui::Rect r = worldRect(field, part);
  const fui::Paint ink = fui::Paint::solid(fui::Color::Black);
  const fui::Paint paper = fui::Paint::solid(fui::Color::White);
  screen.target().fill(r, paper, 6);
  screen.target().stroke(r, ink, 3, 6);
  screen.target().line(fui::Point{static_cast<int16_t>(r.x + 4), static_cast<int16_t>(r.y + r.height / 3)},
                       fui::Point{static_cast<int16_t>(r.x + r.width - 4), static_cast<int16_t>(r.y + r.height / 3)}, 2,
                       ink);
  screen.target().line(
      fui::Point{static_cast<int16_t>(r.x + 4), static_cast<int16_t>(r.y + (r.height * 2) / 3)},
      fui::Point{static_cast<int16_t>(r.x + r.width - 4), static_cast<int16_t>(r.y + (r.height * 2) / 3)}, 2, ink);
}

void drawBallMagazine(toybox::Screen& screen, const FieldGeometry& field, const bal::Game& game,
                      const bal::Side owner) {
  const bal::Rect part = bal::partRect(game, owner, bal::PartKind::BallMagazine);
  if (!bal::partAlive(game, owner, bal::PartKind::BallMagazine)) {
    drawDestroyedMark(screen, field, part);
    return;
  }
  const fui::Rect r = worldRect(field, part);
  const fui::Paint ink = fui::Paint::solid(fui::Color::Black);
  const fui::Paint paper = fui::Paint::solid(fui::Color::White);
  screen.target().fill(r, paper);
  screen.target().stroke(r, ink, 2);
  const int cx = r.x + r.width / 2;
  const int cy = r.y + r.height / 2;
  const int d = 5;
  toybox::disc(screen, static_cast<int16_t>(cx - d), static_cast<int16_t>(cy - d), 4, fui::Color::Black);
  toybox::disc(screen, static_cast<int16_t>(cx + d), static_cast<int16_t>(cy - d), 4, fui::Color::Black);
  toybox::disc(screen, static_cast<int16_t>(cx - d), static_cast<int16_t>(cy + d), 4, fui::Color::Black);
  toybox::disc(screen, static_cast<int16_t>(cx + d), static_cast<int16_t>(cy + d), 4, fui::Color::Black);
}

void drawTreasure(toybox::Screen& screen, const FieldGeometry& field, const bal::Game& game, const bal::Side owner) {
  const bal::Rect part = bal::partRect(game, owner, bal::PartKind::Treasure);
  if (!bal::partAlive(game, owner, bal::PartKind::Treasure)) {
    drawDestroyedMark(screen, field, part);
    return;
  }
  const fui::Rect r = worldRect(field, part);
  const fui::Paint ink = fui::Paint::solid(fui::Color::Black);
  const fui::Paint paper = fui::Paint::solid(fui::Color::White);
  screen.target().fill(r, paper);
  screen.target().stroke(r, ink, 2);
  const int cx = r.x + r.width / 2;
  const int cy = r.y + r.height / 2;
  const int hw = r.width / 2 - 4;
  const int hh = r.height / 2 - 4;
  screen.target().triangle(fui::Point{static_cast<int16_t>(cx), static_cast<int16_t>(cy - hh)},
                           fui::Point{static_cast<int16_t>(cx - hw), static_cast<int16_t>(cy)},
                           fui::Point{static_cast<int16_t>(cx + hw), static_cast<int16_t>(cy)}, ink);
  screen.target().triangle(fui::Point{static_cast<int16_t>(cx), static_cast<int16_t>(cy + hh)},
                           fui::Point{static_cast<int16_t>(cx - hw), static_cast<int16_t>(cy)},
                           fui::Point{static_cast<int16_t>(cx + hw), static_cast<int16_t>(cy)}, ink);
}

void drawVane(toybox::Screen& screen, const FieldGeometry& field, const bal::Game& game, const bal::Side owner) {
  const bal::Rect part = bal::partRect(game, owner, bal::PartKind::Vane);
  const fui::Rect r = worldRect(field, part);
  const fui::Paint ink = fui::Paint::solid(fui::Color::Black);
  if (!bal::partAlive(game, owner, bal::PartKind::Vane)) {
    drawDestroyedMark(screen, field, part);
    return;
  }
  const int cx = r.x + r.width / 2;
  const int bottom = r.y + r.height;
  const int top = r.y;
  screen.target().line(fui::Point{static_cast<int16_t>(cx), static_cast<int16_t>(bottom)},
                       fui::Point{static_cast<int16_t>(cx), static_cast<int16_t>(top)}, 2, ink);
  const int dir = game.wind < 0 ? -1 : 1;
  const int tipX = cx + dir * (r.width / 2 + 6);
  const int midY = top + 5;
  screen.target().line(fui::Point{static_cast<int16_t>(cx), static_cast<int16_t>(midY)},
                       fui::Point{static_cast<int16_t>(tipX), static_cast<int16_t>(midY - 4)}, 3, ink);
  screen.target().triangle(fui::Point{static_cast<int16_t>(tipX), static_cast<int16_t>(midY - 4)},
                           fui::Point{static_cast<int16_t>(tipX - dir * 8), static_cast<int16_t>(midY - 1)},
                           fui::Point{static_cast<int16_t>(tipX - dir * 5), static_cast<int16_t>(midY + 5)}, ink);
}

void drawParts(toybox::Screen& screen, const FieldGeometry& field, const bal::Game& game, const bal::Side owner) {
  drawKing(screen, field, game, owner);
  drawPowder(screen, field, game, owner);
  drawBallMagazine(screen, field, game, owner);
  drawTreasure(screen, field, game, owner);
  drawVane(screen, field, game, owner);
  for (int c = 0; c < bal::kCannonCount; ++c) {
    const bal::PartKind kind = bal::cannonPart(c);
    if (!bal::partAlive(game, owner, kind)) {
      drawDestroyedMark(screen, field, bal::partRect(game, owner, kind));
    } else {
      drawCannon(screen, field, game, owner, c);
    }
  }
}

void buildBanner(const bal::Game& game, char* text, const size_t cap) {
  text[0] = '\0';
  if (game.lastShot == bal::ShotResult::None) return;
  const char* who = sideLabel(game, game.lastShooter);
  switch (game.lastShot) {
    case bal::ShotResult::MissGround:
      std::snprintf(text, cap, "%.12s MISSED", who);
      break;
    case bal::ShotResult::MissOut:
      std::snprintf(text, cap, "%.12s MISSED WIDE", who);
      break;
    case bal::ShotResult::WallHit:
      std::snprintf(text, cap, "%.12s HIT THE WALL", who);
      break;
    case bal::ShotResult::KingHit:
      std::snprintf(text, cap, "%.12s HIT THE KING", who);
      break;
    case bal::ShotResult::CannonHit:
      std::snprintf(text, cap, "%.12s HIT A CANNON", who);
      break;
    case bal::ShotResult::PowderHit:
    case bal::ShotResult::MagazineExploded:
      std::snprintf(text, cap, "%.12s BLEW THE MAGAZINE", who);
      break;
    case bal::ShotResult::BallHit:
      std::snprintf(text, cap, "%.12s HIT THE BALLS", who);
      break;
    case bal::ShotResult::TreasureHit:
      std::snprintf(text, cap, "%.12s HIT THE TREASURE", who);
      break;
    case bal::ShotResult::VaneHit:
      std::snprintf(text, cap, "%.12s HIT THE VANE", who);
      break;
    case bal::ShotResult::CannonsDestroyed:
      std::snprintf(text, cap, "%.12s KNOCKED OUT THE CANNONS", who);
      break;
    case bal::ShotResult::None:
      return;
  }
  if (game.windChanged) {
    size_t used = 0;
    while (text[used] != '\0') ++used;
    if (used + 18 < cap) std::snprintf(text + used, cap - used, " - WIND CHANGED");
  }
}

void drawBanner(toybox::Screen& screen, const FieldGeometry& field, const bal::Game& game) {
  char text[96];
  buildBanner(game, text, sizeof(text));
  if (text[0] == '\0') return;
  fui::TextStyle style;
  style.font = toybox::kUiFont;
  style.align = fui::TextAlign::Center;
  style.color = fui::Color::Black;
  const fui::Size measured = screen.target().measureText(style.font, text, style);
  int16_t width = static_cast<int16_t>(measured.width + 24);
  const int16_t maxWidth = static_cast<int16_t>(field.width - 16);
  if (width > maxWidth) width = maxWidth;
  const int16_t x = static_cast<int16_t>(field.left + (field.width - width) / 2);
  const int16_t y = static_cast<int16_t>(field.top + 4);
  const fui::Rect box = fui::makeRect(x, y, width, 42);
  screen.target().fill(box, fui::Paint::solid(fui::Color::White));
  screen.target().stroke(box, fui::Paint::solid(fui::Color::Black), 2);
  screen.target().text(box, text, style);
}

void drawField(toybox::Screen& screen, const FieldGeometry& field, const bal::Game& game) {
  screen.target().fill(fui::makeRect(field.left, field.top, field.width, field.height),
                       fui::Paint::solid(fui::Color::White));
  drawGround(screen, field, game);
  drawTrails(screen, field, game);
  for (int i = 0; i < 2; ++i) {
    const bal::Side owner = i == 0 ? bal::Side::Left : bal::Side::Right;
    drawCastleBody(screen, field, game, owner);
    drawParts(screen, field, game, owner);
  }
  drawBanner(screen, field, game);
}

void drawWindArrow(toybox::Screen& screen, const int16_t centerX, const int16_t centerY, const int wind) {
  const fui::Paint ink = fui::Paint::solid(fui::Color::Black);
  if (wind == 0) {
    screen.target().line(fui::Point{static_cast<int16_t>(centerX - 12), centerY},
                         fui::Point{static_cast<int16_t>(centerX + 12), centerY}, 3, ink);
    return;
  }
  const int dir = wind > 0 ? 1 : -1;
  const fui::Point tail{static_cast<int16_t>(centerX - dir * 24), centerY};
  const fui::Point tip{static_cast<int16_t>(centerX + dir * 24), centerY};
  screen.target().line(tail, tip, 4, ink);
  const fui::Point a = tip;
  const fui::Point b{static_cast<int16_t>(tip.x - dir * 14), static_cast<int16_t>(tip.y - 10)};
  const fui::Point c{static_cast<int16_t>(tip.x - dir * 14), static_cast<int16_t>(tip.y + 10)};
  screen.target().triangle(a, b, c, ink);
}

void drawGameButton(toybox::Screen& screen, const fui::DeviceContext& device, const int index, const char* label,
                    const bool enabled) {
  fui::ButtonProps button;
  button.label = label;
  button.action = ActionGame;
  button.value = static_cast<int16_t>(index);
  button.enabled = enabled;
  button.state = enabled ? fui::StateNormal : fui::StateDisabled;
  button.text = toybox::buttonText(screen.theme());
  if (!enabled) button.styles = toybox::disabledButtonStyles();
  screen.button(button, gameButtonRect(device, index));
}

}  // namespace

const char* difficultyName(const bal::Difficulty difficulty) {
  switch (difficulty) {
    case bal::Difficulty::Easy:
      return "EASY";
    case bal::Difficulty::Normal:
      return "NORMAL";
    case bal::Difficulty::Hard:
      return "HARD";
  }
  return "NORMAL";
}

const char* layoutName(const bal::CastleLayout layout) {
  switch (layout) {
    case bal::CastleLayout::Keep:
      return "KEEP";
    case bal::CastleLayout::TwinTowers:
      return "TWIN TOWERS";
    case bal::CastleLayout::WideFort:
      return "WIDE FORT";
    case bal::CastleLayout::Count:
      return "KEEP";
  }
  return "KEEP";
}

int howToPages() { return 4; }

int16_t controlPanelTop(const fui::DeviceContext& device) {
  return static_cast<int16_t>(device.height - kControlPanelHeight);
}

FieldGeometry fieldGeometry(const fui::DeviceContext& device) {
  FieldGeometry field;
  const int16_t contentTop = static_cast<int16_t>(toybox::chromeBelow(kHeaderBand) + toybox::kGutter);
  const int16_t panel = controlPanelTop(device);
  const int maxHeight = panel - contentTop;
  int height = (device.width * bal::kWorldHeight) / bal::kWorldWidth;
  if (maxHeight > 0 && height > maxHeight) {
    height = maxHeight;
    field.width = static_cast<int16_t>((height * bal::kWorldWidth) / bal::kWorldHeight);
    field.left = static_cast<int16_t>((device.width - field.width) / 2);
  } else {
    field.width = device.width;
    field.left = 0;
  }
  if (height < 1) height = 1;
  field.height = static_cast<int16_t>(height);
  const int slack = maxHeight - height;
  field.top = static_cast<int16_t>(contentTop + (slack > 0 ? slack / 2 : 0));
  return field;
}

fui::Rect gameButtonRect(const fui::DeviceContext& device, const int index) {
  const int16_t margin = 10;
  const int16_t gap = 4;
  static constexpr int kShare[static_cast<int>(GameButton::Count)] = {16, 16, 18, 18, 17, 15};
  const int count = static_cast<int>(GameButton::Count);
  if (index < 0 || index >= count) return fui::makeRect(0, 0, 0, 0);
  const int usable = device.width - margin * 2 - gap * (count - 1);
  int x = margin;
  for (int i = 0; i < index; ++i) x += usable * kShare[i] / 100 + gap;
  const int width = index == count - 1 ? device.width - margin - x : usable * kShare[index] / 100;
  const int16_t panel = controlPanelTop(device);
  return fui::makeRect(static_cast<int16_t>(x), static_cast<int16_t>(panel + 55), static_cast<int16_t>(width), 60);
}

void buildMenu(toybox::Screen& screen, const MenuModel& model) {
  char right[48];
  std::snprintf(right, sizeof(right), "CPU %.8s", difficultyName(model.difficulty));
  toyboxChrome(screen, "BALLERBURG", right);

  const fui::Rect line = screen.takeTop(26);
  fui::TextStyle caption;
  caption.font = toybox::kTileFont;
  caption.align = fui::TextAlign::Left;
  screen.target().text(line, "HIT THE KING OR THE MAGAZINE", caption);
  screen.target().fill(fui::makeRect(line.x, static_cast<int16_t>(line.bottom() + 6), line.width, toybox::kRule),
                       fui::Paint::solid(fui::Color::Black));

  fui::ListItem rows[static_cast<int>(MenuRow::Count)] = {};
  // No subtitles: on the 480px-tall screen a subtitle row is 100px, and five
  // rows with two of them do not fit under the band and the caption.
  rows[static_cast<int>(MenuRow::PlayComputer)].label = "PLAY COMPUTER";
  rows[static_cast<int>(MenuRow::PlayComputer)].actionValue = static_cast<int16_t>(MenuRow::PlayComputer);

  rows[static_cast<int>(MenuRow::Difficulty)].label = "DIFFICULTY";
  rows[static_cast<int>(MenuRow::Difficulty)].value = difficultyName(model.difficulty);
  rows[static_cast<int>(MenuRow::Difficulty)].actionValue = static_cast<int16_t>(MenuRow::Difficulty);

  rows[static_cast<int>(MenuRow::Castle)].label = "CASTLE";
  rows[static_cast<int>(MenuRow::Castle)].value = layoutName(model.layout);
  rows[static_cast<int>(MenuRow::Castle)].actionValue = static_cast<int16_t>(MenuRow::Castle);

  rows[static_cast<int>(MenuRow::TwoPlayers)].label = "TWO PLAYERS";
  rows[static_cast<int>(MenuRow::TwoPlayers)].actionValue = static_cast<int16_t>(MenuRow::TwoPlayers);

  rows[static_cast<int>(MenuRow::HowTo)].label = "HOW TO PLAY";
  rows[static_cast<int>(MenuRow::HowTo)].actionValue = static_cast<int16_t>(MenuRow::HowTo);

  fui::ListProps list;
  list.items = rows;
  list.count = static_cast<uint16_t>(MenuRow::Count);
  const int selected = model.selected < 0                                   ? 0
                       : model.selected >= static_cast<int>(MenuRow::Count) ? static_cast<int>(MenuRow::Count) - 1
                                                                            : model.selected;
  list.selectedIndex = static_cast<int16_t>(selected);
  list.action = ActionMenuRow;
  emblem::row(screen, screen.contentRect().height -
                          fui::listContentHeight(screen.target(), screen.frame().assets(), screen.contentRect(),
                                                 screen.resolveListProps(list)),
              6 + toybox::kRule);
  // The rest of the screen, not count * kRowHeight: kRowHeight is a row's
  // minimum, and a row with a subtitle grows past it (label line, subtitle line
  // and padding), so a list sized from it held one row fewer than the menu.
  screen.list(list, 0, fui::LayoutAnchor::Top);
}

void buildHowTo(toybox::Screen& screen, const HowToModel& model) {
  const int pages = howToPages();
  int page = model.page;
  if (page < 0) page = 0;
  if (page >= pages) page = pages - 1;

  char progress[toybox::kSlashCounterChars];
  std::snprintf(progress, sizeof(progress), "%d/%d", page + 1, pages);
  toyboxChrome(screen, "HOW TO PLAY", progress);

  fui::ButtonProps next;
  next.label = page + 1 < pages ? "NEXT" : "GOT IT";
  next.action = ActionHowToNext;
  next.text = toybox::buttonText(screen.theme());
  screen.button(next, screen.takeBottom(toybox::kPillHeight, toybox::kGutter));

  const fui::Rect area = screen.body();
  static const char* const kLines[] = {
      "SET AIM AND POWDER (PWR), THEN FIRE. GUN SWITCHES CANNONS. X4: UP AND DOWN ANGLE, LEFT AND "
      "RIGHT POWDER, CONFIRM FIRES. TOUCH DOES THE REST.",
      "THE MOUNTAIN STOPS FLAT LOW SHOTS, SO ARC OVER IT. EVERY SHOT LEAVES A TRACE. WIND CHANGES ONLY "
      "AT A NEW TURN, NEVER IN FLIGHT.",
      "HIT THE KING OR THE POWDER MAGAZINE TO WIN AT ONCE. KNOCK OUT BOTH ENEMY CANNONS TO WIN. BALLS, "
      "TREASURE, VANE AND WALLS CAN ALSO BE BROKEN.",
      "THREE DIFFICULTIES SET THE COMPUTER'S AIM. TWO PLAYERS SHARE THE DEVICE: PLAYER 1 LEFT, PLAYER 2 "
      "RIGHT. EACH CASTLE LAYOUT MOVES THE PARTS.",
  };
  fui::TextStyle body;
  body.font = toybox::kUiFont;
  body.align = fui::TextAlign::Center;
  body.maxLines = 5;
  const fui::Rect textArea =
      fui::makeRect(area.x + 24, static_cast<int16_t>(area.y + 20), static_cast<int16_t>(area.width - 48), 240);
  screen.target().text(textArea, kLines[page], body);
}

void buildBoard(toybox::Screen& screen, const BoardModel& model) {
  if (model.game == nullptr) return;
  const bal::Game& game = *model.game;

  char right[48];
  if (game.mode == bal::Mode::TwoPlayer) {
    std::snprintf(right, sizeof(right), "TWO PLAYERS");
  } else {
    std::snprintf(right, sizeof(right), "CPU %.8s", difficultyName(game.difficulty));
  }

  fui::HeaderProps header;
  header.title = "BALLERBURG";
  header.rightLabel = right;
  header.subtitleText = fui::TextStyle{};
  header.subtitleText.font = toybox::kUiFont;
  header.subtitleText.color = fui::Color::White;
  header.subtitleText.align = fui::TextAlign::Right;
  header.borderEdges = fui::EdgesNone;
  toybox::headerBand(screen, header);

  const fui::DeviceContext device = screen.device();
  const FieldGeometry field = fieldGeometry(device);
  drawField(screen, field, game);

  const int16_t panel = controlPanelTop(device);
  screen.target().fill(fui::makeRect(0, panel, device.width, toybox::kRule), fui::Paint::solid(fui::Color::Black));

  const int16_t statusY = static_cast<int16_t>(panel + 7);
  const int16_t statusH = 42;
  const int16_t statusMid = static_cast<int16_t>(statusY + statusH / 2);

  fui::TextStyle readout;
  readout.font = toybox::kTileFont;
  readout.align = fui::TextAlign::Left;

  int16_t x = 14;
  const auto put = [&](const char* text) {
    const int16_t w = static_cast<int16_t>(screen.target().measureText(readout.font, text, readout).width + 2);
    screen.target().text(fui::makeRect(x, statusY, w, statusH), text, readout);
    x = static_cast<int16_t>(x + w + 14);
  };
  put(statusTurnLabel(game));
  char buffer[32];
  const int turnIndex = bal::sideIndex(game.turn);
  std::snprintf(buffer, sizeof(buffer), "ANGLE %d", static_cast<int>(game.angle[turnIndex]));
  put(buffer);
  std::snprintf(buffer, sizeof(buffer), "POWDER %d", static_cast<int>(game.powder[turnIndex]));
  put(buffer);

  std::snprintf(buffer, sizeof(buffer), "%d", game.wind < 0 ? -game.wind : game.wind);
  fui::TextStyle windNumber = readout;
  windNumber.align = fui::TextAlign::Right;
  const int16_t numW = static_cast<int16_t>(screen.target().measureText(readout.font, "8", readout).width + 4);
  const int16_t numX = static_cast<int16_t>(device.width - 14 - numW);
  screen.target().text(fui::makeRect(numX, statusY, numW, statusH), buffer, windNumber);
  const int16_t arrowCenter = static_cast<int16_t>(numX - 8 - 26);
  drawWindArrow(screen, arrowCenter, statusMid, game.wind);

  const bool canAct = bal::canAct(game);
  const int angle = game.angle[turnIndex];
  const int powder = game.powder[turnIndex];
  const int active = bal::activeCannon(game, game.turn);
  char cannonLabel[20];
  if (active < 0) {
    std::snprintf(cannonLabel, sizeof(cannonLabel), "GUN -");
  } else {
    std::snprintf(cannonLabel, sizeof(cannonLabel), "GUN %d", active + 1);
  }
  drawGameButton(screen, device, static_cast<int>(GameButton::AngleDown), "AIM -", canAct && angle > bal::kMinAngle);
  drawGameButton(screen, device, static_cast<int>(GameButton::AngleUp), "AIM +", canAct && angle < bal::kMaxAngle);
  drawGameButton(screen, device, static_cast<int>(GameButton::PowderDown), "PWR -",
                 canAct && powder > bal::kMinPowder);
  drawGameButton(screen, device, static_cast<int>(GameButton::PowderUp), "PWR +",
                 canAct && powder < bal::kMaxPowder);
  drawGameButton(screen, device, static_cast<int>(GameButton::Cannon), cannonLabel,
                 canAct && bal::aliveCannons(game, game.turn) > 1);
  drawGameButton(screen, device, static_cast<int>(GameButton::Fire), "FIRE", canAct && active >= 0);
}

void buildResult(toybox::Screen& screen, const ResultModel& model) {
  if (model.game == nullptr) return;
  const bal::Game& game = *model.game;

  fui::HeaderProps header;
  header.title = resultHeadline(game);
  header.borderEdges = fui::EdgesNone;
  toybox::headerBand(screen, header);
  screen.insetContent(fui::Insets{toybox::kGutter, toybox::kMargin, toybox::kMargin, toybox::kMargin});

  fui::ButtonProps done;
  done.label = "DONE";
  done.action = ActionDone;
  done.text = toybox::buttonText(screen.theme());
  screen.button(done, screen.takeBottom(toybox::kPillHeight, toybox::kGutter));

  fui::ButtonProps again;
  again.label = "PLAY AGAIN";
  again.action = ActionAgain;
  again.text = toybox::buttonText(screen.theme());
  screen.button(again, screen.takeBottom(toybox::kPillHeight, toybox::kGutter));

  const fui::Rect area = screen.body();
  fui::TextStyle big;
  big.font = toybox::kDisplayFont;
  big.align = fui::TextAlign::Center;
  screen.target().text(fui::makeRect(area.x, static_cast<int16_t>(area.y + 12), area.width, 72), endReasonLabel(game),
                       big);

  fui::TextStyle body;
  body.font = toybox::kUiFont;
  body.align = fui::TextAlign::Center;
  char line[96];
  if (game.mode == bal::Mode::TwoPlayer) {
    std::snprintf(line, sizeof(line), "TWO PLAYERS - %.12s", layoutName(game.layout));
  } else {
    std::snprintf(line, sizeof(line), "VS CPU %.8s - %.12s", difficultyName(game.difficulty), layoutName(game.layout));
  }
  screen.target().text(fui::makeRect(area.x, static_cast<int16_t>(area.y + 104), area.width, 42), line, body);

  const char* leftName = game.mode == bal::Mode::TwoPlayer ? "PLAYER 1" : "YOU";
  const char* rightName = game.mode == bal::Mode::TwoPlayer ? "PLAYER 2" : "CPU";
  const auto shotWord = [](const int n) { return n == 1 ? "SHOT" : "SHOTS"; };
  const auto hitWord = [](const int n) { return n == 1 ? "HIT" : "HITS"; };
  const int leftShots = game.shots[0];
  const int leftHits = game.hits[0];
  const int rightShots = game.shots[1];
  const int rightHits = game.hits[1];
  std::snprintf(line, sizeof(line), "%.10s: %d %s, %d %s", leftName, leftShots, shotWord(leftShots), leftHits,
                hitWord(leftHits));
  screen.target().text(fui::makeRect(area.x, static_cast<int16_t>(area.y + 164), area.width, 42), line, body);
  std::snprintf(line, sizeof(line), "%.10s: %d %s, %d %s", rightName, rightShots, shotWord(rightShots), rightHits,
                hitWord(rightHits));
  screen.target().text(fui::makeRect(area.x, static_cast<int16_t>(area.y + 208), area.width, 42), line, body);
}

}  // namespace ballerburgui
