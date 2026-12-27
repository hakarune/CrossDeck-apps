// Klondike solitaire for CrossDeck. The rules are CrossRetro's SolitaireCore,
// unchanged; this file lays the table out in portrait, draws the cards with the
// shared suit art, and reads taps and buttons. GPL-3.0-or-later.
#include "cards/CardSuits.h"
#include "deckpp.h"
#include "emblem.h"
#include "logic.h"

namespace sol = solitaire;

namespace {

enum class Screen : uint8_t { Menu, Play, Won, HowTo };

constexpr int kResults = 64;  // last games kept for the stats: 0 none, 1 lost, 2 won

const char* const kHowTo[] = {
    "BUILD EACH SUIT UP FROM ACE TO KING ON THE FOUR PILES AT THE TOP RIGHT.",
    "ON THE TABLE, PUT A CARD ON ONE A RANK HIGHER OF THE OTHER COLOUR. "
    "ONLY A KING GOES IN AN EMPTY COLUMN.",
    "TAP A CARD TO PICK IT UP WITH THE CARDS ON IT, THEN TAP WHERE IT GOES. "
    "A CARD THAT CAN GO UP TO ITS SUIT GOES THERE WHEN YOU TAP IT.",
    "TAP THE STOCK AT THE TOP LEFT TO TURN CARDS OVER. WHEN EVERY CARD IS FACE UP, FINISH PLAYS THE REST.",
    "WITH THE BUTTONS: LEFT AND RIGHT MOVE ALONG A ROW, UP AND DOWN BETWEEN THE ROWS, SELECT PICKS UP AND PUTS DOWN.",
};
constexpr int kHowToCount = 5;

struct Results {
  uint8_t last[kResults];
  uint8_t count;
};

sol::Game game;
sol::Game::Save saved;
Results results;
bool hasGame = false;
bool drawThree = false;
Screen screen = Screen::Menu;
int menuSelected = 0;
int howToPage = 0;
int selectedPile = -1;
int selectedCard = 0;
uint32_t rng = 0;

// Button cursor: row 0 the top piles (stock, waste, four foundations), row 1
// the seven columns, row 2 the tools. Column within the row.
int curRow = 1;
int curCol = 0;

// Geometry, worked out on every draw and kept for taps.
int cardW = 60;
int cardH = 84;
int pileX[sol::kPileCount];
int pileY[sol::kPileCount];
int cardY[sol::kTableauPiles][sol::kPileCapacity];
int tableBottom = 0;
ui::Rect tools[3];
ui::Rect menuRows[3];
int wasteFan = 0;  // pixels between fanned waste cards

int top() { return 12 + ui::lineHeight(DSN_FONT_TITLE) + 8; }
int bottom() { return ui::height() - ui::hintBand() - 8; }

void title(const char* text) {
  ui::text(ui::Rect{0, 12, ui::width(), ui::lineHeight(DSN_FONT_TITLE)}, text, DSN_FONT_TITLE);
}

void roundFill(const ui::Rect& r, const uint8_t color, const uint8_t radius) {
  dsn_fill_round(static_cast<int16_t>(r.x), static_cast<int16_t>(r.y), static_cast<int16_t>(r.w),
                 static_cast<int16_t>(r.h), color, radius, 15);
}

// ---- Saves ---------------------------------------------------------------------

void saveGame() {
  if (!hasGame) return;
  game.save(saved);
  store::save("game.bin", &saved, sizeof saved);
}

void loadAll() {
  if (store::load("game.bin", &saved, sizeof saved) == static_cast<int>(sizeof saved)) {
    hasGame = game.restore(saved) && !game.won();
    if (hasGame) drawThree = game.drawThree();
  }
  if (store::load("results.bin", &results, sizeof results) != static_cast<int>(sizeof results) ||
      results.count > kResults) {
    results = Results{};
  }
}

void record(const bool won) {
  if (results.count == kResults) {
    for (int i = 1; i < kResults; ++i) results.last[i - 1] = results.last[i];
    --results.count;
  }
  results.last[results.count++] = won ? 2 : 1;
  store::save("results.bin", &results, sizeof results);
}

void newDeal() {
  // Leaving a game you had started counts as a loss, so a streak cannot be
  // kept by dealing again whenever a deal goes badly.
  if (hasGame && !game.won() && game.moveCount() > 0) record(false);
  rng ^= rng << 13;
  rng ^= rng >> 17;
  rng ^= rng << 5;
  if (rng == 0) rng = 0x9E3779B9u;
  game.deal(rng, drawThree);
  hasGame = true;
  selectedPile = -1;
  curRow = 1;
  curCol = 0;
  saveGame();
  screen = Screen::Play;
}

void settleWin() {
  if (game.won()) {
    record(true);
    hasGame = false;
    store::remove("game.bin");
    screen = Screen::Won;
  }
}

// ---- Cards ---------------------------------------------------------------------

const freeink::Icon& suitIcon(const uint8_t card, const bool big) {
  // Black suits solid, red suits outlined: on a one-bit panel that is the colour.
  switch (sol::suitOf(card)) {
    case sol::Suit::Clubs: return big ? icon_clubSolid_46 : icon_clubSolid_18;
    case sol::Suit::Spades: return big ? icon_spadeSolid_46 : icon_spadeSolid_18;
    case sol::Suit::Hearts: return big ? icon_heartOutline_46 : icon_heartOutline_18;
    default: return big ? icon_diamondOutline_46 : icon_diamondOutline_18;
  }
}

void icon(const freeink::Icon& i, const int x, const int y) {
  dsn_bitmap(static_cast<int16_t>(x), static_cast<int16_t>(y), static_cast<int16_t>(i.w), static_cast<int16_t>(i.h),
             i.bits, static_cast<uint32_t>((i.w + 7) / 8 * i.h), i.w, i.h, 0, 0, DSN_COLOR_BLACK, 0);
}

void drawCard(const uint8_t card, const int x, const int y, const int h) {
  const ui::Rect r{x, y, cardW, h};
  if (!sol::isFaceUp(card)) {
    roundFill(r, DSN_COLOR_DARK_GRAY, 5);
    ui::frame(r, DSN_COLOR_BLACK, 1, 5);
    return;
  }
  roundFill(r, DSN_COLOR_WHITE, 5);
  ui::frame(r, DSN_COLOR_BLACK, 1, 5);
  const int lh = ui::lineHeight(DSN_FONT_SMALL);
  ui::text(ui::Rect{x + 3, y + 2, cardW / 2, lh}, cards::rankLabel(sol::rankOf(card)), DSN_FONT_SMALL, DSN_ALIGN_LEFT,
           1, DSN_TEXT_BOLD);
  icon(suitIcon(card, false), x + cardW - 21, y + 3);
  // The big pip, when the whole card shows.
  if (h >= cardH && cardH >= 70) icon(suitIcon(card, true), x + (cardW - 46) / 2, y + cardH / 2 - 14);
}

void emptySlot(const int x, const int y, const char* label) {
  const ui::Rect r{x, y, cardW, cardH};
  ui::frame(r, DSN_COLOR_DARK_GRAY, 1, 5);
  if (label[0] != '\0') ui::text(r, label, DSN_FONT_SMALL, DSN_ALIGN_CENTER, 2, 0);
}

void layout() {
  const int w = ui::width();
  const int gap = 6;
  cardW = (w - 16 - gap * (sol::kTableauPiles - 1)) / sol::kTableauPiles;
  cardH = cardW * 7 / 5;
  const int left = (w - (cardW * sol::kTableauPiles + gap * (sol::kTableauPiles - 1))) / 2;
  const int rowY = top() + 4;
  pileX[sol::kStockPile] = left;
  pileX[sol::kWastePile] = left + (cardW + gap);
  for (int f = 0; f < sol::kFoundationPiles; ++f) pileX[sol::kFirstFoundation + f] = left + (3 + f) * (cardW + gap);
  for (int p = 0; p < sol::kFirstTableau; ++p) pileY[p] = rowY;
  wasteFan = drawThree ? (cardW + gap) / 3 : 0;
  const int tableY = rowY + cardH + 14;
  const int toolH = ui::lineHeight(DSN_FONT_BODY) + 20;
  tableBottom = bottom() - toolH - 10;
  for (int t = 0; t < sol::kTableauPiles; ++t) {
    const int p = sol::kFirstTableau + t;
    pileX[p] = left + t * (cardW + gap);
    pileY[p] = tableY;
    // Face-down cards show a thin edge, face-up ones their corner. Squeeze both
    // if a long column would run into the tools.
    const sol::Pile& pile = game.pile(p);
    int down = 10;
    int up = ui::lineHeight(DSN_FONT_SMALL) + 8;
    for (int squeeze = 0; squeeze < 12; ++squeeze) {
      int y = tableY;
      for (int i = 0; i + 1 < pile.count; ++i) y += sol::isFaceUp(pile.at(i)) ? up : down;
      if (y + cardH <= tableBottom) break;
      if (up > 14) {
        up -= 2;
      } else if (down > 4) {
        down -= 1;
      }
    }
    int y = tableY;
    for (int i = 0; i < pile.count; ++i) {
      cardY[t][i] = y;
      y += sol::isFaceUp(pile.at(i)) ? up : down;
    }
  }
  const int toolW = (w - 2 * left) / 3;
  for (int i = 0; i < 3; ++i) tools[i] = ui::Rect{left + i * toolW + 4, tableBottom + 10, toolW - 8, toolH};
}

void drawTable() {
  const bool buttons = !ui::hasTouch();
  // Stock and waste.
  const sol::Pile& stock = game.pile(sol::kStockPile);
  if (stock.empty()) {
    emptySlot(pileX[sol::kStockPile], pileY[sol::kStockPile], game.pile(sol::kWastePile).empty() ? "" : "AGAIN");
  } else {
    drawCard(sol::faceDown(stock.top()), pileX[sol::kStockPile], pileY[sol::kStockPile], cardH);
  }
  const sol::Pile& waste = game.pile(sol::kWastePile);
  if (waste.empty()) {
    emptySlot(pileX[sol::kWastePile], pileY[sol::kWastePile], "");
  } else {
    const int shown = drawThree ? (waste.count < 3 ? waste.count : 3) : 1;
    for (int i = 0; i < shown; ++i) {
      const int x = pileX[sol::kWastePile] + i * wasteFan;
      drawCard(waste.at(waste.count - shown + i), x, pileY[sol::kWastePile], cardH);
    }
  }
  for (int f = 0; f < sol::kFoundationPiles; ++f) {
    const int p = sol::kFirstFoundation + f;
    if (game.pile(p).empty()) {
      emptySlot(pileX[p], pileY[p], "A");
    } else {
      drawCard(game.pile(p).top(), pileX[p], pileY[p], cardH);
    }
  }
  for (int t = 0; t < sol::kTableauPiles; ++t) {
    const int p = sol::kFirstTableau + t;
    const sol::Pile& pile = game.pile(p);
    if (pile.empty()) {
      emptySlot(pileX[p], pileY[p], "K");
      continue;
    }
    for (int i = 0; i < pile.count; ++i) {
      const bool last = i + 1 == pile.count;
      drawCard(pile.at(i), pileX[p], cardY[t][i], last ? cardH : cardY[t][i + 1] - cardY[t][i] + 6);
    }
  }
  // The run in hand: a heavy outline round it.
  if (selectedPile >= 0) {
    int x = pileX[selectedPile];
    int y = pileY[selectedPile];
    int h = cardH;
    if (selectedPile >= sol::kFirstTableau) {
      const int t = selectedPile - sol::kFirstTableau;
      const int last = game.pile(selectedPile).count - 1;
      y = cardY[t][selectedCard];
      h = cardY[t][last] + cardH - y;
    } else if (selectedPile == sol::kWastePile) {
      const int shown = drawThree ? (waste.count < 3 ? waste.count : 3) : 1;
      x += (shown - 1) * wasteFan;
    }
    ui::frame(ui::Rect{x - 3, y - 3, cardW + 6, h + 6}, DSN_COLOR_BLACK, 4, 7);
  }
  static const char* const kTools[3] = {"UNDO", "NEW", "FINISH"};
  for (int i = 0; i < 3; ++i) {
    const bool idle = (i == 0 && !game.canUndo()) || (i == 2 && !game.canAutoFinish());
    if (idle) roundFill(tools[i], DSN_COLOR_LIGHT_GRAY, 10);
    ui::frame(tools[i], DSN_COLOR_BLACK, 2, 10);
    ui::text(tools[i], kTools[i], DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
  }
  if (buttons) {
    ui::Rect c;
    if (curRow == 0) {
      const int p = curCol == 0 ? sol::kStockPile : curCol == 1 ? sol::kWastePile : sol::kFirstFoundation + curCol - 2;
      c = ui::Rect{pileX[p], pileY[p], cardW, cardH};
    } else if (curRow == 1) {
      const int p = sol::kFirstTableau + curCol;
      const int n = game.pile(p).count;
      c = ui::Rect{pileX[p], n == 0 ? pileY[p] : cardY[curCol][n - 1], cardW, cardH};
    } else {
      c = tools[curCol];
    }
    ui::frame(ui::Rect{c.x - 6, c.y - 6, c.w + 12, c.h + 12}, DSN_COLOR_DARK_GRAY, 2, 9);
  }
}

void drawPlay() {
  layout();
  dsn_clear();
  title(drawThree ? "SOLITAIRE: DRAW 3" : "SOLITAIRE");
  drawTable();
  ui::hints("Menu\nSelect\nPrev\nNext");
  dsn_refresh();
}

// ---- Menu ----------------------------------------------------------------------

void stats(int& played, int& wins, int& streak) {
  played = 0;
  wins = 0;
  streak = 0;
  for (int i = 0; i < results.count; ++i) {
    if (results.last[i] != 0) ++played;
    if (results.last[i] == 2) ++wins;
  }
  for (int i = results.count - 1; i >= 0 && results.last[i] == 2; --i) ++streak;
}

void drawMenu() {
  dsn_clear();
  title("SOLITAIRE");
  const int w = ui::width();
  const int rowH = ui::lineHeight(DSN_FONT_BODY) + 28;
  int y = emblem_above(top(), bottom() - 48, 3 * (rowH + 14) + 2 * ui::lineHeight(DSN_FONT_SMALL) + 8);
  for (int i = 0; i < 3; ++i) {
    const ui::Rect r{24, y, w - 48, rowH};
    menuRows[i] = r;
    if (i == menuSelected) roundFill(r, DSN_COLOR_LIGHT_GRAY, 12);
    ui::frame(r, DSN_COLOR_BLACK, i == menuSelected ? 3 : 2, 12);
    const char* label = i == 0 ? (hasGame ? "CONTINUE" : "NEW GAME") : i == 1 ? (drawThree ? "DRAW: 3" : "DRAW: 1")
                                                                              : "HOW TO PLAY";
    ui::text(r, label, DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
    y += rowH + 14;
  }
  ui::Str<96> line;
  if (hasGame && game.drawThree() != drawThree) {
    line.add("CONTINUE KEEPS YOUR DRAW ").add(game.drawThree() ? 3 : 1).add(" GAME; NEW IN PLAY DEALS DRAW ").add(drawThree ? 3 : 1);
  } else if (hasGame) {
    line.add(game.moveCount()).add(" MOVES SO FAR");
  }
  ui::text(ui::Rect{24, y, w - 48, ui::lineHeight(DSN_FONT_SMALL) * 2 + 8}, line.c_str(), DSN_FONT_SMALL,
           DSN_ALIGN_CENTER, 2, 0);
  int played = 0;
  int wins = 0;
  int streak = 0;
  stats(played, wins, streak);
  ui::Str<96> s;
  s.add("LAST ").add(played).add(" GAMES: ").add(wins).add(" WON");
  if (streak > 1) s.add(", ").add(streak).add(" IN A ROW");
  ui::text(ui::Rect{24, bottom() - 40, w - 48, 32}, s.c_str(), DSN_FONT_SMALL);
  ui::hints("Exit\nSelect\nUp\nDown");
  dsn_refresh();
}

void drawWon() {
  dsn_clear();
  title("SOLITAIRE");
  const int mid = (top() + bottom()) / 2;
  const int titleH = ui::lineHeight(DSN_FONT_TITLE);
  ui::text(ui::Rect{24, mid - titleH * 2, ui::width() - 48, titleH}, "YOU WON!", DSN_FONT_TITLE);
  ui::Str<96> line;
  line.add("IN ").add(game.moveCount()).add(" MOVES");
  ui::text(ui::Rect{24, mid - titleH / 2, ui::width() - 48, ui::lineHeight(DSN_FONT_BODY) + 4}, line.c_str(),
           DSN_FONT_BODY);
  int played = 0;
  int wins = 0;
  int streak = 0;
  stats(played, wins, streak);
  ui::Str<96> s;
  s.add(wins).add(" OF THE LAST ").add(played).add(" WON");
  if (streak > 1) s.add(", ").add(streak).add(" IN A ROW");
  ui::text(ui::Rect{24, mid + titleH, ui::width() - 48, ui::lineHeight(DSN_FONT_BODY) + 4}, s.c_str(), DSN_FONT_BODY);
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

// Picks up from `pile` at `card`, or plays a lone card straight to its suit.
void pickUp(const int pile, const int card) {
  if (card < 0) return;
  const int run = game.runLength(pile, card);
  if (run == 1) {
    const int foundation = game.foundationFor(pile);
    if (foundation >= 0) {
      game.move(pile, foundation, 1);
      saveGame();
      settleWin();
      return;
    }
  }
  if (run == 0) return;
  selectedPile = pile;
  selectedCard = card;
}

// Puts the run in hand on `pile`. Taken from the selected card up, or, when
// that does not fit (the buttons pick up the longest run), the part that does.
void putDown(const int pile, const int card) {
  if (pile == selectedPile) {
    selectedPile = -1;
    return;
  }
  const int held = game.pile(selectedPile).count - selectedCard;
  for (int count = held; count >= 1; --count) {
    if (game.move(selectedPile, pile, count)) {
      selectedPile = -1;
      saveGame();
      settleWin();
      return;
    }
  }
  // Not a legal place: aim at what was tapped instead, unless it is an empty
  // pile, where keeping hold says the card does not go there.
  if (card >= 0 && game.runLength(pile, card) > 0) {
    selectedPile = pile;
    selectedCard = card;
  } else if (!game.pile(pile).empty()) {
    selectedPile = -1;
  }
}

void pileAction(const int pile, const int card) {
  if (pile == sol::kStockPile) {
    selectedPile = -1;
    game.drawFromStock();
    saveGame();
    return;
  }
  if (selectedPile < 0) {
    pickUp(pile, card);
  } else {
    putDown(pile, card);
  }
}

void toolAction(const int t) {
  selectedPile = -1;
  if (t == 0) {
    game.undo();
    saveGame();
  } else if (t == 1) {
    newDeal();
  } else if (game.canAutoFinish()) {
    game.autoPlay();
    saveGame();
    settleWin();
  }
}

// The card of `pile` a tap at y lands on: the strip you touched, or the top card.
int cardAt(const int pile, const int y) {
  const int n = game.pile(pile).count;
  if (n == 0) return -1;
  if (pile < sol::kFirstTableau) return n - 1;
  const int t = pile - sol::kFirstTableau;
  for (int i = n - 1; i >= 0; --i) {
    if (y >= cardY[t][i]) return sol::isFaceUp(game.pile(pile).at(i)) ? i : -1;
  }
  return -1;
}

bool playTap(const int x, const int y) {
  for (int i = 0; i < 3; ++i) {
    if (tools[i].contains(x, y)) {
      toolAction(i);
      return true;
    }
  }
  for (int p = 0; p < sol::kPileCount; ++p) {
    int w = cardW;
    if (p == sol::kWastePile) w += 2 * wasteFan;
    int h = cardH;
    if (p >= sol::kFirstTableau) {
      const int n = game.pile(p).count;
      h = (n == 0 ? pileY[p] : cardY[p - sol::kFirstTableau][n - 1]) + cardH - pileY[p];
    }
    if (ui::Rect{pileX[p], pileY[p], w, h}.contains(x, y)) {
      pileAction(p, cardAt(p, y));
      return true;
    }
  }
  if (selectedPile >= 0) {
    selectedPile = -1;
    return true;
  }
  return false;
}

// The deepest face-up card of a column that still moves with everything on it.
int longestRun(const int pile) {
  const int n = game.pile(pile).count;
  for (int i = 0; i < n; ++i) {
    if (game.runLength(pile, i) == n - i) return i;
  }
  return n - 1;
}

void playKey(const uint32_t ev) {
  const uint32_t type = DSN_EV_TYPE(ev);
  if (type == DSN_EV_CONFIRM) {
    if (curRow == 2) {
      toolAction(curCol);
      return;
    }
    int pile = 0;
    if (curRow == 0) {
      pile = curCol == 0 ? sol::kStockPile : curCol == 1 ? sol::kWastePile : sol::kFirstFoundation + curCol - 2;
    } else {
      pile = sol::kFirstTableau + curCol;
    }
    const int n = game.pile(pile).count;
    const int card = n == 0 ? -1 : (pile >= sol::kFirstTableau && selectedPile < 0 ? longestRun(pile) : n - 1);
    pileAction(pile, card);
    return;
  }
  const int step = type == DSN_EV_NEXT ? 1 : -1;
  const int widths[3] = {2 + sol::kFoundationPiles, sol::kTableauPiles, 3};
  if ((ev & DSN_EV_HORIZONTAL) != 0) {
    curCol = (curCol + step + widths[curRow]) % widths[curRow];
  } else {
    const int from = curRow;
    curRow = (curRow + step + 3) % 3;
    // Keep roughly the same place across the screen.
    curCol = curCol * widths[curRow] / widths[from];
    if (curCol >= widths[curRow]) curCol = widths[curRow] - 1;
  }
}

void menuChoose(const int row) {
  menuSelected = row;
  if (row == 0) {
    if (hasGame) {
      selectedPile = -1;
      screen = Screen::Play;
    } else {
      newDeal();
    }
  } else if (row == 1) {
    drawThree = !drawThree;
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
      case Screen::Menu:
        if (type == DSN_EV_BACK) return 0;
        if (type == DSN_EV_PREV) menuSelected = (menuSelected + 2) % 3;
        if (type == DSN_EV_NEXT) menuSelected = (menuSelected + 1) % 3;
        if (type == DSN_EV_CONFIRM) menuChoose(menuSelected);
        if (type == DSN_EV_TAP) {
          redraw = false;
          for (int i = 0; i < 3; ++i) {
            if (menuRows[i].contains(x, y)) {
              menuChoose(i);
              redraw = true;
            }
          }
        }
        break;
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
          saveGame();
          selectedPile = -1;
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
