// From CrossRetro's ArtilleryScreens.cpp. GPL-3.0-or-later.
#include "ArtilleryScreens.h"

#include "retro_emblem.h"

#include <cmath>
#include <cstdio>

#include "../ui/ToyboxFormat.h"

namespace artilleryui {

namespace {

namespace art = artillery;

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
  return static_cast<int16_t>(field.left + (x * field.width) / art::kWorldWidth);
}

int16_t mapWorldY(const FieldGeometry& field, const int y) {
  return static_cast<int16_t>(field.top + (y * field.height) / art::kWorldHeight);
}

bool inWorld(const int x, const int y) { return x >= 0 && x <= art::kWorldWidth && y >= 0 && y <= art::kWorldHeight; }

const char* sideLabel(const art::Game& game, const art::Side side) {
  if (game.mode == art::Mode::TwoPlayer) return side == art::Side::Left ? "PLAYER 1" : "PLAYER 2";
  return side == art::Side::Left ? "YOU" : "CPU";
}

const char* statusTurnLabel(const art::Game& game) {
  // Short, so the status row has room for every readout at the UI size:
  // "PLAYER 1 TURN" and "CPU THINKING" pushed POWDER off the row.
  if (game.mode == art::Mode::TwoPlayer) return game.turn == art::Side::Left ? "PLAYER 1" : "PLAYER 2";
  if (game.turn == art::Side::Left) return "YOUR TURN";
  return "CPU TURN";
}

const char* resultHeadline(const art::Game& game) {
  if (game.mode == art::Mode::TwoPlayer) {
    return game.winner == art::Side::Left ? "PLAYER 1 WINS" : "PLAYER 2 WINS";
  }
  return game.winner == art::Side::Left ? "YOU WIN" : "CPU WINS";
}

void drawGround(toybox::Screen& screen, const FieldGeometry& field, const art::Game& game) {
  const int16_t groundY = mapWorldY(field, art::kGroundY);
  const fui::Rect ground =
      fui::makeRect(field.left, groundY, field.width, static_cast<int16_t>(field.top + field.height - groundY));
  const fui::Paint earth = fui::Paint::dither(fui::Color::LightGray);
  const fui::Paint ink = fui::Paint::solid(fui::Color::Black);
  screen.target().fill(ground, earth);

  // The hill: columns of earth up to its outline, then the outline itself,
  // walked across the whole field so flat ground and hill are one line.
  constexpr int16_t kColumn = 3;
  fui::Point previous{field.left, groundY};
  for (int16_t px = field.left; px <= field.left + field.width; px = static_cast<int16_t>(px + kColumn)) {
    const int worldX = ((px - field.left) * art::kWorldWidth) / (field.width > 0 ? field.width : 1);
    const int16_t top = mapWorldY(field, art::groundY(game.field, worldX));
    if (top < groundY) {
      screen.target().fill(fui::makeRect(px, top, kColumn, static_cast<int16_t>(groundY - top)), earth);
    }
    const fui::Point here{px, top};
    if (px != field.left) screen.target().line(previous, here, 3, ink);
    previous = here;
  }
  const fui::Point end{static_cast<int16_t>(field.left + field.width), groundY};
  if (previous.x != end.x) screen.target().line(previous, end, 3, ink);
}

void drawTrails(toybox::Screen& screen, const FieldGeometry& field, const art::Game& game) {
  const fui::Paint ink = fui::Paint::solid(fui::Color::Black);
  for (int i = 0; i < static_cast<int>(game.trailCount); ++i) {
    const art::Trail* trail = art::trailAt(game, i);
    if (trail == nullptr || trail->count < 2) continue;
    const uint8_t weight = static_cast<uint8_t>(i == static_cast<int>(game.trailCount) - 1 ? 3 : 2);
    for (int p = 1; p < static_cast<int>(trail->count); ++p) {
      const art::Point a = trail->points[p - 1];
      const art::Point b = trail->points[p];
      if (!inWorld(a.x, a.y) || !inWorld(b.x, b.y)) continue;
      const fui::Point from{mapWorldX(field, a.x), mapWorldY(field, a.y)};
      const fui::Point to{mapWorldX(field, b.x), mapWorldY(field, b.y)};
      if (from.x == to.x && from.y == to.y) continue;
      screen.target().line(from, to, weight, ink);
    }
  }
}

void worldLine(toybox::Screen& screen, const FieldGeometry& field, const int x0, const int y0, const int x1,
               const int y1, const uint8_t width) {
  screen.target().line(fui::Point{mapWorldX(field, x0), mapWorldY(field, y0)},
                       fui::Point{mapWorldX(field, x1), mapWorldY(field, y1)}, width,
                       fui::Paint::solid(fui::Color::Black));
}

void drawCrack(toybox::Screen& screen, const FieldGeometry& field, const int x[4], const int y[4]) {
  for (int i = 1; i < 4; ++i) worldLine(screen, field, x[i - 1], y[i - 1], x[i], y[i], 3);
}

void drawCastle(toybox::Screen& screen, const FieldGeometry& field, const art::Game& game, const art::Side owner,
                const int hp) {
  const int left = art::castleX(game, owner);
  const int top = art::kCastleTop;
  const fui::Paint ink = fui::Paint::solid(fui::Color::Black);
  const fui::Paint paper = fui::Paint::solid(fui::Color::White);

  // Four battlements across the top, then the wall beneath them.
  const int merlonWidth = 18;
  const int merlonHeight = 22;
  for (int m = 0; m < 4; ++m) {
    const int mx = left + 8 + m * 26;
    screen.target().fill(fui::makeRect(mapWorldX(field, mx), mapWorldY(field, top),
                                       mapWorldX(field, mx + merlonWidth) - mapWorldX(field, mx),
                                       mapWorldY(field, top + merlonHeight) - mapWorldY(field, top)),
                         ink);
  }
  const fui::Rect wall = fui::makeRect(mapWorldX(field, left + 6), mapWorldY(field, top + merlonHeight - 2),
                                       mapWorldX(field, left + art::kCastleWidth - 6) - mapWorldX(field, left + 6),
                                       mapWorldY(field, art::kGroundY) - mapWorldY(field, top + merlonHeight - 2));
  screen.target().fill(wall, paper);
  screen.target().stroke(wall, ink, 4);

  // Gate: a black arch at the foot of the wall.
  const int gateW = 28;
  const int gateH = 40;
  const int gateLeft = left + art::kCastleWidth / 2 - gateW / 2;
  screen.target().fill(fui::makeRect(mapWorldX(field, gateLeft), mapWorldY(field, art::kGroundY - gateH),
                                     mapWorldX(field, gateLeft + gateW) - mapWorldX(field, gateLeft),
                                     mapWorldY(field, art::kGroundY) - mapWorldY(field, art::kGroundY - gateH)),
                       ink, 12, fui::CornersTop);

  // Two narrow windows either side of the gate.
  const int centers[2] = {left + 32, left + art::kCastleWidth - 32};
  for (int i = 0; i < 2; ++i) {
    const int wx = centers[i] - 5;
    const int wy = top + 48;
    screen.target().fill(
        fui::makeRect(mapWorldX(field, wx), mapWorldY(field, wy), mapWorldX(field, wx + 10) - mapWorldX(field, wx),
                      mapWorldY(field, wy + 16) - mapWorldY(field, wy)),
        ink);
  }

  // Damage: one jagged crack per hit taken.
  const int damage = art::kCastleHp - hp;
  static const int cx[3][4] = {
      {0, 12, 3, 15},
      {82, 70, 82, 72},
      {44, 34, 46, 39},
  };
  static const int cy[3][4] = {
      {34, 48, 61, 78},
      {36, 52, 64, 82},
      {26, 40, 52, 64},
  };
  for (int d = 0; d < damage && d < 3; ++d) {
    int px[4];
    int py[4];
    for (int i = 0; i < 4; ++i) {
      px[i] = left + cx[d][i];
      py[i] = top + cy[d][i];
    }
    drawCrack(screen, field, px, py);
  }
}

void drawCannon(toybox::Screen& screen, const FieldGeometry& field, const art::Game& game, const art::Side owner,
                const int angle) {
  const int pivotX = art::muzzleX(game, owner);
  const int pivotY = art::kMuzzleY;
  const float radians = static_cast<float>(angle) * 3.14159265358979323846f / 180.0f;
  const int direction = owner == art::Side::Left ? 1 : -1;
  const int tipX = pivotX + direction * static_cast<int>(26.0f * std::cos(radians));
  const int tipY = pivotY - static_cast<int>(26.0f * std::sin(radians));
  worldLine(screen, field, pivotX, pivotY, tipX, tipY, 7);
  toybox::disc(screen, mapWorldX(field, pivotX), mapWorldY(field, pivotY), 7, fui::Color::Black);
  // A paper pivot pin keeps the wheel readable against the black barrel.
  toybox::disc(screen, mapWorldX(field, pivotX), mapWorldY(field, pivotY), 2, fui::Color::White);
}

void drawHealthPips(toybox::Screen& screen, const FieldGeometry& field, const art::Game& game, const art::Side owner,
                    const int hp) {
  const int center = art::castleX(game, owner) + art::kCastleWidth / 2;
  const int pip = 10;
  const int gap = 4;
  const int total = art::kCastleHp * pip + (art::kCastleHp - 1) * gap;
  const int start = center - total / 2;
  const int y = 126;
  for (int i = 0; i < art::kCastleHp; ++i) {
    const int x = start + i * (pip + gap);
    const fui::Rect r = fui::makeRect(mapWorldX(field, x), mapWorldY(field, y), pip, pip);
    if (i < hp) {
      screen.target().fill(r, fui::Paint::solid(fui::Color::Black));
    } else {
      screen.target().fill(r, fui::Paint::solid(fui::Color::White));
      screen.target().stroke(r, fui::Paint::solid(fui::Color::Black), 2);
    }
  }
}

// The powder, as barrels stacked on the ground beside each castle: one barrel
// per kPowderStep, in a pyramid six wide at the base (6+5+4+3+2 = 20 barrels,
// kMaxPowder). It reads at a glance, for both sides, without a number.
void drawPowderBarrels(toybox::Screen& screen, const FieldGeometry& field, const art::Game& game, const art::Side owner,
                       const int powder) {
  constexpr int kBarrelW = 11;
  constexpr int kBarrelH = 10;
  constexpr int kBaseRow = 6;
  const int barrels = powder / art::kPowderStep;
  // Just inside the castle, toward the enemy, so it never meets the wall.
  const int baseLeft = owner == art::Side::Left ? art::castleX(game, owner) + art::kCastleWidth + 6
                                                : art::castleX(game, owner) - 6 - kBaseRow * kBarrelW;
  const fui::Paint ink = fui::Paint::solid(fui::Color::Black);
  const fui::Paint paper = fui::Paint::solid(fui::Color::White);
  int drawn = 0;
  for (int row = 0; row < kBaseRow - 1 && drawn < barrels; ++row) {
    const int across = kBaseRow - row;
    const int rowLeft = baseLeft + row * kBarrelW / 2;
    const int y = art::kGroundY - (row + 1) * kBarrelH;
    for (int b = 0; b < across && drawn < barrels; ++b, ++drawn) {
      const int x = rowLeft + b * kBarrelW;
      const fui::Rect r = fui::makeRect(mapWorldX(field, x), mapWorldY(field, y),
                                        mapWorldX(field, x + kBarrelW - 1) - mapWorldX(field, x),
                                        mapWorldY(field, y + kBarrelH - 1) - mapWorldY(field, y));
      screen.target().fill(r, paper, 3);
      screen.target().stroke(r, ink, 2, 3);
      // One hoop across the middle, so a stack reads as barrels, not bricks.
      screen.target().fill(fui::makeRect(r.x, static_cast<int16_t>(r.y + r.height / 2 - 1), r.width, 2), ink);
    }
  }
}

void buildBanner(const art::Game& game, char* text, const size_t cap) {
  text[0] = '\0';
  if (game.lastShot == art::ShotResult::None) return;
  const char* who = sideLabel(game, game.lastShooter);
  switch (game.lastShot) {
    case art::ShotResult::MissGround:
      std::snprintf(text, cap, "%.12s MISSED", who);
      break;
    case art::ShotResult::MissOut:
      std::snprintf(text, cap, "%.12s MISSED WIDE", who);
      break;
    case art::ShotResult::CastleHit: {
      const art::Side target = art::otherSide(game.lastShooter);
      const int hp = game.hp[art::sideIndex(target)];
      std::snprintf(text, cap, "%.12s HIT! CASTLE %d/%d", who, hp, art::kCastleHp);
      break;
    }
    case art::ShotResult::CastleDestroyed:
      std::snprintf(text, cap, "%.12s DESTROYED THE CASTLE", who);
      break;
    case art::ShotResult::None:
      return;
  }
  if (game.windChanged) {
    size_t used = 0;
    while (text[used] != '\0') ++used;
    if (used + 18 < cap) std::snprintf(text + used, cap - used, " - WIND CHANGED");
  }
}

void drawBanner(toybox::Screen& screen, const FieldGeometry& field, const art::Game& game) {
  char text[96];
  buildBanner(game, text, sizeof(text));
  if (text[0] == '\0') return;
  fui::TextStyle style;
  style.font = toybox::kUiFont;
  style.align = fui::TextAlign::Center;
  style.color = fui::Color::Black;
  const fui::Size measured = screen.target().measureText(style.font, text, style);
  int16_t width = static_cast<int16_t>(measured.width + 28);
  const int16_t maxWidth = static_cast<int16_t>(field.width - 16);
  if (width > maxWidth) width = maxWidth;
  const int16_t x = static_cast<int16_t>(field.left + (field.width - width) / 2);
  const int16_t y = static_cast<int16_t>(field.top + 4);
  const fui::Rect box = fui::makeRect(x, y, width, 42);
  screen.target().fill(box, fui::Paint::solid(fui::Color::White));
  screen.target().stroke(box, fui::Paint::solid(fui::Color::Black), 2);
  screen.target().text(box, text, style);
}

void drawField(toybox::Screen& screen, const FieldGeometry& field, const art::Game& game) {
  screen.target().fill(fui::makeRect(field.left, field.top, field.width, field.height),
                       fui::Paint::solid(fui::Color::White));
  drawGround(screen, field, game);
  drawPowderBarrels(screen, field, game, art::Side::Left, game.powder[0]);
  drawPowderBarrels(screen, field, game, art::Side::Right, game.powder[1]);
  drawTrails(screen, field, game);
  for (int i = 0; i < 2; ++i) {
    const art::Side owner = i == 0 ? art::Side::Left : art::Side::Right;
    drawCastle(screen, field, game, owner, game.hp[i]);
  }
  drawCannon(screen, field, game, art::Side::Left, game.angle[0]);
  drawCannon(screen, field, game, art::Side::Right, game.angle[1]);
  drawHealthPips(screen, field, game, art::Side::Left, game.hp[0]);
  drawHealthPips(screen, field, game, art::Side::Right, game.hp[1]);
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
  if (!enabled) button.styles = toybox::disabledButtonStyles();
  screen.button(button, gameButtonRect(device, index));
}

}  // namespace

const char* difficultyName(const art::Difficulty difficulty) {
  switch (difficulty) {
    case art::Difficulty::Easy:
      return "EASY";
    case art::Difficulty::Normal:
      return "NORMAL";
    case art::Difficulty::Hard:
      return "HARD";
  }
  return "NORMAL";
}

int howToPages() { return 3; }

int16_t controlPanelTop(const fui::DeviceContext& device) {
  return static_cast<int16_t>(device.height - kControlPanelHeight);
}

FieldGeometry fieldGeometry(const fui::DeviceContext& device) {
  FieldGeometry field;
  const int16_t contentTop = static_cast<int16_t>(toybox::chromeBelow(kHeaderBand) + toybox::kGutter);
  const int16_t panel = controlPanelTop(device);
  const int maxHeight = panel - contentTop;
  int height = (device.width * art::kWorldHeight) / art::kWorldWidth;
  if (maxHeight > 0 && height > maxHeight) {
    height = maxHeight;
    field.width = static_cast<int16_t>((height * art::kWorldWidth) / art::kWorldHeight);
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
  const int16_t margin = 14;
  const int16_t gap = 8;
  // Not five equal widths: "POWDER -" is the widest label and FIRE the
  // narrowest, and at equal widths POWDER was cut to "POWDE...". Shares of
  // the row, in hundredths, for ANGLE - / + , POWDER - / +, FIRE.
  // At 800 wide each fits its label in Jersey 20 with the button's 4px
  // padding: ANGLE - 132 of 140, POWDER - 161 of 169, FIRE 68 of 82.
  static constexpr int kShare[5] = {20, 20, 24, 24, 12};
  const int count = static_cast<int>(GameButton::Count);
  if (index < 0 || index >= count) return fui::makeRect(0, 0, 0, 0);
  const int usable = device.width - margin * 2 - gap * (count - 1);
  int x = margin;
  for (int i = 0; i < index; ++i) x += usable * kShare[i] / 100 + gap;
  // The last button takes what is left, so the row ends on the margin.
  const int width = index == count - 1 ? device.width - margin - x : usable * kShare[index] / 100;
  const int16_t panel = controlPanelTop(device);
  return fui::makeRect(static_cast<int16_t>(x), static_cast<int16_t>(panel + 55), static_cast<int16_t>(width), 60);
}

void buildMenu(toybox::Screen& screen, const MenuModel& model) {
  char right[32];
  std::snprintf(right, sizeof(right), "CPU %.8s", difficultyName(model.difficulty));
  toyboxChrome(screen, "ARTILLERY", right);

  const fui::Rect line = screen.takeTop(26);
  fui::TextStyle caption;
  caption.font = toybox::kTileFont;
  caption.align = fui::TextAlign::Left;
  screen.target().text(line, "THREE HITS DESTROY A CASTLE", caption);
  screen.target().fill(fui::makeRect(line.x, static_cast<int16_t>(line.bottom() + 6), line.width, toybox::kRule),
                       fui::Paint::solid(fui::Color::Black));

  fui::ListItem rows[static_cast<int>(MenuRow::Count)] = {};
  rows[static_cast<int>(MenuRow::PlayComputer)].label = "PLAY COMPUTER";
  rows[static_cast<int>(MenuRow::PlayComputer)].subtitle = "YOU AGAINST THE COMPUTER";
  rows[static_cast<int>(MenuRow::PlayComputer)].actionValue = static_cast<int16_t>(MenuRow::PlayComputer);

  rows[static_cast<int>(MenuRow::Difficulty)].label = "DIFFICULTY";
  rows[static_cast<int>(MenuRow::Difficulty)].value = difficultyName(model.difficulty);
  rows[static_cast<int>(MenuRow::Difficulty)].actionValue = static_cast<int16_t>(MenuRow::Difficulty);

  rows[static_cast<int>(MenuRow::TwoPlayers)].label = "TWO PLAYERS";
  rows[static_cast<int>(MenuRow::TwoPlayers)].subtitle = "PASS AND PLAY";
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
  screen.button(next, screen.takeBottom(toybox::kPillHeight, toybox::kGutter));

  const fui::Rect area = screen.body();
  static const char* const kLines[] = {
      "SET ANGLE AND POWDER, THEN FIRE. ON THE X4: UP AND DOWN CHANGE ANGLE, LEFT AND RIGHT CHANGE "
      "POWDER, AND CONFIRM FIRES. ON TOUCH SCREENS USE THE FIVE BUTTONS ALONG THE BOTTOM.",
      "EVERY SHOT LEAVES ITS ARC ON THE FIELD. THE ARROW SHOWS THE WIND DIRECTION AND THE NUMBER IS "
      "ITS STRENGTH. WIND CAN CHANGE ONLY AT THE START OF A NEW TURN, NEVER IN FLIGHT.",
      "A CASTLE TAKES THREE HITS TO DESTROY. EASY, NORMAL AND HARD SET THE COMPUTER'S AIM. TWO "
      "PLAYERS SHARES THE DEVICE: PLAYER 1 IS ON THE LEFT, PLAYER 2 ON THE RIGHT.",
  };
  fui::TextStyle body;
  body.font = toybox::kUiFont;
  body.align = fui::TextAlign::Center;
  body.maxLines = 9;
  const fui::Rect textArea =
      fui::makeRect(area.x + 24, static_cast<int16_t>(area.y + 20), static_cast<int16_t>(area.width - 48), 240);
  screen.target().text(textArea, kLines[page], body);
}

void buildBoard(toybox::Screen& screen, const BoardModel& model) {
  if (model.game == nullptr) return;
  const art::Game& game = *model.game;

  char right[32];
  if (game.mode == art::Mode::TwoPlayer) {
    std::snprintf(right, sizeof(right), "TWO PLAYERS");
  } else {
    std::snprintf(right, sizeof(right), "CPU %.8s", difficultyName(game.difficulty));
  }

  fui::HeaderProps header;
  header.title = "ARTILLERY";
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

  // Each readout gets the width it measures, not a fixed share of the row: at
  // fixed shares "POWDER 60" was wider than its slot and did not show.
  // Left to right: turn, angle, powder; wind keeps to the right edge.
  int16_t x = 16;
  const auto put = [&](const char* text) {
    const int16_t w = static_cast<int16_t>(screen.target().measureText(readout.font, text, readout).width + 2);
    screen.target().text(fui::makeRect(x, statusY, w, statusH), text, readout);
    x = static_cast<int16_t>(x + w + 14);
  };
  put(statusTurnLabel(game));
  char buffer[32];
  const int turnIndex = art::sideIndex(game.turn);
  std::snprintf(buffer, sizeof(buffer), "ANGLE %d", static_cast<int>(game.angle[turnIndex]));
  put(buffer);
  std::snprintf(buffer, sizeof(buffer), "POWDER %d", static_cast<int>(game.powder[turnIndex]));
  put(buffer);

  std::snprintf(buffer, sizeof(buffer), "%d", game.wind < 0 ? -game.wind : game.wind);
  fui::TextStyle windNumber = readout;
  windNumber.align = fui::TextAlign::Right;
  const int16_t numW = static_cast<int16_t>(screen.target().measureText(readout.font, "8", readout).width + 4);
  const int16_t numX = static_cast<int16_t>(device.width - 16 - numW);
  screen.target().text(fui::makeRect(numX, statusY, numW, statusH), buffer, windNumber);
  // The arrow is 48 wide plus its head; it sits just left of the number.
  const int16_t arrowCenter = static_cast<int16_t>(numX - 8 - 26);
  drawWindArrow(screen, arrowCenter, statusMid, game.wind);

  const bool canAct = art::canAct(game);
  const int angle = game.angle[turnIndex];
  const int powder = game.powder[turnIndex];
  drawGameButton(screen, device, static_cast<int>(GameButton::AngleDown), "ANGLE -", canAct && angle > art::kMinAngle);
  drawGameButton(screen, device, static_cast<int>(GameButton::AngleUp), "ANGLE +", canAct && angle < art::kMaxAngle);
  drawGameButton(screen, device, static_cast<int>(GameButton::PowderDown), "POWDER -",
                 canAct && powder > art::kMinPowder);
  drawGameButton(screen, device, static_cast<int>(GameButton::PowderUp), "POWDER +",
                 canAct && powder < art::kMaxPowder);
  drawGameButton(screen, device, static_cast<int>(GameButton::Fire), "FIRE", canAct);
}

void buildResult(toybox::Screen& screen, const ResultModel& model) {
  if (model.game == nullptr) return;
  const art::Game& game = *model.game;

  fui::HeaderProps header;
  header.title = resultHeadline(game);
  header.borderEdges = fui::EdgesNone;
  toybox::headerBand(screen, header);
  screen.insetContent(fui::Insets{toybox::kGutter, toybox::kMargin, toybox::kMargin, toybox::kMargin});

  fui::ButtonProps done;
  done.label = "DONE";
  done.action = ActionDone;
  screen.button(done, screen.takeBottom(toybox::kPillHeight, toybox::kGutter));

  fui::ButtonProps again;
  again.label = "PLAY AGAIN";
  again.action = ActionAgain;
  screen.button(again, screen.takeBottom(toybox::kPillHeight, toybox::kGutter));

  const fui::Rect area = screen.body();
  fui::TextStyle big;
  big.font = toybox::kDisplayFont;
  big.align = fui::TextAlign::Center;
  screen.target().text(fui::makeRect(area.x, static_cast<int16_t>(area.y + 20), area.width, 72), "CASTLE DESTROYED",
                       big);

  fui::TextStyle body;
  body.font = toybox::kUiFont;
  body.align = fui::TextAlign::Center;
  char line[96];
  if (game.mode == art::Mode::TwoPlayer) {
    std::snprintf(line, sizeof(line), "TWO PLAYERS");
  } else {
    std::snprintf(line, sizeof(line), "YOU AGAINST THE COMPUTER - %.8s", difficultyName(game.difficulty));
  }
  screen.target().text(fui::makeRect(area.x, static_cast<int16_t>(area.y + 110), area.width, 42), line, body);

  const char* leftName = game.mode == art::Mode::TwoPlayer ? "PLAYER 1" : "YOU";
  const char* rightName = game.mode == art::Mode::TwoPlayer ? "PLAYER 2" : "CPU";
  std::snprintf(line, sizeof(line), "%.10s: %d SHOTS, %d HITS", leftName, static_cast<int>(game.shots[0]),
                static_cast<int>(game.hits[0]));
  screen.target().text(fui::makeRect(area.x, static_cast<int16_t>(area.y + 168), area.width, 42), line, body);
  std::snprintf(line, sizeof(line), "%.10s: %d SHOTS, %d HITS", rightName, static_cast<int>(game.shots[1]),
                static_cast<int>(game.hits[1]));
  screen.target().text(fui::makeRect(area.x, static_cast<int16_t>(area.y + 212), area.width, 42), line, body);
}

}  // namespace artilleryui
