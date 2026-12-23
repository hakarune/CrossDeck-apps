// Cards for CrossDeck: loyalty cards with the barcodes a till reads, badges,
// and pictures of either. GPL-3.0-or-later.
#include <initializer_list>

#include "bmp.h"
#include "kit.h"
#include "logic.h"

namespace cd = cards;

namespace {

enum : int { kAdd = 1, kImport, kHelp, kDetails, kKind, kNumber, kDelete, kItem = 100, kChoice = 300 };

constexpr char kTitleBar[] = "CARDS";
constexpr int kMaxItems = 120;
constexpr int kTextMax = 14 * 1024;
constexpr int kLoose = cd::kWindow;

cd::Item items[kMaxItems];
int count = 0;
// The words of all items. Loading starts it afresh.
char text[kTextMax];
int used = 0;
// For whatever is being done: a zip's window, a file being written, a list
// of files or a picture's rows.
uint8_t loose[kLoose + 4];
codes::Picture code;
int codeOf = -1;  // the item it shows
bool codeOk = false;

char folder[160];     // "/cards/", or this app's own
char importName[80];  // a Catima export waiting there
kit::List list;
kit::List kindList;
int chosen = 0;
bool lost = false;  // the list on the card did not all fit

// ---- Files ---------------------------------------------------------------------

struct Path {
  char s[260];
  explicit Path(const char* name) {
    const int n = deck_copy(s, sizeof s, folder);
    deck_append(s, n, sizeof s, name);
  }
};
int readAt(const char* path, const uint32_t at, void* to, const uint32_t size) {
  return dsn_fs_read_at(path, ui::len(path), at, to, size);
}

const char* keep(const char* s) {
  const int n = static_cast<int>(ui::len(s)) + 1;
  if (n == 1) return "";
  if (used + n > kTextMax) return nullptr;
  char* to = text + used;
  deck_memcpy(to, s, static_cast<size_t>(n));
  used += n;
  return to;
}

void loadList(const char* name, const bool badges) {
  const Path p(name);
  const int room = kTextMax - used - 1;
  if (room < 16) return;
  const int n = readAt(p.s, 0, text + used, static_cast<uint32_t>(room));
  if (n <= 0) return;
  if (n == room) lost = true;
  text[used + n] = '\0';
  count += cd::parse(text + used, items + count, kMaxItems - count, badges);
  used += n + 1;
}

bool mentioned(const char* name) {
  for (int i = 0; i < count; ++i) {
    for (const cd::Field f : {cd::Front, cd::Back, cd::Photo, cd::Logo}) {
      if (cd::sameLoosely(items[i].f[f], name)) return true;
    }
  }
  return false;
}

void load() {
  used = count = 0;
  codeOf = -1;
  lost = false;
  importName[0] = '\0';
  loadList("cards.csv", false);
  loadList("badges.csv", true);
  // What else is in the folder: pictures, and an export to take in.
  char* names = reinterpret_cast<char*>(loose);
  const int n = dsn_fs_list(folder, ui::len(folder), names, kLoose);
  names[n > 0 ? n : 0] = '\0';
  const int listed = count;
  for (char* p = names; *p != '\0';) {
    char* end = p;
    while (*end != '\0' && *end != '\n') ++end;
    char* next = *end != '\0' ? end + 1 : end;
    *end = '\0';
    if (p[0] != '.' && cd::isPicture(p) && !cd::ends(p, "~") && count < kMaxItems) {
      bool ours = false;  // a picture that came with a Catima export or was made here
      for (const char* own : {"catima-", "pic-"}) {
        int k = 0;
        while (own[k] != '\0' && p[k] == own[k]) ++k;
        ours = ours || own[k] == '\0';
      }
      const int all = count;
      count = listed;
      const bool known = ours || mentioned(p);
      count = all;
      if (!known) {
        cd::Item& it = items[count];
        for (const char*& f : it.f) f = "";
        it.badge = true;
        const char* file = keep(p);
        for (char* q = end; q > p; --q) {
          if (*q == '.') {
            *q = '\0';
            break;
          }
        }
        const char* name = keep(p);
        if (file != nullptr && name != nullptr) {
          it.f[cd::Front] = file;
          it.f[cd::Store] = name;
          ++count;
        }
      }
    }
    if ((cd::ends(p, ".zip") || cd::same(p, "catima.csv")) && importName[0] == '\0' && ui::len(p) < sizeof importName) {
      deck_copy(importName, sizeof importName, p);
    }
    p = next;
  }
  cd::sort(items, count);
}

bool save() {
  char* out = reinterpret_cast<char*>(loose);
  int n = cd::writeHead(out, kLoose);
  for (int i = 0; i < count && n >= 0; ++i) {
    if (!items[i].badge) n = cd::writeItem(out, n, kLoose, items[i]);
  }
  const Path p("cards.csv");
  const bool ok = !lost && n > 0 && dsn_fs_write(p.s, ui::len(p.s), out, static_cast<uint32_t>(n)) == n;
  if (!ok) kit::tell(kTitleBar, lost ? "There are more cards on the SD card than there is room for here, so nothing was changed."
                                     : "The cards could not be saved. The SD card may be full.");
  return ok;
}

// ---- Codes -----------------------------------------------------------------------

// Draws a code as large as it goes with whole pixels, and with the white
// around it that scanners need. False when it does not fit.
bool drawCode(const ui::Rect& box, const codes::Type type) {
  const bool square = codes::isSquare(type);
  const bool stripes = code.h == 1;
  const int quiet = square ? 4 : stripes ? 10 : 2;
  const int w = code.w + 2 * quiet;
  const int tall = square ? code.h + 2 * quiet : code.h * 3 + 2 * quiet;
  int across = box.w / w;
  int along = box.h / w;  // turned a quarter
  if (!stripes) {
    if (box.h / tall < across) across = box.h / tall;
    if (box.w / tall < along) along = box.w / tall;
  }
  const bool turned = !square && along > across && across < 3;
  const int px = turned ? along : across;
  if (px < 1) return false;
  int pw = code.w * px;
  int ph = square ? code.h * px : stripes ? (turned ? box.w - 40 : box.h) : code.h * 3 * px;
  if (stripes && ph > 280) ph = 280;
  if (stripes && ph > pw * 2 / 3 && ph > 90) ph = pw * 2 / 3 > 90 ? pw * 2 / 3 : 90;
  if (turned) {
    const int t = pw;
    pw = ph;
    ph = t;
  }
  dsn_bitmap(static_cast<int16_t>(box.x + (box.w - pw) / 2), static_cast<int16_t>(box.y + (box.h - ph) / 2), static_cast<int16_t>(pw),
             static_cast<int16_t>(ph), code.bits, static_cast<uint32_t>(code.stride * code.h), static_cast<uint16_t>(code.w),
             static_cast<uint16_t>(code.h), 1, 1, DSN_COLOR_BLACK, turned ? 1 : 0);
  return true;
}
void makeCode(const int i) {
  if (codeOf == i) return;
  codeOf = i;
  codeOk = codes::make(cd::kind(items[i].f[cd::Kind]), cd::coded(items[i]), code);
}

// ---- Pictures ----------------------------------------------------------------------

struct Shown {
  char path[200];
  bmp::Head head;
  bool turned;
  bool ok;
};
Shown pictures[2];

// Makes ready the picture `name` for a box: the reader turns it into black
// and white once, and the result is kept.
void prepare(Shown& s, const char* name, const int w, const int h, const bool mayTurn) {
  s.ok = false;
  if (name[0] == '\0') return;
  const Path p(name);
  int pw = 0;
  int ph = 0;
  const auto at = [&p](const uint32_t from, uint8_t* to, const uint32_t size) { return readAt(p.s, from, to, size); };
  if (!cd::pictureSize(at, pw, ph)) return;
  s.turned = mayTurn && pw > ph && h > w;
  const int ask = cd::heightToAsk(pw, ph, s.turned ? h : w, s.turned ? w : h);
  // Known again by its name and its first bytes.
  uint32_t id = 2166136261u ^ static_cast<uint32_t>(ask);
  for (const char* q = name; *q != '\0'; ++q) id = (id ^ static_cast<uint8_t>(*q)) * 16777619u;
  const int n = readAt(p.s, 0, loose, 2048);
  for (int i = 0; i < n; ++i) id = (id ^ loose[i]) * 16777619u;
  ui::Str<20> file;
  file.add("pic-");
  for (int shift = 28; shift >= 0; shift -= 4) {
    const char digit[2] = {"0123456789abcdef"[id >> shift & 15], '\0'};
    file.add(digit);
  }
  file.add(".bmp");
  if (!store::path(s.path, sizeof s.path, file.c_str())) return;
  uint8_t head[80];
  int got = readAt(s.path, 0, head, sizeof head);
  if (got <= 0) {
    kit::busy(kTitleBar, "Making the picture ready. This is only slow the first time...");
    if (dsn_image_convert(p.s, ui::len(p.s), s.path, ui::len(s.path), static_cast<uint16_t>(ask)) <= 0) return;
    got = readAt(s.path, 0, head, sizeof head);
  }
  s.ok = bmp::head(head, got, s.head);
}

// Draws it in the middle of a box, a band of rows at a time from the card.
void drawPicture(const Shown& s, const ui::Rect& box) {
  if (!s.ok) return;
  const bmp::Picture& p = s.head.p;
  const int w = s.turned ? p.height : p.width;
  const int h = s.turned ? p.width : p.height;
  const int x = box.x + (box.w - w) / 2;
  const int y = box.y + (box.h - h) / 2;
  int band = kLoose / p.stride;
  if (band > 64) band = 64;
  for (int from = 0; from < p.height; from += band) {
    const int rows = p.height - from < band ? p.height - from : band;
    const int first = s.head.topDown ? from : p.height - from - rows;
    const int size = rows * p.stride;
    if (readAt(s.path, static_cast<uint32_t>(p.from + first * p.stride), loose, static_cast<uint32_t>(size)) != size) return;
    bmp::turn(loose, rows, s.head);
    // The bitmap is given with its padding, which has no ink.
    const int wide = p.stride * 8;
    if (s.turned) {
      dsn_bitmap(static_cast<int16_t>(x + p.height - from - rows), static_cast<int16_t>(y), static_cast<int16_t>(rows),
                 static_cast<int16_t>(wide), loose, static_cast<uint32_t>(size), static_cast<uint16_t>(wide), static_cast<uint16_t>(rows),
                 1, 0, DSN_COLOR_BLACK, 1);
    } else {
      dsn_bitmap(static_cast<int16_t>(x), static_cast<int16_t>(y + from), static_cast<int16_t>(wide), static_cast<int16_t>(rows), loose,
                 static_cast<uint32_t>(size), static_cast<uint16_t>(wide), static_cast<uint16_t>(rows), 1, 0, DSN_COLOR_BLACK, 0);
    }
  }
}

// ---- One card ------------------------------------------------------------------------

enum class View : uint8_t { Code, Badge, Front, Back };
View views[4];
int viewCount = 0;
int view = 0;

void drawCodeView() {
  const cd::Item& it = items[chosen];
  kit::begin(it.f[cd::Store][0] != '\0' ? it.f[cd::Store] : kTitleBar);
  const int foot = kit::footerTop();
  const int top = kit::kBarH + 12;
  const char* number = it.f[cd::Number];
  const ui::Rect box{12, top, ui::width() - 24, foot - top - 110};
  const codes::Type type = cd::kind(it.f[cd::Kind]);
  if (!codeOk || !drawCode(box, type)) {
    const char* why = "";
    if (type == codes::None) {
      why = it.f[cd::Kind][0] != '\0' ? "This kind of barcode cannot be drawn here. The number can be typed in at the till." : "";
    } else {
      why = codeOk ? "The barcode is too wide for this screen." : "This number does not suit the kind of barcode chosen. See DETAILS.";
    }
    if (why[0] != '\0') ui::text(ui::Rect{kit::kMargin, top, kit::inner(), box.h / 2}, why, DSN_FONT_BODY, DSN_ALIGN_CENTER, 5);
  }
  if (number[0] == '\0') number = cd::coded(it);
  const int size = static_cast<int>(ui::len(number));
  if (ui::textWidth(number, ui::len(number), DSN_FONT_SMALL, 0) <= kit::inner()) {
    ui::text(ui::Rect{kit::kMargin, foot - 100, kit::inner(), 60}, number, DSN_FONT_TITLE);
  } else {
    // Too long for a line, and with no spaces to break it at.
    kit::page(number, size, 0, ui::Rect{kit::kMargin, foot - 106, kit::inner(), 76}, DSN_FONT_SMALL);
  }
  if (viewCount > 1) {
    ui::Str<24> s;
    s.add("1 of ").add(viewCount);
    ui::text(ui::Rect{kit::kMargin, foot - 32, kit::inner(), 26}, s.c_str(), DSN_FONT_SMALL);
  }
  const kit::Choice c[] = {{"DETAILS", kDetails, false}};
  kit::footer(c, 1);
  kit::pages = viewCount > 1;
}

void blank() {
  dsn_clear();
  kit::targetCount = 0;
  kit::targets[kit::kMaxTargets - 1].id = kit::kNothing;
  kit::pages = true;
  dsn_back_button(0, 0, 0, 0);
}

void drawPictureView() {
  blank();
  const ui::Rect all{0, 0, ui::width(), kit::bottom()};
  if (pictures[0].ok) {
    drawPicture(pictures[0], all);
  } else {
    ui::text(ui::Rect{kit::kMargin, 0, kit::inner(), all.h},
             "This picture could not be read. PNG and JPEG files up to 2,048 pixels wide work.", DSN_FONT_BODY, DSN_ALIGN_CENTER, 6);
  }
}

void drawBadgeView() {
  const cd::Item& it = items[chosen];
  blank();
  const int w = ui::width();
  const int end = kit::bottom() - 12;
  ui::frame(ui::Rect{10, 10, w - 20, end - 10}, DSN_COLOR_BLACK, 3, 24);
  const int left = 32;
  const int in = w - 2 * left;
  const bool hasCode = codeOk;
  const codes::Type type = cd::kind(it.f[cd::Kind]);
  const int codeH = !hasCode ? 0 : codes::isSquare(type) ? 170 : 110;
  // What there is, one under the other, with the room left shared out.
  const int logoH = pictures[1].ok ? 96 : 0;
  const int companyH = it.f[cd::Company][0] != '\0' ? 46 : 0;
  const int photoH = pictures[0].ok ? 280 : 0;
  const int roleH = it.f[cd::Note][0] != '\0' ? 44 : 0;
  const int numberH = it.f[cd::Number][0] != '\0' ? 28 : 0;
  constexpr int kNameH = 60;
  int parts = 1;
  int sum = kNameH + roleH + numberH;
  for (const int h : {logoH, companyH, photoH, codeH}) {
    parts += h > 0;
    sum += h;
  }
  int gap = (end - 30 - sum) / (parts + 1);
  if (gap > 60) gap = 60;
  if (gap < 0) gap = 0;
  int y = 20 + (end - 30 - sum - gap * (parts - 1)) / 2;
  if (logoH > 0) {
    drawPicture(pictures[1], ui::Rect{left, y, in, logoH});
    y += logoH + gap;
  }
  if (companyH > 0) {
    ui::text(ui::Rect{left, y, in, companyH}, it.f[cd::Company], DSN_FONT_BODY);
    y += companyH + gap;
  }
  if (photoH > 0) {
    drawPicture(pictures[0], ui::Rect{left, y, in, photoH});
    y += photoH + gap;
  }
  ui::text(ui::Rect{left, y, in, kNameH}, it.f[cd::Store], DSN_FONT_TITLE, DSN_ALIGN_CENTER, 1, DSN_TEXT_BOLD);
  y += kNameH;
  if (roleH > 0) ui::text(ui::Rect{left, y, in, roleH}, it.f[cd::Note], DSN_FONT_BODY);
  y += roleH;
  if (numberH > 0) ui::text(ui::Rect{left, y, in, numberH}, it.f[cd::Number], DSN_FONT_SMALL);
  y += numberH + gap;
  if (codeH > 0) drawCode(ui::Rect{left, y, in, codeH}, type);
}

void drawDetails() {
  const cd::Item& it = items[chosen];
  kit::begin("DETAILS");
  int y = kit::kBarH + 8;
  const auto line = [&y](const char* name, const char* value) {
    if (value[0] == '\0') return;
    kit::row(ui::Rect{kit::kMargin, y, kit::inner(), kit::kRowH}, name, value, kit::kNothing);
    y += kit::kRowH;
  };
  line("Name", it.f[cd::Store]);
  line("Number", it.f[cd::Number]);
  if (!cd::same(cd::coded(it), it.f[cd::Number])) line("In the barcode", cd::coded(it));
  const codes::Type type = cd::kind(it.f[cd::Kind]);
  line("Barcode", type == codes::None && it.f[cd::Kind][0] != '\0' ? it.f[cd::Kind] : codes::kNames[type].title);
  ui::Str<60> balance;
  if (!cd::same(it.f[cd::Balance], "0")) {
    balance.add(it.f[cd::Balance]);
    if (balance.n > 0) balance.add(" ").add(it.f[cd::Unit][0] != '\0' ? it.f[cd::Unit] : "points");
  }
  line("Balance", balance.c_str());
  char day[24];
  cd::day(it.f[cd::Expiry], day, sizeof day);
  line("Ends", day);
  const int foot = kit::footerTop();
  if (it.f[cd::Note][0] != '\0' && foot - y > 60) {
    const int h = foot - y - 20;
    ui::text(ui::Rect{kit::kMargin + 8, y + 10, kit::inner() - 16, h}, it.f[cd::Note], DSN_FONT_SMALL, DSN_ALIGN_LEFT,
             static_cast<uint8_t>(h / ui::lineHeight(DSN_FONT_SMALL)));
  }
  const kit::Choice c[] = {{"BARCODE", kKind, false}, {"NUMBER", kNumber, false}, {"DELETE", kDelete, false}};
  kit::footer(c, 3);
}

void drawKinds() {
  kit::begin("KIND OF BARCODE");
  kindList.count = codes::kTypes;
  kindList.draw(kit::kBarH + 8, kit::bottom() - 4, [](const int i) { return codes::kNames[i].title; },
                [](const int i) { return i == cd::kind(items[chosen].f[cd::Kind]) ? "CHOSEN" : ""; }, kChoice, 60);
}
bool chooseKind() {
  kit::focus = 0;
  for (;;) {
    const int a = kit::ask(drawKinds);
    if (a == kit::kBack) return false;
    if (kindList.turn(a) || a < kChoice) continue;
    items[chosen].f[cd::Kind] = codes::kNames[a - kChoice].id;
    codeOf = -1;
    return true;
  }
}

// False when the card is gone.
bool details() {
  kit::focus = 0;
  for (;;) {
    const int a = kit::ask(drawDetails);
    if (a == kit::kBack) return true;
    if (a == kKind) {
      if (chooseKind()) save();
      kit::focusId = kKind;
    }
    if (a == kNumber) {
      char typed[300];
      if (kit::type("The card's number", typed, sizeof typed)) {
        const char* s = keep(typed);
        if (s != nullptr) {
          items[chosen].f[cd::Number] = s;
          items[chosen].f[cd::Code] = "";
          codeOf = -1;
          save();
        }
      }
      kit::focusId = kNumber;
    }
    if (a == kDelete) {
      if (kit::tell(items[chosen].f[cd::Store], "Delete this card?", "DELETE", "KEEP") == 0) {
        for (int i = chosen; i + 1 < count; ++i) items[i] = items[i + 1];
        --count;
        codeOf = -1;
        save();
        return false;
      }
      kit::focusId = kDelete;
    }
  }
}

void show(const int i) {
  chosen = i;
  for (;;) {
    const cd::Item& it = items[chosen];
    makeCode(chosen);
    viewCount = 0;
    const bool front = it.f[cd::Front][0] != '\0';
    if (it.badge) {
      views[viewCount++] = front ? View::Front : View::Badge;
      if (front && it.f[cd::Back][0] != '\0') views[viewCount++] = View::Back;
      if (codeOk) views[viewCount++] = View::Code;
    } else {
      views[viewCount++] = View::Code;
      if (front) views[viewCount++] = View::Front;
      if (it.f[cd::Back][0] != '\0') views[viewCount++] = View::Back;
    }
    if (view >= viewCount) view = 0;
    const View v = views[view];
    if (v == View::Front || v == View::Back) {
      prepare(pictures[0], it.f[v == View::Front ? cd::Front : cd::Back], ui::width(), kit::bottom(), true);
    }
    if (v == View::Badge) {
      prepare(pictures[1], it.f[cd::Logo], ui::width() - 64, 96, false);
      prepare(pictures[0], it.f[cd::Photo], ui::width() - 100, 280, false);
    }
    kit::focus = 0;
    kit::finish = true;  // clean edges for the scanner
    int a = kit::kNothing;
    while (a == kit::kNothing) a = kit::ask(v == View::Code ? drawCodeView : v == View::Badge ? drawBadgeView : drawPictureView,
                                            v == View::Code ? "Details" : viewCount > 1 ? "Turn" : "");
    if (a == kit::kBack) return;
    if (a == kDetails && !it.badge && !details()) return;
    if (a == kit::kPageDown) view = (view + 1) % viewCount;
    if (a == kit::kPageUp) view = (view + viewCount - 1) % viewCount;
  }
}

// ---- New cards ---------------------------------------------------------------------------

void add() {
  if (count >= kMaxItems) {
    kit::tell(kTitleBar, "There is no room for more cards.");
    return;
  }
  char typed[300];
  if (!kit::type("Whose card is it? A shop, a library...", typed, 80)) return;
  const char* name = keep(typed);
  if (!kit::type("The number under the barcode", typed, sizeof typed)) return;
  const char* number = keep(typed);
  if (name == nullptr || number == nullptr) {
    kit::tell(kTitleBar, "There is no room for more cards.");
    return;
  }
  cd::Item& it = items[count];
  for (const char*& f : it.f) f = "";
  it.badge = false;
  it.f[cd::Store] = name;
  it.f[cd::Number] = number;
  it.f[cd::Kind] = codes::kNames[codes::guess(number)].id;
  ++count;
  cd::sort(items, count);
  save();
  for (int i = 0; i < count; ++i) {
    if (items[i].f[cd::Number] == number) {
      kit::focusId = kItem + i;
      view = 0;
      show(i);
      return;
    }
  }
}

uint32_t sizeOf(const char* path) {
  uint8_t b;
  uint32_t low = 0;  // bytes known to be there
  uint32_t step = 1u << 28;
  for (; step > 0; step >>= 1) {
    if (readAt(path, low + step - 1, &b, 1) == 1) low += step;
  }
  return low;
}

// Unpacks one file of the export to `to`.
bool unpack(const char* zip, const cd::Entry& e, const char* to) {
  uint8_t head[30];
  if (e.locked || readAt(zip, e.header, head, 30) != 30) return false;
  uint32_t at = e.header + 30 + cd::le(head + 26, 2) + cd::le(head + 28, 2);
  uint32_t left = e.packed;
  uint32_t written = 0;
  const auto out = [&](const uint8_t* s, const int size) {
    const uint32_t n = static_cast<uint32_t>(size);
    const int got = written == 0 ? dsn_fs_write(to, ui::len(to), s, n) : dsn_fs_write_at(to, ui::len(to), written, s, n);
    written += n;
    return got == size;
  };
  if (e.method == 0) {
    while (left > 0) {
      const uint32_t want = left < 8192 ? left : 8192;
      if (readAt(zip, at, loose, want) != static_cast<int>(want) || !out(loose, static_cast<int>(want))) return false;
      at += want;
      left -= want;
    }
    return written > 0;
  }
  if (e.method != 8) return false;
  static uint8_t piece[1024];
  int have = 0;
  int next = 0;
  const auto in = [&]() -> int {
    if (next == have) {
      const uint32_t want = left < sizeof piece ? left : static_cast<uint32_t>(sizeof piece);
      if (want == 0) return -1;
      have = readAt(zip, at, piece, want);
      if (have <= 0) {
        have = next = 0;
        return -1;
      }
      next = 0;
      at += static_cast<uint32_t>(have);
      left -= static_cast<uint32_t>(have);
    }
    return piece[next++];
  };
  using Work = cd::Inflate<decltype(in), decltype(out)>;
  static typename Work::Codes room[2];
  Work work{in, out, loose};
  return work.run(room) && written == e.size;
}

// "card_12_front.png" as 12 and Front.
bool cardPicture(const char* name, char* id, cd::Field& side) {
  const char* s = name;
  for (const char* q = name; *q != '\0'; ++q) {
    if (*q == '/') s = q + 1;
  }
  const char* start = "card_";
  while (*start != '\0') {
    if (*s++ != *start++) return false;
  }
  int n = 0;
  while (codes::isDigit(*s) && n < 10) id[n++] = *s++;
  id[n] = '\0';
  if (cd::same(s, "_front.png")) {
    side = cd::Front;
  } else if (cd::same(s, "_back.png")) {
    side = cd::Back;
  } else {
    return false;
  }
  return n > 0;
}

void import() {
  const Path source(importName);
  const bool zip = cd::ends(importName, ".zip");
  char csv[200];
  if (!store::path(csv, sizeof csv, "import.csv")) return;
  kit::busy("IMPORT", "Reading the export...");
  const auto at = [&source](const uint32_t from, uint8_t* to, const uint32_t size) { return readAt(source.s, from, to, size); };
  const uint32_t size = zip ? sizeOf(source.s) : 0;
  bool found = !zip;
  bool locked = false;
  if (zip) {
    cd::entries(size, at, [&](const cd::Entry& e) {
      if (!cd::ends(e.name, "catima.csv")) return true;
      locked = e.locked;
      found = unpack(source.s, e, csv);
      return false;
    });
  }
  if (!found) {
    kit::tell("IMPORT", locked ? "The export has a password. Make another in Catima without one."
                               : "No cards were found in it. It should be the .zip file that Catima's export makes.");
    return;
  }
  const char* from = zip ? csv : source.s;
  const int got = readAt(from, 0, loose, kLoose);
  store::remove("import.csv");
  if (got == kLoose) {
    kit::tell("IMPORT", "The export is too large for this app: it takes about a hundred cards.");
    return;
  }
  loose[got > 0 ? got : 0] = '\0';
  const int old = count;
  const int came = cd::parse(reinterpret_cast<char*>(loose), items + old, kMaxItems - old, false);
  int fresh = 0;
  int same = 0;
  int left = 0;
  bool full = came == kMaxItems - old;
  int end = old;
  for (int i = 0; i < came; ++i) {
    cd::Item it = items[old + i];
    if (it.f[cd::Archive][0] == '1') {
      ++left;
      continue;
    }
    int place = -1;
    for (int k = 0; k < end && place < 0; ++k) {
      if (!items[k].badge && cd::same(items[k].f[cd::Store], it.f[cd::Store]) && cd::same(items[k].f[cd::Number], it.f[cd::Number])) place = k;
    }
    bool room = true;
    for (const char*& f : it.f) {
      const char* s = keep(f);
      room = room && s != nullptr;
      f = s != nullptr ? s : "";
    }
    if (!room) {
      full = true;
      break;
    }
    if (place >= 0) {
      it.f[cd::Front] = items[place].f[cd::Front];
      it.f[cd::Back] = items[place].f[cd::Back];
      items[place] = it;
      ++same;
    } else {
      items[end++] = it;
      ++fresh;
    }
  }
  count = end;
  codeOf = -1;
  int photos = 0;
  if (zip && fresh + same > 0) {
    kit::busy("IMPORT", "Unpacking the pictures...");
    cd::entries(size, at, [&](const cd::Entry& e) {
      char id[12];
      cd::Field side = cd::Front;
      if (!cardPicture(e.name, id, side)) return true;
      for (int i = 0; i < count; ++i) {
        if (items[i].badge || !cd::same(items[i].f[cd::Id], id)) continue;
        ui::Str<48> name;
        name.add("catima-").add(id).add(side == cd::Front ? "-front.png" : "-back.png");
        const Path to(name.c_str());
        const char* kept = unpack(source.s, e, to.s) ? keep(name.c_str()) : nullptr;
        if (kept != nullptr) {
          items[i].f[side] = kept;
          ++photos;
        }
      }
      return true;
    });
  }
  const bool ok = fresh + same == 0 || save();
  load();
  if (!ok) return;
  ui::Str<360> s;
  if (fresh + same + left == 0) {
    s.add("No cards were found in it.");
  } else {
    s.add(fresh).add(fresh == 1 ? " new card" : " new cards");
    if (same > 0) s.add(", ").add(same).add(" brought up to date");
    if (photos > 0) s.add(", ").add(photos).add(photos == 1 ? " picture" : " pictures");
    s.add(".");
    if (left > 0) s.add(" ").add(left).add(" in Catima's archive left out.");
    if (full) s.add(" There was no room for all of them.");
    s.add(" The export holds your numbers: you can take it off the SD card now.");
  }
  kit::tell("IMPORT", s.c_str());
}

// ---- The list ---------------------------------------------------------------------------------

void drawHelp() {
  kit::begin("ADDING CARDS");
  ui::Str<900> s;
  s.add("ADD takes a name and the number under the barcode.\n\nFrom a computer, put these in ").add(folder).add(" on the SD card:\n\n"
        "- a Catima export (.zip)\n- pictures of cards or badges (.png, .jpg)\n- badges.csv, to make badges: name, role, company, number, type, photo, logo");
  ui::text(ui::Rect{kit::kMargin, kit::kBarH + 10, kit::inner(), kit::bottom() - kit::kBarH - 20}, s.c_str(), DSN_FONT_BODY,
           DSN_ALIGN_LEFT, 16);
}

void drawList() {
  kit::begin(kTitleBar, "HELP", kHelp);
  const int foot = kit::footerTop() - 8;
  list.count = count;
  if (count == 0) {
    ui::text(ui::Rect{kit::kMargin, kit::kBarH + 10, kit::inner(), foot - kit::kBarH - 20},
             "Your loyalty cards and badges, ready for the scanner. ADD one by its number, or see HELP for bringing them from a phone.",
             DSN_FONT_BODY, DSN_ALIGN_CENTER, 8);
  } else {
    list.draw(kit::kBarH + 8, foot, [](const int i) { return items[i].f[cd::Store][0] != '\0' ? items[i].f[cd::Store] : items[i].f[cd::Number]; },
              [](const int i) { return items[i].badge ? (items[i].f[cd::Front][0] != '\0' ? "PICTURE" : "BADGE") : ""; }, kItem, 72);
  }
  const kit::Choice c[] = {{"ADD", kAdd, count == 0}, {"IMPORT", kImport, true}};
  kit::footer(c, importName[0] != '\0' ? 2 : 1);
}

}  // namespace

int main() {
  if (dsn_fs_list("/cards", 6, loose, kLoose) >= 0) {
    deck_copy(folder, sizeof folder, "/cards/");
  } else if (!store::path(folder, sizeof folder, "")) {
    return 1;
  }
  load();
  for (;;) {
    const int a = kit::ask(drawList);
    if (a == kit::kBack) return 0;
    if (list.turn(a)) continue;
    if (a == kAdd) add();
    if (a == kImport) {
      import();
      kit::focus = 0;
      continue;
    }
    if (a == kHelp) {
      while (kit::ask(drawHelp) != kit::kBack) {
      }
      kit::focusId = kHelp;
    }
    if (a >= kItem) {
      view = 0;
      show(a - kItem);
      kit::focusId = a;
    }
  }
}
