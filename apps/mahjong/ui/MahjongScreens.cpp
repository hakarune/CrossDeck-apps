// From CrossRetro's MahjongScreens.cpp. GPL-3.0-or-later.
#include "MahjongScreens.h"

// The app is close to its limit of memory: no room for the largest picture.
#define EMBLEM_LARGEST 96
#include "retro_emblem.h"

#include <cstdio>
#include <cstring>

#include "../ui/ToyboxBackChrome.h"
#include "MahjongTiles.h"

namespace mj4ui {

namespace {

namespace m = mj4;

const fui::Paint kInk = fui::Paint::solid(fui::Color::Black);

constexpr int16_t kLine = 30;
constexpr int16_t kStatusH = 48;
constexpr int16_t kGap = 6;
constexpr int16_t kColumn = 160;

bool wide(const fui::DeviceContext& device) { return device.width > device.height; }

void text(toybox::Screen& screen, const fui::Rect& rect, const char* s, const fui::TextAlign align, const int lines = 1,
          const fui::Color colour = fui::Color::Black) {
  fui::TextStyle style;
  style.font = toybox::kUiFont;
  style.align = align;
  style.maxLines = static_cast<uint8_t>(lines);
  style.color = colour;
  screen.target().text(rect, s, style);
}

void pill(toybox::Screen& screen, const fui::Rect& rect, const char* label, const fui::ActionId action,
          const int16_t value = 0) {
  fui::ButtonProps button;
  button.label = label;
  button.action = action;
  button.value = value;
  screen.button(button, rect);
}

// A run of small tiles left to right, as many as fit.
void smallRow(toybox::Screen& screen, const fui::Rect& r, const uint8_t* kinds, const int n, const int16_t w,
              const int16_t h, const int ringIndex = -1, const uint8_t backsMask = 0) {
  int16_t x = r.x;
  for (int i = 0; i < n; ++i) {
    if (x + w > r.right()) break;
    const fui::Rect face = fui::makeRect(x, static_cast<int16_t>(r.y + (r.height - h) / 2), w, h);
    if (i < 8 && ((backsMask >> i) & 1u)) {
      mahjong::drawBack(screen, face);
    } else {
      mahjong::drawTile(screen, face, kinds[i], i == ringIndex ? mahjong::Mark::Ringed : mahjong::Mark::None);
    }
    x = static_cast<int16_t>(x + w + 2);
  }
}

// A seat's claimed sets as tiles: a chow's three, a pung's three, a kong's
// four, with a concealed kong's two ends face down as real tables show it.
void drawSets(toybox::Screen& screen, const fui::Rect& r, const m::Player& p, const int16_t w, const int16_t h) {
  int16_t x = r.x;
  for (int i = 0; i < p.meldCount; ++i) {
    const m::Meld& meld = p.melds[i];
    uint8_t kinds[4];
    int n = 3;
    uint8_t backs = 0;
    if (meld.type == m::MeldType::Chow) {
      for (int k = 0; k < 3; ++k) kinds[k] = static_cast<uint8_t>(meld.kind + k);
    } else {
      n = meld.type == m::MeldType::Pung ? 3 : 4;
      for (int k = 0; k < n; ++k) kinds[k] = meld.kind;
      if (meld.type == m::MeldType::ConcealedKong) backs = 0b1001;
    }
    const int16_t span = static_cast<int16_t>(n * (w + 2));
    if (x + span > r.right()) return;
    smallRow(screen, fui::makeRect(x, r.y, span, r.height), kinds, n, w, h, -1, backs);
    x = static_cast<int16_t>(x + span + w / 2);
  }
}

// The person across the table in a nearby match, set for the length of one
// build(): seat names are wanted deep in helpers that only see the game.
const char* gAcross = nullptr;

const char* nameOf(const int seat) { return seat == 2 && gAcross != nullptr ? gAcross : seatName(seat); }

void seatLabel(toybox::Screen& screen, const fui::Rect& r, const m::Game& game, const int seat) {
  static const char* const kWind[4] = {"E", "S", "W", "N"};
  char label[32];
  const m::Player& p = game.players[seat];
  std::snprintf(label, sizeof(label), "%s %s  %+d", nameOf(seat), kWind[m::seatWind(game, seat)], p.score);
  // The seat to play is inverted, so whose turn it is reads from across the room.
  const bool turn = game.phase != m::Phase::Over && game.turn == seat;
  if (turn) screen.target().fill(r, kInk, 6);
  text(screen,
       fui::makeRect(static_cast<int16_t>(r.x + 6), static_cast<int16_t>(r.y + 3), static_cast<int16_t>(r.width - 12),
                     static_cast<int16_t>(r.height - 3)),
       label, fui::TextAlign::Left, 1, turn ? fui::Color::White : fui::Color::Black);
}

void river(toybox::Screen& screen, const fui::Rect& r, const m::Game& game, const int seat, const TableGeometry& g) {
  const m::Player& p = game.players[seat];
  const int first = p.discardCount > g.riverTiles ? p.discardCount - g.riverTiles : 0;
  const int n = p.discardCount - first;
  // The tile up for claim is ringed: it is the newest in its seat's river.
  const bool onTable =
      (game.phase == m::Phase::Claims || game.phase == m::Phase::PlayerClaim) && game.discarder == seat;
  smallRow(screen, r, p.discards + first, n, g.smallW, g.smallH, onTable ? n - 1 : -1);
}

void appendName(char* out, const size_t size, const char* name) {
  const size_t used = std::strlen(out);
  if (used >= size - 1) return;
  std::snprintf(out + used, size - used, "%s%s", used ? ", " : "", name);
}

void resultLines(const m::Game& game, char* first, const size_t firstSize, char* second, const size_t secondSize) {
  const m::Result& r = game.result;
  second[0] = '\0';
  if (r.winner == m::kNoSeat) {
    std::snprintf(first, firstSize, "A DRAW: THE WALL IS EMPTY");
    return;
  }
  char how[32];
  if (r.payer == m::kNoSeat) {
    std::snprintf(how, sizeof(how), "SELF-DRAWN");
  } else if (r.payer == 0) {
    std::snprintf(how, sizeof(how), "ON YOUR DISCARD");
  } else {
    std::snprintf(how, sizeof(how), "ON %s'S DISCARD", nameOf(r.payer));
  }
  std::snprintf(first, firstSize, "%s %s %s", r.winner == 0 ? "YOU" : nameOf(r.winner), r.winner == 0 ? "WIN" : "WINS",
                how);
  char names[96] = "";
  if (r.hands & m::AllHonours) appendName(names, sizeof(names), "ALL HONOURS");
  if (r.hands & m::FullFlush) appendName(names, sizeof(names), "FULL FLUSH");
  if (r.hands & m::HalfFlush) appendName(names, sizeof(names), "HALF FLUSH");
  if (r.hands & m::AllPungs) appendName(names, sizeof(names), "ALL PUNGS");
  if (r.hands & m::AllChows) appendName(names, sizeof(names), "ALL CHOWS");
  if (r.hands & m::DragonPung) appendName(names, sizeof(names), r.dragonPungs > 1 ? "DRAGONS" : "DRAGON");
  if (r.hands & m::SeatWind) appendName(names, sizeof(names), "SEAT WIND");
  if (r.hands & m::PrevailingWind) appendName(names, sizeof(names), "EAST WIND");
  if (r.hands & m::Concealed) appendName(names, sizeof(names), "CONCEALED");
  if (r.hands & m::SelfDrawn) appendName(names, sizeof(names), "SELF-DRAWN");
  std::snprintf(second, secondSize, "%u FAAN, %d POINT%s. %s", static_cast<unsigned>(r.faan),
                r.payer == m::kNoSeat ? r.points * 3 : r.points * 3, r.points * 3 == 1 ? "" : "S",
                names[0] ? names : "A PLAIN HAND");
}

void statusLines(const Model& model, char* first, const size_t firstSize, char* second, const size_t secondSize) {
  const m::Game& game = *model.game;
  second[0] = '\0';
  char tile[32];
  switch (game.phase) {
    case m::Phase::Over:
      resultLines(game, first, firstSize, second, secondSize);
      if (model.across != nullptr && !model.yourTurn && second[0] == '\0') {
        std::snprintf(second, secondSize, "%s DEALS THE NEXT HAND", model.across);
      }
      return;
    case m::Phase::PlayerClaim:
      mahjong::tileName(game.discard, tile, sizeof(tile));
      std::snprintf(first, firstSize, "%s DISCARDED %s", nameOf(game.discarder), tile);
      if (game.asking == 0) {
        std::snprintf(second, secondSize, "CLAIM IT, OR PASS");
      } else {
        std::snprintf(second, secondSize, "%s MAY CLAIM IT", nameOf(game.asking));
      }
      return;
    case m::Phase::Act:
      if (game.turn == 0) {
        if (game.drawn < mahjong::kKinds) {
          mahjong::tileName(game.drawn, tile, sizeof(tile));
          std::snprintf(first, firstSize, "YOU DREW %s", tile);
        } else {
          std::snprintf(first, firstSize, "YOUR TURN");
        }
        std::snprintf(second, secondSize, model.selected >= 0 ? "TAP IT AGAIN, OR DISCARD" : "PICK A TILE TO DISCARD");
        return;
      }
      break;
    default:
      break;
  }
  std::snprintf(first, firstSize, "%s TO PLAY", nameOf(game.turn));
}

void buildButtons(toybox::Screen& screen, const Model& model, const TableGeometry& g) {
  const m::Game& game = *model.game;
  struct Button {
    const char* label;
    fui::ActionId action;
    int16_t value;
  };
  Button buttons[6];
  int n = 0;
  if (game.phase == m::Phase::Over) {
    // In a nearby match one device deals the next hand: the one holding the
    // turn. The other waits, and MENU there would leave the match.
    if (model.across == nullptr || model.yourTurn) buttons[n++] = {"NEXT HAND", ActionNextHand, 0};
    if (model.across == nullptr) buttons[n++] = {"MENU", ActionDone, 0};
  } else if (!model.yourTurn) {
    // The other device's decision: nothing to press here.
  } else if (game.phase == m::Phase::PlayerClaim && game.asking == 0) {
    const m::Options o = m::claimOptions(game);
    if (o.win) buttons[n++] = {"WIN", ActionWin, 0};
    if (o.kong) buttons[n++] = {"KONG", ActionKong, 0};
    if (o.pung) buttons[n++] = {"PUNG", ActionPung, 0};
    if (o.chowCount > 0) buttons[n++] = {"CHOW", ActionChow, 0};
    buttons[n++] = {"PASS", ActionPass, 0};
  } else if (game.phase == m::Phase::Act && game.turn == 0) {
    if (m::canSelfDraw(game)) buttons[n++] = {"WIN", ActionWin, 0};
    uint8_t kongs[4];
    if (m::concealedKongs(game, kongs) > 0) buttons[n++] = {"KONG", ActionKong, kongs[0]};
    if (model.selected >= 0) buttons[n++] = {"DISCARD", ActionDiscard, 0};
  }
  if (n == 0) return;
  if (g.column) {
    const int16_t h = static_cast<int16_t>((g.buttons.height - toybox::kGutter * (n - 1)) / n);
    const int16_t pillH = h > toybox::kPillHeight ? toybox::kPillHeight : h;
    for (int i = 0; i < n; ++i) {
      pill(screen,
           fui::makeRect(g.buttons.x,
                         static_cast<int16_t>(g.buttons.bottom() - (n - i) * pillH - (n - 1 - i) * toybox::kGutter),
                         g.buttons.width, pillH),
           buttons[i].label, buttons[i].action, buttons[i].value);
    }
    return;
  }
  const int16_t w = static_cast<int16_t>((g.buttons.width - toybox::kGutter * (n - 1)) / n);
  for (int i = 0; i < n; ++i) {
    pill(screen,
         fui::makeRect(static_cast<int16_t>(g.buttons.x + i * (w + toybox::kGutter)), g.buttons.y, w, g.buttons.height),
         buttons[i].label, buttons[i].action, buttons[i].value);
  }
}

void buildTable(toybox::Screen& screen, const Model& model) {
  const m::Game& game = *model.game;
  char wall[24];
  std::snprintf(wall, sizeof(wall), "WALL %d", m::wallLeft(game));
  toybox::backChrome(screen, "MAHJONG", ActionBack, wall);
  const TableGeometry g = tableGeometry(screen.device());
  if (model.waitingDeal) {
    char waiting[64];
    std::snprintf(waiting, sizeof(waiting), "WAITING FOR %s TO DEAL", model.across ? model.across : "THEM");
    text(screen, fui::makeRect(g.status.x, g.status.y, g.status.width, kLine - 4), waiting, fui::TextAlign::Center);
    return;
  }

  for (int i = 0; i < 3; ++i) {
    const int seat = i + 1;
    const fui::Rect& row = g.opponent[i];
    const int16_t labelW = static_cast<int16_t>(row.width * 2 / 5);
    seatLabel(screen, fui::makeRect(row.x, row.y, labelW, row.height), game, seat);
    drawSets(screen,
             fui::makeRect(static_cast<int16_t>(row.x + labelW + kGap), row.y,
                           static_cast<int16_t>(row.width - labelW - kGap), row.height),
             game.players[seat], static_cast<int16_t>(g.smallW * 4 / 5), static_cast<int16_t>(g.smallH * 4 / 5));
    river(screen, g.river[seat], game, seat, g);
  }
  river(screen, g.river[0], game, 0, g);
  const int16_t labelW = static_cast<int16_t>(g.you.width * 2 / 5);
  seatLabel(screen, fui::makeRect(g.you.x, g.you.y, labelW, g.you.height), game, 0);
  drawSets(screen,
           fui::makeRect(static_cast<int16_t>(g.you.x + labelW + kGap), g.you.y,
                         static_cast<int16_t>(g.you.width - labelW - kGap), g.you.height),
           game.players[0], static_cast<int16_t>(g.smallW * 4 / 5), static_cast<int16_t>(g.smallH * 4 / 5));

  char first[64];
  char second[128];
  statusLines(model, first, sizeof(first), second, sizeof(second));
  if (model.saveFailed) std::snprintf(second, sizeof(second), "COULD NOT SAVE TO THE CARD");
  text(screen, fui::makeRect(g.status.x, g.status.y, g.status.width, kLine - 4), first, fui::TextAlign::Center);
  if (second[0]) {
    text(screen,
         fui::makeRect(g.status.x, static_cast<int16_t>(g.status.y + kLine - 6), g.status.width,
                       static_cast<int16_t>(g.status.height - kLine + 6)),
         second, fui::TextAlign::Center, 1);
  }

  // The hand: the player's, or at the end the winner's, laid open.
  const bool reveal = game.phase == m::Phase::Over && game.result.winner != m::kNoSeat && game.result.winner != 0;
  uint8_t tiles[18];
  bool drawnLast = false;
  int count = 0;
  if (reveal) {
    const m::Player& w = game.players[game.result.winner];
    for (int k = 0; k < mahjong::kKinds; ++k) {
      for (int c = 0; c < w.counts[k] && count < 14; ++c) tiles[count++] = static_cast<uint8_t>(k);
    }
  } else {
    count = handTiles(game, tiles, drawnLast);
  }
  for (int i = 0; i < count; ++i) {
    const fui::Rect face = slotRect(g, i, count, drawnLast);
    screen.target().fill(
        fui::makeRect(static_cast<int16_t>(face.x + 3), static_cast<int16_t>(face.y + 3), face.width, face.height),
        kInk, 6);
    const bool winning = game.phase == m::Phase::Over && tiles[i] == game.result.tile && i == count - 1;
    mahjong::drawTile(
        screen, face, tiles[i],
        i == model.selected ? mahjong::Mark::Selected : (winning ? mahjong::Mark::Ringed : mahjong::Mark::None));
  }
  if (game.phase == m::Phase::Act && game.turn == 0) screen.frame().hit(g.hand, ActionHand, 0);
  if (game.phase == m::Phase::PlayerClaim && game.asking == 0) screen.frame().hit(g.hand, ActionHand, 0);
  buildButtons(screen, model, g);
}

void buildMenu(toybox::Screen& screen, const Model& model) {
  toybox::backChrome(screen, "MAHJONG", ActionBack);
  const m::Game& game = *model.game;
  const bool resume = game.started;
  char progress[48];
  std::snprintf(progress, sizeof(progress), "HAND %u, YOU %+d",
                static_cast<unsigned>(game.hands + (game.phase == m::Phase::Over ? 0 : 1)), game.players[0].score);
  fui::ListItem rows[static_cast<int>(MenuRow::Count)] = {};
  rows[0].label = resume ? "CONTINUE" : "PLAY";
  rows[0].subtitle = resume ? progress : "YOU AND THREE DEVICE PLAYERS";
  rows[1].label = "NEW MATCH";
  rows[1].subtitle = "SCORES BACK TO ZERO";
  rows[2].label = "LEVEL";
  rows[2].value = levelLabel(game.level);
  rows[3].label = "HOW TO PLAY";
  for (int i = 0; i < static_cast<int>(MenuRow::Count); ++i) rows[i].actionValue = static_cast<int16_t>(i);
  fui::ListProps list;
  list.items = rows;
  list.count = static_cast<uint16_t>(MenuRow::Count);
  list.selectedIndex = 0;
  list.action = ActionMenuRow;
  const int count = static_cast<int>(MenuRow::Count);
  const int16_t listHeight =
      static_cast<int16_t>(count * toybox::kRowHeight + (count - 1) * toybox::kGutter / 2 + toybox::kGutter);
  screen.list(list, listHeight, fui::LayoutAnchor::Bottom);
  emblem::row(screen, screen.contentRect().height - 80);
  const fui::Rect content = screen.contentRect();
  const int16_t listTop = content.bottom();

  // A winning hand as the ornament: four sets and a pair.
  const uint8_t sample[14] = {0, 1, 2, 13, 14, 15, 22, 22, 22, 31, 31, 31, 27, 27};
  const int16_t room = static_cast<int16_t>(listTop - content.y - toybox::kGutter * 2);
  int16_t w = static_cast<int16_t>((content.width - 13 * 2) / 14);
  if (w * 5 / 4 > room) w = static_cast<int16_t>(room * 4 / 5);
  if (w < 20) return;
  const int16_t h = static_cast<int16_t>(w * 5 / 4);
  const int16_t x0 = static_cast<int16_t>(content.x + (content.width - (14 * w + 13 * 2)) / 2);
  smallRow(screen, fui::makeRect(x0, static_cast<int16_t>(content.y + (listTop - content.y - h) / 2), content.width, h),
           sample, 14, w, h);
}

void buildHowTo(toybox::Screen& screen) {
  toybox::backChrome(screen, "HOW TO PLAY", ActionBack);
  pill(screen, screen.takeBottom(toybox::kPillHeight, toybox::kGutter), "GOT IT", ActionDone);
  fui::TextStyle body;
  body.font = toybox::kBodyFont;
  body.align = fui::TextAlign::Left;
  body.maxLines = 22;
  screen.target().text(screen.body(),
                       "MAKE FOUR SETS AND A PAIR. A SET IS A CHOW (THREE IN A ROW OF ONE SUIT), A PUNG "
                       "(THREE ALIKE) OR A KONG (FOUR ALIKE).\n\nDRAW, THEN DISCARD: TAP A TILE, THEN TAP IT "
                       "AGAIN. ANYONE MAY TAKE A DISCARD TO WIN, PUNG OR KONG; ONLY THE NEXT PLAYER MAY "
                       "CHOW. TO CHOOSE WHICH CHOW, PICK ONE OF ITS TILES FIRST.\n\nSCORING (FAAN): "
                       "SELF-DRAWN 1, CONCEALED 1, ALL CHOWS 1, EACH DRAGON PUNG 1, SEAT OR EAST WIND PUNG 1, "
                       "ALL PUNGS 3, HALF FLUSH 3, FULL FLUSH 7, ALL HONOURS 10. POINTS ARE 2 TO THE FAAN.",
                       body);
}

}  // namespace

int handTiles(const mj4::Game& game, uint8_t* out, bool& drawnLast) {
  const m::Player& p = game.players[0];
  drawnLast = game.phase == m::Phase::Act && game.turn == 0 && game.drawn < mahjong::kKinds && p.counts[game.drawn] > 0;
  int n = 0;
  bool skipped = false;
  for (int k = 0; k < mahjong::kKinds; ++k) {
    for (int c = 0; c < p.counts[k] && n < 14; ++c) {
      if (drawnLast && !skipped && k == game.drawn) {
        skipped = true;
        continue;
      }
      out[n++] = static_cast<uint8_t>(k);
    }
  }
  if (drawnLast && n < 14) out[n++] = game.drawn;
  return n;
}

TableGeometry tableGeometry(const fui::DeviceContext& device) {
  TableGeometry g;
  const int16_t m = toybox::kMargin;
  const int16_t top = static_cast<int16_t>(toybox::kBodyTop);
  const int16_t right = static_cast<int16_t>(device.width - m);
  const int16_t bottom = static_cast<int16_t>(device.height - m);
  if (!wide(device)) {
    const int16_t width = static_cast<int16_t>(right - m);
    g.smallW = static_cast<int16_t>((width - 13 * 2) / 14);
    g.smallH = static_cast<int16_t>(g.smallW * 5 / 4);
    g.riverTiles = 14;
    g.perRow = 7;
    g.tileW = static_cast<int16_t>((width - 6 * 4 - 12) / 7);
    g.tileH = static_cast<int16_t>(g.tileW * 5 / 4);
    g.buttons = fui::makeRect(m, static_cast<int16_t>(bottom - toybox::kPillHeight), width, toybox::kPillHeight);
    const int16_t handH = static_cast<int16_t>(g.tileH * 2 + 6);
    g.hand = fui::makeRect(m, static_cast<int16_t>(g.buttons.y - toybox::kGutter - handH), width, handH);
    g.status = fui::makeRect(m, static_cast<int16_t>(g.hand.y - kGap - kStatusH), width, kStatusH);
    int16_t y = top;
    for (int i = 0; i < 3; ++i) {
      g.opponent[i] = fui::makeRect(m, y, width, kLine);
      g.river[i + 1] = fui::makeRect(m, static_cast<int16_t>(y + kLine + 2), width, g.smallH);
      y = static_cast<int16_t>(y + kLine + 2 + g.smallH + kGap);
    }
    g.river[0] = fui::makeRect(m, y, width, g.smallH);
    y = static_cast<int16_t>(y + g.smallH + 2);
    g.you = fui::makeRect(m, y, width, kLine);
    return g;
  }
  // Landscape: the three opponents side by side across the top, the buttons in
  // a column on the right, and the player's half of the table on the left.
  const int16_t width = static_cast<int16_t>(right - m);
  const int16_t colW = static_cast<int16_t>((width - toybox::kGutter * 2) / 3);
  g.smallW = static_cast<int16_t>((colW - 9 * 2) / 10);
  g.smallH = static_cast<int16_t>(g.smallW * 5 / 4);
  g.riverTiles = 10;
  for (int i = 0; i < 3; ++i) {
    const int16_t x = static_cast<int16_t>(m + i * (colW + toybox::kGutter));
    g.opponent[i] = fui::makeRect(x, top, colW, kLine);
    g.river[i + 1] = fui::makeRect(x, static_cast<int16_t>(top + kLine + 2), colW, g.smallH);
  }
  const int16_t below = static_cast<int16_t>(top + kLine + 2 + g.smallH + kGap * 2);
  g.column = true;
  g.buttons =
      fui::makeRect(static_cast<int16_t>(right - kColumn), below, kColumn, static_cast<int16_t>(bottom - below));
  const int16_t leftW = static_cast<int16_t>(width - kColumn - toybox::kGutter);
  g.perRow = 14;
  g.tileW = static_cast<int16_t>((leftW - 13 * 2 - 10) / 14);
  g.tileH = static_cast<int16_t>(g.tileW * 5 / 4);
  g.hand = fui::makeRect(m, static_cast<int16_t>(bottom - g.tileH), leftW, g.tileH);
  g.status = fui::makeRect(m, static_cast<int16_t>(g.hand.y - kGap - kStatusH), leftW, kStatusH);
  g.river[0] = fui::makeRect(m, below, leftW, g.smallH);
  g.you = fui::makeRect(m, static_cast<int16_t>(below + g.smallH + 2), leftW, kLine);
  return g;
}

fui::Rect slotRect(const TableGeometry& g, const int slot, const int count, const bool drawnLast) {
  const int16_t gap = g.perRow == 7 ? 4 : 2;
  const int row = slot / g.perRow;
  const int col = slot % g.perRow;
  int16_t x = static_cast<int16_t>(g.hand.x + col * (g.tileW + gap));
  // The fresh tile stands a little apart, as it does at a real table.
  if (drawnLast && slot == count - 1) x = static_cast<int16_t>(x + 10);
  const int16_t y = static_cast<int16_t>(g.hand.y + row * (g.tileH + 6));
  return fui::makeRect(x, y, g.tileW, g.tileH);
}

int slotAt(const TableGeometry& g, const int count, const bool drawnLast, const int x, const int y) {
  for (int i = 0; i < count; ++i) {
    const fui::Rect r = slotRect(g, i, count, drawnLast);
    if (x >= r.x && y >= r.y && x < r.right() && y < r.bottom()) return i;
  }
  return -1;
}

const char* levelLabel(const mj4::Level level) { return level == mj4::Level::Easy ? "EASY" : "NORMAL"; }

const char* seatName(const int seat) {
  switch (seat) {
    case 0:
      return "YOU";
    case 1:
      return "RIGHT";
    case 2:
      return "ACROSS";
    case 3:
      return "LEFT";
    default:
      return "";
  }
}

bool yourDecision(const mj4::Game& game) {
  if (game.phase == m::Phase::Act) return game.turn == 0;
  return game.phase == m::Phase::PlayerClaim && game.asking == 0;
}

void build(toybox::Screen& screen, const Model& model) {
  if (model.game == nullptr) return;
  gAcross = model.across;
  switch (model.view) {
    case View::Menu:
      buildMenu(screen, model);
      return;
    case View::Table:
      buildTable(screen, model);
      return;
    case View::HowTo:
      buildHowTo(screen);
      return;
  }
}

}  // namespace mj4ui
