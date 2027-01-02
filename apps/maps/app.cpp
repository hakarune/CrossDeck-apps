// Maps for CrossDeck: maps that need no internet, made on the web page in
// docs/maps and kept on the card. GPL-3.0-or-later.
#include "app_icon.h"
#include "deckpp.h"
#include "kit.h"
#include "logic.h"

namespace {

using maps::Header;
using maps::Level;
using maps::Place;

constexpr const char* kFolder = "/maps";
constexpr const char* kLast = "last.set";
constexpr int kMaxMaps = 24;
constexpr int kMaxSaved = 40;
constexpr int kMaxFound = 48;
constexpr int kBarHeight = 84;
constexpr int kCleanEvery = 12;           // maps between two clean refreshes
constexpr unsigned kPollMs = 20;
constexpr unsigned kLongMs = 600;
constexpr unsigned kQuietMs = 30000;      // then it waits for the next touch without looking for it
constexpr uint8_t kVersion = 1;

enum { kFirstMap = 1, kSearch = 100, kSavedList, kSaveHere, kOtherMap, kZoomIn, kZoomOut, kFirstKind = 120, kFirstFound = 200, kFirstSaved = 300 };

struct Saved {
  int32_t x, y;
  char name[40];
};
struct State {  // of one map, kept in the app's folder
  uint8_t version;
  uint8_t level;
  uint8_t count;
  uint8_t spare;
  int32_t x, y;
  Saved saved[kMaxSaved];
};

char fileNames[2048];
const char* mapNames[kMaxMaps];
int mapCount = 0;
int current = 0;
char path[200];
Header map;
State state;
int drawnMaps = 0;

Place target;  // what was picked last, marked on the map
bool hasTarget = false;
int32_t spotX = 0, spotY = 0;  // what "here" is in the menu

maps::Best<kMaxFound> found;
kit::List list;
char question[64];
ui::Str<48> listTitle;

uint32_t packedWords[maps::kTileBytes / 4];
uint32_t tileWords[maps::kTileBytes / 4];

bool readMap(const uint32_t from, void* to, const uint32_t size) {
  return dsn_fs_read_at(path, ui::len(path), from, to, size) == static_cast<int32_t>(size);
}

// ---- Which maps there are ----

void findMaps() {
  mapCount = 0;
  const int size = dsn_fs_list(kFolder, ui::len(kFolder), fileNames, sizeof fileNames - 1);
  char* const end = fileNames + (size > 0 ? size : 0);
  for (char* p = fileNames; p < end;) {
    char* q = p;
    while (q < end && *q != '\n') ++q;
    *q = '\0';
    if (mapCount < kMaxMaps && q - p < 120 && maps::isMap(p, static_cast<int>(q - p))) mapNames[mapCount++] = p;
    p = q + 1;
  }
  for (int i = 1; i < mapCount; ++i) {
    for (int k = i; k > 0 && maps::compare(mapNames[k - 1], mapNames[k]) > 0; --k) {
      const char* t = mapNames[k];
      mapNames[k] = mapNames[k - 1];
      mapNames[k - 1] = t;
    }
  }
}

const char* stateName() {
  static ui::Str<24> s;
  const uint32_t h = maps::hash(mapNames[current]);
  s.clear().add("map-");
  for (int i = 28; i >= 0; i -= 4) {
    const char digit[2] = {"0123456789abcdef"[h >> i & 15], '\0'};
    s.add(digit);
  }
  return s.add(".sav").c_str();
}

void saveState() { store::save(stateName(), &state, sizeof state); }

bool openMap(const int i) {
  current = i;
  int n = deck_append(path, 0, sizeof path, kFolder);
  n = deck_append(path, n, sizeof path, "/");
  deck_append(path, n, sizeof path, mapNames[i]);
  uint8_t* const data = reinterpret_cast<uint8_t*>(packedWords);
  const int got = dsn_fs_read_at(path, ui::len(path), 0, data, maps::kHeaderBytes + maps::kMaxLevels * maps::kLevelBytes);
  if (!maps::parse(data, got, map)) return false;
  hasTarget = false;
  State read;
  if (store::load(stateName(), &read, sizeof read) == static_cast<int>(sizeof read) && read.version == kVersion &&
      read.count <= kMaxSaved) {
    state = read;
  } else {
    state = State();
    state.version = kVersion;
    state.x = map.x;
    state.y = map.y;
    state.level = static_cast<uint8_t>(map.levels > 2 ? map.levels - 2 : map.levels - 1);
  }
  if (state.level >= map.levels) state.level = static_cast<uint8_t>(map.levels - 1);
  store::save(kLast, mapNames[i], ui::len(mapNames[i]) + 1);
  return true;
}

// ---- The map itself ----

int mapHeight() { return ui::hasTouch() ? ui::height() - kBarHeight : ui::height() - ui::hintBand(); }

void keepInside() {
  const Level& l = map.last();
  const int32_t x0 = l.x * maps::kTile, y0 = l.y * maps::kTile;
  const int32_t x1 = x0 + l.cols * maps::kTile - 1, y1 = y0 + l.rows * maps::kTile - 1;
  state.x = state.x < x0 ? x0 : state.x > x1 ? x1 : state.x;
  state.y = state.y < y0 ? y0 : state.y > y1 ? y1 : state.y;
}

int32_t leftOf() { return (state.x >> map.shift(state.level)) - ui::width() / 2; }
int32_t topOf() { return (state.y >> map.shift(state.level)) - mapHeight() / 2; }

void drawTiles() {
  const Level& l = map.level[state.level];
  const int32_t left = leftOf(), top = topOf();
  const int w = ui::width(), h = mapHeight();
  const int32_t x0 = l.x * maps::kTile, y0 = l.y * maps::kTile;
  const int32_t x1 = x0 + l.cols * maps::kTile, y1 = y0 + l.rows * maps::kTile;
  int firstCol = left > x0 ? (left - x0) / maps::kTile : 0;
  int lastCol = left + w < x1 ? (left + w - 1 - x0) / maps::kTile : l.cols - 1;
  int firstRow = top > y0 ? (top - y0) / maps::kTile : 0;
  int lastRow = top + h < y1 ? (top + h - 1 - y0) / maps::kTile : l.rows - 1;
  constexpr int kMostCols = 8;
  if (lastCol - firstCol >= kMostCols) lastCol = firstCol + kMostCols - 1;
  for (int row = firstRow; row <= lastRow; ++row) {
    uint8_t index[kMostCols * 8];
    const int cols = lastCol - firstCol + 1;
    if (cols <= 0 || !readMap(l.index + static_cast<uint32_t>(row * l.cols + firstCol) * 8, index, static_cast<uint32_t>(cols * 8))) continue;
    for (int i = 0; i < cols; ++i) {
      const int size = maps::u16(index + i * 8 + 4);
      if (size == 0 || size > maps::kTileBytes) continue;
      uint8_t* const packed = reinterpret_cast<uint8_t*>(packedWords);
      uint8_t* bits = reinterpret_cast<uint8_t*>(tileWords);
      if (!readMap(maps::u32(index + i * 8), packed, static_cast<uint32_t>(size))) continue;
      if (size == maps::kTileBytes) {
        bits = packed;
      } else if (!maps::expand(packed, size, bits)) {
        continue;
      }
      ui::picture(ui::Rect{x0 + (firstCol + i) * maps::kTile - left, y0 + row * maps::kTile - top, maps::kTile, maps::kTile}, bits,
                  maps::kTile, maps::kTile);
    }
  }
  // The map's edge.
  const int ex0 = x0 - left, ey0 = y0 - top, ex1 = x1 - left, ey1 = y1 - top;
  const int ya = ey0 > 0 ? ey0 : 0, yb = ey1 < h ? ey1 : h;
  const int xa = ex0 > 0 ? ex0 : 0, xb = ex1 < w ? ex1 : w;
  if (ex0 > 0) ui::fill(ui::Rect{ex0 - 3, ya, 3, yb - ya}, DSN_COLOR_BLACK);
  if (ex1 < w) ui::fill(ui::Rect{ex1, ya, 3, yb - ya}, DSN_COLOR_BLACK);
  if (ey0 > 0) ui::fill(ui::Rect{xa, ey0 - 3, xb - xa, 3}, DSN_COLOR_BLACK);
  if (ey1 < h) ui::fill(ui::Rect{xa, ey1, xb - xa, 3}, DSN_COLOR_BLACK);
}

void disc(const int x, const int y, const int r, const uint8_t color) {
  dsn_fill_round(static_cast<int16_t>(x - r), static_cast<int16_t>(y - r), static_cast<int16_t>(2 * r), static_cast<int16_t>(2 * r), color,
                 static_cast<uint8_t>(r), 15);
}

// A pin whose point is at x, y in the last level's pixels, and a name by it.
void drawPin(const int32_t px, const int32_t py, const char* name, const bool large) {
  const int s = map.shift(state.level);
  const int x = (px >> s) - leftOf(), y = (py >> s) - topOf();
  if (x < 0 || y < 0 || x >= ui::width() || y >= mapHeight()) return;
  const int r = large ? 15 : 10;
  const int up = large ? 34 : 24;
  for (int i = 0; i <= up; ++i) {  // white round it, then ink
    const int half = (r + 3) * i / up;
    ui::fill(ui::Rect{x - half - 1, y - i + 3, 2 * half + 2, 1}, DSN_COLOR_WHITE);
  }
  disc(x, y - up, r + 3, DSN_COLOR_WHITE);
  for (int i = 0; i <= up; ++i) {
    const int half = (r - 1) * i / up;
    ui::fill(ui::Rect{x - half, y - i, 2 * half + 1, 1}, DSN_COLOR_BLACK);
  }
  disc(x, y - up, r, DSN_COLOR_BLACK);
  disc(x, y - up, large ? 5 : 3, DSN_COLOR_WHITE);
  if (name == nullptr || name[0] == '\0') return;
  int w = ui::textWidth(name, ui::len(name), DSN_FONT_SMALL, 0) + 30;
  if (w > ui::width() - 40) w = ui::width() - 40;
  const int h = ui::lineHeight(DSN_FONT_SMALL) + 8;
  int bx = x - w / 2;
  if (bx < 8) bx = 8;
  if (bx + w > ui::width() - 8) bx = ui::width() - 8 - w;
  int by = y - up - r - h - 8;
  if (by < 4) by = y + 10;
  const ui::Rect box{bx, by, w, h};
  ui::fill(box, DSN_COLOR_WHITE);
  ui::frame(box, DSN_COLOR_BLACK, 2, 8);
  ui::text(ui::Rect{bx + 8, by + 4, w - 16, h - 8}, name, DSN_FONT_SMALL);
}

ui::Rect barButton(const int i) { return ui::Rect{68 + i * 76, mapHeight() + 11, 68, 62}; }
ui::Rect findButton() { return ui::Rect{barButton(2).x, mapHeight() + 11, 96, 62}; }

void drawScale(const int right, const int y, const bool box) {
  const maps::Scale s = maps::scaleBar(map.micrometres << map.shift(state.level), map.miles, 120);
  const int w = s.pixels;
  const int x = right - w;
  if (box) {
    ui::fill(ui::Rect{x - 12, y - 30, w + 24, 46}, DSN_COLOR_WHITE);
    ui::frame(ui::Rect{x - 12, y - 30, w + 24, 46}, DSN_COLOR_BLACK, 1, 6);
  }
  ui::text(ui::Rect{x - 10, y - 28, w + 20, 26}, s.label, DSN_FONT_SMALL);
  ui::fill(ui::Rect{x, y + 4, w, 3}, DSN_COLOR_BLACK);
  ui::fill(ui::Rect{x, y - 2, 3, 9}, DSN_COLOR_BLACK);
  ui::fill(ui::Rect{x + w - 3, y - 2, 3, 9}, DSN_COLOR_BLACK);
}

void drawSign(const ui::Rect& r, const bool plus, const bool off) {
  ui::frame(r, off ? DSN_COLOR_LIGHT_GRAY : DSN_COLOR_BLACK, 2, 12);
  if (off) return;
  const int cx = r.x + r.w / 2, cy = r.y + r.h / 2;
  ui::fill(ui::Rect{cx - 12, cy - 2, 24, 4}, DSN_COLOR_BLACK);
  if (plus) ui::fill(ui::Rect{cx - 2, cy - 12, 4, 24}, DSN_COLOR_BLACK);
}

void drawMap() {
  dsn_clear();
  dsn_set_clip(0, 0, static_cast<int16_t>(ui::width()), static_cast<int16_t>(mapHeight()));
  drawTiles();
  for (int i = 0; i < state.count; ++i) {
    drawPin(state.saved[i].x, state.saved[i].y, state.level + 2 >= map.levels ? state.saved[i].name : nullptr, false);
  }
  if (hasTarget) drawPin(target.x, target.y, target.name, true);
  // The middle: what Find measures from, and what the keys move.
  const int cx = ui::width() / 2, cy = mapHeight() / 2;
  ui::fill(ui::Rect{cx - 9, cy - 2, 18, 4}, DSN_COLOR_WHITE);
  ui::fill(ui::Rect{cx - 2, cy - 9, 4, 18}, DSN_COLOR_WHITE);
  ui::fill(ui::Rect{cx - 8, cy - 1, 16, 2}, DSN_COLOR_BLACK);
  ui::fill(ui::Rect{cx - 1, cy - 8, 2, 16}, DSN_COLOR_BLACK);
  const int h = mapHeight();
  dsn_set_clip(0, 0, -1, -1);
  if (ui::hasTouch()) {
    ui::fill(ui::Rect{0, h, ui::width(), kBarHeight}, DSN_COLOR_WHITE);
    ui::fill(ui::Rect{0, h, ui::width(), 3}, DSN_COLOR_BLACK);
    const int mid = h + kBarHeight / 2;
    dsn_line(40, static_cast<int16_t>(mid - 13), 27, static_cast<int16_t>(mid), 4, DSN_COLOR_BLACK);
    dsn_line(27, static_cast<int16_t>(mid), 40, static_cast<int16_t>(mid + 13), 4, DSN_COLOR_BLACK);
    drawSign(barButton(0), false, state.level == 0);
    drawSign(barButton(1), true, state.level + 1 == map.levels);
    ui::frame(findButton(), DSN_COLOR_BLACK, 2, 12);
    ui::text(findButton(), "Find", DSN_FONT_BODY);
    drawScale(ui::width() - 20, mid + 6, false);
  } else {
    drawScale(ui::width() - 24, h - 24, true);
    ui::hints("Back\nZoom\nLeft\nRight");
  }
}

void showMap(const bool clean) {
  keepInside();
  drawMap();
  if (clean || ++drawnMaps >= kCleanEvery) {
    drawnMaps = 0;
    dsn_refresh_full();
  } else {
    dsn_refresh();
  }
}

// ---- Finding places ----

char names[4096];

// Every place of the kinds from..to, in the order of the file.
template <typename Each>
void eachPlace(const int from, const int to, Each&& each) {
  uint32_t at = from > 0 ? map.ends[from - 1] : 0;
  const uint32_t end = map.ends[to] < map.placesSize ? map.ends[to] : map.placesSize;
  int kept = 0;
  while (at < end || kept > 0) {
    uint32_t want = static_cast<uint32_t>(sizeof names) - static_cast<uint32_t>(kept);
    if (want > end - at) want = end - at;
    if (want == 0) return;
    if (!readMap(map.places + at, names + kept, want)) return;
    at += want;
    const int size = kept + static_cast<int>(want);
    int i = 0;
    maps::Record r;
    for (;;) {
      const int n = maps::record(reinterpret_cast<const uint8_t*>(names) + i, size - i, r);
      if (n == 0) break;
      each(r);
      i += n;
    }
    kept = size - i;
    for (int k = 0; k < kept; ++k) names[k] = names[i + k];
  }
}

void lookFor(const char* words) {
  static char want[96];
  const int length = maps::fold(words, want, sizeof want);
  found.clear();
  if (length == 0) return;
  eachPlace(0, maps::kKinds - 1, [&](const maps::Record& r) {
    const int how = maps::match(r.search, r.searchSize, want, length);
    if (how < 0) return;
    // Better matches first, then towns and streets, then the nearest.
    const uint32_t far = maps::distance(r.x - state.x, r.y - state.y);
    const uint32_t group = static_cast<uint32_t>(how * 3 + (r.kind < 2 ? r.kind : 2));
    found.add(group << 27 | (far < 0x7FFFFFF ? far : 0x7FFFFFF), r.kind, r.x, r.y, r.name, r.nameSize);
  });
}

void nearest(const int kind) {
  found.clear();
  eachPlace(kind, kind, [&](const maps::Record& r) {
    if (!found.wants(maps::roughly(r.x - state.x, r.y - state.y) / 8 * 7)) return;
    found.add(maps::distance(r.x - state.x, r.y - state.y), r.kind, r.x, r.y, r.name, r.nameSize);
  });
}

const char* away(const int32_t x, const int32_t y) {
  static const char* const kWays[] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
  static ui::Str<32> s;
  char d[20];
  const uint32_t pixels = maps::distance(x - state.x, y - state.y);
  maps::say(maps::metres(pixels, map.micrometres), map.miles, d, sizeof d);
  s.clear().add(d);
  if (pixels > 12) s.add(" ").add(kWays[maps::towards(x - state.x, y - state.y)]);
  return s.c_str();
}

const char* foundName(const int i) { return found.place[i].name; }
const char* foundValue(const int i) { return away(found.place[i].x, found.place[i].y); }

void drawFound() {
  kit::begin(listTitle.c_str());
  if (found.count == 0) {
    ui::text(ui::Rect{kit::kMargin, kit::kBarH + 24, kit::inner(), 160}, "Nothing like that is on this map.", DSN_FONT_BODY,
             DSN_ALIGN_CENTER, 4);
    return;
  }
  list.count = found.count;
  list.draw(kit::kBarH + 6, kit::bottom() - 6, foundName, foundValue, kFirstFound);
}

void goTo(const int32_t x, const int32_t y) {
  state.x = x;
  state.y = y;
  if (state.level + 2 < map.levels) state.level = static_cast<uint8_t>(map.levels - 2);
}

// True when a place was picked and the map is to be shown.
bool pickFound() {
  list.top = 0;
  for (;;) {
    const int id = kit::ask(drawFound, "Show");
    if (id == kit::kBack) return false;
    if (list.turn(id)) continue;
    if (id >= kFirstFound && id < kFirstFound + found.count) {
      target = found.place[id - kFirstFound];
      hasTarget = true;
      goTo(target.x, target.y);
      return true;
    }
  }
}

// ---- Saved places ----

const char* savedName(const int i) { return state.saved[i].name; }
const char* savedValue(const int i) { return away(state.saved[i].x, state.saved[i].y); }

void drawSaved() {
  kit::begin("Saved places");
  if (state.count == 0) {
    ui::text(ui::Rect{kit::kMargin, kit::kBarH + 24, kit::inner(), 200},
             ui::say("None yet. Hold a finger on the map to save the place under it.",
                     "None yet. Move the cross to a place, hold Zoom and choose Save this place."),
             DSN_FONT_BODY, DSN_ALIGN_CENTER, 6);
    return;
  }
  const int foot = kit::bottom() - 40;
  list.count = state.count;
  list.draw(kit::kBarH + 6, foot, savedName, savedValue, kFirstSaved);
  ui::text(ui::Rect{kit::kMargin, foot + 4, kit::inner(), 30}, ui::say("Hold one to remove it", "Hold Show to remove one"), DSN_FONT_SMALL);
}

bool pickSaved() {
  list.top = 0;
  for (;;) {
    const int id = kit::ask(drawSaved, "Show");
    if (id == kit::kBack) return false;
    if (list.turn(id)) continue;
    if (id < kFirstSaved || id >= kFirstSaved + state.count) continue;
    const int i = id - kFirstSaved;
    if (kit::held) {
      if (kit::tell("Remove this place?", state.saved[i].name, "Remove", "Keep") == 0) {
        for (int k = i; k + 1 < state.count; ++k) state.saved[k] = state.saved[k + 1];
        --state.count;
        saveState();
      }
      continue;
    }
    hasTarget = false;
    goTo(state.saved[i].x, state.saved[i].y);
    return true;
  }
}

void savePlace(const int32_t x, const int32_t y) {
  if (state.count == kMaxSaved) {
    kit::tell("Saved places", "There is room for 40 places. Remove one first.");
    return;
  }
  char name[160];
  // What was found there keeps its name.
  if (hasTarget && maps::distance(x - target.x, y - target.y) < (24U << map.shift(state.level))) {
    deck_copy(name, sizeof name, target.name);
    state.saved[state.count].x = target.x;
    state.saved[state.count].y = target.y;
  } else {
    if (!kit::type("Name of the place", name, sizeof name)) return;
    state.saved[state.count].x = x;
    state.saved[state.count].y = y;
  }
  char* const to = state.saved[state.count].name;
  int n = 0;
  while (name[n] != '\0' && n + 1 < static_cast<int>(sizeof state.saved[0].name)) {
    to[n] = name[n];
    ++n;
  }
  while (n > 0 && name[n] != '\0' && (static_cast<uint8_t>(name[n]) & 0xC0) == 0x80) --n;  // not half a letter
  to[n] = '\0';
  ++state.count;
  hasTarget = false;
  saveState();
}

// ---- The menu ----

// The pins of a map that has some come first.
bool hasPins() { return map.ends[maps::kPins] > map.ends[maps::kPins - 1]; }
int menuKind(const int i) { return hasPins() ? (i == 4 ? maps::kPins : i - 5 + 2) : i - 4 + 2; }
int menuRows() { return 4 + maps::kKinds - 2 - (hasPins() ? 0 : 1); }

const char* menuName(const int i) {
  if (i == 0) return "Search by name";
  if (i == 1) return "Saved places";
  if (i == 2) return "Save this place";
  if (i == 3) return "Another map";
  return maps::kKindNames[menuKind(i)];
}
const char* menuValue(const int i) {
  static ui::Str<12> s;
  s.clear();
  if (i == 1 && state.count > 0) s.add(state.count);
  return s.c_str();
}

void drawMenu() {
  kit::begin(map.title);
  list.count = menuRows();
  list.draw(kit::kBarH + 6, kit::bottom() - 6, menuName, menuValue, kFirstMap);
}

enum class Next { Map, Maps };

Next menu() {
  kit::List kept;
  kit::focus = 0;
  for (;;) {
    list = kept;
    const int id = kit::ask(drawMenu);
    if (id == kit::kBack) return Next::Map;
    if (list.turn(id)) {
      kept = list;
      continue;
    }
    kept = list;
    const int i = id - kFirstMap;
    if (i < 0 || i >= menuRows()) continue;
    const int focus = kit::focus;
    bool done = false;
    if (i == 0) {
      if (!kit::type("Name of a street or place", question, sizeof question)) continue;
      kit::busy("Search", "Looking…");
      lookFor(question);
      listTitle.clear().add(question);
      kit::focus = 0;
      done = pickFound();
    } else if (i == 1) {
      kit::focus = 0;
      done = pickSaved();
    } else if (i == 2) {
      savePlace(spotX, spotY);
      done = true;
    } else if (i == 3) {
      return Next::Maps;
    } else {
      const int kind = menuKind(i);
      nearest(kind);
      listTitle.clear().add(maps::kKindNames[kind]);
      kit::focus = 0;
      done = pickFound();
    }
    if (done) return Next::Map;
    kit::focus = focus;
  }
}

// ---- Moving about ----

int barAt(const int x, const int y) {
  if (y < mapHeight()) return kit::kNothing;
  if (x < 66) return kit::kBack;
  if (barButton(0).contains(x, y)) return kZoomOut;
  if (barButton(1).contains(x, y)) return kZoomIn;
  if (findButton().contains(x, y)) return kSearch;
  return kit::kNothing;
}

void move(const int dx, const int dy) {
  const int s = map.shift(state.level);
  state.x += dx * (1 << s);
  state.y += dy * (1 << s);
}

// Follows the finger and the keys until the map is left. True to show the list
// of maps, false to leave the app.
bool browse() {
  bool draw = true;
  bool clean = true;
  bool down = false;
  bool longDone = false;
  int startX = 0, startY = 0, lastX = 0, lastY = 0;
  unsigned held = 0;
  unsigned quiet = 0;
  const bool touch = ui::hasTouch();
  for (;;) {
    if (draw) {
      showMap(clean);
      draw = clean = false;
    }
    int act = kit::kNothing;
    int longX = -1, longY = -1;
    unsigned e = 0;
    if (touch && quiet < kQuietMs) {
      const unsigned t = dsn_touch();
      if ((t & DSN_TOUCH_DOWN) != 0) {
        lastX = static_cast<int>(DSN_EV_X(t));
        lastY = static_cast<int>(DSN_EV_Y(t));
        quiet = 0;
        if (!down) {
          down = true;
          longDone = false;
          held = 0;
          startX = lastX;
          startY = lastY;
        }
        held += kPollMs;
        const int mx = lastX - startX, my = lastY - startY;
        if (!longDone && held >= kLongMs && mx * mx + my * my < 400 && startY < mapHeight()) {
          longDone = true;
          longX = lastX;
          longY = lastY;
        }
      } else if (down) {
        down = false;
        const int mx = startX - lastX, my = startY - lastY;
        if (longDone) {
        } else if (startY >= mapHeight()) {
          act = barAt(startX, startY);
        } else if (mx * mx + my * my >= 400) {
          move(mx, my);
          draw = true;
        } else {
          move(lastX - ui::width() / 2, lastY - mapHeight() / 2);
          draw = true;
        }
      }
      e = dsn_wait_event_timeout(kPollMs);
      quiet += kPollMs;
    } else {
      e = dsn_wait_event();
      quiet = 0;
    }
    const int stepX = ui::width() / 2, stepY = mapHeight() / 2;
    switch (DSN_EV_TYPE(e)) {
      case DSN_EV_BACK: act = kit::kBack; break;
      case DSN_EV_CONFIRM: act = (e & DSN_EV_LONG_PRESS_FLAG) != 0 ? kSearch : kZoomIn; break;
      case DSN_EV_PREV:
      case DSN_EV_NEXT: {
        const int dir = DSN_EV_TYPE(e) == DSN_EV_NEXT ? 1 : -1;
        if ((e & DSN_EV_HORIZONTAL) != 0) {
          move(dir * stepX, 0);
        } else {
          move(0, dir * stepY);
        }
        draw = true;
        break;
      }
      case DSN_EV_SWIPE_LEFT: move(stepX, 0); draw = true; break;
      case DSN_EV_SWIPE_RIGHT: move(-stepX, 0); draw = true; break;
      case DSN_EV_SWIPE_UP: move(0, stepY); draw = true; break;
      case DSN_EV_SWIPE_DOWN: move(0, -stepY); draw = true; break;
      case DSN_EV_LONG_PRESS:
      case DSN_EV_TAP: {
        const int x = static_cast<int>(DSN_EV_X(e)), y = static_cast<int>(DSN_EV_Y(e));
        if (y >= mapHeight()) {
          act = barAt(x, y);
        } else if (DSN_EV_TYPE(e) == DSN_EV_LONG_PRESS) {
          longX = x;
          longY = y;
        } else {
          move(x - ui::width() / 2, y - mapHeight() / 2);
          draw = true;
        }
        break;
      }
      default:
        break;
    }
    if (longX >= 0) {
      const int s = map.shift(state.level);
      savePlace((longX + leftOf()) * (1 << s), (longY + topOf()) * (1 << s));
      draw = clean = true;
      down = false;
    }
    if (act == kZoomIn || act == kZoomOut) {
      int level = state.level + (act == kZoomIn ? 1 : -1);
      if (level >= map.levels) level = touch ? map.levels - 1 : 0;  // round again with one key
      if (level < 0) level = 0;
      if (level != state.level) {
        state.level = static_cast<uint8_t>(level);
        draw = true;
      }
    } else if (act == kSearch) {
      keepInside();
      saveState();
      spotX = state.x;
      spotY = state.y;
      if (menu() == Next::Maps) return true;
      draw = clean = true;
    } else if (act == kit::kBack) {
      keepInside();
      saveState();
      return false;
    }
  }
}

// ---- The list of maps ----

const char* mapName(const int i) {
  static char name[120];
  deck_copy(name, sizeof name, mapNames[i]);
  const int n = static_cast<int>(ui::len(name)) - 6;
  name[n] = '\0';
  for (int k = 0; k < n; ++k) {
    if (name[k] == '-' || name[k] == '_') name[k] = ' ';
  }
  return name;
}

void drawMaps() {
  kit::begin("Maps");
  if (mapCount == 0) {
    ui::text(ui::Rect{kit::kMargin, kit::kBarH + 24, kit::inner(), kit::bottom() - kit::kBarH - 40},
             "There is no map on the card yet.\n\nMake one on a phone or a computer, at\nhakarune.github.io/CrossDeck-apps/maps\n\n"
             "Then put the file in a folder named maps on the card: File Transfer on this reader can do that.",
             DSN_FONT_BODY, DSN_ALIGN_LEFT, 16);
    return;
  }
  const int foot = kit::bottom() - 36;
  list.count = mapCount;
  list.draw(kit::kBarH + 6, foot - 4, mapName, nullptr, kFirstMap);
  ui::text(ui::Rect{kit::kMargin, foot, kit::inner(), 28}, "Map data from OpenStreetMap", DSN_FONT_SMALL);
}

}  // namespace

extern "C" int main() {
  kit::valueRoom = 16;
  findMaps();
  char last[120] = {};
  store::load(kLast, last, sizeof last - 1);
  int open = -1;
  for (int i = 0; i < mapCount; ++i) {
    if (maps::compare(mapNames[i], last) == 0) open = i;
  }
  if (open < 0 && mapCount == 1) open = 0;
  kit::finish = true;
  for (;;) {
    if (open >= 0) {
      const int i = open;
      open = -1;
      if (!openMap(i)) {
        kit::tell("Maps", "This map cannot be read. Copy it to the card again, or make it again.");
      } else {
        if (last[0] == '\0') {
          last[0] = '-';
          kit::tell("Maps", ui::say("Drag the map to move it. Tap a spot to bring it to the middle. Hold a finger on a spot to save it.\n\n"
                                    "Find searches for streets and places, and shows what is near the middle.",
                                    "The arrows move the map, and Zoom comes closer.\n\n"
                                    "Hold Zoom to search for streets and places, and to see what is near the middle."));
        }
        if (!browse()) return 0;
      }
      kit::finish = true;
      kit::focus = i;
      list.top = 0;
    }
    const int id = kit::ask(drawMaps, "Open");
    if (id == kit::kBack) return 0;
    if (list.turn(id)) continue;
    if (id >= kFirstMap && id < kFirstMap + mapCount) open = id - kFirstMap;
  }
}
