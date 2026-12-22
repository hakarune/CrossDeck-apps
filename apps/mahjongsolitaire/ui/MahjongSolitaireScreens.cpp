// From CrossRetro's MahjongSolitaireScreens.cpp. GPL-3.0-or-later.
#include "MahjongSolitaireScreens.h"

#include <Retro.h>

#include <cstdio>

#include "../ui/ToyboxBackChrome.h"
#include "MahjongTiles.h"

namespace mjsolui {

namespace {

constexpr int16_t kStatus = 28;
// Landscape keeps the buttons in a column beside the board, because the board
// needs every row of the short side.
constexpr int16_t kSideColumn = 168;

bool wide(const fui::DeviceContext& device) { return device.width > device.height; }

int maxLayer(const mjsol::Layout& l) {
  int top = 0;
  for (int i = 0; i < l.count; ++i) {
    if (l.spots[i].z > top) top = l.spots[i].z;
  }
  return top;
}

void pill(toybox::Screen& screen, const fui::Rect& rect, const char* label, const fui::ActionId action) {
  fui::ButtonProps button;
  button.label = label;
  button.action = action;
  if (action == fui::NO_ACTION) button.borderEdges = fui::EdgesNone;
  screen.button(button, rect);
}

void line(toybox::Screen& screen, const fui::Rect& rect, const char* text, const fui::TextAlign align) {
  fui::TextStyle style;
  style.font = toybox::kUiFont;
  style.align = align;
  style.maxLines = 2;
  screen.target().text(rect, text, style);
}

void drawBoard(toybox::Screen& screen, const Model& model, const Geometry& g) {
  const mjsol::Board& board = *model.board;
  const mjsol::Layout& l = mjsol::layout(board.layoutIndex);
  const fui::Paint ink = fui::Paint::solid(fui::Color::Black);
  // Layouts are built layer by layer in reading order, which is the order that
  // lets each tile cover the edge of the one before it.
  for (int i = 0; i < l.count; ++i) {
    if (!mjsol::isPresent(board, i)) continue;
    const fui::Rect face = tileRect(g, l.spots[i]);
    // The tile's thickness: its edge showing below and to the right.
    screen.target().fill(fui::makeRect(static_cast<int16_t>(face.x + g.depth), static_cast<int16_t>(face.y + g.depth),
                                       face.width, face.height),
                         ink, static_cast<uint8_t>(face.width / 8 > 6 ? 6 : face.width / 8));
    mahjong::Mark mark = mahjong::Mark::None;
    if (board.selected == i) mark = mahjong::Mark::Selected;
    if (i == model.hintA || i == model.hintB) mark = mahjong::Mark::Ringed;
    mahjong::drawTile(screen, face, board.kinds[i], mark);
  }
}

void buildMenu(toybox::Screen& screen, const Model& model) {
  toybox::backChrome(screen, "MAHJONG SOLITAIRE", ActionBack);
  const mjsol::Board& board = *model.board;
  const bool resume = mjsol::inProgress(board);

  char progress[40];
  std::snprintf(progress, sizeof(progress), "%s, %d TILES LEFT", mjsol::layoutName(board.layoutIndex),
                mjsol::remaining(board));

  fui::ListItem rows[static_cast<int>(MenuRow::Count)] = {};
  rows[0].label = resume ? "CONTINUE" : "PLAY";
  rows[0].subtitle = resume ? progress : nullptr;
  rows[1].label = "NEW GAME";
  rows[1].subtitle = mjsol::layoutName(board.nextLayout);
  rows[2].label = "LAYOUT";
  rows[2].value = mjsol::layoutName(board.nextLayout);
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
  const fui::Rect content = screen.contentRect();
  const int16_t listTop = static_cast<int16_t>(content.bottom() - listHeight);
  screen.list(list, listHeight, fui::LayoutAnchor::Bottom);

  // Three tiles as the ornament, one of each kind of face, when there is room.
  const int16_t room = static_cast<int16_t>(listTop - content.y - toybox::kGutter * 2);
  int16_t h = room > 150 ? 150 : room;
  if (h < 70) return;
  const int16_t w = static_cast<int16_t>(h * 4 / 5);
  const int16_t gap = toybox::kGutter;
  const int16_t total = static_cast<int16_t>(w * 3 + gap * 2);
  const int16_t x0 = static_cast<int16_t>(content.x + (content.width - total) / 2);
  const int16_t y0 = static_cast<int16_t>(content.y + (listTop - content.y - h) / 2);
  const uint8_t sample[3] = {4, 9 + 6, 31};  // 5 dots, 7 bamboo, red dragon
  const fui::Paint ink = fui::Paint::solid(fui::Color::Black);
  for (int n = 0; n < 3; ++n) {
    const fui::Rect face = fui::makeRect(static_cast<int16_t>(x0 + n * (w + gap)), y0, w, h);
    screen.target().fill(fui::makeRect(static_cast<int16_t>(face.x + 5), static_cast<int16_t>(face.y + 5), w, h), ink,
                         6);
    mahjong::drawTile(screen, face, sample[n]);
  }
}

void buildHowTo(toybox::Screen& screen) {
  toybox::backChrome(screen, "HOW TO PLAY", ActionBack);
  pill(screen, screen.takeBottom(toybox::kPillHeight, toybox::kGutter), "GOT IT", ActionDone);
  fui::TextStyle body;
  body.font = toybox::kBodyFont;
  body.align = fui::TextAlign::Left;
  body.maxLines = 16;
  screen.target().text(screen.body(),
                       "TAP TWO MATCHING TILES TO TAKE THEM OFF THE BOARD. CLEAR EVERY TILE TO WIN.\n\n"
                       "ONLY A FREE TILE CAN BE TAKEN: NOTHING ON TOP OF IT, AND NOTHING TO ITS LEFT OR "
                       "NOTHING TO ITS RIGHT.\n\nHINT RINGS A PAIR YOU CAN TAKE. UNDO PUTS THE LAST PAIR "
                       "BACK. SHUFFLE MIXES THE TILES STILL STANDING WHEN YOU ARE STUCK.\n\nEVERY DEAL "
                       "CAN BE CLEARED.",
                       body);
}

void buildBoard(toybox::Screen& screen, const Model& model) {
  const mjsol::Board& board = *model.board;
  char left[24];
  std::snprintf(left, sizeof(left), "%d LEFT", mjsol::remaining(board));
  toybox::backChrome(screen, "MAHJONG", ActionBack, left);
  const fui::DeviceContext device = screen.device();
  const Geometry g = geometry(device, board.layoutIndex);

  const char* status = model.message;
  char picked[32];
  if (status == nullptr && board.selected != mjsol::kNone) {
    mahjong::tileName(board.kinds[board.selected], picked, sizeof(picked));
    status = picked;
  }
  if (model.saveFailed) status = "COULD NOT SAVE TO THE CARD";

  if (wide(device)) {
    const int16_t x = static_cast<int16_t>(device.width - toybox::kMargin - kSideColumn);
    int16_t y = static_cast<int16_t>(device.height - toybox::kMargin - toybox::kPillHeight);
    pill(screen, fui::makeRect(x, y, kSideColumn, toybox::kPillHeight), "SHUFFLE", ActionShuffle);
    y = static_cast<int16_t>(y - toybox::kGutter - toybox::kPillHeight);
    pill(screen, fui::makeRect(x, y, kSideColumn, toybox::kPillHeight), "HINT", ActionHint);
    y = static_cast<int16_t>(y - toybox::kGutter - toybox::kPillHeight);
    pill(screen, fui::makeRect(x, y, kSideColumn, toybox::kPillHeight), "UNDO", ActionUndo);
    if (status != nullptr) {
      line(screen, fui::makeRect(x, static_cast<int16_t>(toybox::kBodyTop), kSideColumn, kStatus * 2), status,
           fui::TextAlign::Center);
    }
  } else {
    const int16_t width = static_cast<int16_t>(device.width - toybox::kMargin * 2);
    const int16_t pillW = static_cast<int16_t>((width - toybox::kGutter * 2) / 3);
    const int16_t y = static_cast<int16_t>(device.height - toybox::kMargin - toybox::kPillHeight);
    pill(screen, fui::makeRect(toybox::kMargin, y, pillW, toybox::kPillHeight), "UNDO", ActionUndo);
    pill(screen,
         fui::makeRect(static_cast<int16_t>(toybox::kMargin + pillW + toybox::kGutter), y, pillW, toybox::kPillHeight),
         "HINT", ActionHint);
    pill(screen,
         fui::makeRect(static_cast<int16_t>(toybox::kMargin + (pillW + toybox::kGutter) * 2), y, pillW,
                       toybox::kPillHeight),
         "SHUFFLE", ActionShuffle);
    if (status != nullptr) {
      line(screen,
           fui::makeRect(toybox::kMargin, static_cast<int16_t>(y - toybox::kGutter / 2 - kStatus), width, kStatus),
           status, fui::TextAlign::Center);
    }
  }

  drawBoard(screen, model, g);
  screen.frame().hit(g.area, ActionBoard, 0);
  if (!retro::hasTouch()) {
    const mjsol::Layout& l = mjsol::layout(model.board->layoutIndex);
    for (int i = 0; i < l.count; ++i) {
      if (mjsol::isPresent(*model.board, i) && mjsol::isFree(*model.board, i)) retro::spot(tileRect(g, l.spots[i]));
    }
  }
}

void buildResult(toybox::Screen& screen, const Model& model) {
  const mjsol::Board& board = *model.board;
  toybox::backChrome(screen, "CLEARED", ActionBack);
  pill(screen, screen.takeBottom(toybox::kPillHeight, toybox::kGutter), "DONE", ActionDone);
  pill(screen, screen.takeBottom(toybox::kPillHeight, toybox::kGutter), "PLAY AGAIN", ActionAgain);
  char summary[64];
  if (board.shuffles == 0) {
    std::snprintf(summary, sizeof(summary), "%s CLEARED WITHOUT A SHUFFLE.", mjsol::layoutName(board.layoutIndex));
  } else {
    std::snprintf(summary, sizeof(summary), "%s CLEARED WITH %u SHUFFLE%s.", mjsol::layoutName(board.layoutIndex),
                  static_cast<unsigned>(board.shuffles), board.shuffles == 1 ? "" : "S");
  }
  const fui::Rect body = screen.body();
  line(screen, fui::makeRect(body.x, static_cast<int16_t>(body.y + body.height / 3), body.width, kStatus * 2), summary,
       fui::TextAlign::Center);
}

}  // namespace

Geometry geometry(const fui::DeviceContext& device, const int layoutIndex) {
  Geometry g;
  const int16_t top = static_cast<int16_t>(toybox::kBodyTop);
  if (wide(device)) {
    g.area = fui::makeRect(toybox::kMargin, top,
                           static_cast<int16_t>(device.width - toybox::kMargin * 2 - kSideColumn - toybox::kGutter),
                           static_cast<int16_t>(device.height - toybox::kMargin - top));
  } else {
    g.area = fui::makeRect(toybox::kMargin, top, static_cast<int16_t>(device.width - toybox::kMargin * 2),
                           static_cast<int16_t>(device.height - toybox::kMargin - toybox::kPillHeight -
                                                toybox::kGutter - kStatus - toybox::kGutter / 2 - top));
  }
  const mjsol::Layout& l = mjsol::layout(layoutIndex);
  const int layers = maxLayer(l) + 1;
  const int across = l.width;  // half tiles
  const int down = l.height;
  if (across <= 0 || down <= 0) return g;
  // First guess the tile ignoring the stack's step, then make room for it.
  int w = g.area.width * 2 / across;
  const int byHeight = g.area.height * 2 / down * 4 / 5;
  if (byHeight < w) w = byHeight;
  int depth = w / 10 < 2 ? 2 : w / 10;
  const int room = layers * depth;
  w = (g.area.width - room) * 2 / across;
  const int byHeight2 = (g.area.height - room) * 2 / down * 4 / 5;
  if (byHeight2 < w) w = byHeight2;
  w &= ~1;  // even, so half a tile is a whole pixel
  int h = w * 5 / 4;
  h &= ~1;
  depth = w / 10 < 2 ? 2 : w / 10;
  g.tileW = static_cast<int16_t>(w);
  g.tileH = static_cast<int16_t>(h);
  g.depth = static_cast<int16_t>(depth);
  const int totalW = across * w / 2 + layers * depth;
  const int totalH = down * h / 2 + layers * depth;
  g.originX = static_cast<int16_t>(g.area.x + (g.area.width - totalW) / 2 + (layers - 1) * depth);
  g.originY = static_cast<int16_t>(g.area.y + (g.area.height - totalH) / 2 + (layers - 1) * depth);
  return g;
}

fui::Rect tileRect(const Geometry& g, const mjsol::Spot& spot) {
  return fui::makeRect(static_cast<int16_t>(g.originX + spot.x * g.tileW / 2 - spot.z * g.depth),
                       static_cast<int16_t>(g.originY + spot.y * g.tileH / 2 - spot.z * g.depth), g.tileW, g.tileH);
}

int tileAt(const fui::DeviceContext& device, const mjsol::Board& board, const int x, const int y) {
  const Geometry g = geometry(device, board.layoutIndex);
  const mjsol::Layout& l = mjsol::layout(board.layoutIndex);
  // Topmost first: the layouts list layers bottom up, so walk backwards.
  for (int i = l.count - 1; i >= 0; --i) {
    if (!mjsol::isPresent(board, i)) continue;
    const fui::Rect r = tileRect(g, l.spots[i]);
    if (x >= r.x && y >= r.y && x < r.right() && y < r.bottom()) return i;
  }
  return mjsol::kNone;
}

void build(toybox::Screen& screen, const Model& model) {
  if (model.board == nullptr) return;
  switch (model.view) {
    case View::Menu:
      buildMenu(screen, model);
      return;
    case View::HowTo:
      buildHowTo(screen);
      return;
    case View::Board:
      buildBoard(screen, model);
      return;
    case View::Result:
      buildResult(screen, model);
      return;
  }
}

}  // namespace mjsolui
