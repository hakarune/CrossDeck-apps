// The screen kit of the list-and-text apps: a title bar, buttons, lists, long
// text in pages, notices and downloads. A screen is a function that draws
// everything from the app's state and names what can be picked; ask() shows it
// and answers with what the reader picked, by touch or with the buttons.
// GPL-3.0-or-later.
#pragma once

#include "deckpp.h"
#include "emblem.h"

namespace kit {

// What ask() answers besides the ids a screen gives its places.
enum : int { kNothing = -1, kBack = -2, kPageUp = -3, kPageDown = -4 };

constexpr int kMargin = 24;
constexpr int kBarH = 72;
constexpr int kRowH = 64;
constexpr int kButtonH = 68;
constexpr int kGap = 12;
constexpr int kMaxTargets = 72;

struct Target {
  ui::Rect r;
  int id;
  bool dark;  // black underneath: the frame shows as a white line inside it
};

inline Target targets[kMaxTargets];
inline int targetCount = 0;
inline int focus = 0;
inline int focusId = kNothing;  // where the frame should start, by id
inline bool pages = false;      // this screen turns pages
inline bool held = false;       // the last pick was a long press
inline ui::Rect hot;            // where the last pick was

inline int bottom() { return ui::height() - ui::hintBand(); }
inline int inner() { return ui::width() - 2 * kMargin; }

inline void pick(const ui::Rect& r, const int id, const bool dark = false) {
  if (targetCount < kMaxTargets) targets[targetCount++] = Target{r, id, dark};
}

inline void begin(const char* title, const char* right = nullptr, const int rightId = kNothing) {
  dsn_clear();
  targetCount = 0;
  pages = false;
  int x = kMargin;
  if (ui::hasTouch()) {
    const int mid = kBarH / 2;
    dsn_line(static_cast<int16_t>(36), static_cast<int16_t>(mid - 13), 23, static_cast<int16_t>(mid), 4,
             DSN_COLOR_BLACK);
    dsn_line(23, static_cast<int16_t>(mid), static_cast<int16_t>(36), static_cast<int16_t>(mid + 13), 4,
             DSN_COLOR_BLACK);
    dsn_back_button(0, 0, 64, kBarH);
    x = 64;
  }
  // The app's picture goes before the title of its opening screen only.
  static const char* opening = title;
  if (title == opening) {
    emblem_draw(x, (kBarH - 48) / 2 - 1, 48);
    x += 48 + 12;
  }
  int rightW = 0;
  if (right != nullptr && right[0] != '\0') {
    rightW = ui::textWidth(right, ui::len(right), DSN_FONT_SMALL, 0) + (rightId == kNothing ? 4 : 32);
    const ui::Rect r{ui::width() - kMargin - rightW, 12, rightW, kBarH - 24};
    ui::text(r, right, DSN_FONT_SMALL, rightId == kNothing ? DSN_ALIGN_RIGHT : DSN_ALIGN_CENTER);
    if (rightId != kNothing) ui::frame(r, DSN_COLOR_BLACK, 2, 8);
  }
  ui::text(ui::Rect{x, 8, ui::width() - x - kMargin - rightW - 8, kBarH - 14}, title, DSN_FONT_TITLE, DSN_ALIGN_LEFT);
  ui::fill(ui::Rect{0, kBarH - 3, ui::width(), 3}, DSN_COLOR_BLACK);
  // The bar's button comes last in the button order: screens add it with bar().
  if (rightId != kNothing) {
    targets[kMaxTargets - 1] = Target{ui::Rect{ui::width() - kMargin - rightW, 12, rightW, kBarH - 24}, rightId, false};
  } else {
    targets[kMaxTargets - 1].id = kNothing;
  }
}

inline void button(const ui::Rect& r, const char* label, const int id, const bool filled = false,
                   const uint8_t font = DSN_FONT_BODY) {
  if (filled) {
    dsn_fill_round(static_cast<int16_t>(r.x), static_cast<int16_t>(r.y), static_cast<int16_t>(r.w),
                   static_cast<int16_t>(r.h), DSN_COLOR_BLACK, 12, 15);
  } else {
    ui::frame(r, DSN_COLOR_BLACK, 2, 12);
  }
  ui::text(ui::Rect{r.x + 10, r.y + 8, r.w - 20, r.h - 16}, label, font, DSN_ALIGN_CENTER, 2,
           filled ? DSN_TEXT_INVERTED : 0);
  pick(r, id, filled);
}

// Buttons side by side along the bottom, from footerTop() down. Drawn after a
// list, so that the frame meets the list first.
inline int footerTop() { return bottom() - kButtonH - 10; }
struct Choice {
  const char* label;
  int id;
  bool filled;
};
inline int footer(const Choice* c, const int n) {
  const int y = footerTop();
  const int w = (inner() - (n - 1) * kGap) / n;
  // One size for all of them: the small one if any label needs it.
  uint8_t font = DSN_FONT_BODY;
  for (int i = 0; i < n; ++i) {
    if (ui::textWidth(c[i].label, ui::len(c[i].label), DSN_FONT_BODY, 0) > w - 20) font = DSN_FONT_SMALL;
  }
  for (int i = 0; i < n; ++i) {
    button(ui::Rect{kMargin + i * (w + kGap), y, w, kButtonH}, c[i].label, c[i].id, c[i].filled, font);
  }
  return y;
}

// What a value at the right gets beside its width. The reader counts a space a
// little wider when it breaks lines, so values of several words need more.
inline int valueRoom = 4;

// One line of a list: a name, a value at the right, and a thin rule below.
inline void row(const ui::Rect& r, const char* name, const char* value, const int id, const bool strong = false, const int indent = 0) {
  int valueW = 0;
  if (value != nullptr && value[0] != '\0') {
    valueW = ui::textWidth(value, ui::len(value), DSN_FONT_SMALL, 0) + valueRoom;
    if (valueW > r.w / 2) valueW = r.w / 2;
    ui::text(ui::Rect{r.x + r.w - valueW - 8, r.y + 4, valueW, r.h - 10}, value, DSN_FONT_SMALL, DSN_ALIGN_RIGHT);
    valueW += 12;
  }
  ui::text(ui::Rect{r.x + 8 + indent, r.y + 4, r.w - valueW - 16 - indent, r.h - 10}, name, DSN_FONT_BODY, DSN_ALIGN_LEFT, 2,
           strong ? DSN_TEXT_BOLD : 0);
  ui::fill(ui::Rect{r.x, r.y + r.h - 1, r.w, 1}, DSN_COLOR_BLACK);
  if (id != kNothing) pick(r, id);
}

// A list that turns pages. `name` and `value` give line i's texts; picking
// line i answers firstId + i.
struct List {
  int top = 0;
  int count = 0;
  int rows = 1;
  using Text = const char* (*)(int);
  void draw(const int y, const int end, const Text name, const Text value, const int firstId, const int h = kRowH,
            const int indent = 0) {
    rows = (end - y - 30) / h;
    if (count * h <= end - y) rows = (end - y) / h;
    if (rows < 1) rows = 1;
    if (top >= count) top = count > 0 ? (count - 1) / rows * rows : 0;
    for (int i = 0; i < rows && top + i < count; ++i) {
      const char* v = value != nullptr ? value(top + i) : nullptr;
      static char kept[64];
      deck_copy(kept, sizeof kept, v != nullptr ? v : "");
      row(ui::Rect{kMargin, y + i * h, inner(), h}, name(top + i), kept, firstId + top + i, false, indent);
    }
    if (count > rows) {
      pages = true;
      ui::Str<32> s;
      s.add(top / rows + 1).add(" / ").add((count + rows - 1) / rows);
      ui::text(ui::Rect{kMargin, end - 28, inner(), 26}, s.c_str(), DSN_FONT_SMALL);
    }
  }
  bool turn(const int answer) {
    if (answer == kPageDown) {
      top = top + rows < count ? top + rows : 0;
      return true;
    }
    if (answer == kPageUp) {
      top = top > 0 ? (top > rows ? top - rows : 0) : (count > 0 ? (count - 1) / rows * rows : 0);
      return true;
    }
    return false;
  }
};

inline void drawFocus() {
  if (ui::hasTouch() || targetCount == 0) return;
  const ui::Rect& r = targets[focus].r;
  ui::frame(ui::Rect{r.x - 4, r.y - 4, r.w + 8, r.h + 8}, DSN_COLOR_WHITE, 3, 14);
  ui::frame(ui::Rect{r.x - 1, r.y - 1, r.w + 2, r.h + 2}, DSN_COLOR_BLACK, 5, 12);
  if (targets[focus].dark) ui::frame(ui::Rect{r.x + 5, r.y + 5, r.w - 10, r.h - 10}, DSN_COLOR_WHITE, 3, 9);
}

// The nearest place in the row above (-1) or below (1), or -1.
inline int neighbour(const int dir) {
  const ui::Rect& from = targets[focus].r;
  const int fx = from.x + from.w / 2;
  const int fy = from.y + from.h / 2;
  int best = -1;
  int bestScore = 0;
  for (int i = 0; i < targetCount; ++i) {
    const ui::Rect& r = targets[i].r;
    const int dy = (r.y + r.h / 2 - fy) * dir;
    if (dy <= from.h / 3) continue;
    int dx = r.x + r.w / 2 - fx;
    if (dx < 0) dx = -dx;
    if (r.x <= fx && fx < r.x + r.w) dx = 0;
    const int score = dy * 3 + dx;
    if (best < 0 || score < bestScore) {
      best = i;
      bestScore = score;
    }
  }
  return best;
}

inline bool finish = false;  // draw the next screen with a clean refresh

inline int ask(void (*draw)(), const char* confirm = "Select") {
  held = false;
  bool fresh = true;
  for (;;) {
    draw();
    if (targets[kMaxTargets - 1].id != kNothing && targetCount < kMaxTargets - 1) {
      targets[targetCount++] = targets[kMaxTargets - 1];
    }
    if (fresh && focusId != kNothing) {
      focus = 0;
      for (int i = 0; i < targetCount; ++i) {
        if (targets[i].id == focusId) focus = i;
      }
    }
    fresh = false;
    focusId = kNothing;
    if (focus >= targetCount) focus = targetCount > 0 ? targetCount - 1 : 0;
    drawFocus();
    ui::Str<64> h;
    h.add("Back\n").add(targetCount > 0 ? confirm : "").add("\nPrev\nNext");
    ui::hints(h.c_str());
    if (finish) {
      dsn_refresh_full();
    } else {
      dsn_refresh();
    }
    finish = false;
    const unsigned e = dsn_wait_event();
    switch (DSN_EV_TYPE(e)) {
      case DSN_EV_BACK:
        return kBack;
      case DSN_EV_SWIPE_UP:
      case DSN_EV_SWIPE_LEFT:
        if (pages) return kPageDown;
        break;
      case DSN_EV_SWIPE_DOWN:
      case DSN_EV_SWIPE_RIGHT:
        if (pages) return kPageUp;
        break;
      case DSN_EV_LONG_PRESS:
      case DSN_EV_TAP: {
        const int x = static_cast<int>(DSN_EV_X(e));
        const int y = static_cast<int>(DSN_EV_Y(e));
        for (int i = 0; i < targetCount; ++i) {
          if (!targets[i].r.contains(x, y)) continue;
          focus = i;
          hot = targets[i].r;
          held = DSN_EV_TYPE(e) == DSN_EV_LONG_PRESS;
          return targets[i].id;
        }
        if (pages && y > kBarH) return x < ui::width() / 3 ? kPageUp : kPageDown;
        break;
      }
      case DSN_EV_CONFIRM:
        if (targetCount == 0) return pages ? kPageDown : kNothing;
        held = (e & DSN_EV_LONG_PRESS_FLAG) != 0;
        hot = targets[focus].r;
        return targets[focus].id;
      case DSN_EV_PREV:
      case DSN_EV_NEXT: {
        const int dir = DSN_EV_TYPE(e) == DSN_EV_NEXT ? 1 : -1;
        if (targetCount == 0) {
          if (pages) return dir > 0 ? kPageDown : kPageUp;
          break;
        }
        if ((e & DSN_EV_HORIZONTAL) != 0) {
          if (targetCount == 1 && pages) return dir > 0 ? kPageDown : kPageUp;
          focus = (focus + dir + targetCount) % targetCount;
          break;
        }
        const int to = neighbour(dir);
        if (to >= 0) {
          focus = to;
        } else if (pages) {
          focus = dir > 0 ? 0 : targetCount - 1;
          return dir > 0 ? kPageDown : kPageUp;
        } else {
          focus = dir > 0 ? 0 : targetCount - 1;
        }
        break;
      }
      default:
        break;
    }
  }
}

// ---- Notices ---------------------------------------------------------------

// Shows a line and returns at once: put it before slow work.
inline void busy(const char* title, const char* s) {
  begin(title);
  ui::text(ui::Rect{kMargin, kBarH + 20, inner(), bottom() - kBarH - 40}, s, DSN_FONT_BODY, DSN_ALIGN_CENTER, 8);
  ui::hints("Back\n\n\n");
  dsn_refresh();
}

// A message with up to two buttons; answers 0, 1 or kBack.
inline const char* tellTitle;
inline const char* tellText;
inline const char* tellYes;
inline const char* tellNo;
inline void drawTell() {
  begin(tellTitle);
  Choice c[2] = {{tellYes, 0, true}, {tellNo, 1, false}};
  const int y = footer(c, tellNo != nullptr ? 2 : 1);
  ui::text(ui::Rect{kMargin, kBarH + 16, inner(), y - kBarH - 32}, tellText, DSN_FONT_BODY, DSN_ALIGN_CENTER, 12);
}
inline int tell(const char* title, const char* s, const char* yes = "OK", const char* no = nullptr) {
  tellTitle = title;
  tellText = s;
  tellYes = yes;
  tellNo = no;
  focus = 0;
  int a = kNothing;
  while (a == kNothing) a = ask(drawTell);
  focus = 0;
  return a;
}

// The reader's own keyboard. False when it was left without a text.
inline bool type(const char* prompt, char* out, const unsigned cap) {
  const int n = dsn_text_input(prompt, ui::len(prompt), out, cap - 1);
  if (n <= 0) return false;
  out[n < static_cast<int>(cap) ? n : static_cast<int>(cap) - 1] = '\0';
  return true;
}

// ---- Long text ---------------------------------------------------------------

// How many bytes of s, which ends at `end`, go on one line w wide. Breaks at a
// space or a newline, both of which are counted in.
inline int lineBytes(const char* s, const char* end, const int w, const uint8_t font) {
  const char* p = s;
  const char* fit = s;
  int x = 0;
  const int space = ui::textWidth("n n", 3, font, 0) - 2 * ui::textWidth("n", 1, font, 0);
  while (p < end) {
    if (*p == '\n') return static_cast<int>(p + 1 - s);
    if (*p == ' ') {
      x += space;
      ++p;
      fit = p;
      continue;
    }
    const char* q = p;
    while (q < end && *q != ' ' && *q != '\n' && q - p < 120) ++q;
    int word = ui::textWidth(p, static_cast<unsigned>(q - p), font, 0);
    if (x + word > w) {
      if (fit > s) return static_cast<int>(fit - s);
      // One word wider than the line: as many letters as fit.
      while (q > p + 1 && word > w) {
        --q;
        while (q > p + 1 && (*q & 0xC0) == 0x80) --q;
        word = ui::textWidth(p, static_cast<unsigned>(q - p), font, 0);
      }
      return static_cast<int>(q - s);
    }
    x += word;
    p = q;
    fit = p;
  }
  return static_cast<int>(end - s);
}

// Draws text from `from` until the box is full; answers where the next page
// starts (the text's length when it all fitted). With draw false it only
// measures.
inline int page(const char* s, const int size, int from, const ui::Rect& r, const uint8_t font = DSN_FONT_BODY,
                const bool draw = true) {
  const int lh = ui::lineHeight(font);
  int y = r.y;
  while (from < size && s[from] == '\n') ++from;
  while (from < size && y + lh <= r.y + r.h) {
    const int n = lineBytes(s + from, s + size, r.w, font);
    if (n <= 0) break;
    int shown = n;
    while (shown > 0 && (s[from + shown - 1] == '\n' || s[from + shown - 1] == ' ')) --shown;
    if (draw && shown > 0) {
      dsn_text_box(static_cast<int16_t>(r.x), static_cast<int16_t>(y), static_cast<int16_t>(r.w + 12),
                   static_cast<int16_t>(lh), s + from, static_cast<uint32_t>(shown), font, DSN_ALIGN_LEFT, 1, 0);
    }
    from += n;
    y += shown == 0 ? lh / 2 : lh;
  }
  return from;
}

// A text read in pages, with the way back remembered.
struct Pages {
  static constexpr int kMax = 400;
  int start[kMax];
  int at = 0;
  int next = 0;
  void open() {
    at = 0;
    start[0] = 0;
  }
  void draw(const char* s, const int size, const ui::Rect& r, const uint8_t font) {
    next = page(s, size, start[at], r, font);
    pages = true;
  }
  // False when there is no page that way.
  bool turn(const int answer, const int size) {
    if (answer == kPageDown) {
      if (next >= size || at + 1 >= kMax) return false;
      start[++at] = next;
      return true;
    }
    if (answer == kPageUp && at > 0) {
      --at;
      return true;
    }
    return false;
  }
};

// ---- The network ---------------------------------------------------------------

// Joins the reader's saved Wi-Fi, saying so. False when it cannot.
inline bool online(const char* title) {
  busy(title, "Joining Wi-Fi...");
  const int r = dsn_wifi_connect();
  if (r == 0) return true;
  if (r != DSN_ERR_CANCELLED) {
    tell(title, "No Wi-Fi. Join a network once in the reader's own settings, then try again.");
  }
  return false;
}

// GETs url into out, ended with a NUL. Answers the body's length, or a
// negative error; another status than 200 is DSN_ERR_IO.
inline int get(const char* url, char* out, const int cap) {
  static char head[700];
  int n = deck_append(head, 0, sizeof head, "GET ");
  n = deck_append(head, n, sizeof head, url);
  const int got = dsn_net_request(head, static_cast<uint32_t>(n), "", 0, out, static_cast<uint32_t>(cap - 1));
  if (got < 4) return got < 0 ? got : DSN_ERR_IO;
  const int status = static_cast<uint8_t>(out[0]) | static_cast<uint8_t>(out[1]) << 8;
  deck_memmove(out, out + 4, static_cast<size_t>(got - 4));
  out[got - 4] = '\0';
  return status == 200 ? got - 4 : DSN_ERR_IO;
}

// GETs url into a file on the card.
inline int fetch(const char* url, const char* path) {
  static char head[700];
  int n = deck_append(head, 0, sizeof head, "GET ");
  n = deck_append(head, n, sizeof head, url);
  return dsn_fetch_to_sd(head, static_cast<uint32_t>(n), path, ui::len(path));
}

// Adds text to a URL with everything but letters and digits escaped.
inline int addEscaped(char* out, int n, const int cap, const char* s) {
  static const char kHex[] = "0123456789ABCDEF";
  for (; *s != '\0' && n + 4 < cap; ++s) {
    const uint8_t c = static_cast<uint8_t>(*s);
    if ((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '-' || c == '.') {
      out[n++] = static_cast<char>(c);
    } else {
      out[n++] = '%';
      out[n++] = kHex[c >> 4];
      out[n++] = kHex[c & 15];
    }
  }
  out[n] = '\0';
  return n;
}

}  // namespace kit
