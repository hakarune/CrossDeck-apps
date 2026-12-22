// From CrossRetro's ShogiScreens.cpp. GPL-3.0-or-later.
// Shogi's screens. See ShogiScreens.h.

#include "ShogiScreens.h"

#include <Retro.h>

#include <cstdio>

#include "../ui/ToyboxBackChrome.h"

namespace shogiui {

namespace {

namespace s = shogi;

const fui::Paint kInk = fui::Paint::solid(fui::Color::Black);
const fui::Paint kPaper = fui::Paint::solid(fui::Color::White);

// The two hands, above and below the board.
constexpr int16_t kHandHeight = 50;
constexpr int16_t kHandGap = 6;
// The smallest square that still gets its piece letter.
constexpr int16_t kLetterCell = 32;
// A menu row in landscape, where six rows of the usual height do not fit.
constexpr int16_t kLandscapeRow = 48;
// Hand slots, most valuable first, the order a player reads a hand in.
constexpr uint8_t kHandOrder[s::kHandKinds] = {s::kRook,   s::kBishop, s::kGold, s::kSilver,
                                               s::kKnight, s::kLance,  s::kPawn};

const char* letterOf(const uint8_t kind) {
  switch (s::unpromoted(kind)) {
    case s::kPawn:
      return "P";
    case s::kLance:
      return "L";
    case s::kKnight:
      return "N";
    case s::kSilver:
      return "S";
    case s::kGold:
      return "G";
    case s::kBishop:
      return "B";
    case s::kRook:
      return "R";
    default:
      return "K";
  }
}

int16_t lerp(const int16_t a, const int16_t span, const int num, const int den) {
  return static_cast<int16_t>(a + span * num / den);
}

// The five corners of a piece in `r`, apex toward the top when `up`.
void pentagon(const fui::Rect& r, const bool up, fui::Point out[5]) {
  const int16_t w = r.width;
  const int16_t h = r.height;
  const int16_t apexY = up ? r.y : static_cast<int16_t>(r.y + h);
  const int16_t shoulderY = up ? lerp(r.y, h, 1, 4) : lerp(r.y, h, 3, 4);
  const int16_t baseY = up ? static_cast<int16_t>(r.y + h) : r.y;
  out[0] = fui::Point{lerp(r.x, w, 1, 2), apexY};
  out[1] = fui::Point{lerp(r.x, w, 5, 6), shoulderY};
  out[2] = fui::Point{lerp(r.x, w, 11, 12), baseY};
  out[3] = fui::Point{lerp(r.x, w, 1, 12), baseY};
  out[4] = fui::Point{lerp(r.x, w, 1, 6), shoulderY};
}

void fillPentagon(toybox::Screen& screen, const fui::Point p[5], const fui::Paint& paint) {
  screen.target().triangle(p[0], p[1], p[2], paint);
  screen.target().triangle(p[0], p[2], p[3], paint);
  screen.target().triangle(p[0], p[3], p[4], paint);
}

// One piece filling `cell`. `up` points it at the top of the screen.
void drawPiece(toybox::Screen& screen, const fui::Rect& cell, const uint8_t kind, const bool up) {
  const int16_t pad = static_cast<int16_t>(cell.width / 10 < 2 ? 2 : cell.width / 10);
  const fui::Rect r =
      fui::makeRect(static_cast<int16_t>(cell.x + pad), static_cast<int16_t>(cell.y + pad),
                    static_cast<int16_t>(cell.width - pad * 2), static_cast<int16_t>(cell.height - pad * 2));
  fui::Point outer[5];
  pentagon(r, up, outer);
  fillPentagon(screen, outer, kInk);
  const bool solid = s::isPromoted(kind);
  if (!solid) {
    const int16_t edge = static_cast<int16_t>(cell.width / 16 < 2 ? 2 : cell.width / 16);
    const fui::Rect inner =
        fui::makeRect(static_cast<int16_t>(r.x + edge + 1), static_cast<int16_t>(r.y + edge + (up ? 2 : 0)),
                      static_cast<int16_t>(r.width - edge * 2 - 2), static_cast<int16_t>(r.height - edge * 2 - 2));
    fui::Point in[5];
    pentagon(inner, up, in);
    fillPentagon(screen, in, kPaper);
  }
  // Too small for a letter (the menu's ornament): the shape alone.
  if (cell.width < kLetterCell) return;
  fui::TextStyle letter;
  letter.font = cell.width >= 40 ? toybox::kUiFont : toybox::kTileFont;
  letter.align = fui::TextAlign::Center;
  letter.color = solid ? fui::Color::White : fui::Color::Black;
  letter.bold = true;
  // The letter sits in the body of the pentagon, below the shoulders for a
  // piece pointing up and above them for one pointing down.
  const int16_t lineH = static_cast<int16_t>(cell.height / 2);
  const int16_t y = up ? static_cast<int16_t>(r.y + r.height - lineH - pad / 2) : static_cast<int16_t>(r.y + pad / 2);
  screen.target().text(fui::makeRect(r.x, y, r.width, lineH), letterOf(kind), letter);
}

bool showsCheck(const s::Game& game) { return !s::over(game) && s::inCheck(game, game.turn); }

// The model square drawn at screen position (row, col) from `viewer`'s seat.
int modelSquare(const int row, const int col, const uint8_t viewer) {
  const int square = row * s::kSide + col;
  return viewer == s::kBlack ? square : s::kSquares - 1 - square;
}

void drawBoard(toybox::Screen& screen, const fui::Rect& r, const s::Game& game, const uint8_t viewer,
               const Model* marks) {
  const int16_t cell = static_cast<int16_t>(r.width / s::kSide);
  screen.target().fill(r, kPaper);
  for (int i = 1; i < s::kSide; ++i) {
    const int16_t at = static_cast<int16_t>(i * cell);
    screen.target().fill(fui::makeRect(static_cast<int16_t>(r.x + at), r.y, toybox::kHairline, r.height), kInk);
    screen.target().fill(fui::makeRect(r.x, static_cast<int16_t>(r.y + at), r.width, toybox::kHairline), kInk);
  }
  for (int row = 0; row < s::kSide; ++row) {
    for (int col = 0; col < s::kSide; ++col) {
      const int square = modelSquare(row, col, viewer);
      const fui::Rect box =
          fui::makeRect(static_cast<int16_t>(r.x + col * cell), static_cast<int16_t>(r.y + row * cell), cell, cell);
      const uint8_t piece = game.board[square];
      if (piece != 0) drawPiece(screen, box, s::kindOf(piece), s::ownerOf(piece) == viewer);
      // The last move, marked by a notch in its square's corner.
      if (square == game.lastTo) {
        const int16_t notch = static_cast<int16_t>(cell / 4);
        screen.target().fill(fui::makeRect(static_cast<int16_t>(box.x + 2), static_cast<int16_t>(box.y + 2), notch, 3),
                             kInk);
        screen.target().fill(fui::makeRect(static_cast<int16_t>(box.x + 2), static_cast<int16_t>(box.y + 2), 3, notch),
                             kInk);
      }
      if (marks == nullptr) continue;
      if (square == marks->picked) {
        screen.target().stroke(fui::makeRect(static_cast<int16_t>(box.x + 1), static_cast<int16_t>(box.y + 1),
                                             static_cast<int16_t>(cell - 1), static_cast<int16_t>(cell - 1)),
                               kInk, 4);
      }
      if (marks->marks[square] == 1) {
        toybox::disc(screen, static_cast<int16_t>(box.x + cell / 2), static_cast<int16_t>(box.y + cell / 2),
                     static_cast<int16_t>(cell / 8 < 3 ? 3 : cell / 8), fui::Color::Black);
      } else if (marks->marks[square] == 2) {
        toybox::bracket(screen, box, static_cast<int16_t>(cell / 3), 4);
      }
    }
  }
  screen.target().stroke(
      fui::makeRect(static_cast<int16_t>(r.x - toybox::kFrame), static_cast<int16_t>(r.y - toybox::kFrame),
                    static_cast<int16_t>(r.width + toybox::kFrame * 2),
                    static_cast<int16_t>(r.height + toybox::kFrame * 2)),
      kInk, toybox::kFrame);
}

// A hand: the kinds held, packed from the left in value order, each a small
// piece and its count. `tappable` registers each one.
void drawHand(toybox::Screen& screen, const fui::Rect& band, const s::Game& game, const uint8_t side, const bool up,
              const bool tappable, const uint8_t picked) {
  const int16_t slot = static_cast<int16_t>(band.width / s::kHandKinds);
  const int16_t glyph = static_cast<int16_t>(band.height - 8);
  fui::TextStyle count;
  count.font = toybox::kTileFont;
  count.align = fui::TextAlign::Left;
  int at = 0;
  for (int i = 0; i < s::kHandKinds; ++i) {
    const uint8_t kind = kHandOrder[i];
    const int n = game.hand[side][kind];
    if (n == 0) continue;
    const fui::Rect box = fui::makeRect(static_cast<int16_t>(band.x + at * slot), band.y, slot, band.height);
    ++at;
    if (picked == kind) screen.target().stroke(box, kInk, 3, 6);
    drawPiece(screen, fui::makeRect(static_cast<int16_t>(box.x + 4), static_cast<int16_t>(box.y + 4), glyph, glyph),
              kind, up);
    if (n > 1) {
      char text[12];
      std::snprintf(text, sizeof(text), "%d", n);
      screen.target().text(
          fui::makeRect(static_cast<int16_t>(box.x + glyph + 6), static_cast<int16_t>(box.y + band.height / 2 - 11),
                        static_cast<int16_t>(slot - glyph - 6), 22),
          text, count);
    }
    if (tappable) screen.frame().hit(box, ActionHand, kind);
  }
}

void pill(toybox::Screen& screen, const fui::Rect& rect, const char* label, const fui::ActionId action,
          const int16_t value = 0) {
  fui::ButtonProps button;
  button.label = label;
  button.action = action;
  button.value = value;
  if (action == fui::NO_ACTION) button.borderEdges = fui::EdgesNone;
  screen.button(button, rect);
}

const char* statusLabel(const Model& model) {
  const s::State& state = *model.state;
  const s::Game& game = state.game;
  const bool check = showsCheck(game);
  if (state.twoPlayers) {
    if (game.turn == s::kBlack) return check ? "CHECK: BLACK TO MOVE" : "BLACK TO MOVE";
    return check ? "CHECK: WHITE TO MOVE" : "WHITE TO MOVE";
  }
  if (model.awaitingTap) {
    if (model.pickedHand != 0) return "TAP A SQUARE TO DROP IT";
    return check ? "CHECK: YOUR MOVE" : "YOUR MOVE";
  }
  return "THINKING";
}

void buildMenu(toybox::Screen& screen, const Model& model) {
  toybox::backChrome(screen, "SHOGI", ActionBack);
  const s::State& state = *model.state;
  const bool resume = s::inProgress(state);

  char progress[40];
  std::snprintf(progress, sizeof(progress), "%sMOVE %d", state.twoPlayers ? "2 PLAYERS, " : "", state.game.ply / 2 + 1);
  char nextSide[24];
  std::snprintf(nextSide, sizeof(nextSide), "YOU PLAY %s", colourLabel(state.nextHuman));

  fui::ListItem rows[static_cast<int>(MenuRow::Count)] = {};
  rows[0].label = resume ? "CONTINUE" : "PLAY";
  rows[0].subtitle = resume ? progress : "AGAINST THE DEVICE";
  rows[1].label = "NEW GAME";
  rows[1].subtitle = nextSide;
  rows[2].label = "2 PLAYERS";
  rows[2].subtitle = "PASS AND PLAY";
  rows[3].label = "YOUR COLOUR";
  rows[3].value = colourLabel(state.nextHuman);
  rows[4].label = "LEVEL";
  rows[4].value = levelLabel(state.level);
  rows[5].label = "HOW TO PLAY";
  for (int i = 0; i < static_cast<int>(MenuRow::Count); ++i) rows[i].actionValue = static_cast<int16_t>(i);

  fui::ListProps list;
  list.items = rows;
  list.count = static_cast<uint16_t>(MenuRow::Count);
  list.selectedIndex = 0;
  list.action = ActionMenuRow;
  const int count = static_cast<int>(MenuRow::Count);
  int16_t rowHeight = toybox::kRowHeight;
  int16_t rowGap = toybox::kGutter / 2;
  const fui::DeviceContext device = screen.device();
  if (device.width > device.height) {
    // Landscape has room for six full rows only without their subtitles.
    rowHeight = kLandscapeRow;
    rowGap = 4;
    list.rowHeight = rowHeight;
    list.rowGap = rowGap;
    for (auto& row : rows) row.subtitle = nullptr;
  }
  const int16_t listHeight = static_cast<int16_t>(count * rowHeight + (count - 1) * rowGap + toybox::kGutter);
  const fui::Rect content = screen.contentRect();
  const int16_t listTop = static_cast<int16_t>(content.bottom() - listHeight);
  screen.list(list, listHeight, fui::LayoutAnchor::Bottom);

  // The game in progress as the ornament, when there is room above the rows.
  int16_t side = static_cast<int16_t>(listTop - content.y - toybox::kGutter * 2 - toybox::kFrame * 2);
  if (side > 270) side = 270;
  side = static_cast<int16_t>(side / s::kSide * s::kSide);
  if (side < 135) return;
  drawBoard(screen,
            fui::makeRect(static_cast<int16_t>(content.x + (content.width - side) / 2),
                          static_cast<int16_t>(content.y + (listTop - content.y - side) / 2), side, side),
            state.game, state.twoPlayers ? s::kBlack : state.human, nullptr);
}

void buildHowTo(toybox::Screen& screen, const Model& model) {
  static const char* const kPages[kHowToPages] = {
      "CAPTURE THE OTHER KING. EACH SIDE HAS TWENTY PIECES; BLACK MOVES FIRST. A PIECE POINTS AT THE SIDE IT "
      "ATTACKS.\n\nTAP ONE OF YOURS, THEN A DOT TO MOVE IT. A PIECE YOU TAKE IS YOURS: IT GOES TO YOUR HAND, BELOW "
      "THE BOARD. TAP IT THERE, THEN AN EMPTY SQUARE, TO DROP IT BACK IN AS YOUR MOVE.\n\nA KING THAT CANNOT "
      "ESCAPE CAPTURE IS CHECKMATE, AND THAT SIDE LOSES.",
      "K KING: ONE STEP ANY WAY.\nR ROOK: ANY DISTANCE ACROSS OR DOWN.\nB BISHOP: ANY DISTANCE DIAGONALLY.\nG "
      "GOLD: ONE STEP, BUT NOT DIAGONALLY BACK.\nS SILVER: ONE STEP FORWARD OR DIAGONALLY, NOT SIDEWAYS OR "
      "STRAIGHT BACK.\nN KNIGHT: TWO FORWARD AND ONE ACROSS, JUMPING.\nL LANCE: ANY DISTANCE STRAIGHT "
      "FORWARD.\nP PAWN: ONE STEP FORWARD, AND IT TAKES THE SAME WAY.",
      "A PIECE THAT MOVES INTO, OUT OF OR WITHIN THE FAR THREE ROWS MAY PROMOTE, AND TURNS BLACK. A PROMOTED "
      "ROOK OR BISHOP ALSO STEPS ONE SQUARE ANY WAY; ANY OTHER PROMOTED PIECE MOVES LIKE A GOLD. GOLD AND KING "
      "NEVER PROMOTE.\n\nNO DROP WHERE A PIECE COULD NEVER MOVE AGAIN, NO SECOND PAWN OF YOURS ON A COLUMN, AND "
      "NO DROPPED PAWN THAT GIVES CHECKMATE.\n\nTHE SAME POSITION FOUR TIMES IS A DRAW.",
  };
  const int page = model.howToPage < 0 ? 0 : (model.howToPage >= kHowToPages ? kHowToPages - 1 : model.howToPage);
  char title[40];
  std::snprintf(title, sizeof(title), "HOW TO PLAY %d/%d", page + 1, kHowToPages);
  toybox::backChrome(screen, title, ActionBack);
  pill(screen, screen.takeBottom(toybox::kPillHeight, toybox::kGutter), page + 1 < kHowToPages ? "NEXT" : "GOT IT",
       ActionHowToNext);
  fui::TextStyle body;
  body.font = toybox::kBodyFont;
  body.align = fui::TextAlign::Left;
  body.maxLines = 18;
  screen.target().text(screen.body(), kPages[page], body);
}

void buildBoard(toybox::Screen& screen, const Model& model) {
  const s::State& state = *model.state;
  toybox::backChrome(screen, "SHOGI", ActionBack, state.twoPlayers ? "2 PLAYERS" : levelLabel(state.level));
  const Layout layout = layoutFor(screen.device());
  const fui::Rect& board = layout.board;
  const uint8_t viewer = model.viewer;

  if (model.askPromote) {
    const fui::Rect& bar = layout.bar;
    const int16_t half = static_cast<int16_t>((bar.width - toybox::kGutter) / 2);
    pill(screen, fui::makeRect(bar.x, bar.y, half, bar.height), "PROMOTE", ActionPromote, 1);
    pill(screen, fui::makeRect(static_cast<int16_t>(bar.x + half + toybox::kGutter), bar.y, half, bar.height), "KEEP",
         ActionPromote, 0);
  } else {
    pill(screen, layout.bar, statusLabel(model), fui::NO_ACTION);
  }

  drawHand(screen, layout.theirHand, state.game, s::other(viewer), false, false, 0);
  drawHand(screen, layout.yourHand, state.game, viewer, true, model.awaitingTap, model.pickedHand);
  drawBoard(screen, board, state.game, viewer, &model);
  if (model.saveFailed) {
    fui::TextStyle small;
    small.font = toybox::kTileFont;
    small.align = fui::TextAlign::Center;
    const fui::Rect& under = layout.yourHand;
    screen.target().text(fui::makeRect(under.x, static_cast<int16_t>(under.bottom() + 2), under.width, 22),
                         "COULD NOT SAVE TO THE CARD", small);
  }
  // Registered only while a tap can do something, so a tap on the device's
  // turn takes nothing and repaints nothing.
  if (model.awaitingTap) {
    screen.frame().hit(board, ActionBoard, 0);
    retro::grid(board, s::kSide, s::kSide);
  }
}

void buildResult(toybox::Screen& screen, const Model& model) {
  const s::State& state = *model.state;
  toybox::backChrome(screen, headline(state, model.byRepetition), ActionBack);
  pill(screen, screen.takeBottom(toybox::kPillHeight, toybox::kGutter), "DONE", ActionDone);
  pill(screen, screen.takeBottom(toybox::kPillHeight, toybox::kGutter), "PLAY AGAIN", ActionAgain);
  fui::TextStyle reason;
  reason.font = toybox::kUiFont;
  reason.align = fui::TextAlign::Center;
  const char* why = state.game.outcome == s::Outcome::Draw
                        ? (model.byRepetition ? "THE SAME POSITION FOUR TIMES" : "400 MOVES WITHOUT A WINNER")
                        : "CHECKMATE";
  screen.target().text(screen.takeTop(30), why, reason);
  const fui::Rect area = screen.body();
  int16_t side = static_cast<int16_t>(area.height - toybox::kGutter * 2 - toybox::kFrame * 2);
  if (side > area.width - toybox::kFrame * 2) side = static_cast<int16_t>(area.width - toybox::kFrame * 2);
  if (side > 405) side = 405;
  side = static_cast<int16_t>(side / s::kSide * s::kSide);
  if (side < 135) return;
  drawBoard(screen,
            fui::makeRect(static_cast<int16_t>(area.x + (area.width - side) / 2),
                          static_cast<int16_t>(area.y + (area.height - side) / 2), side, side),
            state.game, state.twoPlayers ? s::kBlack : state.human, nullptr);
}

}  // namespace

Layout layoutFor(const fui::DeviceContext& device) {
  Layout out;
  const int16_t top = static_cast<int16_t>(toybox::kBodyTop);
  const int16_t frame = toybox::kFrame;
  if (device.width > device.height) {
    // Landscape: the board on the left as tall as the body allows; their hand,
    // your hand and the status pill down a column on its right.
    int16_t side = static_cast<int16_t>(device.height - top - toybox::kMargin - frame * 2);
    side = static_cast<int16_t>(side / s::kSide * s::kSide);
    out.board =
        fui::makeRect(static_cast<int16_t>(toybox::kMargin + frame), static_cast<int16_t>(top + frame), side, side);
    const int16_t colX = static_cast<int16_t>(out.board.right() + frame + toybox::kGutter * 2);
    const int16_t colW = static_cast<int16_t>(device.width - toybox::kMargin - colX);
    out.theirHand = fui::makeRect(colX, top, colW, kHandHeight);
    out.bar = fui::makeRect(colX, static_cast<int16_t>(device.height - toybox::kMargin - toybox::kPillHeight), colW,
                            toybox::kPillHeight);
    out.yourHand =
        fui::makeRect(colX, static_cast<int16_t>(out.bar.y - toybox::kGutter - kHandHeight), colW, kHandHeight);
    return out;
  }
  // Portrait, top to bottom: their hand, the board, your hand; the status pill
  // at the foot, and the three centred in the room above it.
  out.bar = fui::makeRect(static_cast<int16_t>(toybox::kMargin),
                          static_cast<int16_t>(device.height - toybox::kMargin - toybox::kPillHeight),
                          static_cast<int16_t>(device.width - toybox::kMargin * 2), toybox::kPillHeight);
  const int16_t room = static_cast<int16_t>(out.bar.y - toybox::kGutter - top);
  const int16_t chrome = static_cast<int16_t>(2 * (kHandHeight + kHandGap) + frame * 2);
  int16_t side = static_cast<int16_t>(device.width - toybox::kMargin * 2 - frame * 2);
  if (side > room - chrome) side = static_cast<int16_t>(room - chrome);
  side = static_cast<int16_t>(side / s::kSide * s::kSide);
  const int16_t blockTop = static_cast<int16_t>(top + (room - chrome - side) / 2);
  out.board = fui::makeRect(static_cast<int16_t>((device.width - side) / 2),
                            static_cast<int16_t>(blockTop + kHandHeight + kHandGap + frame), side, side);
  const int16_t handX = static_cast<int16_t>(out.board.x - frame);
  const int16_t handW = static_cast<int16_t>(side + frame * 2);
  out.theirHand = fui::makeRect(handX, blockTop, handW, kHandHeight);
  out.yourHand = fui::makeRect(handX, static_cast<int16_t>(out.board.bottom() + frame + kHandGap), handW, kHandHeight);
  return out;
}

fui::Rect boardRect(const fui::DeviceContext& device) { return layoutFor(device).board; }

fui::Rect squareRect(const fui::DeviceContext& device, const int square, const uint8_t viewer) {
  const fui::Rect board = boardRect(device);
  const int16_t cell = static_cast<int16_t>(board.width / s::kSide);
  const int screenSquare = viewer == s::kBlack ? square : s::kSquares - 1 - square;
  return fui::makeRect(static_cast<int16_t>(board.x + (screenSquare % s::kSide) * cell),
                       static_cast<int16_t>(board.y + (screenSquare / s::kSide) * cell), cell, cell);
}

int squareAt(const fui::DeviceContext& device, const int x, const int y, const uint8_t viewer) {
  const fui::Rect board = boardRect(device);
  if (x < board.x || y < board.y || x >= board.right() || y >= board.bottom()) return s::kNoSquare;
  const int cell = board.width / s::kSide;
  if (cell <= 0) return s::kNoSquare;
  const int row = (y - board.y) / cell;
  const int col = (x - board.x) / cell;
  if (row >= s::kSide || col >= s::kSide) return s::kNoSquare;
  return modelSquare(row, col, viewer);
}

const char* levelLabel(const shogi::Level level) {
  switch (level) {
    case shogi::Level::Easy:
      return "EASY";
    case shogi::Level::Normal:
      return "NORMAL";
    default:
      return "HARD";
  }
}

const char* colourLabel(const uint8_t side) { return side == shogi::kWhite ? "WHITE" : "BLACK"; }

const char* headline(const shogi::State& state, const bool byRepetition) {
  (void)byRepetition;
  switch (state.game.outcome) {
    case shogi::Outcome::BlackWins:
    case shogi::Outcome::WhiteWins: {
      const uint8_t winner = state.game.outcome == shogi::Outcome::BlackWins ? shogi::kBlack : shogi::kWhite;
      if (state.twoPlayers) return winner == shogi::kBlack ? "BLACK WINS" : "WHITE WINS";
      return winner == state.human ? "YOU WIN" : "THE DEVICE WINS";
    }
    default:
      return "A DRAW";
  }
}

void build(toybox::Screen& screen, const Model& model) {
  if (model.state == nullptr) return;
  switch (model.view) {
    case View::Menu:
      buildMenu(screen, model);
      return;
    case View::HowTo:
      buildHowTo(screen, model);
      return;
    case View::Board:
      buildBoard(screen, model);
      return;
    case View::Result:
      buildResult(screen, model);
      return;
  }
}

}  // namespace shogiui
