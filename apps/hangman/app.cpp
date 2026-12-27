// Hangman for CrossDeck. The rules and word lists are CrossRetro's
// HangmanCore, HangmanFlow and HangmanWords, unchanged; this file draws the
// gallows, word blanks and keyboard, and reads taps and buttons. GPL-3.0-or-later.
#include "deckpp.h"
#include "emblem.h"
#include "logic.h"

namespace hm = hangman;

namespace {

const char* const kHowTo[] = {
    "TAP A LETTER. IF IT IS IN THE WORD IT FILLS IN EVERY PLACE IT APPEARS.",
    "A LETTER THAT IS NOT IN THE WORD COSTS A LIFE. TWELVE WRONG AND THE GAME ENDS.",
};
constexpr int kHowToPages = 2;
constexpr int kKeyGap = 4;
constexpr int kRowGap = 6;
constexpr int kKeysPerRow = 7;
constexpr int kKeyRows = 4;
constexpr char kWordDir[] = "/Games/hangman";

struct Layout {
  int keySize;
  int keyboardX;
  int keyboardY;
  int keyboardW;
  int keyboardH;
  int missY;
  int missH;
  int wordY;
  int wordH;
  ui::Rect gallows;
};

hm::Game game = {};
hm::Record record = {};
hm::WordList words = {};
hm::Category categories[hm::kMaxCategories] = {};
int categoryCount = 0;
int selectedCategory = 0;
int currentCategory = 0;
int lastWord = -1;
uint32_t randomState = 0;
bool fallback = true;
hm::Screen screen = hm::Screen::Categories;
int menuSelected = 0;
int howToPage = 0;
int cursor = 0;
char fileBuf[4096];
ui::Rect menuRows[3] = {};
ui::Rect againRect = {};
ui::Rect doneRect = {};
ui::Rect nextRect = {};
Layout lay = {};

int margin() { return ui::width() < 400 ? 12 : 24; }
int topY() { return 12 + ui::lineHeight(DSN_FONT_TITLE) + 8; }
int bottomY() { return ui::height() - ui::hintBand() - 12; }

void roundRect(const ui::Rect& r, const uint8_t color, const uint8_t radius) {
  dsn_fill_round(static_cast<int16_t>(r.x), static_cast<int16_t>(r.y), static_cast<int16_t>(r.w),
                 static_cast<int16_t>(r.h), color, radius, 15);
}

void header(const char* left, const char* right) {
  const int w = ui::width();
  const int m = margin();
  const int lhTitle = ui::lineHeight(DSN_FONT_TITLE);
  const int lhBody = ui::lineHeight(DSN_FONT_BODY);
  const int rightW = (right != nullptr && right[0] != '\0') ? 140 : 0;
  ui::text(ui::Rect{m, 12, w - 2 * m - rightW, lhTitle}, left, DSN_FONT_TITLE, DSN_ALIGN_LEFT, 1, 0);
  if (rightW > 0) {
    ui::text(ui::Rect{w - m - rightW, 12 + (lhTitle - lhBody) / 2, rightW, lhBody}, right, DSN_FONT_BODY,
             DSN_ALIGN_RIGHT, 1, 0);
  }
  ui::fill(ui::Rect{m, 12 + lhTitle + 2, w - 2 * m, 2}, DSN_COLOR_BLACK);
}

char lowerChar(const char c) { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c; }

bool endsWithTxt(const char* name, const int length) {
  if (length <= 4) return false;
  const char* ext = name + length - 4;
  return lowerChar(ext[0]) == '.' && lowerChar(ext[1]) == 't' && lowerChar(ext[2]) == 'x' &&
         lowerChar(ext[3]) == 't';
}

// Read up to the buffer size of a word list. Returns bytes read, or <= 0.
int readList(const char* path, const uint32_t length) {
  return dsn_fs_read_at(path, length, 0, fileBuf, static_cast<uint32_t>(sizeof fileBuf));
}

void loadCategories() {
  categoryCount = 0;
  fallback = true;
  words.count = 0;
  char entries[2048];
  const int listed = dsn_fs_list(kWordDir, ui::len(kWordDir), entries, static_cast<uint32_t>(sizeof entries));
  if (listed > 0) {
    int at = 0;
    while (at < listed && categoryCount < hm::kMaxCategories - 1) {
      int end = at;
      while (end < listed && entries[end] != '\n') ++end;
      const int length = end - at;
      if (length > 0 && entries[end - 1] != '/' && endsWithTxt(entries + at, length) && length < 120) {
        char entry[128];
        deck_copy(entry, sizeof entry, "");
        for (int i = 0; i < length; ++i) entry[i] = entries[at + i];
        entry[length] = '\0';

        char name[hm::kMaxCategoryName + 1];
        if (hm::categoryNameFromPath(entry, name)) {
          hm::Category& category = categories[categoryCount];
          deck_copy(category.name, sizeof category.name, name);
          int n = deck_copy(category.path, sizeof category.path, kWordDir);
          n = deck_append(category.path, n, sizeof category.path, "/");
          n = deck_append(category.path, n, sizeof category.path, entry);
          if (n > 0 && static_cast<unsigned>(n) + 1 < sizeof category.path) {
            category.builtIn = false;
            words.count = 0;
            const int read = readList(category.path, ui::len(category.path));
            int found = 0;
            if (read > 0) found = hm::parseWordList(fileBuf, static_cast<size_t>(read), words);
            if (found > 0) {
              category.words = found;
              ++categoryCount;
              fallback = false;
            }
          }
        }
      }
      at = end + 1;
    }
  }

  hm::Category& builtIn = categories[categoryCount];
  deck_copy(builtIn.name, sizeof builtIn.name, hm::builtInCategoryName());
  builtIn.path[0] = '\0';
  builtIn.builtIn = true;
  words.count = 0;
  hm::builtInWords(words);
  builtIn.words = words.count;
  ++categoryCount;
  words.count = 0;
  lastWord = -1;
  selectedCategory = categoryCount - 1;
}

bool loadWords(const int index) {
  words.count = 0;
  lastWord = -1;
  if (index < 0 || index >= categoryCount) return false;
  const hm::Category& category = categories[index];
  if (!category.builtIn) {
    const int read = readList(category.path, ui::len(category.path));
    if (read > 0) hm::parseWordList(fileBuf, static_cast<size_t>(read), words);
  }
  if (words.count == 0) hm::builtInWords(words);
  return words.count > 0;
}

void playAgain() {
  const int which = hm::pickWord(words, randomState, lastWord);
  if (which < 0) return;
  if (!hm::start(game, words.words[which])) return;
  lastWord = which;
  cursor = 0;
  screen = hm::Screen::Board;
}

void beginGame() {
  if (!loadWords(selectedCategory)) return;
  currentCategory = selectedCategory;
  playAgain();
}

// ---- Gallows and word ------------------------------------------------------

void bar(const int x, const int y, const int w, const int h) {
  if (w <= 0 || h <= 0) return;
  ui::fill(ui::Rect{x, y, w, h}, DSN_COLOR_BLACK);
}

void limbLine(const int x0, const int y0, const int x1, const int y1, const int width) {
  dsn_line(static_cast<int16_t>(x0), static_cast<int16_t>(y0), static_cast<int16_t>(x1),
           static_cast<int16_t>(y1), static_cast<uint8_t>(width), DSN_COLOR_BLACK);
}

void disc(const int cx, const int cy, const int radius) {
  if (radius <= 0) return;
  roundRect(ui::Rect{cx - radius, cy - radius, radius * 2, radius * 2}, DSN_COLOR_BLACK,
            static_cast<uint8_t>(radius));
}

void drawGallows(const ui::Rect& area, const int wrong) {
  if (area.w <= 0 || area.h <= 0) return;
  int stroke = area.h / 40;
  if (stroke < 3) stroke = 3;
  if (stroke > 6) stroke = 6;

  const int baseY = area.y + area.h - stroke;
  const int postX = area.x + area.w / 4;
  const int beamY = area.y;
  const int ropeX = area.x + area.w * 3 / 4;
  const int ropeLen = area.h / 8;

  bar(postX - area.w / 8, baseY, area.w / 2, stroke);
  bar(postX, beamY, stroke, baseY - beamY);
  bar(postX, beamY, ropeX - postX + stroke, stroke);
  bar(ropeX, beamY, stroke, ropeLen);

  const int headR = area.h / 10 < 6 ? 6 : area.h / 10;
  const int headCx = ropeX + stroke / 2;
  const int headCy = beamY + ropeLen + headR;
  const int bodyTop = headCy + headR;
  const int bodyLen = area.h / 4;
  const int bodyBottom = bodyTop + bodyLen;
  const int limb = area.h / 5;

  if (wrong >= 1) {
    const ui::Rect head{headCx - headR, headCy - headR, headR * 2, headR * 2};
    roundRect(head, DSN_COLOR_WHITE, static_cast<uint8_t>(headR));
    ui::frame(head, DSN_COLOR_BLACK, static_cast<uint8_t>(stroke), static_cast<uint8_t>(headR));
  }
  if (wrong >= 2) bar(headCx - stroke / 2, bodyTop, stroke, bodyLen);
  const int armY = bodyTop + bodyLen / 3;
  if (wrong >= 3) limbLine(headCx, armY, headCx - limb, armY + limb / 2, stroke);
  if (wrong >= 4) limbLine(headCx, armY, headCx + limb, armY + limb / 2, stroke);
  if (wrong >= 5) limbLine(headCx, bodyBottom, headCx - limb, bodyBottom + limb, stroke);
  if (wrong >= 6) limbLine(headCx, bodyBottom, headCx + limb, bodyBottom + limb, stroke);

  int handR = stroke + 2;
  if (handR > limb / 4) handR = limb / 4;
  if (handR < 2) handR = 2;
  const int handY = armY + limb / 2;
  if (wrong >= 7) disc(headCx - limb, handY, handR);
  if (wrong >= 8) disc(headCx + limb, handY, handR);

  const int footLen = limb / 2;
  const int footY = bodyBottom + limb - stroke / 2;
  if (wrong >= 9) bar(headCx - limb - footLen, footY, footLen + stroke / 2, stroke);
  if (wrong >= 10) bar(headCx + limb - stroke / 2, footY, footLen + stroke / 2, stroke);

  int eyeR = stroke * 2 / 3;
  if (eyeR < 2) eyeR = 2;
  const int eyeY = headCy - headR / 6;
  const int eyeDx = headR / 3;
  if (wrong >= 11) disc(headCx - eyeDx, eyeY, eyeR);
  if (wrong >= 12) disc(headCx + eyeDx, eyeY, eyeR);
}

void drawWord(const ui::Rect& area) {
  const int length = static_cast<int>(game.length);
  if (length <= 0) return;
  const int gap = 6;
  int slot = (area.w - (length - 1) * gap) / length;
  if (slot > 40) slot = 40;
  if (slot < 8) slot = 8;
  const int total = length * slot + (length - 1) * gap;
  const int left = area.x + (area.w - total) / 2;
  const int ruleY = area.y + area.h - 3;
  for (int i = 0; i < length; ++i) {
    const int x = left + i * (slot + gap);
    ui::fill(ui::Rect{x, ruleY, slot, 3}, DSN_COLOR_BLACK);
    if (!hm::revealed(game, i)) continue;
    char letter[2] = {game.word[i], '\0'};
    ui::text(ui::Rect{x, area.y, slot, area.h - 6}, letter, DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
  }
}

// ---- Menu, board, result, how-to ------------------------------------------

bool menuChoose(const int row) {
  const int previous = menuSelected;
  menuSelected = row;
  switch (row) {
    case 0:
      beginGame();
      return true;
    case 1:
      if (categoryCount <= 1) return previous != row;
      selectedCategory = (selectedCategory + 1) % categoryCount;
      return true;
    default:
      howToPage = 0;
      screen = hm::Screen::HowTo;
      return true;
  }
}

void drawMenu() {
  dsn_clear();
  const int w = ui::width();
  const int m = margin();
  const int lhTitle = ui::lineHeight(DSN_FONT_TITLE);
  const int lhBody = ui::lineHeight(DSN_FONT_BODY);
  const int lhSmall = ui::lineHeight(DSN_FONT_SMALL);
  ui::text(ui::Rect{0, 12, w, lhTitle}, "HANGMAN", DSN_FONT_TITLE);

  ui::Str<64> status;
  const int played = hm::played(record);
  if (played > 0) {
    status.add(record.won).add(" OF ").add(played).add(" GOT");
  } else if (fallback) {
    status.add("NO WORD LISTS ON THE CARD");
  } else {
    status.add("PICK A WORD LIST");
  }
  const int statusY = 12 + lhTitle + 4;
  const int statusH = lhSmall + 2;
  ui::text(ui::Rect{m, statusY, w - 2 * m, statusH}, status.c_str(), DSN_FONT_SMALL);

  const int areaTop = statusY + statusH + 10;
  const int rowH = lhBody + 28;
  const int gap = 14;
  const int total = 3 * rowH + 2 * gap;
  int y = emblem_above(areaTop, bottomY(), total);
  for (int i = 0; i < 3; ++i) {
    const ui::Rect r{m, y, w - 2 * m, rowH};
    menuRows[i] = r;
    const bool sel = i == menuSelected;
    if (sel) roundRect(r, DSN_COLOR_LIGHT_GRAY, 12);
    ui::frame(r, DSN_COLOR_BLACK, sel ? 3 : 2, 12);
    ui::Str<64> label;
    if (i == 0) {
      label.add("PLAY");
    } else if (i == 1) {
      label.add("WORD LIST: ").add(categories[selectedCategory].name);
    } else {
      label.add("HOW TO PLAY");
    }
    ui::text(r, label.c_str(), DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
    y += rowH + gap;
  }
  ui::hints("Exit\nSelect\nUp\nDown");
  dsn_refresh();
}

void layoutBoard() {
  const int w = ui::width();
  const int m = margin();
  const int top = topY();
  const int bottom = bottomY();
  const int lhBody = ui::lineHeight(DSN_FONT_BODY);
  const int lhSmall = ui::lineHeight(DSN_FONT_SMALL);

  int keySize = (w - 2 * m - (kKeysPerRow - 1) * kKeyGap) / kKeysPerRow;
  const int wordH = lhBody + 16;
  const int missH = lhSmall + 8;
  const int gaps = 8 * 3;
  const int galMin = 100;
  int maxByH = (bottom - top - wordH - missH - gaps - galMin - (kKeyRows - 1) * kRowGap) / kKeyRows;
  if (maxByH < 20) maxByH = 20;
  if (keySize > maxByH) keySize = maxByH;
  if (keySize > 60) keySize = 60;
  if (keySize < 20) keySize = 20;

  lay.keySize = keySize;
  lay.keyboardW = kKeysPerRow * keySize + (kKeysPerRow - 1) * kKeyGap;
  lay.keyboardH = kKeyRows * keySize + (kKeyRows - 1) * kRowGap;
  lay.keyboardX = (w - lay.keyboardW) / 2;
  lay.keyboardY = bottom - lay.keyboardH;
  lay.missH = missH;
  lay.missY = lay.keyboardY - 8 - missH;
  lay.wordH = wordH;
  lay.wordY = lay.missY - 8 - wordH;

  const int gallowsBottom = lay.wordY - 8;
  const int gallowsAvail = gallowsBottom - top;
  int gh = gallowsAvail < 240 ? gallowsAvail : 240;
  if (gh < 40) gh = gallowsAvail;
  int gw = w * 2 / 3;
  if (gw > gh * 4 / 3) gw = gh * 4 / 3;
  if (gw < 60) gw = 60;
  if (gw > w - 2 * m) gw = w - 2 * m;
  const int gx = (w - gw) / 2;
  const int gy = top + (gallowsAvail - gh) / 2;
  lay.gallows = ui::Rect{gx, gy, gw, gh};
}

ui::Rect keyRect(const int index) {
  if (index < 0 || index >= hm::kAlphabet) return ui::Rect{0, 0, 0, 0};
  const int row = index / kKeysPerRow;
  const int column = index % kKeysPerRow;
  int onRow = hm::kAlphabet - row * kKeysPerRow;
  if (onRow > kKeysPerRow) onRow = kKeysPerRow;
  const int rowW = onRow * lay.keySize + (onRow - 1) * kKeyGap;
  const int rowLeft = lay.keyboardX + (lay.keyboardW - rowW) / 2;
  return ui::Rect{rowLeft + column * (lay.keySize + kKeyGap), lay.keyboardY + row * (lay.keySize + kRowGap),
                  lay.keySize, lay.keySize};
}

int keyAt(const int x, const int y) {
  for (int i = 0; i < hm::kAlphabet; ++i) {
    if (keyRect(i).contains(x, y)) return i;
  }
  return -1;
}

void drawBoard() {
  layoutBoard();
  dsn_clear();
  const int w = ui::width();
  const int m = margin();
  const char* categoryName =
      (currentCategory >= 0 && currentCategory < categoryCount) ? categories[currentCategory].name : "HANGMAN";
  ui::Str<24> lives;
  lives.add(hm::livesLeft(game)).add(" LEFT");
  header(categoryName, lives.c_str());

  drawGallows(lay.gallows, static_cast<int>(game.wrong));
  drawWord(ui::Rect{m, lay.wordY, w - 2 * m, lay.wordH});

  char wrong[hm::kAlphabet + 1];
  ui::Str<48> missLine;
  if (hm::wrongLetters(game, wrong) > 0) {
    missLine.add("MISSES: ").add(wrong);
  } else {
    missLine.add("TAP A LETTER OR USE THE BUTTONS");
  }
  ui::text(ui::Rect{m, lay.missY, w - 2 * m, lay.missH}, missLine.c_str(), DSN_FONT_SMALL);

  for (int i = 0; i < hm::kAlphabet; ++i) {
    const char letter = static_cast<char>('A' + i);
    const ui::Rect box = keyRect(i);
    const bool spent = hm::asked(game, letter);
    if (spent) ui::fill(box, DSN_COLOR_LIGHT_GRAY);
    const uint8_t width = i == cursor ? 3 : (spent ? 1 : 2);
    ui::frame(box, DSN_COLOR_BLACK, width, 4);
    char text[2] = {letter, '\0'};
    ui::text(box, text, DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, spent ? 0 : DSN_TEXT_BOLD);
  }
  ui::hints("Menu\nGuess\nPrev\nNext");
  dsn_refresh();
}

void drawHowTo() {
  dsn_clear();
  const int w = ui::width();
  const int m = margin();
  const int lhBody = ui::lineHeight(DSN_FONT_BODY);
  ui::Str<16> progress;
  progress.add(howToPage + 1).add("/").add(kHowToPages);
  header("HOW TO PLAY", progress.c_str());

  const int top = topY();
  const int bottom = bottomY();
  const int btnH = lhBody + 24;
  const int btnW = 200;
  const int btnX = (w - btnW) / 2;
  const int btnY = bottom - btnH;
  nextRect = ui::Rect{btnX, btnY, btnW, btnH};

  const int textY = top + 12;
  const int textH = lhBody * 4;
  ui::text(ui::Rect{m + 8, textY, w - 2 * m - 16, textH}, kHowTo[howToPage], DSN_FONT_BODY, DSN_ALIGN_CENTER, 4, 0);

  const int gallowsTop = textY + textH + 12;
  const int gallowsAvail = btnY - 12 - gallowsTop;
  int gh = gallowsAvail < 240 ? gallowsAvail : 240;
  if (gh < 40) gh = gallowsAvail;
  int gw = w * 2 / 3;
  if (gw > gh * 4 / 3) gw = gh * 4 / 3;
  if (gw < 60) gw = 60;
  if (gw > w - 2 * m) gw = w - 2 * m;
  if (gh > 0 && gw > 0) {
    const ui::Rect gallows{(w - gw) / 2, gallowsTop + (gallowsAvail - gh) / 2, gw, gh};
    drawGallows(gallows, howToPage == 0 ? 0 : hm::kMaxWrong);
  }

  roundRect(nextRect, DSN_COLOR_WHITE, 12);
  ui::frame(nextRect, DSN_COLOR_BLACK, 2, 12);
  ui::text(nextRect, howToPage + 1 < kHowToPages ? "NEXT" : "GOT IT", DSN_FONT_BODY, DSN_ALIGN_CENTER, 1,
           DSN_TEXT_BOLD);
  ui::hints("Menu\nNext\nBack\nNext");
  dsn_refresh();
}

void layoutResult() {
  const int w = ui::width();
  const int m = margin();
  const int bottom = bottomY();
  const int lhBody = ui::lineHeight(DSN_FONT_BODY);
  const int btnH = lhBody + 24;
  const int gap = 12;
  const int btnW = (w - 2 * m - gap) / 2;
  const int btnY = bottom - btnH;
  againRect = ui::Rect{m, btnY, btnW, btnH};
  doneRect = ui::Rect{m + btnW + gap, btnY, btnW, btnH};
}

void drawResult() {
  layoutResult();
  dsn_clear();
  const int w = ui::width();
  const int m = margin();
  const int lhTitle = ui::lineHeight(DSN_FONT_TITLE);
  const int lhSmall = ui::lineHeight(DSN_FONT_SMALL);
  ui::Str<24> score;
  score.add(record.won).add(" OF ").add(hm::played(record));
  header(hm::headline(game.outcome), score.c_str());

  const char* categoryName =
      (currentCategory >= 0 && currentCategory < categoryCount) ? categories[currentCategory].name : "HANGMAN";
  int y = topY() + 4;
  ui::text(ui::Rect{m, y, w - 2 * m, lhSmall + 2}, categoryName, DSN_FONT_SMALL);
  y += lhSmall + 8;
  ui::text(ui::Rect{m, y, w - 2 * m, lhTitle}, game.word, DSN_FONT_TITLE, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
  y += lhTitle + 12;

  const int gallowsAvail = againRect.y - 12 - y;
  int gh = gallowsAvail < 240 ? gallowsAvail : 240;
  if (gh < 40) gh = gallowsAvail;
  int gw = w * 2 / 3;
  if (gw > gh * 4 / 3) gw = gh * 4 / 3;
  if (gw < 60) gw = 60;
  if (gw > w - 2 * m) gw = w - 2 * m;
  if (gh > 0 && gw > 0) {
    const ui::Rect gallows{(w - gw) / 2, y + (gallowsAvail - gh) / 2, gw, gh};
    drawGallows(gallows, static_cast<int>(game.wrong));
  }

  roundRect(againRect, DSN_COLOR_LIGHT_GRAY, 12);
  ui::frame(againRect, DSN_COLOR_BLACK, 2, 12);
  ui::text(againRect, "PLAY AGAIN", DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
  roundRect(doneRect, DSN_COLOR_WHITE, 12);
  ui::frame(doneRect, DSN_COLOR_BLACK, 2, 12);
  ui::text(doneRect, "DONE", DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
  ui::hints("Menu\nAgain\n\n");
  dsn_refresh();
}

// ---- Input -----------------------------------------------------------------

bool applyGuess(const int index) {
  if (index < 0 || index >= hm::kAlphabet) return false;
  const char letter = static_cast<char>('A' + index);
  const hm::Guess result = hm::guess(game, letter);
  if (result == hm::Guess::Rejected) return false;
  cursor = index;
  if (hm::over(game)) {
    hm::record(record, game.outcome);
    screen = hm::Screen::Result;
  }
  return true;
}

void advanceHowTo() {
  if (howToPage + 1 < kHowToPages) {
    ++howToPage;
  } else {
    screen = hm::Screen::Categories;
  }
}

void draw() {
  switch (screen) {
    case hm::Screen::Categories: drawMenu(); break;
    case hm::Screen::HowTo: drawHowTo(); break;
    case hm::Screen::Board: drawBoard(); break;
    case hm::Screen::Result: drawResult(); break;
  }
}

}  // namespace

int main() {
  dsn_random_bytes(&randomState, sizeof randomState);
  loadCategories();
  bool needDraw = true;
  for (;;) {
    if (needDraw) draw();
    needDraw = false;
    const uint32_t ev = dsn_wait_event();
    const uint32_t type = DSN_EV_TYPE(ev);
    const int x = static_cast<int>(DSN_EV_X(ev));
    const int y = static_cast<int>(DSN_EV_Y(ev));

    if (type == DSN_EV_BACK) {
      if (hm::leavesApp(screen)) return 0;
      screen = hm::back(screen);
      needDraw = true;
      continue;
    }

    switch (screen) {
      case hm::Screen::Categories:
        if (type == DSN_EV_PREV) {
          menuSelected = (menuSelected + 2) % 3;
          needDraw = true;
        } else if (type == DSN_EV_NEXT) {
          menuSelected = (menuSelected + 1) % 3;
          needDraw = true;
        } else if (type == DSN_EV_CONFIRM) {
          needDraw = menuChoose(menuSelected);
        } else if (type == DSN_EV_TAP) {
          for (int i = 0; i < 3; ++i) {
            if (menuRows[i].contains(x, y)) {
              needDraw = menuChoose(i);
              break;
            }
          }
        }
        break;

      case hm::Screen::HowTo:
        if (type == DSN_EV_PREV) {
          if (howToPage > 0) {
            --howToPage;
            needDraw = true;
          }
        } else if (type == DSN_EV_CONFIRM || type == DSN_EV_NEXT) {
          advanceHowTo();
          needDraw = true;
        } else if (type == DSN_EV_TAP) {
          if (nextRect.contains(x, y)) {
            advanceHowTo();
            needDraw = true;
          }
        }
        break;

      case hm::Screen::Board:
        if (type == DSN_EV_CONFIRM) {
          needDraw = applyGuess(cursor);
        } else if (type == DSN_EV_PREV) {
          cursor = (cursor + hm::kAlphabet - 1) % hm::kAlphabet;
          needDraw = true;
        } else if (type == DSN_EV_NEXT) {
          cursor = (cursor + 1) % hm::kAlphabet;
          needDraw = true;
        } else if (type == DSN_EV_TAP) {
          const int key = keyAt(x, y);
          if (key >= 0) needDraw = applyGuess(key);
        }
        break;

      case hm::Screen::Result:
        if (type == DSN_EV_CONFIRM) {
          playAgain();
          needDraw = screen == hm::Screen::Board;
        } else if (type == DSN_EV_TAP) {
          if (againRect.contains(x, y)) {
            playAgain();
            needDraw = screen == hm::Screen::Board;
          } else if (doneRect.contains(x, y)) {
            screen = hm::Screen::Categories;
            needDraw = true;
          }
        }
        break;
    }
  }
}
