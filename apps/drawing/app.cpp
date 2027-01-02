// Drawing for CrossDeck: draw with a finger, keep up to 99 pictures on the card.
// Ported from CrossRetro's Drawing. GPL-3.0-or-later.
#include "kit.h"
#include "logic.h"

namespace {

enum : int { kPen, kEraser, kSize, kUndo, kRedo, kClear, kTools, kPages, kLeave, kNew = 100, kOpen = 200, kDelete = 300 };

char folder[160];  // "/sketches/", or the app's own folder where that cannot be made
constexpr int kToolH = 56;
constexpr int kToolGap = 6;
constexpr unsigned kSaveAfterMs = 4000;  // without drawing
constexpr unsigned kPollMs = 10;
constexpr unsigned kGatherMs = 90;       // of a line, before the panel starts on it: a short one then shows at once
constexpr unsigned kToolsAfterMs = 600;  // without drawing, Undo and Redo show what they can do
constexpr unsigned kCleanAfterMs = 3000;  // without drawing, a clean refresh
constexpr int kCleanEvery = 40;           // but only after so many changes

// The canvas, its undo steps, one more to read a file into, and the small
// pictures. A reader with a touch screen has the memory for them.
constexpr unsigned kCanvasMax = 72 * 720;
constexpr int kBuffers = drawing::kMaxUndo + 4;
alignas(4) uint8_t buffers[kBuffers][kCanvasMax];
bool bufferUsed[kBuffers];
constexpr int kPerPage = 4;
constexpr unsigned kThumbMax = 40 * 320;
alignas(4) uint8_t thumbMemory[kPerPage][kThumbMax];
alignas(4) uint8_t file[drawing::kBmpHeaderSize + kCanvasMax + 4096];

uint8_t* take(const size_t bytes) {
  if (bytes > kCanvasMax) return nullptr;
  for (int i = 0; i < kBuffers; ++i) {
    if (bufferUsed[i]) continue;
    bufferUsed[i] = true;
    return buffers[i];
  }
  return nullptr;
}

void give(uint8_t* p) {
  for (int i = 0; i < kBuffers; ++i) {
    if (buffers[i] == p) bufferUsed[i] = false;
  }
}

struct Settings {
  uint32_t magic;
  int32_t current;
  uint8_t tool;
  uint8_t size;
  uint8_t spare[2];
};
constexpr uint32_t kMagic = 0x31575244;  // "DRW1"

drawing::Canvas canvas;
drawing::History history;
Settings set = {kMagic, 1, 0, 1, {}};
ui::Rect area;               // the canvas on the screen
ui::Rect tools[kTools];
bool changed = false;        // since the last save
char names[4096];
int ids[drawing::kMaxDrawings];
int count = 0;
int page = 0;
int asked = 0;               // the drawing whose Delete was picked once

// The rows of the canvas that the screen does not show yet.
int dirtyTop = 0;
int dirtyBottom = -1;

drawing::Tool tool() { return static_cast<drawing::Tool>(set.tool); }
drawing::BrushSize size() { return static_cast<drawing::BrushSize>(set.size); }

// ---- The card ----------------------------------------------------------------

void scan() {
  count = 0;
  const int n = dsn_fs_list(folder, ui::len(folder) - 1, names, sizeof names);
  const char* end = names + (n > 0 ? n : 0);
  for (const char* p = names; p < end;) {
    const char* e = p;
    while (e < end && *e != '\n') ++e;
    const int id = drawing::parseName(p, static_cast<int>(e - p));
    if (id > 0 && count < drawing::kMaxDrawings) {
      int at = count++;
      for (; at > 0 && ids[at - 1] > id; --at) ids[at] = ids[at - 1];
      ids[at] = id;
    }
    p = e + 1;
  }
}

// A reader before CrossDeck 1.15.1 makes no folder for an app. Drawings that
// went to the app's own folder there are still found after an update.
bool findFolder() {
  constexpr char kPublic[] = "/sketches/";
  constexpr char kTry[] = "/sketches/try.tmp";
  deck_copy(folder, sizeof folder, kPublic);
  const int n = dsn_fs_list(folder, ui::len(folder) - 1, names, sizeof names);
  if (n >= 0 || n == DSN_ERR_TOO_BIG) return true;
  if (!store::path(folder, sizeof folder, "")) return false;
  scan();
  if (count > 0) return true;
  const bool made = dsn_fs_write(kTry, ui::len(kTry), "1", 1) == 1;
  dsn_fs_delete(kTry, ui::len(kTry));
  if (made) deck_copy(folder, sizeof folder, kPublic);
  return true;
}

bool listed(const int id) {
  for (int i = 0; i < count; ++i) {
    if (ids[i] == id) return true;
  }
  return false;
}

// A drawing from the card into `file`; its length, or 0.
size_t read(const int id) {
  char path[200];
  drawing::pathOf(folder, id, path);
  const int n = dsn_fs_read(path, ui::len(path), file, sizeof file);
  return n > 0 ? static_cast<size_t>(n) : 0;
}

void open(const int id) {
  set.current = id;
  canvas.clear();
  history.clear();
  const size_t n = read(id);
  if (n > 0) drawing::decodeBmp1Bit(file, n, canvas);
  changed = false;
}

void saveSettings() { store::save("drawing.set", &set, sizeof set); }

// False when the card would not take it.
bool save() {
  if (!changed) return true;
  if (canvas.isBlank() && !listed(set.current)) {
    changed = false;
    return true;
  }
  const int w = canvas.width();
  const int h = canvas.height();
  const size_t stride = drawing::bmpRowStride(w);
  const size_t from = static_cast<size_t>(canvas.rowBytes());
  drawing::buildBmpHeader(w, h, file);
  for (int y = 0; y < h; ++y) {
    uint8_t* row = file + drawing::kBmpHeaderSize + static_cast<size_t>(y) * stride;
    deck_memset(row, 0xFF, stride);
    deck_memcpy(row, canvas.data() + static_cast<size_t>(h - 1 - y) * from, from);
  }
  char path[200];
  drawing::pathOf(folder, set.current, path);
  const size_t total = drawing::bmpFileSize(w, h);
  if (dsn_fs_write(path, ui::len(path), file, total) != static_cast<int32_t>(total)) return false;
  changed = false;
  if (!listed(set.current)) scan();
  return true;
}

void saveOrTell() {
  if (!save()) kit::tell("Drawing", "This drawing could not be saved. Is the card full?");
}

// ---- The canvas ----------------------------------------------------------------

void layout() {
  const int gap = 10;
  const int w = (kit::inner() - (kTools - 1) * kToolGap) / kTools;
  for (int i = 0; i < kTools; ++i) {
    tools[i] = ui::Rect{kit::kMargin + i * (w + kToolGap), kit::kBarH + gap, w, kToolH};
  }
  const int top = kit::kBarH + gap + kToolH + gap;
  int cw = (ui::width() - 24) & ~7;
  int ch = kit::bottom() - top - 14;
  while (static_cast<unsigned>(cw / 8 * ch) > kCanvasMax) --ch;
  area = ui::Rect{(ui::width() - cw) / 2, top + 2, cw, ch};
}

void drawTool(const int i) {
  static constexpr const char* kLabels[kTools] = {"Pen", "Erase", "", "Undo", "Redo", "Clear"};
  const ui::Rect& r = tools[i];
  const bool on = (i == kPen && tool() == drawing::Tool::Pen) || (i == kEraser && tool() == drawing::Tool::Eraser);
  const bool off = (i == kUndo && !history.canUndo()) || (i == kRedo && !history.canRedo());
  ui::fill(r, DSN_COLOR_WHITE);
  if (on) {
    dsn_fill_round(static_cast<int16_t>(r.x), static_cast<int16_t>(r.y), static_cast<int16_t>(r.w),
                   static_cast<int16_t>(r.h), DSN_COLOR_BLACK, 10, 15);
  } else {
    ui::frame(r, off ? DSN_COLOR_LIGHT_GRAY : DSN_COLOR_BLACK, 2, 10);
  }
  if (i == kSize) {
    const int d = 2 * drawing::previewDotRadius(size());
    dsn_fill_round(static_cast<int16_t>(r.x + (r.w - d) / 2), static_cast<int16_t>(r.y + (r.h - d) / 2),
                   static_cast<int16_t>(d), static_cast<int16_t>(d), DSN_COLOR_BLACK, static_cast<uint8_t>(d / 2), 15);
  } else if (!off) {
    ui::text(ui::Rect{r.x + 2, r.y + 4, r.w - 4, r.h - 8}, kLabels[i], DSN_FONT_SMALL, DSN_ALIGN_CENTER, 1,
             on ? DSN_TEXT_INVERTED : 0);
  }
}

// The rows [top, bottom] of the canvas, as they are now.
void drawRows(int top, int bottom) {
  if (top < 0) top = 0;
  if (bottom >= canvas.height()) bottom = canvas.height() - 1;
  if (top > bottom) return;
  const int rows = bottom - top + 1;
  ui::fill(ui::Rect{area.x, area.y + top, area.w, rows}, DSN_COLOR_WHITE);
  const int rb = canvas.rowBytes();
  // Format 0: clear bits are ink.
  dsn_bitmap(static_cast<int16_t>(area.x), static_cast<int16_t>(area.y + top), static_cast<int16_t>(area.w),
             static_cast<int16_t>(rows), canvas.data() + top * rb, static_cast<uint32_t>(rows * rb),
             static_cast<uint16_t>(area.w), static_cast<uint16_t>(rows), 0, 0, DSN_COLOR_BLACK, 0);
}

void drawCanvas() {
  ui::Str<24> title;
  title.add("Drawing ").add(set.current);
  kit::begin(title.c_str(), "Pages", kPages);
  for (int i = 0; i < kTools; ++i) drawTool(i);
  ui::frame(ui::Rect{area.x - 2, area.y - 2, area.w + 4, area.h + 4}, DSN_COLOR_BLACK, 2);
  drawRows(0, canvas.height() - 1);
  dirtyBottom = -1;
}

void touchRows(const int y0, const int y1, const int radius) {
  const int top = (y0 < y1 ? y0 : y1) - radius;
  const int bottom = (y0 < y1 ? y1 : y0) + radius;
  if (dirtyBottom < dirtyTop) {
    dirtyTop = top;
    dirtyBottom = bottom;
    return;
  }
  if (top < dirtyTop) dirtyTop = top;
  if (bottom > dirtyBottom) dirtyBottom = bottom;
}

int targetAt(const int x, const int y) {
  if (y < kit::kBarH) {
    if (x < 64) return kLeave;
    const ui::Rect& button = kit::targets[kit::kMaxTargets - 1].r;
    return x >= button.x - 8 ? static_cast<int>(kPages) : static_cast<int>(kit::kNothing);
  }
  for (int i = 0; i < kTools; ++i) {
    if (tools[i].contains(x, y)) return i;
  }
  return kit::kNothing;
}

// Uses a tool of the row. False when it changes nothing.
bool useTool(const int i) {
  switch (i) {
    case kPen:
    case kEraser:
      if (set.tool == i) return false;
      set.tool = static_cast<uint8_t>(i);
      return true;
    case kSize:
      set.size = static_cast<uint8_t>(drawing::nextBrushSize(size()));
      return true;
    case kUndo:
      if (!history.undo(canvas)) return false;
      break;
    case kRedo:
      if (!history.redo(canvas)) return false;
      break;
    case kClear:
      if (canvas.isBlank()) return true;  // a clean refresh for a clean page
      history.pushUndo(canvas);
      canvas.clear();
      break;
    default:
      return false;
  }
  changed = true;
  return true;
}

// What the tools look like: another number, another look.
unsigned toolLook() {
  return static_cast<unsigned>(set.tool) | static_cast<unsigned>(set.size) << 1 | (history.canUndo() ? 8u : 0u) |
         (history.canRedo() ? 16u : 0u);
}

// Follows the finger until something else than drawing is picked: kPages or
// kLeave. Points are put on the canvas at once and shown when the panel is
// ready, so that none is missed while it updates.
int follow() {
  drawCanvas();
  dsn_refresh_full();
  unsigned look = toolLook();
  bool down = false;
  bool stroke = false;
  int startX = 0, startY = 0, lastX = 0, lastY = 0;
  int picked = kit::kNothing;
  int changes = 0;      // since the last clean refresh
  unsigned idle = 0;
  unsigned unseen = 0;  // how long the panel has not shown the newest line
  bool all = false;     // the screen has to be drawn again, with a clean refresh
  for (;;) {
    const unsigned t = dsn_touch();
    if ((t & DSN_TOUCH_DOWN) != 0) {
      const int x = static_cast<int>(DSN_EV_X(t));
      const int y = static_cast<int>(DSN_EV_Y(t));
      const int radius = drawing::brushRadius(tool(), size());
      const bool ink = tool() == drawing::Tool::Pen;
      if (!down) {
        down = true;
        startX = x;
        startY = y;
        stroke = area.contains(x, y);
        if (stroke) {
          history.pushUndo(canvas);
          canvas.stampDisc(x - area.x, y - area.y, radius, ink);
          touchRows(y - area.y, y - area.y, radius);
          changed = true;
        }
      } else if (stroke && (drawing::absolute(x - lastX) >= 2 || drawing::absolute(y - lastY) >= 2)) {
        canvas.drawSegment(lastX - area.x, lastY - area.y, x - area.x, y - area.y, radius, ink);
        touchRows(lastY - area.y, y - area.y, radius);
      } else if (stroke) {
        idle = 0;
        dsn_wait_event_timeout(kPollMs);
        continue;
      }
      lastX = x;
      lastY = y;
      idle = 0;
    } else if (down) {
      down = false;
      idle = 0;
      if (stroke) {
        stroke = false;
        ++changes;
      } else {
        const int at = targetAt(startX, startY);
        if (at != kit::kNothing && at == targetAt(lastX, lastY)) picked = at;
      }
    }

    // A touch too short to be seen above, and the keys, come as events.
    const unsigned e = dsn_wait_event_timeout(kPollMs);
    idle += kPollMs;
    switch (DSN_EV_TYPE(e)) {
      case DSN_EV_BACK:
        picked = kLeave;
        break;
      case DSN_EV_PREV:
        picked = kUndo;
        break;
      case DSN_EV_NEXT:
        picked = kRedo;
        break;
      case DSN_EV_TAP: {
        const int x = static_cast<int>(DSN_EV_X(e));
        const int y = static_cast<int>(DSN_EV_Y(e));
        if (down) break;
        if (area.contains(x, y)) {
          const int radius = drawing::brushRadius(tool(), size());
          history.pushUndo(canvas);
          canvas.stampDisc(x - area.x, y - area.y, radius, tool() == drawing::Tool::Pen);
          touchRows(y - area.y, y - area.y, radius);
          changed = true;
          ++changes;
        } else {
          picked = targetAt(x, y);
        }
        break;
      }
      default:
        break;
    }
    if (e != 0) idle = 0;
    if (picked == kPages || picked == kLeave) return picked;
    if (picked != kit::kNothing) {
      if (useTool(picked)) {
        if (picked == kClear) {
          all = true;
        } else if (picked >= kUndo) {
          dirtyTop = 0;
          dirtyBottom = canvas.height() - 1;
          changes += 4;
        }
        idle = kToolsAfterMs;  // the tools at once
      }
      picked = kit::kNothing;
    }

    if ((t & DSN_TOUCH_BUSY) != 0) continue;
    const bool lines = dirtyBottom >= dirtyTop;
    const bool tools = look != toolLook();
    if (all && !down) {
      all = false;
      changes = 0;
      drawCanvas();
      look = toolLook();
      dsn_refresh_full();
    } else if (lines && down && stroke && unseen < kGatherMs) {
      unseen += kPollMs;
    } else if (lines || (tools && !down && idle >= kToolsAfterMs)) {
      if (lines) drawRows(dirtyTop, dirtyBottom);
      dirtyBottom = -1;
      unseen = 0;
      if (tools && !down) {
        for (int i = 0; i < kTools; ++i) drawTool(i);
        look = toolLook();
      }
      dsn_refresh();
    } else if (changes >= kCleanEvery && !down && idle >= kCleanAfterMs) {
      changes = 0;
      dsn_refresh_full();
    } else if (changed && !down && idle >= kSaveAfterMs) {
      idle = 0;
      if (!save()) {
        kit::tell("Drawing", "This drawing could not be saved. Is the card full?");
        all = true;
      }
    }
  }
}

// ---- The pages -----------------------------------------------------------------

void drawPages() {
  kit::begin("Drawings", "New", kNew);
  if (count == 0) {
    ui::text(ui::Rect{kit::kMargin, 200, kit::inner(), 200}, "No drawings yet. Tap New, or go back to draw.",
             DSN_FONT_BODY, DSN_ALIGN_CENTER, 4);
    return;
  }
  const int pageCount = (count + kPerPage - 1) / kPerPage;
  kit::pages = pageCount > 1;
  const int top = kit::kBarH + 14;
  const int end = kit::bottom() - (pageCount > 1 ? 40 : 10);
  const int w = (kit::inner() - kit::kGap) / 2;
  const int h = (end - top - kit::kGap) / 2;
  constexpr int kLabelH = 52;
  for (int i = 0; i < kPerPage && page * kPerPage + i < count; ++i) {
    const int id = ids[page * kPerPage + i];
    const ui::Rect card{kit::kMargin + i % 2 * (w + kit::kGap), top + i / 2 * (h + kit::kGap), w, h};
    ui::frame(card, DSN_COLOR_BLACK, id == set.current ? 4 : 2, 8);
    // As wide as fits in whole bytes, in the canvas's own shape.
    int th = h - kLabelH - 16;
    int tw = th * area.w / area.h;
    if (tw > w - 16) {
      tw = w - 16;
      th = tw * area.h / area.w;
    }
    drawing::Canvas small;
    static int slot;
    slot = i;
    const size_t n = read(id);
    if (n > 0 &&
        small.init(tw, th, [](const size_t b) { return b <= kThumbMax ? thumbMemory[slot] : nullptr; }, [](uint8_t*) {}) &&
        drawing::downsampleBmpToCanvas(file, n, small)) {
      dsn_bitmap(static_cast<int16_t>(card.x + (w - tw) / 2), static_cast<int16_t>(card.y + 8), static_cast<int16_t>(tw),
                 static_cast<int16_t>(th), small.data(), static_cast<uint32_t>(small.sizeBytes()),
                 static_cast<uint16_t>(tw), static_cast<uint16_t>(th), 0, 0, DSN_COLOR_BLACK, 0);
    }
    const int y = card.y + h - kLabelH;
    ui::fill(ui::Rect{card.x + 2, y, w - 4, 1}, DSN_COLOR_BLACK);
    ui::Str<16> label;
    label.add(id);
    ui::text(ui::Rect{card.x + 14, y + 4, w - 120, kLabelH - 10}, label.c_str(), DSN_FONT_BODY, DSN_ALIGN_LEFT);
    kit::button(ui::Rect{card.x + w - 100, y + 4, 94, kLabelH - 10}, asked == id ? "Sure?" : "Delete", kDelete + i,
                asked == id, DSN_FONT_SMALL);
    kit::pick(card, kOpen + i);
  }
  if (pageCount > 1) {
    ui::Str<16> s;
    s.add(page + 1).add(" / ").add(pageCount);
    ui::text(ui::Rect{kit::kMargin, kit::bottom() - 32, kit::inner(), 26}, s.c_str(), DSN_FONT_SMALL);
  }
}

void erase(const int id) {
  char path[200];
  drawing::pathOf(folder, id, path);
  dsn_fs_delete(path, ui::len(path));
  scan();
  if (id == set.current) open(count > 0 ? ids[count - 1] : 1);
}

int unusedId() {
  int id = 1;
  while (listed(id)) ++id;
  return id;
}

void browse() {
  scan();
  page = 0;
  for (int i = 0; i < count; ++i) {
    if (ids[i] == set.current) page = i / kPerPage;
  }
  asked = 0;
  kit::finish = true;
  for (;;) {
    const int pageCount = count > 0 ? (count + kPerPage - 1) / kPerPage : 1;
    if (page >= pageCount) page = pageCount - 1;
    const int a = kit::ask(drawPages);
    const int before = asked;
    asked = 0;
    if (a == kit::kBack) return;
    if (a == kit::kPageDown) {
      page = (page + 1) % pageCount;
    } else if (a == kit::kPageUp) {
      page = (page + pageCount - 1) % pageCount;
    } else if (a == kNew) {
      if (count >= drawing::kMaxDrawings) {
        kit::tell("Drawings", "There are 99 drawings here. Delete one to make room.");
        continue;
      }
      open(unusedId());
      return;
    } else if (a >= kDelete) {
      const int id = ids[page * kPerPage + a - kDelete];
      if (before == id) {
        erase(id);
      } else {
        asked = id;
      }
    } else if (a >= kOpen) {
      open(ids[page * kPerPage + a - kOpen]);
      return;
    }
  }
}

}  // namespace

int main() {
  if (!ui::hasTouch()) {
    kit::tell("Drawing", "Drawing needs a touch screen.");
    return 0;
  }
  layout();
  if (!canvas.init(area.w, area.h, take, give)) return 1;
  history.configure(canvas.sizeBytes(), take, give);
  Settings kept = {};
  if (store::load("drawing.set", &kept, sizeof kept) == static_cast<int>(sizeof kept) && kept.magic == kMagic &&
      kept.current >= 1 && kept.current <= 9999 && kept.tool <= 1 && kept.size <= 2) {
    set = kept;
  }
  if (!findFolder()) return 1;
  scan();
  open(set.current);
  for (;;) {
    const int a = follow();
    saveOrTell();
    if (a == kLeave) break;
    browse();
    saveSettings();
  }
  saveSettings();
  return 0;
}
