// Five Letters for CrossDeck. The rules and data formats are CrossRetro's,
// renamed; this file draws the menu, game, calendar archive and how-to
// screens, and reads taps and buttons. GPL-3.0-or-later.
#include "deckpp.h"
#include "emblem.h"
#include "logic.h"
#include "words.h"

namespace wl = fiveletters;

namespace {

// Local copies of FiveLettersCore's date arithmetic so the app does not depend on
// a file-scope initializer in the rules file, which the runtime's start-up
// code does not run.
long daysFromCivilLocal(int y, const int m, const int d) {
  y -= m <= 2 ? 1 : 0;
  const long era = (y >= 0 ? y : y - 399) / 400;
  const long yoe = y - era * 400;
  const long doy = (153L * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const long doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + doe - 719468;
}

long launchLocal() { return daysFromCivilLocal(2021, 6, 19); }

int dayIndexOf(const int year, const int month, const int day) {
  return static_cast<int>(daysFromCivilLocal(year, month, day) - launchLocal());
}

void dateOfDayOf(const int index, int& year, int& month, int& day) {
  const long z = index + launchLocal() + 719468;
  const long era = (z >= 0 ? z : z - 146096) / 146097;
  const long doe = z - era * 146097;
  const long yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  const long doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  const long mp = (5 * doy + 2) / 153;
  day = static_cast<int>(doy - (153 * mp + 2) / 5 + 1);
  month = static_cast<int>(mp < 10 ? mp + 3 : mp - 9);
  year = static_cast<int>(yoe + era * 400 + (month <= 2 ? 1 : 0));
}

constexpr int kResultsDays = 4096;
constexpr int kFallbackDay = 1927;  // 2026-09-28, used when the clock is unset
constexpr uint32_t kSaveMagic = 0x57444C47u;  // WDLG
constexpr uint8_t kSaveVersion = 1;
constexpr int kTileGap = 8;
constexpr int kKeyGap = 6;
constexpr int kMaxTile = 60;
constexpr int kMaxKeyH = 74;
constexpr int kKeys = 28;

constexpr char kCardAnswersPath[] = "/Games/fiveletters/answers.bin";
constexpr char kCardWordsPath[] = "/Games/fiveletters/words.bin";

const char* const kMonths[12] = {"JAN", "FEB", "MAR", "APR", "MAY", "JUN",
                                 "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"};
const char* const kWeekdays[7] = {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};
const char kRow0[] = "QWERTYUIOP";
const char kRow1[] = "ASDFGHJKL";
const char kRow2[] = "ZXCVBNM";

const char* const kHowTo[3] = {
    "SIX GUESSES FOR ONE WORD. TYPE A FIVE-LETTER WORD AND PRESS OK. EACH LETTER IS THEN MARKED.",
    "THE MARKS: RIGHT LETTER IN THE RIGHT PLACE IS BLACK. RIGHT LETTER IN THE WRONG PLACE HAS A HEAVY "
    "BORDER AND A DOT. NOT IN THE WORD IS GREY.",
    "TAP A KEY, OR USE PREV AND NEXT TO PICK A KEY AND SELECT TO PRESS IT. A NEW WORD EVERY DAY; PAST "
    "DAYS ARE IN THE ARCHIVE.",
};

enum class Screen : uint8_t { Menu, Game, HowTo, Archive };

struct SavedGame {
  uint32_t magic;
  uint8_t version;
  uint8_t pad[3];
  int32_t day;
  char answer[5];
  uint8_t guesses;
  uint8_t status;
  char rows[wl::kRows][wl::kLetters];
};

struct Stats {
  int played;
  int won;
  int streak;
  int wins[wl::kRows];
};

fiveletters::Game game = {};
uint8_t results[kResultsDays] = {};
bool usingCardAnswers = false;
int cardWordCount = 0;
int todayCached = kFallbackDay;
int newestDayCached = kFallbackDay;

Screen screen = Screen::Menu;
int menuSelected = 0;
int howToPage = 0;
int keyCursor = 0;
int resultCursor = 0;
int calYear = 2026;
int calMonth = 9;
int calCursor = 28;
const char* message = nullptr;

ui::Rect menuRows[3] = {};
ui::Rect howNextRect = {};
ui::Rect resultArchiveRect = {};
ui::Rect resultNextRect = {};
ui::Rect calPrevRect = {};
ui::Rect calNextRect = {};
ui::Rect calCells[42] = {};
uint8_t calDays[42] = {};

int gridX = 0;
int gridY = 0;
int gridBottom = 0;
int tileSize = 0;
int kbY = 0;
int keyW = 0;
int keyH = 0;
int keyWide = 0;
int rowLeft[3] = {};
bool canNextNow = false;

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

void formatDayShort(const int day, ui::Str<24>& out) {
  int y = 0;
  int m = 0;
  int d = 0;
  dateOfDayOf(day, y, m, d);
  out.add(kMonths[m - 1]).add(" ").add(d);
}

void formatDayLong(const int day, ui::Str<32>& out) {
  int y = 0;
  int m = 0;
  int d = 0;
  dateOfDayOf(day, y, m, d);
  out.add(d).add(" ").add(kMonths[m - 1]).add(" ").add(y);
}

// ---- Word data ---------------------------------------------------------------

int computeToday() {
  const int32_t now = dsn_time();
  if (now <= 0) return kFallbackDay;
  const int32_t days = now / 86400;
  if (days < 0) return kFallbackDay;
  return dayIndexOf(1970, 1, 1) + static_cast<int>(days);
}

bool validLetters5(const char* w) {
  for (int i = 0; i < wl::kLetters; ++i) {
    if (w[i] < 'A' || w[i] > 'Z') return false;
  }
  return true;
}

bool cardSlotAt(const char* path, const int index, char out[wl::kLetters]) {
  if (index < 0) return false;
  const int got = dsn_fs_read_at(path, ui::len(path), static_cast<uint32_t>(index) * wl::kLetters, out,
                                 wl::kLetters);
  return got == wl::kLetters;
}

// Number of whole five-byte slots in a card file, found by exponential probing
// then binary search, since the SDK has no file-size call.
int cardSlotCount(const char* path) {
  char tmp[wl::kLetters];
  if (!cardSlotAt(path, 0, tmp)) return 0;
  int lo = 0;
  int hi = 1;
  while (hi < 1000000 && cardSlotAt(path, hi, tmp)) {
    lo = hi;
    hi *= 2;
  }
  while (lo + 1 < hi) {
    const int mid = lo + (hi - lo) / 2;
    if (cardSlotAt(path, mid, tmp)) {
      lo = mid;
    } else {
      hi = mid;
    }
  }
  return lo + 1;
}

bool rawCardAnswer(const int day, char out[wl::kLetters + 1]) {
  char tmp[wl::kLetters];
  if (!cardSlotAt(kCardAnswersPath, day, tmp) || !validLetters5(tmp)) return false;
  for (int i = 0; i < wl::kLetters; ++i) out[i] = tmp[i];
  out[wl::kLetters] = '\0';
  return true;
}

void initData() {
  todayCached = computeToday();
  usingCardAnswers = false;
  newestDayCached = todayCached;

  const int answerSlots = cardSlotCount(kCardAnswersPath);
  if (answerSlots > 0) {
    char tmp[wl::kLetters + 1];
    int last = answerSlots - 1;
    if (last > todayCached) last = todayCached;
    int lower = last - 400;
    if (lower < 0) lower = 0;
    for (int day = last; day >= lower; --day) {
      if (rawCardAnswer(day, tmp)) {
        usingCardAnswers = true;
        newestDayCached = day;
        break;
      }
    }
  }

  char tmp[wl::kLetters];
  cardWordCount = cardSlotCount(kCardWordsPath);
  if (cardWordCount > 0 && !cardSlotAt(kCardWordsPath, 0, tmp)) cardWordCount = 0;
}

bool dayAvailable(const int day) {
  if (day < 0 || day > newestDayCached) return false;
  if (usingCardAnswers) {
    char tmp[wl::kLetters + 1];
    return rawCardAnswer(day, tmp);
  }
  return true;
}

bool answerForDay(const int day, char out[wl::kLetters + 1]) {
  if (!dayAvailable(day)) return false;
  if (usingCardAnswers) return rawCardAnswer(day, out);
  int index = day % fivelettersapp::kAnswerCount;
  if (index < 0) index += fivelettersapp::kAnswerCount;
  for (int i = 0; i < wl::kLetters; ++i) out[i] = fivelettersapp::kAnswerWords[index * wl::kLetters + i];
  out[wl::kLetters] = '\0';
  return true;
}

int compareWord5(const char* a, const char* b) {
  for (int i = 0; i < wl::kLetters; ++i) {
    if (a[i] < b[i]) return -1;
    if (a[i] > b[i]) return 1;
  }
  return 0;
}

bool isWordCb(void*, const char* word) {
  if (cardWordCount > 0) {
    int lo = 0;
    int hi = cardWordCount;
    while (lo < hi) {
      const int mid = lo + (hi - lo) / 2;
      char w[wl::kLetters];
      if (!cardSlotAt(kCardWordsPath, mid, w)) return false;
      const int cmp = compareWord5(w, word);
      if (cmp == 0) return true;
      if (cmp < 0) {
        lo = mid + 1;
      } else {
        hi = mid;
      }
    }
    return false;
  }
  return wl::isWord(fivelettersapp::kGuessWords, fivelettersapp::kGuessCount, word);
}

bool alwaysWordCb(void*, const char*) { return true; }

// ---- Results and saved games -------------------------------------------------

void loadResults() {
  int got = store::load("results.bin", results, kResultsDays);
  if (got < 0) got = 0;
  for (int i = got; i < kResultsDays; ++i) results[i] = 0;
}

void saveResults() { store::save("results.bin", results, kResultsDays); }

uint8_t resultRaw(const int day) {
  if (day < 0 || day >= kResultsDays) return 0;
  return results[day];
}

uint8_t resultLower(const int day) { return static_cast<uint8_t>(resultRaw(day) & 0x7Fu); }

bool isFinished(const uint8_t value) {
  const uint8_t v = static_cast<uint8_t>(value & 0x7Fu);
  return (v >= 1 && v <= wl::kRows) || v == wl::kLost;
}

void putResultDay(const int day, const uint8_t value) {
  if (day < 0 || day >= kResultsDays) return;
  results[day] = value;
  saveResults();
}

Stats computeStats(const int today) {
  Stats stats = {};
  for (int day = 0; day < kResultsDays; ++day) {
    const uint8_t r = results[day];
    if ((r & wl::kOnTheDay) == 0) continue;
    const uint8_t v = static_cast<uint8_t>(r & 0x7Fu);
    if (v >= 1 && v <= wl::kRows) {
      ++stats.played;
      ++stats.won;
      ++stats.wins[v - 1];
    } else if (v == wl::kLost) {
      ++stats.played;
    }
  }
  int day = today;
  const uint8_t todayRaw = resultRaw(day);
  const uint8_t todayVal = static_cast<uint8_t>(todayRaw & 0x7Fu);
  const bool todayWon =
      (todayRaw & wl::kOnTheDay) != 0 && todayVal >= 1 && todayVal <= wl::kRows;
  if (!todayWon) {
    if (todayVal == wl::kLost) return stats;
    --day;
  }
  while (day >= 0) {
    const uint8_t r = resultRaw(day);
    const uint8_t v = static_cast<uint8_t>(r & 0x7Fu);
    if ((r & wl::kOnTheDay) == 0 || v < 1 || v > wl::kRows) break;
    ++stats.streak;
    --day;
  }
  return stats;
}

void gameFileName(const int day, char* out, const unsigned cap) {
  ui::Str<24> name;
  name.add("d").add(day).add(".bin");
  deck_copy(out, cap, name.c_str());
}

void saveGame() {
  if (game.day() < 0) return;
  SavedGame saved = {};
  saved.magic = kSaveMagic;
  saved.version = kSaveVersion;
  saved.day = game.day();
  for (int i = 0; i < wl::kLetters; ++i) saved.answer[i] = game.answer()[i];
  saved.guesses = static_cast<uint8_t>(game.guesses());
  saved.status = static_cast<uint8_t>(game.status());
  for (int r = 0; r < game.guesses() && r < wl::kRows; ++r) {
    for (int c = 0; c < wl::kLetters; ++c) saved.rows[r][c] = game.guess(r)[c];
  }
  char name[24];
  gameFileName(game.day(), name, sizeof name);
  store::save(name, &saved, sizeof saved);
}

bool loadGameForDay(const int day, const char* answer) {
  char name[24];
  gameFileName(day, name, sizeof name);
  SavedGame saved = {};
  if (store::load(name, &saved, sizeof saved) != static_cast<int>(sizeof saved)) return false;
  if (saved.magic != kSaveMagic || saved.version != kSaveVersion || saved.day != day) return false;
  for (int i = 0; i < wl::kLetters; ++i) {
    if (saved.answer[i] != answer[i]) return false;
  }
  if (saved.guesses > wl::kRows) return false;
  wl::Game loaded = {};
  loaded.start(day, answer);
  for (int r = 0; r < saved.guesses; ++r) {
    if (loaded.over()) return false;
    for (int c = 0; c < wl::kLetters; ++c) {
      const char ch = saved.rows[r][c];
      if (ch < 'A' || ch > 'Z') return false;
      loaded.type(ch);
    }
    const wl::Game::Submit res = loaded.submit(alwaysWordCb, nullptr);
    if (res == wl::Game::Submit::Short || res == wl::Game::Submit::NotAWord ||
        res == wl::Game::Submit::Over) {
      return false;
    }
  }
  game = loaded;
  return true;
}

int nextUnfinished() {
  if (newestDayCached < 0) return -1;
  int lower = newestDayCached - 2000;
  if (lower < 0) lower = 0;
  for (int day = newestDayCached; day >= lower; --day) {
    if (!dayAvailable(day)) continue;
    if (!isFinished(resultRaw(day))) return day;
  }
  return -1;
}

void updateResultOnOpen(const int day) {
  if (day < 0 || day >= kResultsDays) return;
  if (results[day] == 0) {
    const uint8_t onTheDay = day == todayCached ? wl::kOnTheDay : 0;
    putResultDay(day, static_cast<uint8_t>(wl::kStarted | onTheDay));
  }
}

bool openDay(const int day) {
  char answer[wl::kLetters + 1];
  if (!answerForDay(day, answer)) return false;
  if (!loadGameForDay(day, answer)) {
    game = wl::Game{};
    game.start(day, answer);
  }
  message = nullptr;
  keyCursor = 0;
  resultCursor = 0;
  updateResultOnOpen(day);
  screen = Screen::Game;
  return true;
}

// ---- Game layout and drawing -------------------------------------------------

void layoutBoard() {
  const int w = ui::width();
  const int m = margin();
  const int top = topY();
  const int bottom = bottomY();
  const int lhSmall = ui::lineHeight(DSN_FONT_SMALL);
  const int messageH = lhSmall + 4;
  gridY = top + messageH + 4;

  const int minKeyH = 34;
  const int keyMinH = 3 * minKeyH + 2 * kKeyGap;
  const int tileAvail = bottom - gridY - 12 - keyMinH;
  const int tileByW = (w - 2 * m - 4 * kTileGap) / 5;
  const int tileByH = (tileAvail - 5 * kTileGap) / 6;
  tileSize = kMaxTile;
  if (tileByW < tileSize) tileSize = tileByW;
  if (tileByH < tileSize) tileSize = tileByH;
  if (tileSize < 18) tileSize = 18;

  const int gridW = 5 * tileSize + 4 * kTileGap;
  gridX = (w - gridW) / 2;
  gridBottom = gridY + 6 * tileSize + 5 * kTileGap;

  const int kbMinTop = gridBottom + 12;
  const int kbAvail = bottom - kbMinTop;
  int kh = (kbAvail - 2 * kKeyGap) / 3;
  if (kh > kMaxKeyH) kh = kMaxKeyH;
  if (kh < 24) kh = 24;
  keyH = kh;
  const int kbH = 3 * keyH + 2 * kKeyGap;
  kbY = kbMinTop + (kbAvail - kbH) / 2;
  if (kbY < kbMinTop) kbY = kbMinTop;

  keyW = (w - 2 * m - 9 * kKeyGap) / 10;
  if (keyW < 18) keyW = 18;
  keyWide = keyW * 3 / 2 + kKeyGap / 2;
  for (int row = 0; row < 3; ++row) {
    const int n = row == 0 ? 10 : (row == 1 ? 9 : 7);
    const int width = n * keyW + (n - 1) * kKeyGap + (row == 2 ? 2 * (keyWide + kKeyGap) : 0);
    rowLeft[row] = m + (w - 2 * m - width) / 2;
  }
}

ui::Rect tileRect(const int row, const int col) {
  return ui::Rect{gridX + col * (tileSize + kTileGap), gridY + row * (tileSize + kTileGap), tileSize, tileSize};
}

char slotChar(const int slot) {
  if (slot >= 0 && slot < 10) return kRow0[slot];
  if (slot >= 10 && slot < 19) return kRow1[slot - 10];
  if (slot == 19) return '\n';
  if (slot >= 20 && slot < 27) return kRow2[slot - 20];
  if (slot == 27) return '\b';
  return 0;
}

ui::Rect keySlotRect(const int slot) {
  if (slot < 0 || slot >= kKeys) return ui::Rect{0, 0, 0, 0};
  if (slot < 10) {
    return ui::Rect{rowLeft[0] + slot * (keyW + kKeyGap), kbY, keyW, keyH};
  }
  if (slot < 19) {
    const int i = slot - 10;
    return ui::Rect{rowLeft[1] + i * (keyW + kKeyGap), kbY + keyH + kKeyGap, keyW, keyH};
  }
  const int rowY = kbY + 2 * (keyH + kKeyGap);
  if (slot == 19) return ui::Rect{rowLeft[2], rowY, keyWide, keyH};
  if (slot < 27) {
    const int i = slot - 20;
    const int start = rowLeft[2] + keyWide + kKeyGap;
    return ui::Rect{start + i * (keyW + kKeyGap), rowY, keyW, keyH};
  }
  const int lastLetterX = rowLeft[2] + keyWide + kKeyGap + 6 * (keyW + kKeyGap);
  return ui::Rect{lastLetterX + keyW + kKeyGap, rowY, keyWide, keyH};
}

int keyAt(const int x, const int y) {
  for (int slot = 0; slot < kKeys; ++slot) {
    if (keySlotRect(slot).contains(x, y)) return slot;
  }
  return -1;
}

void drawCell(const ui::Rect& box, const char letter, const wl::Mark mark, const uint8_t font) {
  const char text[2] = {letter, '\0'};
  switch (mark) {
    case wl::Mark::Empty:
      ui::frame(box, DSN_COLOR_BLACK, 1, 4);
      if (letter != '\0') ui::text(box, text, font, DSN_ALIGN_CENTER, 1, 0);
      return;
    case wl::Mark::Typed:
      ui::frame(box, DSN_COLOR_BLACK, 2, 4);
      ui::text(box, text, font, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
      return;
    case wl::Mark::Absent:
      ui::fill(box, DSN_COLOR_LIGHT_GRAY);
      ui::text(box, text, font, DSN_ALIGN_CENTER, 1, 0);
      return;
    case wl::Mark::Present: {
      ui::frame(box, DSN_COLOR_BLACK, 3, 4);
      const int dot = box.w >= 48 ? 10 : 7;
      roundRect(ui::Rect{box.x + box.w - dot - 4, box.y + 4, dot, dot}, DSN_COLOR_BLACK,
                static_cast<uint8_t>(dot / 2));
      ui::text(box, text, font, DSN_ALIGN_CENTER, 1, 0);
      return;
    }
    case wl::Mark::Correct:
      ui::fill(box, DSN_COLOR_BLACK);
      ui::text(box, text, font, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD | DSN_TEXT_INVERTED);
      return;
  }
}

void drawKey(const int slot) {
  const ui::Rect box = keySlotRect(slot);
  const char key = slotChar(slot);
  if (key == '\n') {
    const bool enabled = game.typed() == wl::kLetters && !game.over();
    if (enabled) {
      roundRect(box, DSN_COLOR_BLACK, 6);
      ui::text(box, "OK", DSN_FONT_SMALL, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD | DSN_TEXT_INVERTED);
    } else {
      roundRect(box, DSN_COLOR_LIGHT_GRAY, 6);
      ui::frame(box, DSN_COLOR_BLACK, 1, 4);
      ui::text(box, "OK", DSN_FONT_SMALL, DSN_ALIGN_CENTER, 1, 0);
    }
  } else if (key == '\b') {
    ui::frame(box, DSN_COLOR_BLACK, 2, 4);
    ui::text(box, "DEL", DSN_FONT_SMALL, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
  } else {
    const wl::Mark mark = game.key(key);
    if (mark == wl::Mark::Empty) {
      ui::frame(box, DSN_COLOR_BLACK, 1, 4);
      const char text[2] = {key, '\0'};
      ui::text(box, text, DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
    } else {
      drawCell(box, key, mark, DSN_FONT_BODY);
    }
  }
  if (slot == keyCursor) {
    ui::frame(ui::Rect{box.x - 2, box.y - 2, box.w + 4, box.h + 4}, DSN_COLOR_BLACK, 2, 6);
  }
}

void drawButton(const ui::Rect& r, const char* label, const bool selected, const bool enabled) {
  if (!enabled) {
    roundRect(r, DSN_COLOR_LIGHT_GRAY, 12);
    ui::frame(r, DSN_COLOR_BLACK, 1, 12);
    ui::text(r, label, DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, 0);
    return;
  }
  roundRect(r, selected ? DSN_COLOR_LIGHT_GRAY : DSN_COLOR_WHITE, 12);
  ui::frame(r, DSN_COLOR_BLACK, selected ? 3 : 2, 12);
  ui::text(r, label, DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
}

void drawKeyboard() {
  for (int slot = 0; slot < kKeys; ++slot) drawKey(slot);
}

void drawResultFooter() {
  const int w = ui::width();
  const int m = margin();
  const int bottom = bottomY();
  const int lhBody = ui::lineHeight(DSN_FONT_BODY);
  const int lhTitle = ui::lineHeight(DSN_FONT_TITLE);
  int btnH = lhBody + 24;
  if (btnH < 40) btnH = 40;
  const int btnY = bottom - btnH;
  const int areaTop = gridBottom + 12;
  canNextNow = nextUnfinished() >= 0;

  ui::Str<32> verdict;
  if (game.status() == wl::Game::Status::Won) {
    verdict.add("SOLVED IN ").add(game.guesses());
  } else {
    verdict.add("NOT SOLVED");
  }
  int areaH = btnY - 8 - areaTop;
  if (areaH < lhTitle) areaH = lhTitle;
  ui::text(ui::Rect{m, areaTop, w - 2 * m, areaH}, verdict.c_str(), DSN_FONT_TITLE, DSN_ALIGN_CENTER, 1, 0);

  const int gap = 12;
  const int btnW = (w - 2 * m - gap) / 2;
  resultArchiveRect = ui::Rect{m, btnY, btnW, btnH};
  resultNextRect = ui::Rect{m + btnW + gap, btnY, btnW, btnH};
  drawButton(resultArchiveRect, "ARCHIVE", resultCursor == 0, true);
  drawButton(resultNextRect, "NEXT", resultCursor == 1, canNextNow);
}

void drawGame() {
  layoutBoard();
  dsn_clear();
  const int w = ui::width();
  const int m = margin();
  const int lhSmall = ui::lineHeight(DSN_FONT_SMALL);

  if (game.over()) {
    char answer[wl::kLetters + 1] = {};
    for (int i = 0; i < wl::kLetters; ++i) answer[i] = game.answer()[i];
    ui::Str<16> right;
    if (game.status() == wl::Game::Status::Won) {
      right.add(game.guesses()).add(" / ").add(wl::kRows);
    } else {
      right.add("X / ").add(wl::kRows);
    }
    header(answer, right.c_str());
  } else {
    ui::Str<24> date;
    formatDayShort(game.day(), date);
    header("FIVE LETTERS", date.c_str());
  }

  if (message != nullptr) {
    ui::text(ui::Rect{m, topY(), w - 2 * m, lhSmall + 4}, message, DSN_FONT_SMALL, DSN_ALIGN_CENTER, 1, 0);
  }

  for (int r = 0; r < wl::kRows; ++r) {
    for (int c = 0; c < wl::kLetters; ++c) {
      char letter = '\0';
      wl::Mark mark = wl::Mark::Empty;
      if (r < game.guesses()) {
        letter = game.guess(r)[c];
        mark = game.marks(r)[c];
      } else if (r == game.guesses() && !game.over() && c < game.typed()) {
        letter = game.typing()[c];
        mark = wl::Mark::Typed;
      }
      drawCell(tileRect(r, c), letter, mark, DSN_FONT_TITLE);
    }
  }

  if (game.over()) {
    drawResultFooter();
    ui::hints("Menu\nSelect\nPrev\nNext");
  } else {
    drawKeyboard();
    ui::hints("Menu\nType\nPrev\nNext");
  }
  dsn_refresh();
}

// ---- Input on the game -------------------------------------------------------

bool submitGuess() {
  const wl::Game::Submit res = game.submit(isWordCb, nullptr);
  message = nullptr;
  switch (res) {
    case wl::Game::Submit::Short:
    case wl::Game::Submit::Over:
      return false;
    case wl::Game::Submit::NotAWord:
      message = "NOT IN THE WORD LIST.";
      return true;
    case wl::Game::Submit::Scored:
      saveGame();
      return true;
    case wl::Game::Submit::Won:
    case wl::Game::Submit::Lost: {
      saveGame();
      const int day = game.day();
      if (day >= 0 && day < kResultsDays) {
        const uint8_t before = resultLower(day);
        if (before == 0 || before == wl::kStarted) {
          const uint8_t value =
              res == wl::Game::Submit::Won ? static_cast<uint8_t>(game.guesses()) : wl::kLost;
          const uint8_t onTheDay = day == todayCached ? wl::kOnTheDay : 0;
          putResultDay(day, static_cast<uint8_t>(value | onTheDay));
        }
      }
      return true;
    }
  }
  return false;
}

bool pressKey(const int slot) {
  const char key = slotChar(slot);
  if (key == '\n') return submitGuess();
  if (key == '\b') {
    if (!game.erase()) return false;
    message = nullptr;
    return true;
  }
  if (key >= 'A' && key <= 'Z') {
    if (!game.type(key)) return false;
    message = nullptr;
    return true;
  }
  return false;
}

// ---- Calendar archive --------------------------------------------------------

int daysInMonth(const int year, const int month) {
  const int first = dayIndexOf(year, month, 1);
  const int next = month == 12 ? dayIndexOf(year + 1, 1, 1) : dayIndexOf(year, month + 1, 1);
  return next - first;
}

bool canStepMonth(const int months) {
  int month = calMonth + months;
  int year = calYear;
  while (month < 1) {
    month += 12;
    --year;
  }
  while (month > 12) {
    month -= 12;
    ++year;
  }
  const int first = dayIndexOf(year, month, 1);
  const int next = month == 12 ? dayIndexOf(year + 1, 1, 1) : dayIndexOf(year, month + 1, 1);
  return next > 0 && first <= newestDayCached;
}

void clampCursor() {
  const int dim = daysInMonth(calYear, calMonth);
  if (calCursor < 1) calCursor = 1;
  if (calCursor > dim) calCursor = dim;
}

void stepMonth(const int months) {
  if (!canStepMonth(months)) return;
  calMonth += months;
  while (calMonth < 1) {
    calMonth += 12;
    --calYear;
  }
  while (calMonth > 12) {
    calMonth -= 12;
    ++calYear;
  }
  clampCursor();
}

void archiveMove(const int dir) {
  const int dim = daysInMonth(calYear, calMonth);
  int d = calCursor + dir;
  if (d < 1) {
    if (canStepMonth(-1)) {
      stepMonth(-1);
      calCursor = daysInMonth(calYear, calMonth);
    } else {
      d = 1;
      calCursor = d;
    }
  } else if (d > dim) {
    if (canStepMonth(1)) {
      stepMonth(1);
      calCursor = 1;
    } else {
      calCursor = dim;
    }
  } else {
    calCursor = d;
  }
}

void showArchiveOf(int day) {
  if (day < 0) day = newestDayCached;
  if (day < 0) day = todayCached;
  int y = 0;
  int m = 0;
  int d = 0;
  dateOfDayOf(day, y, m, d);
  calYear = y;
  calMonth = m;
  calCursor = d;
  screen = Screen::Archive;
}

void drawArchive() {
  dsn_clear();
  const int w = ui::width();
  const int m = margin();
  const int lhBody = ui::lineHeight(DSN_FONT_BODY);
  const int lhSmall = ui::lineHeight(DSN_FONT_SMALL);
  header("ARCHIVE", nullptr);

  const int top = topY();
  int btnH = lhBody + 16;
  if (btnH < 32) btnH = 32;
  const int btnW = 110;
  calPrevRect = ui::Rect{m, top, btnW, btnH};
  calNextRect = ui::Rect{w - m - btnW, top, btnW, btnH};
  drawButton(calPrevRect, "PREV", false, canStepMonth(-1));
  drawButton(calNextRect, "NEXT", false, canStepMonth(1));
  ui::Str<24> title;
  title.add(kMonths[calMonth - 1]).add(" ").add(calYear);
  ui::text(ui::Rect{m + btnW + 8, top, w - 2 * m - 2 * btnW - 16, btnH}, title.c_str(), DSN_FONT_BODY,
           DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);

  int y = top + btnH + 8;
  const int cellGap = 3;
  const int cellW = (w - 2 * m - 6 * cellGap) / 7;
  const int weekdayH = lhSmall + 4;
  for (int i = 0; i < 7; ++i) {
    ui::text(ui::Rect{m + i * (cellW + cellGap), y, cellW, weekdayH}, kWeekdays[i], DSN_FONT_SMALL,
             DSN_ALIGN_CENTER, 1, 0);
  }
  y += weekdayH + 4;

  int cellH = (bottomY() - y - 5 * cellGap) / 6;
  if (cellH > 70) cellH = 70;
  if (cellH < 24) cellH = 24;

  for (int i = 0; i < 42; ++i) {
    calCells[i] = ui::Rect{0, 0, 0, 0};
    calDays[i] = 0;
  }
  const int first = dayIndexOf(calYear, calMonth, 1);
  const int next = calMonth == 12 ? dayIndexOf(calYear + 1, 1, 1) : dayIndexOf(calYear, calMonth + 1, 1);
  const int dim = next - first;
  const int lead = ((first % 7) + 7 + 6) % 7;
  int ty = 0;
  int tm = 0;
  int td = 0;
  dateOfDayOf(todayCached, ty, tm, td);

  for (int d = 1; d <= dim; ++d) {
    const int i = lead + d - 1;
    if (i >= 42) break;
    const int row = i / 7;
    const int col = i % 7;
    const ui::Rect cell{m + col * (cellW + cellGap), y + row * (cellH + cellGap), cellW, cellH};
    calCells[i] = cell;
    calDays[i] = static_cast<uint8_t>(d);

    const int dayIndex = first + d - 1;
    const bool avail = dayAvailable(dayIndex);
    const bool isToday = ty == calYear && tm == calMonth && td == d;
    const bool selected = d == calCursor;
    if (selected) roundRect(cell, DSN_COLOR_LIGHT_GRAY, 6);
    ui::frame(cell, DSN_COLOR_BLACK, selected ? 3 : (isToday ? 2 : 1), 6);
    char num[4];
    deck_itoa(d, num, sizeof num);
    ui::text(ui::Rect{cell.x, cell.y + 2, cell.w, lhSmall + 2}, num, DSN_FONT_SMALL, DSN_ALIGN_CENTER, 1,
             avail ? DSN_TEXT_BOLD : 0);
    if (avail) {
      const uint8_t r = resultRaw(dayIndex);
      const uint8_t v = static_cast<uint8_t>(r & 0x7Fu);
      if (v >= 1 && v <= wl::kRows) {
        const int dot = 6;
        roundRect(ui::Rect{cell.x + (cell.w - dot) / 2, cell.y + cell.h - dot - 4, dot, dot}, DSN_COLOR_BLACK,
                  static_cast<uint8_t>(dot / 2));
      } else if (v == wl::kLost) {
        ui::text(ui::Rect{cell.x, cell.y + cell.h - lhSmall - 2, cell.w, lhSmall}, "X", DSN_FONT_SMALL,
                 DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
      } else if (v == wl::kStarted) {
        ui::text(ui::Rect{cell.x, cell.y + cell.h - lhSmall - 2, cell.w, lhSmall}, "-", DSN_FONT_SMALL,
                 DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
      }
    }
  }
  ui::hints("Menu\nOpen\nPrev\nNext");
  dsn_refresh();
}

// ---- Menu and how-to ---------------------------------------------------------

bool menuChoose(const int row) {
  if (row == 0) {
    if (newestDayCached < 0) return false;
    return openDay(newestDayCached);
  }
  if (row == 1) {
    if (newestDayCached < 0) return false;
    showArchiveOf(newestDayCached);
    return true;
  }
  if (row == 2) {
    howToPage = 0;
    screen = Screen::HowTo;
    return true;
  }
  return false;
}

void drawMenu() {
  dsn_clear();
  const int w = ui::width();
  const int m = margin();
  const int lhTitle = ui::lineHeight(DSN_FONT_TITLE);
  const int lhBody = ui::lineHeight(DSN_FONT_BODY);
  const int lhSmall = ui::lineHeight(DSN_FONT_SMALL);
  ui::text(ui::Rect{0, 12, w, lhTitle}, "FIVE LETTERS", DSN_FONT_TITLE);
  ui::fill(ui::Rect{m, 12 + lhTitle + 2, w - 2 * m, 2}, DSN_COLOR_BLACK);

  const bool chart = ui::height() >= 650;
  const int rowH = lhBody + 28;
  const int gap = 12;
  const int menuH = 3 * rowH + 2 * gap;
  int y = 12 + lhTitle + 10;
  const int text = (lhTitle + 8) + (lhBody + 8) + (lhSmall + 12) + (chart ? wl::kRows * 30 + 2 + lhSmall + 12 : 0);
  y += emblem_row(y, bottomY() - menuH - y - text);
  ui::Str<32> date;
  if (newestDayCached >= 0) {
    formatDayLong(newestDayCached, date);
  } else {
    date.add("NONE YET");
  }
  ui::text(ui::Rect{m, y, w - 2 * m, lhTitle + 4}, date.c_str(), DSN_FONT_TITLE, DSN_ALIGN_CENTER, 1,
           DSN_TEXT_BOLD);
  y += lhTitle + 8;

  ui::Str<32> state;
  if (newestDayCached >= 0) {
    const uint8_t v = resultLower(newestDayCached);
    if (v >= 1 && v <= wl::kRows) {
      state.add("SOLVED IN ").add(static_cast<int>(v));
    } else if (v == wl::kLost) {
      state.add("NOT SOLVED");
    } else if (v == wl::kStarted) {
      state.add("IN PROGRESS");
    } else {
      state.add("NOT STARTED");
    }
  } else {
    state.add("NO PUZZLES");
  }
  ui::text(ui::Rect{m, y, w - 2 * m, lhBody + 2}, state.c_str(), DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, 0);
  y += lhBody + 8;

  const Stats stats = computeStats(todayCached);
  ui::Str<64> line;
  line.add(stats.played).add(" PLAYED   ").add(stats.won).add(" WON   STREAK ").add(stats.streak);
  ui::text(ui::Rect{m, y, w - 2 * m, lhSmall + 4}, line.c_str(), DSN_FONT_SMALL, DSN_ALIGN_CENTER, 1, 0);
  y += lhSmall + 12;

  int menuMinTop = y;
  if (chart) {
    int most = 1;
    for (int i = 0; i < wl::kRows; ++i) {
      if (stats.wins[i] > most) most = stats.wins[i];
    }
    const int chartTop = y;
    const int chartRowH = 26;
    const int labelW = 20;
    const int countW = 34;
    const int barMax = w - 2 * m - labelW - countW - 20;
    for (int i = 0; i < wl::kRows; ++i) {
      const int ry = chartTop + i * (chartRowH + 4);
      char label[8];
      deck_itoa(i + 1, label, sizeof label);
      ui::text(ui::Rect{m, ry, labelW, chartRowH}, label, DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, 0);
      const int n = stats.wins[i];
      const ui::Rect track{m + labelW + 8, ry, barMax, chartRowH};
      ui::frame(track, DSN_COLOR_BLACK, 1, 0);
      if (n > 0) {
        const int bw = (barMax * n + most - 1) / most;
        ui::fill(ui::Rect{track.x, track.y, bw, track.h}, DSN_COLOR_BLACK);
      }
      char count[8];
      deck_itoa(n, count, sizeof count);
      ui::text(ui::Rect{track.x + barMax + 8, ry, countW, chartRowH}, count, DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, 0);
    }
    const int captionY = chartTop + wl::kRows * (chartRowH + 4) + 2;
    ui::text(ui::Rect{m, captionY, w - 2 * m, lhSmall + 4}, "GUESSES PER WIN", DSN_FONT_SMALL, DSN_ALIGN_CENTER, 1, 0);
    menuMinTop = captionY + lhSmall + 12;
  }

  int menuTop = bottomY() - menuH;
  if (menuTop < menuMinTop) menuTop = menuMinTop;
  for (int i = 0; i < 3; ++i) {
    const ui::Rect r{m, menuTop + i * (rowH + gap), w - 2 * m, rowH};
    menuRows[i] = r;
    const bool sel = i == menuSelected;
    if (sel) roundRect(r, DSN_COLOR_LIGHT_GRAY, 12);
    ui::frame(r, DSN_COLOR_BLACK, sel ? 3 : 2, 12);
    const char* label = i == 0 ? "PLAY TODAY" : (i == 1 ? "ARCHIVE" : "HOW TO PLAY");
    ui::text(r, label, DSN_FONT_BODY, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
  }
  ui::hints("Exit\nSelect\nUp\nDown");
  dsn_refresh();
}

void advanceHowTo() {
  if (howToPage + 1 < 3) {
    ++howToPage;
  } else {
    screen = Screen::Menu;
  }
}

void drawExample(const int x, const int y, const char letter, const wl::Mark mark, const char* label,
                 const int tile, const int w, const int m) {
  drawCell(ui::Rect{x, y, tile, tile}, letter, mark, DSN_FONT_TITLE);
  ui::text(ui::Rect{x + tile + 16, y, w - m - x - tile - 16, tile}, label, DSN_FONT_SMALL, DSN_ALIGN_LEFT, 1,
           DSN_TEXT_BOLD);
}

void drawHowTo() {
  dsn_clear();
  const int w = ui::width();
  const int m = margin();
  const int lhBody = ui::lineHeight(DSN_FONT_BODY);
  const int lhTitle = ui::lineHeight(DSN_FONT_TITLE);
  ui::Str<16> progress;
  progress.add(howToPage + 1).add("/3");
  header("HOW TO PLAY", progress.c_str());

  const int top = topY();
  const int bottom = bottomY();
  int btnH = lhBody + 24;
  if (btnH < 40) btnH = 40;
  const int btnW = 200;
  const int btnX = (w - btnW) / 2;
  const int btnY = bottom - btnH;
  howNextRect = ui::Rect{btnX, btnY, btnW, btnH};

  const int textY = top + 8;
  const int textH = lhBody * 4;
  ui::text(ui::Rect{m + 8, textY, w - 2 * m - 16, textH}, kHowTo[howToPage], DSN_FONT_BODY, DSN_ALIGN_CENTER, 4,
           0);

  if (howToPage == 1) {
    int tile = w - 2 * m - 32;
    if (tile > 60) tile = 60;
    if (tile < 36) tile = 36;
    int ey = textY + textH + 16;
    const int step = tile + 14;
    drawExample(m + 16, ey, 'P', wl::Mark::Correct, "RIGHT LETTER, RIGHT PLACE", tile, w, m);
    ey += step;
    drawExample(m + 16, ey, 'L', wl::Mark::Present, "RIGHT LETTER, WRONG PLACE", tile, w, m);
    ey += step;
    drawExample(m + 16, ey, 'C', wl::Mark::Absent, "NOT IN THE WORD", tile, w, m);
  } else if (howToPage == 0) {
    int tile = w - 2 * m - 32;
    if (tile > 60) tile = 60;
    if (tile < 36) tile = 36;
    const int ey = textY + textH + 24;
    if (ey + tile < btnY - 12) {
      const int gx = (w - (5 * tile + 4 * 8)) / 2;
      const char word[] = "WORDL";
      for (int i = 0; i < 5; ++i) {
        const ui::Rect box{gx + i * (tile + 8), ey, tile, tile};
        drawCell(box, i == 0 ? word[i] : '\0', i == 0 ? wl::Mark::Typed : wl::Mark::Empty, DSN_FONT_TITLE);
      }
    }
  } else {
    const int ey = textY + textH + 16;
    if (ey + lhTitle < btnY - 12) {
      ui::text(ui::Rect{m, ey, w - 2 * m, lhTitle}, "ONE WORD A DAY", DSN_FONT_TITLE, DSN_ALIGN_CENTER, 1,
               DSN_TEXT_BOLD);
    }
  }

  drawButton(howNextRect, howToPage + 1 < 3 ? "NEXT" : "GOT IT", true, true);
  ui::hints("Menu\nNext\nBack\nNext");
  dsn_refresh();
}

}  // namespace

int main() {
  loadResults();
  initData();
  bool needDraw = true;
  for (;;) {
    if (needDraw) {
      switch (screen) {
        case Screen::Menu: drawMenu(); break;
        case Screen::Game: drawGame(); break;
        case Screen::HowTo: drawHowTo(); break;
        case Screen::Archive: drawArchive(); break;
      }
      needDraw = false;
    }
    const uint32_t ev = dsn_wait_event();
    const uint32_t type = DSN_EV_TYPE(ev);
    const int x = static_cast<int>(DSN_EV_X(ev));
    const int y = static_cast<int>(DSN_EV_Y(ev));

    if (type == DSN_EV_BACK) {
      if (screen == Screen::Menu) return 0;
      if (screen == Screen::Game) saveGame();
      screen = Screen::Menu;
      needDraw = true;
      continue;
    }

    switch (screen) {
      case Screen::Menu:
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

      case Screen::Game:
        if (game.over()) {
          if (type == DSN_EV_PREV || type == DSN_EV_NEXT) {
            resultCursor = 1 - resultCursor;
            needDraw = true;
          } else if (type == DSN_EV_CONFIRM) {
            if (resultCursor == 0) {
              showArchiveOf(game.day());
              needDraw = true;
            } else if (canNextNow) {
              const int next = nextUnfinished();
              if (next >= 0) needDraw = openDay(next);
            }
          } else if (type == DSN_EV_TAP) {
            if (resultArchiveRect.contains(x, y)) {
              showArchiveOf(game.day());
              needDraw = true;
            } else if (resultNextRect.contains(x, y) && canNextNow) {
              const int next = nextUnfinished();
              if (next >= 0) needDraw = openDay(next);
            }
          }
        } else if (type == DSN_EV_CONFIRM) {
          needDraw = pressKey(keyCursor);
        } else if (type == DSN_EV_PREV) {
          keyCursor = (keyCursor + kKeys - 1) % kKeys;
          needDraw = true;
        } else if (type == DSN_EV_NEXT) {
          keyCursor = (keyCursor + 1) % kKeys;
          needDraw = true;
        } else if (type == DSN_EV_TAP) {
          const int slot = keyAt(x, y);
          if (slot >= 0) {
            const int prev = keyCursor;
            keyCursor = slot;
            const bool changed = pressKey(slot);
            needDraw = changed || keyCursor != prev;
          }
        }
        break;

      case Screen::HowTo:
        if (type == DSN_EV_PREV) {
          if (howToPage > 0) {
            --howToPage;
            needDraw = true;
          }
        } else if (type == DSN_EV_CONFIRM || type == DSN_EV_NEXT) {
          advanceHowTo();
          needDraw = true;
        } else if (type == DSN_EV_TAP) {
          if (howNextRect.contains(x, y)) {
            advanceHowTo();
            needDraw = true;
          }
        }
        break;

      case Screen::Archive:
        if (type == DSN_EV_PREV) {
          archiveMove(-1);
          needDraw = true;
        } else if (type == DSN_EV_NEXT) {
          archiveMove(1);
          needDraw = true;
        } else if (type == DSN_EV_CONFIRM) {
          const int day = dayIndexOf(calYear, calMonth, calCursor);
          if (dayAvailable(day)) needDraw = openDay(day);
        } else if (type == DSN_EV_TAP) {
          if (calPrevRect.contains(x, y)) {
            if (canStepMonth(-1)) {
              stepMonth(-1);
              needDraw = true;
            }
          } else if (calNextRect.contains(x, y)) {
            if (canStepMonth(1)) {
              stepMonth(1);
              needDraw = true;
            }
          } else {
            for (int i = 0; i < 42; ++i) {
              if (calDays[i] == 0 || !calCells[i].contains(x, y)) continue;
              calCursor = calDays[i];
              const int day = dayIndexOf(calYear, calMonth, calDays[i]);
              if (dayAvailable(day)) {
                needDraw = openDay(day);
              } else {
                needDraw = true;
              }
              break;
            }
          }
        }
        break;
    }
  }
}
