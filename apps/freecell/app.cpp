// FreeCell for CrossDeck. The rules are CrossRetro's FreeCellCore, unchanged,
// deals numbered as in Windows FreeCell; this file lays the table out in
// portrait and reads taps and buttons. GPL-3.0-or-later.
#include "cards/cardface.h"
#include "deckpp.h"
#include "emblem.h"
#include "logic.h"

namespace fc = freecell;

namespace {

enum class Screen : uint8_t { Menu, Play, Won, HowTo };

const char* const kHowTo[] = {
    "BUILD EACH SUIT UP FROM ACE TO KING ON THE FOUR PLACES AT THE TOP RIGHT.",
    "IN THE COLUMNS, A CARD GOES ON ONE A RANK HIGHER OF THE OTHER COLOUR. ANY CARD MAY GO TO AN EMPTY "
    "FREE CELL (TOP LEFT) OR AN EMPTY COLUMN.",
    "TAP A CARD, THEN TAP WHERE IT GOES. TAP A RUN'S FIRST CARD TO MOVE THE RUN: THE FREE CELLS AND EMPTY "
    "COLUMNS DECIDE HOW LONG A RUN CAN MOVE. TAP A PICKED CARD AGAIN TO SEND IT TO THE BEST PLACE.",
    "CARDS NOTHING NEEDS ANY MORE GO UP BY THEMSELVES.",
    "WITH THE BUTTONS: LEFT AND RIGHT MOVE ALONG A ROW, UP AND DOWN BETWEEN THE ROWS. SELECT PICKS UP A "
    "COLUMN'S RUN AND PUTS DOWN AS MUCH OF IT AS FITS.",
};
constexpr int kHowToCount = 5;

fc::Board board;
uint8_t bytes[fc::kSaveBytes];
Screen screen = Screen::Menu;
int menuSelected = 0;
int howToPage = 0;
int picked = -1;  // place the picked cards come from, or -1
int pickedCount = 0;
const char* message = "";
uint32_t rng = 0;
int wins = 0;
int curRow = 1;  // 0 cells and foundations, 1 columns, 2 tools
int curCol = 0;

int cardW = 54;
int cardH = 76;
int placeX[fc::kPlaces];
int placeY[fc::kPlaces];
int cardY[fc::kCascades][fc::kMaxColumn];
ui::Rect tools[2];
ui::Rect menuRows[3];

int top() { return 12 + ui::lineHeight(DSN_FONT_TITLE) + 8; }
int bottom() { return ui::height() - ui::hintBand() - 8; }

void title(const char* text) {
  ui::text(ui::Rect{0, 12, ui::width(), ui::lineHeight(DSN_FONT_TITLE)}, text, DSN_FONT_TITLE);
}

void save() {
  if (board.deal == 0) return;
  fc::encode(board, bytes);
  store::save("game.bin", bytes, sizeof bytes);
}

void loadAll() {
  if (store::load("game.bin", bytes, sizeof bytes) != static_cast<int>(sizeof bytes) || !fc::decode(bytes, board)) {
    board = fc::Board{};
  }
  uint8_t w[2] = {0, 0};
  if (store::load("wins.bin", w, 2) == 2) wins = w[0] | (w[1] << 8);
}

bool hasGame() { return board.deal != 0 && !fc::won(board); }

void newDeal() {
  rng ^= rng << 13;
  rng ^= rng >> 17;
  rng ^= rng << 5;
  if (rng == 0) rng = 0x9E3779B9u;
  fc::deal(board, 1 + rng % fc::kMaxDeal);
  picked = -1;
  message = "";
  curRow = 1;
  curCol = 0;
  save();
  screen = Screen::Play;
}

void afterMove() {
  picked = -1;
  save();
  if (fc::won(board)) {
    ++wins;
    const uint8_t w[2] = {static_cast<uint8_t>(wins & 0xFF), static_cast<uint8_t>(wins >> 8)};
    store::save("wins.bin", w, 2);
    screen = Screen::Won;
    return;
  }
  message = fc::anyMove(board) ? "" : "NO MOVES LEFT. UNDO, OR TRY A NEW DEAL";
}

// ---- Layout and drawing ------------------------------------------------------

void layout() {
  const int w = ui::width();
  const int gap = 5;
  cardW = (w - 12 - gap * (fc::kCascades - 1)) / fc::kCascades;
  cardH = cardW * 7 / 5;
  const int left = (w - (cardW * fc::kCascades + gap * (fc::kCascades - 1))) / 2;
  const int rowY = top() + 22;
  for (int i = 0; i < fc::kCells; ++i) {
    placeX[fc::kFirstCell + i] = left + i * (cardW + gap);
    placeY[fc::kFirstCell + i] = rowY;
    placeX[fc::kFirstFoundation + i] = left + (4 + i) * (cardW + gap);
    placeY[fc::kFirstFoundation + i] = rowY;
  }
  const int tableY = rowY + cardH + 14;
  const int toolH = ui::lineHeight(DSN_FONT_BODY) + 20;
  const int tableBottom = bottom() - toolH - 10;
  for (int c = 0; c < fc::kCascades; ++c) {
    placeX[c] = left + c * (cardW + gap);
    placeY[c] = tableY;
    const int n = board.heights[c];
    int step = ui::lineHeight(DSN_FONT_SMALL) + 8;
    if (n > 1 && tableY + (n - 1) * step + cardH > tableBottom) step = (tableBottom - cardH - tableY) / (n - 1);
    if (step < 6) step = 6;
    for (int i = 0; i < n; ++i) cardY[c][i] = tableY + i * step;
  }
  const int toolW = (w - 2 * left) / 2;
  for (int i = 0; i < 2; ++i) tools[i] = ui::Rect{left + i * toolW + 4, tableBottom + 10, toolW - 8, toolH};
}

void drawPlace(const int p, const bool buttons) {
  const uint8_t topCard = fc::topOf(board, p);
  if (p >= fc::kFirstFoundation) {
    const int suit = p - fc::kFirstFoundation;
    if (board.foundations[suit] == 0) {
      cardface::empty(placeX[p], placeY[p], cardW, cardH, "A");
    } else {
      cardface::face(cards::makeCard(static_cast<cards::Suit>(suit), board.foundations[suit] - 1), placeX[p],
                     placeY[p], cardW, cardH, cardH);
    }
  } else if (topCard == cards::kNoCard) {
    cardface::empty(placeX[p], placeY[p], cardW, cardH, "");
  } else {
    cardface::face(topCard, placeX[p], placeY[p], cardW, cardH, cardH);
  }
  (void)buttons;
}

void drawPlay() {
  layout();
  const bool buttons = !ui::hasTouch();
  dsn_clear();
  ui::Str<48> head;
  head.add("FREECELL #").add(static_cast<int>(board.deal));
  title(head.c_str());
  const int labelH = ui::lineHeight(DSN_FONT_SMALL) + 4;
  if (message[0] != '\0') {
    ui::text(ui::Rect{0, top(), ui::width(), labelH}, message, DSN_FONT_SMALL, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
  } else {
    const int half = placeX[fc::kFirstFoundation] - placeX[fc::kFirstCell];
    ui::text(ui::Rect{placeX[fc::kFirstCell], top(), half, labelH}, "FREE CELLS", DSN_FONT_SMALL);
    ui::text(ui::Rect{placeX[fc::kFirstFoundation], top(), half, labelH}, "FOUNDATIONS", DSN_FONT_SMALL);
  }
  for (int p = fc::kFirstCell; p < fc::kPlaces; ++p) drawPlace(p, buttons);
  for (int c = 0; c < fc::kCascades; ++c) {
    const int n = board.heights[c];
    if (n == 0) {
      cardface::empty(placeX[c], placeY[c], cardW, cardH, "");
      continue;
    }
    for (int i = 0; i < n; ++i) {
      const bool last = i + 1 == n;
      cardface::face(board.columns[c][i], placeX[c], cardY[c][i], cardW, last ? cardH : cardY[c][i + 1] - cardY[c][i] + 6,
                     cardH);
    }
  }
  if (picked >= 0) {
    int y = placeY[picked];
    int h = cardH;
    if (picked < fc::kCascades) {
      const int n = board.heights[picked];
      y = cardY[picked][n - pickedCount];
      h = cardY[picked][n - 1] + cardH - y;
    }
    ui::frame(ui::Rect{placeX[picked] - 3, y - 3, cardW + 6, h + 6}, DSN_COLOR_BLACK, 4, 7);
  }
  static const char* const kTools[2] = {"UNDO", "NEW DEAL"};
  for (int i = 0; i < 2; ++i) {
    if (i == 0 && board.historyCount == 0) cardface::round(tools[i], DSN_COLOR_LIGHT_GRAY, 10);
    ui::frame(tools[i], DSN_COLOR_BLACK, 2, 10);
    ui::text(tools[i], kTools[i], DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
  }
  if (buttons) {
    ui::Rect c;
    if (curRow == 0) {
      const int p = fc::kFirstCell + curCol;
      c = ui::Rect{placeX[p], placeY[p], cardW, cardH};
    } else if (curRow == 1) {
      const int n = board.heights[curCol];
      c = ui::Rect{placeX[curCol], n == 0 ? placeY[curCol] : cardY[curCol][n - 1], cardW, cardH};
    } else {
      c = tools[curCol];
    }
    ui::frame(ui::Rect{c.x - 6, c.y - 6, c.w + 12, c.h + 12}, DSN_COLOR_DARK_GRAY, 2, 9);
  }
  ui::hints("Menu\nSelect\nPrev\nNext");
  dsn_refresh();
}

int menuCount() { return hasGame() ? 3 : 2; }

void drawMenu() {
  dsn_clear();
  title("FREECELL");
  const int w = ui::width();
  const int rowH = ui::lineHeight(DSN_FONT_BODY) + 28;
  const int rows = hasGame() ? 3 : 2;
  static const char* const kResume[3] = {"CONTINUE", "NEW DEAL", "HOW TO PLAY"};
  static const char* const kFresh[2] = {"NEW DEAL", "HOW TO PLAY"};
  int y = emblem_above(top(), bottom() - 48, rows * (rowH + 14) + ui::lineHeight(DSN_FONT_SMALL) + 8);
  for (int i = 0; i < rows; ++i) {
    const ui::Rect r{24, y, w - 48, rowH};
    menuRows[i] = r;
    if (i == menuSelected) cardface::round(r, DSN_COLOR_LIGHT_GRAY, 12);
    ui::frame(r, DSN_COLOR_BLACK, i == menuSelected ? 3 : 2, 12);
    ui::text(r, rows == 3 ? kResume[i] : kFresh[i], DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
    y += rowH + 14;
  }
  ui::Str<96> line;
  if (hasGame()) line.add("DEAL #").add(static_cast<int>(board.deal)).add(", ").add(board.moves).add(" MOVES");
  ui::text(ui::Rect{24, y, w - 48, ui::lineHeight(DSN_FONT_SMALL) + 8}, line.c_str(), DSN_FONT_SMALL);
  ui::Str<48> s;
  s.add("GAMES WON: ").add(wins);
  ui::text(ui::Rect{24, bottom() - 40, w - 48, 32}, s.c_str(), DSN_FONT_SMALL);
  ui::hints("Exit\nSelect\nUp\nDown");
  dsn_refresh();
}

void drawWon() {
  dsn_clear();
  title("FREECELL");
  const int mid = (top() + bottom()) / 2;
  const int titleH = ui::lineHeight(DSN_FONT_TITLE);
  ui::text(ui::Rect{24, mid - titleH * 2, ui::width() - 48, titleH}, "YOU WON!", DSN_FONT_TITLE);
  ui::Str<96> line;
  line.add("DEAL #").add(static_cast<int>(board.deal)).add(" IN ").add(board.moves).add(" MOVES");
  ui::text(ui::Rect{24, mid - titleH / 2, ui::width() - 48, ui::lineHeight(DSN_FONT_BODY) + 4}, line.c_str(),
           DSN_FONT_BODY);
  ui::hints("Menu\nDeal\n\n");
  dsn_refresh();
}

void drawHowTo() {
  dsn_clear();
  title("HOW TO PLAY");
  ui::text(ui::Rect{24, top() + 20, ui::width() - 48, bottom() - top() - 80}, kHowTo[howToPage], DSN_FONT_BODY,
           DSN_ALIGN_CENTER, 12, 0);
  ui::Str<16> page;
  page.add(howToPage + 1).add(" / ").add(kHowToCount);
  ui::text(ui::Rect{0, bottom() - 50, ui::width(), 40}, page.c_str(), DSN_FONT_SMALL);
  ui::hints("Menu\nNext\nBack\nNext");
  dsn_refresh();
}

// ---- Moves ---------------------------------------------------------------------

// A tap or Select on `place`; `index` is the card of a column it lands on, or
// -1 for the top card.
void placeAction(const int place, int index) {
  message = "";
  if (picked >= 0) {
    // The picked cards themselves: send them to the best place there is.
    const bool onPicked = place == picked && (place >= fc::kFirstCell || index < 0 ||
                                              index >= board.heights[place] - pickedCount);
    if (onPicked) {
      const int to = fc::bestTarget(board, picked, pickedCount);
      if (to >= 0 && fc::move(board, picked, to, pickedCount)) {
        afterMove();
      } else {
        message = "NOWHERE FOR THAT TO GO";
        picked = -1;
      }
      return;
    }
    // Anywhere else: put down as much of the run as may go there.
    for (int count = pickedCount; count >= 1; --count) {
      if (fc::move(board, picked, place, count)) {
        afterMove();
        return;
      }
    }
    if (place >= fc::kFirstFoundation || fc::topOf(board, place) == cards::kNoCard) {
      message = "THAT CANNOT GO THERE";
      picked = -1;
      return;
    }
    // Not a move: pick up what was tapped instead.
  }
  if (place >= fc::kFirstFoundation || fc::topOf(board, place) == cards::kNoCard) {
    picked = -1;
    return;
  }
  int count = 1;
  if (place < fc::kCascades) {
    const int run = fc::runLength(board, place);
    if (index < 0) index = board.heights[place] - run;
    count = board.heights[place] - index;
    if (count > run) {
      message = "ONLY A RUN CAN MOVE TOGETHER";
      picked = -1;
      return;
    }
  }
  picked = place;
  pickedCount = count;
}

void toolAction(const int t) {
  picked = -1;
  message = "";
  if (t == 0) {
    fc::undo(board);
    save();
  } else {
    newDeal();
  }
}

bool playTap(const int x, const int y) {
  for (int i = 0; i < 2; ++i) {
    if (tools[i].contains(x, y)) {
      toolAction(i);
      return true;
    }
  }
  for (int p = fc::kFirstCell; p < fc::kPlaces; ++p) {
    if (ui::Rect{placeX[p], placeY[p], cardW, cardH}.contains(x, y)) {
      placeAction(p, -1);
      return true;
    }
  }
  for (int c = 0; c < fc::kCascades; ++c) {
    const int n = board.heights[c];
    const int bottomY = (n == 0 ? placeY[c] : cardY[c][n - 1]) + cardH;
    if (x < placeX[c] || x >= placeX[c] + cardW || y < placeY[c] || y >= bottomY) continue;
    int index = n - 1;
    for (int i = n - 1; i >= 0; --i) {
      if (y >= cardY[c][i]) {
        index = i;
        break;
      }
    }
    // A tap on the picked run itself counts as a tap on the picked cards.
    placeAction(c, n == 0 ? -1 : index);
    return true;
  }
  if (picked >= 0) {
    picked = -1;
    return true;
  }
  return false;
}

void playKey(const uint32_t ev) {
  const uint32_t type = DSN_EV_TYPE(ev);
  if (type == DSN_EV_CONFIRM) {
    if (curRow == 2) {
      toolAction(curCol);
    } else if (curRow == 0) {
      placeAction(fc::kFirstCell + curCol, -1);
    } else {
      // Picking up takes the column's whole run; putting down is the top card.
      const int n = board.heights[curCol];
      placeAction(curCol, picked >= 0 && picked == curCol ? n - 1 : -1);
    }
    return;
  }
  const int step = type == DSN_EV_NEXT ? 1 : -1;
  const int widths[3] = {fc::kCells * 2, fc::kCascades, 2};
  if ((ev & DSN_EV_HORIZONTAL) != 0) {
    curCol = (curCol + step + widths[curRow]) % widths[curRow];
  } else {
    const int from = curRow;
    curRow = (curRow + step + 3) % 3;
    curCol = curCol * widths[curRow] / widths[from];
    if (curCol >= widths[curRow]) curCol = widths[curRow] - 1;
  }
}

void menuChoose(const int row) {
  menuSelected = row;
  const bool resume = hasGame();
  const int action = resume ? row : (row == 0 ? 1 : 2);  // 0 continue, 1 new deal, 2 how to play
  if (action == 0) {
    picked = -1;
    message = "";
    screen = Screen::Play;
  } else if (action == 1) {
    newDeal();
  } else {
    howToPage = 0;
    screen = Screen::HowTo;
  }
}

}  // namespace

int main() {
  dsn_random_bytes(&rng, sizeof rng);
  loadAll();
  bool redraw = true;
  for (;;) {
    if (redraw) {
      switch (screen) {
        case Screen::Menu: drawMenu(); break;
        case Screen::Play: drawPlay(); break;
        case Screen::Won: drawWon(); break;
        case Screen::HowTo: drawHowTo(); break;
      }
    }
    redraw = true;
    const uint32_t ev = dsn_wait_event();
    const uint32_t type = DSN_EV_TYPE(ev);
    const int x = static_cast<int>(DSN_EV_X(ev));
    const int y = static_cast<int>(DSN_EV_Y(ev));
    switch (screen) {
      case Screen::Menu: {
        const int rows = menuCount();
        if (menuSelected >= rows) menuSelected = 0;
        if (type == DSN_EV_BACK) return 0;
        if (type == DSN_EV_PREV) menuSelected = (menuSelected + rows - 1) % rows;
        if (type == DSN_EV_NEXT) menuSelected = (menuSelected + 1) % rows;
        if (type == DSN_EV_CONFIRM) menuChoose(menuSelected);
        if (type == DSN_EV_TAP) {
          redraw = false;
          for (int i = 0; i < rows; ++i) {
            if (menuRows[i].contains(x, y)) {
              menuChoose(i);
              redraw = true;
            }
          }
        }
        break;
      }
      case Screen::HowTo:
        if (type == DSN_EV_BACK) {
          screen = Screen::Menu;
        } else if (type == DSN_EV_PREV) {
          if (howToPage > 0) --howToPage;
        } else if (++howToPage >= kHowToCount) {
          screen = Screen::Menu;
        }
        break;
      case Screen::Won:
        if (type == DSN_EV_BACK) {
          screen = Screen::Menu;
        } else if (type == DSN_EV_CONFIRM || type == DSN_EV_TAP) {
          newDeal();
        } else {
          redraw = false;
        }
        break;
      case Screen::Play:
        if (type == DSN_EV_BACK) {
          save();
          picked = -1;
          screen = Screen::Menu;
        } else if (type == DSN_EV_TAP) {
          redraw = playTap(x, y);
        } else if (type == DSN_EV_CONFIRM || type == DSN_EV_PREV || type == DSN_EV_NEXT) {
          playKey(ev);
        } else {
          redraw = false;
        }
        break;
    }
  }
}
