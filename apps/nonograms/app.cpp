// Nonograms for CrossDeck. The rules and the puzzle bank are CrossRetro's,
// renamed; this file draws the picker, the board and the win screen and reads
// taps and buttons. GPL-3.0-or-later.
#include "deckpp.h"
#include "emblem.h"
#include "logic.h"

namespace {

enum class Screen : uint8_t { Menu, Board, Won, HowTo };

constexpr uint8_t ModeFill = 0;
constexpr uint8_t ModeCross = 1;

constexpr uint8_t kSaveVersion = 1;

constexpr int kMarginX = 24;
constexpr int kMenuCols = 4;
constexpr int kTileGap = 12;
constexpr int kTabsH = 56;
constexpr int kDotsH = 24;
constexpr int kButtonH = 48;
constexpr int kModeH = 48;
constexpr int kActionH = 44;
constexpr int kActionGap = 8;
constexpr int kStatusH = 28;
constexpr int kClueGap = 8;
constexpr int kMaxCell = 68;
constexpr int kMaxDots = 32;

const char* const kHowTo[] = {
    "THE NUMBERS BESIDE EACH ROW AND COLUMN ARE THE LENGTHS OF THE RUNS OF FILLED CELLS IN THAT LINE, IN ORDER.",
    "TAP A CELL TO FILL OR CROSS IT. USE THE FILL AND CROSS BUTTONS TO SWITCH. A WRONG FILL BECOMES A MISTAKE AND IS "
    "COUNTED.",
    "FINISHING A LINE CROSSES OFF ITS EMPTY CELLS. WITH THE BUTTONS: PREV AND NEXT MOVE THE CURSOR, SELECT ACTS, "
    "HOLD SELECT CROSSES.",
};
constexpr int kHowToCount = 3;

struct Save {
  uint8_t version;
  uint8_t pad;
  uint16_t index;
  uint8_t mistakes;
  uint8_t pad2[2];
  uint8_t cells[nonograms::kMaxSize * nonograms::kMaxSize];
  uint32_t solved[nonograms::kProgressWords];
};

struct SizeGroups {
  int count;
  int size[nonograms::kSizeGroupCount];
  int start[nonograms::kSizeGroupCount];
  int len[nonograms::kSizeGroupCount];
};

struct BoardLayout {
  ui::Rect board;
  int cell;
  int size;
  int numW;
  int slotH;
  uint8_t font;
};

nonograms::Board board;
nonograms::Progress progress;
Screen screen = Screen::Menu;
int selected = 0;
int menuTab = 0;
int menuPage = 0;
uint8_t mode = ModeFill;
int curRow = 0;
int curCol = 0;
int lastCleared = 0;
int lastMistakes = 0;
int howToPage = 0;
bool recorded = false;

// Layout kept from the last draw so taps resolve against what was drawn.
BoardLayout lay;
ui::Rect menuTabs[nonograms::kSizeGroupCount];
ui::Rect menuTiles[kMenuCols * 8];
int menuTileFirst = 0;
int menuTileCount = 0;
ui::Rect dotRects[kMaxDots];
int dotCount = 0;
ui::Rect playRect;
ui::Rect howToRect;
ui::Rect fillRect;
ui::Rect crossRect;
ui::Rect restartRect;
ui::Rect puzzlesRect;
ui::Rect nextRect;

int top() { return 12 + ui::lineHeight(DSN_FONT_TITLE) + 8; }
int bottom() { return ui::height() - ui::hintBand() - 8; }
int contentW() { return ui::width() - 2 * kMarginX; }

void drawTitle(const char* text, const char* right) {
  ui::text(ui::Rect{0, 12, ui::width(), ui::lineHeight(DSN_FONT_TITLE)}, text, DSN_FONT_TITLE);
  if (right != nullptr && right[0] != '\0') {
    const int rh = ui::lineHeight(DSN_FONT_SMALL);
    const int ry = 12 + (ui::lineHeight(DSN_FONT_TITLE) - rh) / 2;
    ui::text(ui::Rect{0, ry, ui::width() - 12, rh}, right, DSN_FONT_SMALL, DSN_ALIGN_RIGHT, 1, 0);
  }
}

void progressLabel(ui::Str<16>& out) {
  out.add(progress.solvedCount()).add("/").add(nonograms::kPuzzleCount);
}

// ---- Saves -------------------------------------------------------------------

void saveAll() {
  Save out = {};
  out.version = kSaveVersion;
  out.index = static_cast<uint16_t>(board.index());
  out.mistakes = static_cast<uint8_t>(board.mistakes() > 255 ? 255 : board.mistakes());
  const uint8_t* cells = board.cells();
  for (int i = 0; i < nonograms::kMaxSize * nonograms::kMaxSize; ++i) out.cells[i] = cells[i];
  for (int w = 0; w < nonograms::kProgressWords; ++w) out.solved[w] = progress.solved[w];
  store::save("nonograms.sav", &out, sizeof out);
}

void loadAll() {
  Save in = {};
  if (store::load("nonograms.sav", &in, sizeof in) == static_cast<int>(sizeof in) &&
      in.version == kSaveVersion && nonograms::isPlayable(in.index)) {
    for (int w = 0; w < nonograms::kProgressWords; ++w) progress.solved[w] = in.solved[w];
    const int rem = nonograms::kPuzzleCount % 32;
    if (rem != 0) progress.solved[nonograms::kProgressWords - 1] &= (uint32_t{1} << rem) - 1u;
    board.restore(in.index, in.cells, in.mistakes);
  } else {
    progress = nonograms::Progress{};
    board.load(0);
  }
}

// ---- Picker geometry ---------------------------------------------------------

SizeGroups sizeGroups() {
  SizeGroups g = {};
  for (int i = 0; i < nonograms::kPuzzleCount; ++i) {
    const int s = nonograms::kPuzzles[i].size;
    if (g.count == 0 || g.size[g.count - 1] != s) {
      if (g.count >= nonograms::kSizeGroupCount) break;
      g.size[g.count] = s;
      g.start[g.count] = i;
      g.len[g.count] = 0;
      ++g.count;
    }
    ++g.len[g.count - 1];
  }
  return g;
}

int groupOf(const SizeGroups& g, const int index) {
  for (int t = 0; t < g.count; ++t)
    if (index >= g.start[t] && index < g.start[t] + g.len[t]) return t;
  return 0;
}

int menuGridTop() { return top() + kTabsH + 8; }
int menuButtonY() { return bottom() - kButtonH; }
int menuDotsY() { return menuButtonY() - 8 - kDotsH; }
int menuGridBottom() { return menuDotsY() - 8; }

int menuCell() {
  int c = (contentW() - (kMenuCols - 1) * kTileGap) / kMenuCols;
  if (c > 118) c = 118;
  if (c < 1) c = 1;
  return c;
}

int menuRows() {
  const int cell = menuCell();
  int rows = (menuGridBottom() - menuGridTop() + kTileGap) / (cell + kTileGap);
  if (rows < 1) rows = 1;
  if (rows > 8) rows = 8;
  return rows;
}

int menuPerPage() { return kMenuCols * menuRows(); }

void syncPicker() {
  const SizeGroups g = sizeGroups();
  if (g.count <= 0) {
    menuTab = 0;
    menuPage = 0;
    return;
  }
  if (!nonograms::isPlayable(selected)) selected = 0;
  const int t = groupOf(g, selected);
  const int per = menuPerPage();
  int page = per > 0 ? (selected - g.start[t]) / per : 0;
  const int pages = per > 0 ? (g.len[t] + per - 1) / per : 1;
  if (page < 0) page = 0;
  if (page >= pages) page = pages - 1;
  menuTab = t;
  menuPage = page;
}

void goMenu() {
  selected = nonograms::isPlayable(board.index()) ? board.index() : 0;
  syncPicker();
  screen = Screen::Menu;
}

// ---- Game actions ------------------------------------------------------------

void settleWin() {
  if (!board.solved() || recorded) return;
  recorded = true;
  lastCleared = board.index();
  lastMistakes = board.mistakes();
  const int solvedSize = board.puzzle().size;
  progress.markSolved(lastCleared);
  const int sameTier = progress.nextUnsolvedAtSize(solvedSize);
  const int nextIndex = sameTier >= 0 ? sameTier : progress.nextUnsolved();
  board.load(nextIndex);
  selected = board.index();
  saveAll();
  screen = Screen::Won;
}

void openPuzzle(const int requested) {
  const int index = nonograms::isPlayable(requested) ? requested : 0;
  const bool resume = index == board.index() && board.touched() && !board.solved();
  if (!resume) {
    board.load(index);
    saveAll();
  }
  recorded = false;
  selected = index;
  mode = ModeFill;
  curRow = 0;
  curCol = 0;
  screen = Screen::Board;
}

bool applyAt(const int row, const int col) {
  const bool changed = mode == ModeCross ? board.mark(row, col) : board.fill(row, col);
  if (!changed) return false;
  if (board.solved()) {
    settleWin();
    return true;
  }
  saveAll();
  return true;
}

bool markAt(const int row, const int col) {
  if (!board.mark(row, col)) return false;
  saveAll();
  return true;
}

void enterNext() {
  recorded = false;
  selected = nonograms::isPlayable(board.index()) ? board.index() : 0;
  mode = ModeFill;
  curRow = 0;
  curCol = 0;
  screen = Screen::Board;
}

bool moreToPlay() { return progress.solvedCount() < nonograms::kPuzzleCount; }

// ---- Drawing helpers ---------------------------------------------------------

void drawPillButton(const ui::Rect& r, const char* label) {
  dsn_fill_round(static_cast<int16_t>(r.x), static_cast<int16_t>(r.y), static_cast<int16_t>(r.w),
                 static_cast<int16_t>(r.h), DSN_COLOR_WHITE, static_cast<uint8_t>(r.h / 2), 15);
  dsn_stroke(static_cast<int16_t>(r.x), static_cast<int16_t>(r.y), static_cast<int16_t>(r.w),
             static_cast<int16_t>(r.h), DSN_COLOR_BLACK, 2, static_cast<uint8_t>(r.h / 2), 15);
  ui::text(r, label, DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
}

void drawPicture(const nonograms::Puzzle& puzzle, const ui::Rect& area, const uint8_t color) {
  const int n = puzzle.size;
  if (n <= 0) return;
  const int side = area.w < area.h ? area.w : area.h;
  const int cell = side / n;
  if (cell <= 0) return;
  const int extent = cell * n;
  const int ox = area.x + (area.w - extent) / 2;
  const int oy = area.y + (area.h - extent) / 2;
  for (int r = 0; r < n; ++r)
    for (int c = 0; c < n; ++c)
      if ((puzzle.rows[r] & (uint16_t{1} << c)) != 0)
        ui::fill(ui::Rect{ox + c * cell, oy + r * cell, cell, cell}, color);
}

void drawPlayGlyph(const int x, const int y, const int w, const int h, const uint8_t color) {
  if (h <= 0 || w <= 0) return;
  const int centre = (h - 1) / 2;
  const int half = centre > 0 ? centre : 1;
  for (int i = 0; i < h; ++i) {
    const int dist = i <= centre ? centre - i : i - centre;
    const int rowW = w - (w * dist) / half;
    if (rowW > 0) ui::fill(ui::Rect{x, y + i, rowW, 1}, color);
  }
}

void drawTile(const ui::Rect& box, const int index, const bool solved, const bool inProgress,
              const bool selectedTile) {
  const uint8_t bg = selectedTile ? DSN_COLOR_BLACK : DSN_COLOR_WHITE;
  const uint8_t fg = selectedTile ? DSN_COLOR_WHITE : DSN_COLOR_BLACK;
  dsn_fill_round(static_cast<int16_t>(box.x), static_cast<int16_t>(box.y), static_cast<int16_t>(box.w),
                 static_cast<int16_t>(box.h), bg, 8, 15);
  dsn_stroke(static_cast<int16_t>(box.x), static_cast<int16_t>(box.y), static_cast<int16_t>(box.w),
             static_cast<int16_t>(box.h), DSN_COLOR_BLACK, 1, 8, 15);
  if (solved) {
    const int insetX = box.w / 10;
    const int insetY = box.h / 8;
    drawPicture(nonograms::kPuzzles[index], ui::Rect{box.x + insetX, box.y + insetY, box.w - 2 * insetX,
                                                    box.h - 2 * insetY},
                fg);
  } else {
    ui::Str<8> number;
    number.add(index + 1);
    ui::text(box, number.c_str(), DSN_FONT_TITLE, DSN_ALIGN_CENTER, 1, selectedTile ? DSN_TEXT_INVERTED : 0);
  }
  if (inProgress) drawPlayGlyph(box.x + 8, box.y + 8, 10, 12, fg);
}

void drawTab(const ui::Rect& r, const int size, const int solvedHere, const int total, const bool on) {
  dsn_fill_round(static_cast<int16_t>(r.x), static_cast<int16_t>(r.y), static_cast<int16_t>(r.w),
                 static_cast<int16_t>(r.h), on ? DSN_COLOR_BLACK : DSN_COLOR_WHITE, 12, 15);
  dsn_stroke(static_cast<int16_t>(r.x), static_cast<int16_t>(r.y), static_cast<int16_t>(r.w),
             static_cast<int16_t>(r.h), DSN_COLOR_BLACK, on ? 2 : 1, 12, 15);
  const uint8_t flags = on ? static_cast<uint8_t>(DSN_TEXT_INVERTED | DSN_TEXT_BOLD) : DSN_TEXT_BOLD;
  ui::Str<16> label;
  label.add(size).add("x").add(size);
  ui::text(ui::Rect{r.x, r.y + 6, r.w, 24}, label.c_str(), DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, flags);
  ui::Str<16> count;
  count.add(solvedHere).add("/").add(total);
  ui::text(ui::Rect{r.x, r.y + 30, r.w, 18}, count.c_str(), DSN_FONT_SMALL, DSN_ALIGN_CENTER, 1,
           on ? DSN_TEXT_INVERTED : 0);
}

void drawMenu() {
  dsn_clear();
  ui::Str<16> prog;
  progressLabel(prog);
  drawTitle("NONOGRAMS", prog.c_str());
  emblem_draw(16, 12 + ui::lineHeight(DSN_FONT_TITLE) / 2 - 24, 48);

  const SizeGroups g = sizeGroups();
  const int per = menuPerPage();
  if (g.count <= 0) {
    ui::hints("Exit\nSelect\nPrev\nNext");
    dsn_refresh();
    return;
  }
  if (menuTab < 0 || menuTab >= g.count) menuTab = 0;
  const int pages = (g.len[menuTab] + per - 1) / per;
  if (menuPage < 0) menuPage = 0;
  if (menuPage >= pages) menuPage = pages - 1;

  // Size tabs.
  const int cw = contentW();
  const int tabGap = 8;
  const int tabW = (cw - (g.count - 1) * tabGap) / g.count;
  for (int t = 0; t < g.count; ++t) {
    const ui::Rect r{kMarginX + t * (tabW + tabGap), top(), tabW, kTabsH};
    menuTabs[t] = r;
    int solvedHere = 0;
    for (int i = g.start[t]; i < g.start[t] + g.len[t]; ++i)
      if (progress.isSolved(i)) ++solvedHere;
    drawTab(r, g.size[t], solvedHere, g.len[t], t == menuTab);
  }

  // Tile grid.
  const int cell = menuCell();
  const int rows = menuRows();
  const int pitch = cell + kTileGap;
  const int gridW = kMenuCols * cell + (kMenuCols - 1) * kTileGap;
  const int left = kMarginX + (cw - gridW) / 2;
  const int fullH = rows * cell + (rows - 1) * kTileGap;
  const int areaH = menuGridBottom() - menuGridTop();
  const int slack = areaH > fullH ? (areaH - fullH) / 2 : 0;
  const int gridTop = menuGridTop() + slack;
  const int firstGroupOffset = menuPage * per;
  const int groupEnd = g.start[menuTab] + g.len[menuTab];
  int n = g.len[menuTab] - firstGroupOffset;
  if (n > per) n = per;
  if (n < 0) n = 0;
  menuTileFirst = g.start[menuTab] + firstGroupOffset;
  menuTileCount = n;
  for (int k = 0; k < n; ++k) {
    const int index = menuTileFirst + k;
    if (index >= groupEnd) break;
    const int r = k / kMenuCols;
    const int c = k % kMenuCols;
    const ui::Rect box{left + c * pitch, gridTop + r * pitch, cell, cell};
    menuTiles[k] = box;
    const bool solved = progress.isSolved(index);
    const bool inProgress = index == board.index() && board.touched() && !board.solved();
    drawTile(box, index, solved, inProgress, index == selected);
  }

  // Page dots.
  dotCount = pages > kMaxDots ? kMaxDots : pages;
  if (pages > 1) {
    int d = 12;
    int gap = 14;
    if (pages > 12) {
      d = 6;
      gap = 4;
    }
    int totalW = pages * d + (pages - 1) * gap;
    while (totalW > cw && gap > 2) {
      --gap;
      totalW = pages * d + (pages - 1) * gap;
    }
    while (totalW > cw && d > 4) {
      --d;
      totalW = pages * d + (pages - 1) * gap;
    }
    int px = kMarginX + (cw - totalW) / 2;
    const int py = menuDotsY() + (kDotsH - d) / 2;
    for (int p = 0; p < dotCount; ++p) {
      const ui::Rect dot{px, py, d, d};
      if (p == menuPage) {
        dsn_fill_round(static_cast<int16_t>(dot.x), static_cast<int16_t>(dot.y), static_cast<int16_t>(d),
                       static_cast<int16_t>(d), DSN_COLOR_BLACK, static_cast<uint8_t>(d / 2), 15);
      } else {
        dsn_stroke(static_cast<int16_t>(dot.x), static_cast<int16_t>(dot.y), static_cast<int16_t>(d),
                   static_cast<int16_t>(d), DSN_COLOR_BLACK, 1, static_cast<uint8_t>(d / 2), 15);
      }
      dotRects[p] = ui::Rect{px - gap / 2, menuDotsY(), d + gap, kDotsH};
      px += d + gap;
    }
  } else {
    dotCount = 0;
  }

  // Bottom buttons: PLAY or RESUME, and HOW TO.
  const int half = (cw - kActionGap) / 2;
  playRect = ui::Rect{kMarginX, menuButtonY(), half, kButtonH};
  howToRect = ui::Rect{kMarginX + half + kActionGap, menuButtonY(), cw - half - kActionGap, kButtonH};
  const bool canResume = selected == board.index() && board.touched() && !board.solved();
  drawPillButton(playRect, canResume ? "RESUME" : "PLAY");
  drawPillButton(howToRect, "HOW TO");

  ui::hints("Exit\nSelect\nPrev\nNext");
  dsn_refresh();
}

// ---- Board drawing -----------------------------------------------------------

int maxRunsInRows(const nonograms::Board& b) {
  int most = 1;
  uint8_t buf[nonograms::kMaxSize];
  for (int r = 0; r < b.size(); ++r) {
    const int k = b.rowClues(r, buf);
    if (k > most) most = k;
  }
  return most;
}

int maxRunsInCols(const nonograms::Board& b) {
  int most = 1;
  uint8_t buf[nonograms::kMaxSize];
  for (int c = 0; c < b.size(); ++c) {
    const int k = b.colClues(c, buf);
    if (k > most) most = k;
  }
  return most;
}

int modeY() { return bottom() - kModeH; }
int actionY() { return modeY() - kActionGap - kActionH; }
int boardBodyTop() { return top() + kStatusH + 8; }
int boardBodyBottom() { return actionY() - 8; }

void layoutBoard() {
  const int n = board.size();
  const uint8_t font = n <= 5 ? DSN_FONT_BODY : DSN_FONT_SMALL;
  const int slotH = n <= 5 ? 26 : 17;
  const int numW = n <= 5 ? 26 : 17;
  const int rowGutter = maxRunsInRows(board) * numW + kClueGap;
  const int colGutter = maxRunsInCols(board) * slotH + kClueGap;
  const int bodyX = kMarginX;
  const int bodyY = boardBodyTop();
  const int bodyW = contentW();
  const int bodyH = boardBodyBottom() - bodyY;
  int cell = (bodyW - rowGutter) / n;
  const int cellH = (bodyH - colGutter) / n;
  if (cellH < cell) cell = cellH;
  if (cell > kMaxCell) cell = kMaxCell;
  if (cell < 1) cell = 1;
  const int extent = cell * n;
  const int totalW = rowGutter + extent;
  const int totalH = colGutter + extent;
  const int ox = bodyX + (bodyW - totalW) / 2;
  const int oy = bodyY + (bodyH - totalH) / 2;
  lay.board = ui::Rect{ox + rowGutter, oy + colGutter, extent, extent};
  lay.cell = cell;
  lay.size = n;
  lay.numW = numW;
  lay.slotH = slotH;
  lay.font = font;
}

bool cellAt(const int x, const int y, int& row, int& col) {
  if (lay.cell <= 0) return false;
  if (!lay.board.contains(x, y)) return false;
  col = (x - lay.board.x) / lay.cell;
  row = (y - lay.board.y) / lay.cell;
  return row >= 0 && row < lay.size && col >= 0 && col < lay.size;
}

ui::Rect cellRect(const int row, const int col) {
  return ui::Rect{lay.board.x + col * lay.cell, lay.board.y + row * lay.cell, lay.cell, lay.cell};
}

void drawX(const ui::Rect& c) {
  int pad = c.w / 4;
  if (pad < 2) pad = 2;
  const uint8_t weight = c.w >= 44 ? 3 : 2;
  dsn_line(static_cast<int16_t>(c.x + pad), static_cast<int16_t>(c.y + pad),
           static_cast<int16_t>(c.x + c.w - pad), static_cast<int16_t>(c.y + c.h - pad), weight, DSN_COLOR_BLACK);
  dsn_line(static_cast<int16_t>(c.x + c.w - pad), static_cast<int16_t>(c.y + pad),
           static_cast<int16_t>(c.x + pad), static_cast<int16_t>(c.y + c.h - pad), weight, DSN_COLOR_BLACK);
}

void drawAsterisk(const ui::Rect& c) {
  const int cx = c.x + c.w / 2;
  const int cy = c.y + c.h / 2;
  const int r = c.w / 4;
  if (r <= 0) return;
  const uint8_t weight = c.w >= 26 ? 2 : 1;
  const int dx = r * 7 / 8;
  const int dy = r / 2;
  dsn_line(static_cast<int16_t>(cx), static_cast<int16_t>(cy - r), static_cast<int16_t>(cx),
           static_cast<int16_t>(cy + r), weight, DSN_COLOR_BLACK);
  dsn_line(static_cast<int16_t>(cx - dx), static_cast<int16_t>(cy - dy), static_cast<int16_t>(cx + dx),
           static_cast<int16_t>(cy + dy), weight, DSN_COLOR_BLACK);
  dsn_line(static_cast<int16_t>(cx - dx), static_cast<int16_t>(cy + dy), static_cast<int16_t>(cx + dx),
           static_cast<int16_t>(cy - dy), weight, DSN_COLOR_BLACK);
}

void drawCellState(const ui::Rect& c, const nonograms::Cell state) {
  switch (state) {
    case nonograms::Cell::Filled: ui::fill(c, DSN_COLOR_BLACK); break;
    case nonograms::Cell::Crossed: drawX(c); break;
    case nonograms::Cell::Mistake: drawAsterisk(c); break;
    case nonograms::Cell::Blank:
    default: break;
  }
}

void drawNumberBox(const ui::Rect& box, const int value, const uint8_t font, const bool satisfied) {
  ui::Str<4> text;
  text.add(value);
  ui::text(box, text.c_str(), font, DSN_ALIGN_CENTER, 1, 0);
  if (satisfied && value > 0) {
    int padX = box.w / 4;
    int padY = box.h / 3;
    if (padX < 2) padX = 2;
    if (padY < 2) padY = 2;
    dsn_line(static_cast<int16_t>(box.x + padX), static_cast<int16_t>(box.y + box.h - padY),
             static_cast<int16_t>(box.x + box.w - padX), static_cast<int16_t>(box.y + padY), 2, DSN_COLOR_BLACK);
  }
}

void drawClues() {
  uint8_t buf[nonograms::kMaxSize];
  const int n = board.size();
  // Column clues, stacked upward from the board's top edge.
  for (int c = 0; c < n; ++c) {
    const int k = board.colClues(c, buf);
    const bool sat = board.colSatisfied(c);
    const int x = lay.board.x + c * lay.cell;
    if (k == 0) {
      const ui::Rect box{x, lay.board.y - kClueGap - lay.slotH, lay.cell, lay.slotH};
      drawNumberBox(box, 0, lay.font, sat);
      continue;
    }
    for (int i = 0; i < k; ++i) {
      const int y = lay.board.y - kClueGap - (k - i) * lay.slotH;
      // Room for two digits, which are wider than a small cell.
      const int spare = buf[i] > 9 && lay.cell < 28 ? (28 - lay.cell) / 2 : 0;
      const ui::Rect box{x - spare, y, lay.cell + 2 * spare, lay.slotH};
      drawNumberBox(box, buf[i], lay.font, sat);
    }
  }
  // Row clues, right-aligned against the board's left edge.
  for (int r = 0; r < n; ++r) {
    const int k = board.rowClues(r, buf);
    const bool sat = board.rowSatisfied(r);
    const int y = lay.board.y + r * lay.cell;
    if (k == 0) {
      const ui::Rect box{lay.board.x - kClueGap - lay.numW, y, lay.numW, lay.cell};
      drawNumberBox(box, 0, lay.font, sat);
      continue;
    }
    int x = lay.board.x - kClueGap;
    for (int i = k - 1; i >= 0; --i) {
      const int w = buf[i] > 9 && lay.numW < 28 ? 28 : lay.numW;
      x -= w;
      const ui::Rect box{x, y, w, lay.cell};
      drawNumberBox(box, buf[i], lay.font, sat);
    }
  }
}

void drawGrid() {
  const int n = board.size();
  const int extent = lay.cell * n;
  ui::fill(lay.board, DSN_COLOR_WHITE);
  for (int r = 0; r < n; ++r)
    for (int c = 0; c < n; ++c) drawCellState(cellRect(r, c), board.cell(r, c));

  // Thin cell lines, then heavier lines every five cells as a counting aid.
  for (int i = 1; i < n; ++i) {
    const int x = lay.board.x + i * lay.cell;
    const int y = lay.board.y + i * lay.cell;
    ui::fill(ui::Rect{x, lay.board.y, 1, extent}, DSN_COLOR_BLACK);
    ui::fill(ui::Rect{lay.board.x, y, extent, 1}, DSN_COLOR_BLACK);
  }
  for (int i = 5; i < n; i += 5) {
    const int x = lay.board.x + i * lay.cell;
    const int y = lay.board.y + i * lay.cell;
    ui::fill(ui::Rect{x - 1, lay.board.y, 3, extent}, DSN_COLOR_BLACK);
    ui::fill(ui::Rect{lay.board.x, y - 1, extent, 3}, DSN_COLOR_BLACK);
  }
  ui::frame(ui::Rect{lay.board.x - 2, lay.board.y - 2, lay.board.w + 4, lay.board.h + 4}, DSN_COLOR_BLACK, 3, 0);

  // Button cursor frame, drawn whenever a cell is focused.
  if (curRow >= 0 && curRow < n && curCol >= 0 && curCol < n) {
    const ui::Rect c = cellRect(curRow, curCol);
    ui::frame(ui::Rect{c.x - 3, c.y - 3, c.w + 6, c.h + 6}, DSN_COLOR_BLACK, 3, 0);
  }
}

void drawStatus() {
  const int y = top();
  ui::Str<32> mistakes;
  if (board.mistakes() == 0)
    mistakes.add("NO MISTAKES");
  else
    mistakes.add("MISTAKES ").add(board.mistakes());
  ui::text(ui::Rect{kMarginX, y, contentW() / 2, kStatusH}, mistakes.c_str(), DSN_FONT_BODY, DSN_ALIGN_LEFT, 1, 0);
  ui::Str<24> label;
  label.add("PUZZLE ").add(board.index() + 1);
  ui::text(ui::Rect{kMarginX + contentW() / 2, y, contentW() / 2, kStatusH}, label.c_str(), DSN_FONT_SMALL,
           DSN_ALIGN_RIGHT, 1, 0);
}

void drawModeHalf(const ui::Rect& r, const char* label, const bool on) {
  dsn_fill_round(static_cast<int16_t>(r.x), static_cast<int16_t>(r.y), static_cast<int16_t>(r.w),
                 static_cast<int16_t>(r.h), on ? DSN_COLOR_BLACK : DSN_COLOR_WHITE, 12, 15);
  dsn_stroke(static_cast<int16_t>(r.x), static_cast<int16_t>(r.y), static_cast<int16_t>(r.w),
             static_cast<int16_t>(r.h), DSN_COLOR_BLACK, 2, 12, 15);
  ui::text(r, label, DSN_FONT_BODY, DSN_ALIGN_CENTER, 1,
           on ? static_cast<uint8_t>(DSN_TEXT_INVERTED | DSN_TEXT_BOLD) : DSN_TEXT_BOLD);
}

void drawBoardControls() {
  const int cw = contentW();
  const int half = (cw - kActionGap) / 2;
  const int my = modeY();
  fillRect = ui::Rect{kMarginX, my, half, kModeH};
  crossRect = ui::Rect{kMarginX + half + kActionGap, my, cw - half - kActionGap, kModeH};
  drawModeHalf(fillRect, "FILL", mode == ModeFill);
  drawModeHalf(crossRect, "CROSS", mode == ModeCross);

  const int ay = actionY();
  restartRect = ui::Rect{kMarginX, ay, half, kActionH};
  puzzlesRect = ui::Rect{kMarginX + half + kActionGap, ay, cw - half - kActionGap, kActionH};
  drawPillButton(restartRect, "RESTART");
  drawPillButton(puzzlesRect, "PUZZLES");
}

void drawBoard() {
  dsn_clear();
  ui::Str<16> prog;
  progressLabel(prog);
  drawTitle("NONOGRAMS", prog.c_str());
  drawStatus();
  layoutBoard();
  drawGrid();
  drawClues();
  drawBoardControls();
  ui::hints("Menu\nSelect\nPrev\nNext");
  dsn_refresh();
}

// ---- Win screen --------------------------------------------------------------

void drawWon() {
  dsn_clear();
  ui::Str<16> prog;
  progressLabel(prog);
  drawTitle("SOLVED", prog.c_str());

  const int cw = contentW();
  const int buttonsY = bottom() - kButtonH;
  const int gradeH = 28;
  const int gradeY = buttonsY - 8 - gradeH;
  const nonograms::Puzzle& puzzle = nonograms::kPuzzles[lastCleared];
  const bool named = puzzle.name != nullptr && puzzle.name[0] != '\0';
  const int nameH = ui::lineHeight(DSN_FONT_TITLE) + 4;
  const int nameY = gradeY - 8 - nameH;
  const int pictureTop = top() + 8;
  const int pictureBottom = (named ? nameY : gradeY) - 8;

  if (pictureBottom > pictureTop) {
    drawPicture(puzzle, ui::Rect{kMarginX, pictureTop, cw, pictureBottom - pictureTop}, DSN_COLOR_BLACK);
  }
  if (named) {
    ui::text(ui::Rect{kMarginX, nameY, cw, nameH}, puzzle.name, DSN_FONT_TITLE, DSN_ALIGN_CENTER, 1, 0);
  }
  ui::Str<48> grade;
  if (lastMistakes == 0)
    grade.add("PERFECT, NO MISTAKES");
  else if (lastMistakes == 1)
    grade.add("SOLVED WITH 1 MISTAKE");
  else
    grade.add("SOLVED WITH ").add(lastMistakes).add(" MISTAKES");
  ui::text(ui::Rect{kMarginX, gradeY, cw, gradeH}, grade.c_str(), DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, 0);

  const int half = (cw - kActionGap) / 2;
  nextRect = ui::Rect{kMarginX, buttonsY, half, kButtonH};
  puzzlesRect = ui::Rect{kMarginX + half + kActionGap, buttonsY, cw - half - kActionGap, kButtonH};
  drawPillButton(nextRect, moreToPlay() ? "NEXT" : "PUZZLES");
  drawPillButton(puzzlesRect, "PUZZLES");
  ui::hints("Menu\nNext\n\n");
  dsn_refresh();
}

// ---- How to play -------------------------------------------------------------

void drawHowTo() {
  dsn_clear();
  drawTitle("HOW TO PLAY", "");
  ui::text(ui::Rect{kMarginX, top() + 20, contentW(), bottom() - top() - 80}, kHowTo[howToPage], DSN_FONT_BODY,
           DSN_ALIGN_CENTER, 10, 0);
  ui::Str<16> page;
  page.add(howToPage + 1).add(" / ").add(kHowToCount);
  ui::text(ui::Rect{0, bottom() - 50, ui::width(), 40}, page.c_str(), DSN_FONT_SMALL);
  ui::hints("Menu\nNext\nBack\nNext");
  dsn_refresh();
}

// ---- Input -------------------------------------------------------------------

void moveMenuSelection(const int delta) {
  if (nonograms::kPuzzleCount <= 0) return;
  int next = selected + delta;
  if (next < 0) next = nonograms::kPuzzleCount - 1;
  if (next >= nonograms::kPuzzleCount) next = 0;
  selected = next;
  syncPicker();
}

void chooseTab(const int tab) {
  const SizeGroups g = sizeGroups();
  if (tab < 0 || tab >= g.count) return;
  menuTab = tab;
  menuPage = 0;
  selected = g.start[tab];
}

void showPage(const int page) {
  const SizeGroups g = sizeGroups();
  if (menuTab < 0 || menuTab >= g.count) return;
  const int per = menuPerPage();
  if (per < 1) return;
  int pages = (g.len[menuTab] + per - 1) / per;
  if (pages < 1) pages = 1;
  int target = page;
  if (target < 0) target = 0;
  if (target >= pages) target = pages - 1;
  menuPage = target;
  const int first = g.start[menuTab] + target * per;
  const int end = g.start[menuTab] + g.len[menuTab];
  const int last = first + per < end ? first + per : end;
  if (selected < first || selected >= last) selected = first;
}

bool menuTap(const int x, const int y) {
  const SizeGroups g = sizeGroups();
  for (int t = 0; t < g.count && t < nonograms::kSizeGroupCount; ++t) {
    if (menuTabs[t].contains(x, y)) {
      chooseTab(t);
      return true;
    }
  }
  for (int k = 0; k < menuTileCount; ++k) {
    if (menuTiles[k].contains(x, y)) {
      openPuzzle(menuTileFirst + k);
      return true;
    }
  }
  for (int p = 0; p < dotCount; ++p) {
    if (dotRects[p].contains(x, y)) {
      showPage(p);
      return true;
    }
  }
  if (playRect.contains(x, y)) {
    openPuzzle(selected);
    return true;
  }
  if (howToRect.contains(x, y)) {
    howToPage = 0;
    screen = Screen::HowTo;
    return true;
  }
  return false;
}

void moveCursor(const int delta) {
  const int n = board.size();
  if (n <= 0) return;
  const int total = n * n;
  int pos = curRow * n + curCol;
  pos = (pos + delta + total) % total;
  curRow = pos / n;
  curCol = pos % n;
}

bool boardTap(const int x, const int y) {
  if (fillRect.contains(x, y)) {
    if (mode == ModeFill) return false;
    mode = ModeFill;
    return true;
  }
  if (crossRect.contains(x, y)) {
    if (mode == ModeCross) return false;
    mode = ModeCross;
    return true;
  }
  if (restartRect.contains(x, y)) {
    board.load(board.index());
    mode = ModeFill;
    curRow = 0;
    curCol = 0;
    recorded = false;
    saveAll();
    return true;
  }
  if (puzzlesRect.contains(x, y)) {
    saveAll();
    goMenu();
    return true;
  }
  int r = 0;
  int c = 0;
  if (!cellAt(x, y, r, c)) return false;
  const bool moved = r != curRow || c != curCol;
  curRow = r;
  curCol = c;
  const bool acted = applyAt(curRow, curCol);
  return moved || acted;
}

}  // namespace

int main() {
  loadAll();
  selected = (board.touched() && !board.solved()) ? board.index() : progress.nextUnsolved();
  if (!nonograms::isPlayable(selected)) selected = 0;
  syncPicker();
  screen = Screen::Menu;
  bool redraw = true;
  for (;;) {
    if (redraw) {
      switch (screen) {
        case Screen::Menu: drawMenu(); break;
        case Screen::Board: drawBoard(); break;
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
        if (type == DSN_EV_BACK) {
          return 0;
        } else if (type == DSN_EV_PREV) {
          moveMenuSelection(-1);
        } else if (type == DSN_EV_NEXT) {
          moveMenuSelection(1);
        } else if (type == DSN_EV_CONFIRM) {
          openPuzzle(selected);
        } else if (type == DSN_EV_SWIPE_UP || type == DSN_EV_LONG_PRESS) {
          howToPage = 0;
          screen = Screen::HowTo;
        } else if (type == DSN_EV_TAP) {
          redraw = menuTap(x, y);
        } else {
          redraw = false;
        }
        break;

      case Screen::Board:
        if (type == DSN_EV_BACK) {
          saveAll();
          goMenu();
        } else if (type == DSN_EV_PREV) {
          moveCursor(-1);
        } else if (type == DSN_EV_NEXT) {
          moveCursor(1);
        } else if (type == DSN_EV_CONFIRM) {
          redraw = applyAt(curRow, curCol);
        } else if (type == DSN_EV_LONG_PRESS) {
          bool moved = false;
          int r = 0;
          int c = 0;
          if (cellAt(x, y, r, c) && (r != curRow || c != curCol)) {
            curRow = r;
            curCol = c;
            moved = true;
          }
          const bool acted = markAt(curRow, curCol);
          redraw = moved || acted;
        } else if (type == DSN_EV_SWIPE_UP) {
          if (mode == ModeFill) {
            redraw = false;
          } else {
            mode = ModeFill;
          }
        } else if (type == DSN_EV_SWIPE_DOWN) {
          if (mode == ModeCross) {
            redraw = false;
          } else {
            mode = ModeCross;
          }
        } else if (type == DSN_EV_TAP) {
          redraw = boardTap(x, y);
        } else {
          redraw = false;
        }
        break;

      case Screen::Won:
        if (type == DSN_EV_BACK) {
          goMenu();
        } else if (type == DSN_EV_CONFIRM || type == DSN_EV_NEXT) {
          if (moreToPlay())
            enterNext();
          else
            goMenu();
        } else if (type == DSN_EV_TAP) {
          if (nextRect.contains(x, y)) {
            if (moreToPlay())
              enterNext();
            else
              goMenu();
          } else if (puzzlesRect.contains(x, y)) {
            goMenu();
          } else {
            redraw = false;
          }
        } else {
          redraw = false;
        }
        break;

      case Screen::HowTo:
        if (type == DSN_EV_BACK) {
          screen = Screen::Menu;
        } else if (type == DSN_EV_PREV) {
          if (howToPage > 0) {
            --howToPage;
          } else {
            redraw = false;
          }
        } else if (type == DSN_EV_NEXT || type == DSN_EV_CONFIRM || type == DSN_EV_TAP) {
          if (++howToPage >= kHowToCount) screen = Screen::Menu;
        } else {
          redraw = false;
        }
        break;
    }
  }
}
