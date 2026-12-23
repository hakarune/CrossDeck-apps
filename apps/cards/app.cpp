// Cards for CrossDeck: loyalty cards with the barcodes a till reads, badges,
// and pictures of either. GPL-3.0-or-later.
#include <initializer_list>

#include "bmp.h"
#include "kit.h"
#define CARDS_LEAN
#include "letters.h"
#include "logic.h"

namespace cd = cards;

namespace {

enum : int {
  kAdd = 1, kImport, kHelp, kDetails, kKind, kNumber, kDelete, kMove, kOptions, kSleep, kWake, kLetters, kAll, kGroups,
  kItem = 100, kChoice = 300, kLetter = 400
};

constexpr char kTitleBar[] = "CARDS";
constexpr int kMaxItems = 120;
constexpr int kTextMax = 13 * 1024;
constexpr int kLoose = cd::kWindow;

cd::Item items[kMaxItems];
int count = 0;
// The words of all items. Loading starts it afresh.
char text[kTextMax];
int used = 0;
// For whatever is being done: a zip's window, a file being written, a list
// of files or a picture's rows.
alignas(4) uint8_t loose[kLoose + 4];
codes::Picture code;
int codeOf = -1;  // the item it shows
bool codeOk = false;

char folder[160];     // "/cards/", or this app's own
char importName[80];  // a Catima export waiting there
bool catimaFolder = false;  // there is a folder catima/ for exports and their pictures
kit::List list;
kit::List kindList;
kit::List homeList;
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

// Folders for pictures: "ids/" or "ids/work/". The first is the category, the
// second the group.
constexpr int kMaxFolders = 20;
const char* folders[kMaxFolders];
int folderCount = 0;
bool starts(const char* s, const char* with) {
  while (*with != '\0') {
    if (*s++ != *with++) return false;
  }
  return true;
}
const char* keep(const char* s, const int size) {
  char cut[160];
  if (size >= static_cast<int>(sizeof cut)) return nullptr;
  deck_copy(cut, static_cast<size_t>(size) + 1, s);
  return keep(cut);
}

// Takes in what is in a folder: pictures, more folders, and an export.
void scan(const char* sub, const int listed) {
  const bool top = sub[0] == '\0';
  const bool catima = cd::same(sub, "catima/");
  const Path where(sub);
  char* names = reinterpret_cast<char*>(loose);
  const int n = dsn_fs_list(where.s, ui::len(where.s), names, kLoose);
  names[n > 0 ? n : 0] = '\0';
  const char* section = "";
  const char* group = "";
  if (!top && !catima) {
    int cut = 0;
    while (sub[cut] != '/') ++cut;
    section = keep(sub, cut);
    const int all = static_cast<int>(ui::len(sub));
    if (all > cut + 1) group = keep(sub + cut + 1, all - cut - 2);
    if (section == nullptr || group == nullptr) return;
  }
  for (char* p = names; *p != '\0';) {
    char* end = p;
    while (*end != '\0' && *end != '\n') ++end;
    char* next = *end != '\0' ? end + 1 : end;
    *end = '\0';
    ui::Str<200> path;
    path.add(sub).add(p);
    if (p[0] == '.' || path.n >= 158) {
      p = next;
      continue;
    }
    if (end > p && end[-1] == '/') {
      const bool pictures = cd::sameLoosely(p, "photos/") || cd::sameLoosely(p, "logos/") || cd::sameLoosely(p, "pictures/");
      if (top && cd::sameLoosely(p, "catima/")) {
        catimaFolder = true;
      } else if (!catima && !pictures && (top || group[0] == '\0') && folderCount < kMaxFolders) {
        const char* kept = keep(path.c_str());
        if (kept != nullptr) folders[folderCount++] = kept;
      }
    } else if (!catima && cd::isPicture(p) && !cd::ends(p, "~") && count < kMaxItems) {
      // Not one that came with a Catima export or was made here.
      const bool ours = top && (starts(p, "catima-") || starts(p, "pic-"));
      const int all = count;
      count = listed;
      const bool known = ours || mentioned(path.c_str());
      count = all;
      if (!known) {
        cd::Item& it = items[count];
        for (const char*& f : it.f) f = "";
        it.badge = true;
        const char* file = keep(path.c_str());
        char* dot = end;
        while (*dot != '.') --dot;
        const char* name = keep(p, static_cast<int>(dot - p));
        if (file != nullptr && name != nullptr) {
          it.f[cd::Front] = file;
          it.f[cd::Store] = name;
          it.f[cd::Section] = section;
          it.f[cd::Group] = group;
          ++count;
        }
      }
    } else if ((top || catima) && (cd::ends(p, ".zip") || cd::same(p, "catima.csv")) && path.n < static_cast<int>(sizeof importName) &&
               (importName[0] == '\0' || (catima && !starts(importName, "catima/")))) {
      deck_copy(importName, sizeof importName, path.c_str());
    }
    p = next;
  }
}

void load() {
  used = count = folderCount = 0;
  codeOf = -1;
  lost = catimaFolder = false;
  importName[0] = '\0';
  loadList("cards.csv", false);
  loadList("badges.csv", true);
  const int listed = count;
  scan("", listed);
  if (catimaFolder) scan("catima/", listed);
  for (int i = 0; i < folderCount; ++i) scan(folders[i], listed);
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

// ---- What is drawn, on the screen or into the sleep picture -------------------

letters::Band* canvas = nullptr;  // set while the sleep picture is made
letters::Index letterIndex;
// While that is so, `loose` holds the letters' index, one letter, the band of
// rows being made and rows of a picture from the card.
constexpr int kLetterAt = letters::kIndexBytes;
constexpr int kBandAt = kLetterAt + 1000;
constexpr int kRowsAt = 24000;

int readData(const int at, void* to, const int size) {
  char path[200];
  if (!store::path(path, sizeof path, "cards.dat")) return -1;
  return readAt(path, static_cast<uint32_t>(at), to, static_cast<uint32_t>(size));
}
bool openLetters() {
  letterIndex.all = reinterpret_cast<const letters::Glyph*>(loose);
  return readData(letters::kIndexAt, loose, letters::kIndexBytes) == letters::kIndexBytes;
}

// Writes s in the middle of a box with the letters from cards.dat, in the
// largest face from `face` down that fits.
void write(const ui::Rect& r, const char* s, letters::Face face) {
  face = letters::fitting(letterIndex, s, r.w, r.h, face);
  const int tall = letters::kTall[face];
  int lines = letterIndex.lines(s, r.w, face);
  if (lines * tall > r.h) lines = r.h / tall > 0 ? r.h / tall : 1;
  int y = r.y + (r.h - lines * tall) / 2;
  for (; lines > 0 && *s != '\0'; --lines, y += tall) {
    const char* end = letterIndex.line(s, r.w, face);
    const char* ink = end;
    while (ink > s && ink[-1] == ' ') --ink;
    int x = r.x + (r.w - letterIndex.width(s, ink, face)) / 2;
    if (canvas != nullptr && !canvas->meets(y, tall)) {
      s = end;
      continue;
    }
    while (s < ink) {
      const letters::Glyph& g = letterIndex.of(face, letters::next(s, face));
      const int wide = (g.width + 7) / 8;
      const int size = wide * g.rows;
      uint8_t* bits = loose + kLetterAt;
      const bool seen = size > 0 && size <= 1000 && (canvas == nullptr || canvas->meets(y + g.top, g.rows));
      if (seen && readData(static_cast<int>(g.at), bits, size) == size) {
        if (canvas != nullptr) {
          canvas->picture(x, y + g.top, bits, wide, g.width, g.rows, 1, 1);
        } else {
          dsn_bitmap(static_cast<int16_t>(x), static_cast<int16_t>(y + g.top), g.width, g.rows, bits, static_cast<uint32_t>(size), g.width,
                     g.rows, 1, 0, DSN_COLOR_BLACK, 0);
        }
      }
      x += g.advance;
    }
    s = end;
  }
}
void say(const ui::Rect& r, const char* s, const uint8_t font, const bool bold = false) {
  if (canvas == nullptr) {
    ui::text(r, s, font, DSN_ALIGN_CENTER, 1, bold ? DSN_TEXT_BOLD : 0);
  } else {
    write(r, s, font == DSN_FONT_TITLE ? letters::Title : font == DSN_FONT_BODY ? letters::Body : letters::Small);
  }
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
  if (canvas != nullptr) {
    canvas->picture(box.x + (box.w - pw) / 2, box.y + (box.h - ph) / 2, code.bits, code.stride, code.w, code.h, px,
                    (turned ? pw : ph) / code.h, turned);
    return true;
  }
  dsn_bitmap(static_cast<int16_t>(box.x + (box.w - pw) / 2), static_cast<int16_t>(box.y + (box.h - ph) / 2), static_cast<int16_t>(pw),
             static_cast<int16_t>(ph), code.bits, static_cast<uint32_t>(code.stride * code.h), static_cast<uint16_t>(code.w),
             static_cast<uint16_t>(code.h), 1, 1, DSN_COLOR_BLACK, turned ? 1 : 0);
  return true;
}
void makeCode(const int i) {
  if (codeOf == i) return;
  codeOf = i;
  codes::lent = loose + 8192;  // above the patterns
  static_assert(letters::kPatternBytes <= 8192 && 8192 + codes::kLent <= kLoose, "room for a code");
  if (cd::kind(items[i].f[cd::Kind]) == codes::Pdf417) {
    const bool got = readData(letters::kPatternsAt, loose, letters::kPatternBytes) == letters::kPatternBytes;
    codes::pdf::patterns = got ? reinterpret_cast<const uint16_t (*)[929]>(loose) : nullptr;
    if (!got) {
      codeOk = false;
      return;
    }
  }
  codeOk = codes::make(cd::kind(items[i].f[cd::Kind]), cd::coded(items[i]), code);
}

// ---- Pictures ----------------------------------------------------------------------

struct Shown {
  uint32_t id;  // names the file made ready
  bmp::Head head;
  bool turned;
  bool ok;
};
Shown pictures[2];
bool told = false;  // that pictures take a while; once is enough for a page of them
bool readyPath(char* to, const unsigned cap, const uint32_t id) {
  ui::Str<20> file;
  file.add("pic-");
  for (int shift = 28; shift >= 0; shift -= 4) {
    const char digit[2] = {"0123456789abcdef"[id >> shift & 15], '\0'};
    file.add(digit);
  }
  file.add(".bmp");
  return store::path(to, cap, file.c_str());
}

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
  s.id = id;
  char made[200];
  if (!readyPath(made, sizeof made, id)) return;
  uint8_t head[80];
  int got = readAt(made, 0, head, sizeof head);
  if (got <= 0) {
    if (!told) kit::busy(kTitleBar, "Making the picture ready. This is only slow the first time...");
    told = true;
    if (dsn_image_convert(p.s, ui::len(p.s), made, ui::len(made), static_cast<uint16_t>(ask)) <= 0) return;
    got = readAt(made, 0, head, sizeof head);
  }
  s.ok = bmp::head(head, got, s.head);
}

// Draws it in the middle of a box, a band of rows at a time from the card.
void drawPicture(const Shown& s, const ui::Rect& box) {
  if (!s.ok) return;
  char made[200];
  if (!readyPath(made, sizeof made, s.id)) return;
  const bmp::Picture& p = s.head.p;
  const int w = s.turned ? p.height : p.width;
  const int h = s.turned ? p.width : p.height;
  const int x = box.x + (box.w - w) / 2;
  const int y = box.y + (box.h - h) / 2;
  uint8_t* bits = canvas != nullptr ? loose + kRowsAt : loose;
  int band = (canvas != nullptr ? kLoose - kRowsAt : kLoose) / p.stride;
  if (band > 64) band = 64;
  for (int from = 0; from < p.height; from += band) {
    const int rows = p.height - from < band ? p.height - from : band;
    if (canvas != nullptr && !s.turned && !canvas->meets(y + from, rows)) continue;
    const int first = s.head.topDown ? from : p.height - from - rows;
    const int size = rows * p.stride;
    if (readAt(made, static_cast<uint32_t>(p.from + first * p.stride), bits, static_cast<uint32_t>(size)) != size) return;
    bmp::turn(bits, rows, s.head);
    // The bitmap is given with its padding, which has no ink.
    const int wide = p.stride * 8;
    if (canvas != nullptr) {
      canvas->picture(s.turned ? x + p.height - from - rows : x, s.turned ? y : y + from, bits, p.stride, wide, rows, 1, 1, s.turned);
    } else if (s.turned) {
      dsn_bitmap(static_cast<int16_t>(x + p.height - from - rows), static_cast<int16_t>(y), static_cast<int16_t>(rows),
                 static_cast<int16_t>(wide), bits, static_cast<uint32_t>(size), static_cast<uint16_t>(wide), static_cast<uint16_t>(rows),
                 1, 0, DSN_COLOR_BLACK, 1);
    } else {
      dsn_bitmap(static_cast<int16_t>(x), static_cast<int16_t>(y + from), static_cast<int16_t>(wide), static_cast<int16_t>(rows), bits,
                 static_cast<uint32_t>(size), static_cast<uint16_t>(wide), static_cast<uint16_t>(rows), 1, 0, DSN_COLOR_BLACK, 0);
    }
  }
}

// ---- One card ------------------------------------------------------------------------

enum class View : uint8_t { Code, Badge, Front, Back };
View views[4];
int viewCount = 0;
int view = 0;

// The number of a card without a barcode, as large as it goes.
void drawNumber(const ui::Rect& box, const char* number) {
  if (canvas != nullptr || openLetters()) {
    write(box, number, letters::Big);
  } else {
    ui::text(box, number, DSN_FONT_TITLE, DSN_ALIGN_CENTER, 6);
  }
}

void drawCodeView() {
  const cd::Item& it = items[chosen];
  kit::begin(it.f[cd::Store][0] != '\0' ? it.f[cd::Store] : kTitleBar);
  const int foot = kit::footerTop();
  const int top = kit::kBarH + 12;
  const char* number = it.f[cd::Number];
  if (number[0] == '\0') number = cd::coded(it);
  const int logoH = pictures[1].ok ? 108 : 0;
  if (logoH > 0) drawPicture(pictures[1], ui::Rect{kit::kMargin, top, kit::inner(), 96});
  const ui::Rect box{12, top + logoH, ui::width() - 24, foot - top - logoH - 110};
  const codes::Type type = cd::kind(it.f[cd::Kind]);
  if (!codeOk || !drawCode(box, type)) {
    const char* why = "";
    if (type == codes::None) {
      why = it.f[cd::Kind][0] != '\0' ? "This kind of barcode cannot be drawn here. The number can be typed in at the till." : it.f[cd::Note];
    } else {
      why = codeOk ? "The barcode is too wide for this screen." : "This number does not suit the kind of barcode chosen. See OPTIONS, then DETAILS.";
    }
    const int under = why[0] != '\0' ? 150 : 0;
    drawNumber(ui::Rect{kit::kMargin, top + logoH, kit::inner(), foot - 40 - top - logoH - under}, number);
    if (under > 0) ui::text(ui::Rect{kit::kMargin, foot - 40 - under, kit::inner(), under}, why, DSN_FONT_BODY, DSN_ALIGN_CENTER, 4);
  } else if (ui::textWidth(number, ui::len(number), DSN_FONT_SMALL, 0) <= kit::inner()) {
    ui::text(ui::Rect{kit::kMargin, foot - 100, kit::inner(), 60}, number, DSN_FONT_TITLE);
  } else {
    // Too long for a line, and with no spaces to break it at.
    kit::page(number, static_cast<int>(ui::len(number)), 0, ui::Rect{kit::kMargin, foot - 106, kit::inner(), 76}, DSN_FONT_SMALL);
  }
  if (viewCount > 1) {
    ui::Str<24> s;
    s.add(view + 1).add(" of ").add(viewCount);
    ui::text(ui::Rect{kit::kMargin, foot - 32, kit::inner(), 26}, s.c_str(), DSN_FONT_SMALL);
  }
  const kit::Choice c[] = {{"OPTIONS", kOptions, false}};
  kit::footer(c, 1);
  kit::pages = viewCount > 1;
}

// A screen with nothing but the card: a tap or Select opens its options.
void blank() {
  dsn_clear();
  kit::targetCount = 0;
  kit::targets[kit::kMaxTargets - 1].id = kit::kNothing;
  kit::pages = viewCount > 1;
  kit::pick(ui::hasTouch() ? ui::Rect{0, 0, ui::width(), ui::height()} : ui::Rect{0, -80, 10, 10}, kOptions);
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

// The badge above row `end`.
void drawBadge(const int end) {
  const cd::Item& it = items[chosen];
  const int w = ui::width();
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
  // Without a barcode the number is what gets read.
  const int numberH = it.f[cd::Number][0] == '\0' ? 0 : hasCode ? 28 : 60;
  const int nameH = it.f[cd::Store][0] != '\0' ? 60 : 0;
  int parts = nameH + roleH + numberH > 0;
  int sum = nameH + roleH + numberH;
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
    say(ui::Rect{left, y, in, companyH}, it.f[cd::Company], DSN_FONT_BODY);
    y += companyH + gap;
  }
  if (photoH > 0) {
    drawPicture(pictures[0], ui::Rect{left, y, in, photoH});
    y += photoH + gap;
  }
  if (nameH > 0) say(ui::Rect{left, y, in, nameH}, it.f[cd::Store], DSN_FONT_TITLE, true);
  y += nameH;
  if (roleH > 0) say(ui::Rect{left, y, in, roleH}, it.f[cd::Note], DSN_FONT_BODY);
  y += roleH;
  if (numberH > 0) say(ui::Rect{left, y, in, numberH}, it.f[cd::Number], hasCode ? DSN_FONT_SMALL : DSN_FONT_TITLE);
  y += numberH + gap;
  if (codeH > 0) drawCode(ui::Rect{left, y, in, codeH}, type);
}
void drawBadgeView() {
  blank();
  const int end = kit::bottom() - 12;
  ui::frame(ui::Rect{10, 10, ui::width() - 20, end - 10}, DSN_COLOR_BLACK, 3, 24);
  drawBadge(end);
}

// ---- A card as the sleep screen ---------------------------------------------------------

// The reader shows /sleep.bmp before any wallpaper in /.sleep or /sleep, so
// those can stay where they are. A /sleep.bmp that was there is kept beside it
// and put back. Ours has a mark in four bytes that BMP files leave unused.
constexpr char kSleepPicture[] = "/sleep.bmp";
constexpr char kSleepKept[] = "/sleep.before-cards.bmp";
bool asleep = false;  // a card is the sleep screen

uint32_t sizeOf(const char* path);

bool sleepIsOurs() {
  uint8_t head[10];
  return readAt(kSleepPicture, 0, head, 10) == 10 && head[6] == 'C' && head[7] == 'A' && head[8] == 'R' && head[9] == 'D';
}
void lookAsleep() {
  uint8_t b;
  // One kept that is larger than what is there: putting it back was cut short.
  asleep = sleepIsOurs() || (readAt(kSleepKept, 0, &b, 1) == 1 && sizeOf(kSleepKept) > sizeOf(kSleepPicture));
}
bool copyFile(const char* from, const char* to) {
  uint32_t at = 0;
  for (;;) {
    const int n = readAt(from, at, loose, kLoose);
    if (n < 0) return false;
    if (n == 0) break;
    const uint32_t size = static_cast<uint32_t>(n);
    const int put = at == 0 ? dsn_fs_write(to, ui::len(to), loose, size) : dsn_fs_write_at(to, ui::len(to), at, loose, size);
    if (put != n) return false;
    at += size;
    if (n < kLoose) break;
  }
  return at > 0 && sizeOf(to) == at;
}

// Puts the wallpapers back.
bool wake() {
  uint8_t b;
  bool ok = true;
  if (readAt(kSleepKept, 0, &b, 1) == 1) {
    ok = copyFile(kSleepKept, kSleepPicture);
    if (ok) dsn_fs_delete(kSleepKept, ui::len(kSleepKept));
  } else {
    ok = dsn_fs_delete(kSleepPicture, ui::len(kSleepPicture)) == 0;
  }
  lookAsleep();
  return ok;
}
void wakeAndTell() {
  kit::busy(kTitleBar, "One moment...");
  const bool ok = wake();
  kit::tell("SLEEP SCREEN", ok ? "The card is gone from the sleep screen, and your wallpapers are back." : "The SD card could not be changed.");
}

void drawAsleep(const View v) {
  const int w = ui::width();
  const int h = ui::height();
  if (v == View::Badge) {
    drawBadge(h - 12);
    return;
  }
  if (v != View::Code) {
    drawPicture(pictures[0], ui::Rect{0, 0, w, h});
    return;
  }
  const cd::Item& it = items[chosen];
  const char* number = it.f[cd::Number][0] != '\0' ? it.f[cd::Number] : cd::coded(it);
  const int in = w - 2 * kit::kMargin;
  say(ui::Rect{kit::kMargin, 30, in, 110}, it.f[cd::Store], DSN_FONT_TITLE);
  const int logoH = pictures[1].ok ? 108 : 0;
  if (logoH > 0) drawPicture(pictures[1], ui::Rect{kit::kMargin, 150, in, 96});
  if (codeOk && drawCode(ui::Rect{12, 150 + logoH, w - 24, h - 300 - logoH}, cd::kind(it.f[cd::Kind]))) {
    say(ui::Rect{kit::kMargin, h - 140, in, 110}, number, DSN_FONT_TITLE);
  } else {
    drawNumber(ui::Rect{kit::kMargin, 150 + logoH, in, h - 300 - logoH}, number);
    if (it.f[cd::Note][0] != '\0') say(ui::Rect{kit::kMargin, h - 140, in, 110}, it.f[cd::Note], DSN_FONT_BODY);
  }
}
bool writeAsleep(const View v) {
  if (!openLetters()) return false;
  const int w = ui::width();
  const int h = ui::height();
  const int stride = (w + 31) / 32 * 4;
  letters::Band band{loose + kBandAt, w, stride, 0, (kRowsAt - kBandAt) / stride};
  const int most = band.rows;
  uint8_t head[62] = {'B', 'M'};
  const auto put = [&head](const int at, const uint32_t v4) {
    for (int i = 0; i < 4; ++i) head[at + i] = static_cast<uint8_t>(v4 >> 8 * i);
  };
  uint32_t at = sizeof head;
  put(2, at + static_cast<uint32_t>(stride * h));
  head[6] = 'C', head[7] = 'A', head[8] = 'R', head[9] = 'D';
  put(10, at);
  put(14, 40);
  put(18, static_cast<uint32_t>(w));
  put(22, static_cast<uint32_t>(-h));  // rows from the top
  put(26, 1u | 1u << 16);
  put(34, static_cast<uint32_t>(stride * h));
  put(46, 2);
  put(58, 0x00FFFFFF);
  if (dsn_fs_write(kSleepPicture, ui::len(kSleepPicture), head, at) != static_cast<int>(at)) return false;
  for (; band.from < h; band.from += most) {
    band.rows = h - band.from < most ? h - band.from : most;
    band.clear();
    canvas = &band;
    drawAsleep(v);
    canvas = nullptr;
    const int size = band.rows * stride;
    for (int i = 0; i < size; ++i) band.bits[i] = static_cast<uint8_t>(~band.bits[i]);
    if (dsn_fs_write_at(kSleepPicture, ui::len(kSleepPicture), at, band.bits, static_cast<uint32_t>(size)) != size) return false;
    at += static_cast<uint32_t>(size);
  }
  return true;
}
void sleepWith(const View v) {
  kit::busy(items[chosen].f[cd::Store], "Making the sleep picture...");
  uint8_t b;
  bool ok = true;
  if (!sleepIsOurs() && readAt(kSleepPicture, 0, &b, 1) == 1 && !asleep) ok = copyFile(kSleepPicture, kSleepKept);
  if (ok && !writeAsleep(v)) {
    ok = false;
    wake();
  }
  lookAsleep();
  kit::tell("SLEEP SCREEN", ok ? "This card now shows while the reader sleeps, with no power and no unlocking. Press the power button to see it.\n\n"
                                 "It needs Settings, Display, Sleep Screen on Custom. RETURN WALLPAPERS on this app's first page undoes it."
                               : "The picture could not be saved. The SD card may be full. Nothing was changed.");
}

void drawOptions() {
  const cd::Item& it = items[chosen];
  kit::begin(cd::title(it));
  int y = kit::kBarH + 24;
  const auto option = [&y](const char* label, const int id) {
    kit::button(ui::Rect{kit::kMargin, y, kit::inner(), 84}, label, id);
    y += 100;
  };
  option("SHOW IT WHILE ASLEEP", kSleep);
  if (asleep) option("RETURN WALLPAPERS", kWake);
  if (!it.badge) option("DETAILS", kDetails);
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
  ui::Str<80> where;
  where.add(cd::section(it));
  if (it.f[cd::Group][0] != '\0') where.add(", ").add(it.f[cd::Group]);
  line("Category", where.c_str());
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
  const kit::Choice c[] = {{"CODE", kKind, false}, {"NUMBER", kNumber, false}, {"MOVE", kMove, false}, {"DELETE", kDelete, false}};
  kit::footer(c, 4);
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

// ---- Categories --------------------------------------------------------------------------

// Names to choose from: categories, or the groups in one, with how many cards.
constexpr int kMaxNames = 24;
const char* names[kMaxNames];
int counts[kMaxNames];
int nameCount = 0;
void addName(const char* s, const int cards) {
  for (int i = 0; i < nameCount; ++i) {
    if (cd::sameLoosely(names[i], s)) {
      counts[i] += cards;
      return;
    }
  }
  if (nameCount == kMaxNames) return;
  counts[nameCount] = cards;
  names[nameCount++] = s;
}
void takeSections(const bool empty) {
  nameCount = 0;
  for (const cd::Category& c : cd::kCategories) addName(c.id, 0);
  for (int i = 0; i < count; ++i) addName(cd::section(items[i]), 1);
  if (empty) return;
  int n = 0;
  for (int i = 0; i < nameCount; ++i) {
    if (counts[i] == 0) continue;
    names[n] = names[i];
    counts[n++] = counts[i];
  }
  nameCount = n;
}
// The groups in a category, by name; cards without one come last, as "".
void takeGroups(const char* section) {
  nameCount = 0;
  int rest = 0;
  for (int i = 0; i < count; ++i) {
    if (!cd::sameLoosely(cd::section(items[i]), section)) continue;
    if (items[i].f[cd::Group][0] != '\0') {
      addName(items[i].f[cd::Group], 1);
    } else {
      ++rest;
    }
  }
  for (int i = 1; i < nameCount; ++i) {
    for (int k = i; k > 0 && cd::compare(names[k - 1], names[k]) > 0; --k) {
      const char* s = names[k];
      const int n = counts[k];
      names[k] = names[k - 1], counts[k] = counts[k - 1];
      names[k - 1] = s, counts[k - 1] = n;
    }
  }
  if (rest > 0) addName("", rest);
}
// A folder's name may be all small letters.
const char* shownName(const char* s) {
  static char to[64];
  deck_copy(to, sizeof to, s[0] != '\0' ? cd::sectionTitle(s) : "Other");
  if (to[0] >= 'a' && to[0] <= 'z') to[0] = static_cast<char>(to[0] - 32);
  return to;
}

const char* placeTitle;
const char* placeNew;
void drawPlaces() {
  kit::begin(placeTitle);
  kindList.count = nameCount + 1;
  kindList.draw(kit::kBarH + 8, kit::bottom() - 4,
                [](const int i) { return i == nameCount ? placeNew : names[i][0] == '\0' ? "No group" : shownName(names[i]); }, nullptr, kChoice, 72);
}
// Answers one of `names`, a new one, or null.
const char* choosePlace(const char* title, const char* fresh) {
  placeTitle = title;
  placeNew = fresh;
  kindList.top = 0;
  kit::focus = 0;
  for (;;) {
    const int a = kit::ask(drawPlaces);
    if (a == kit::kBack) return nullptr;
    if (kindList.turn(a) || a < kChoice) continue;
    if (a - kChoice < nameCount) return names[a - kChoice];
    char typed[40];
    if (kit::type("Its name", typed, sizeof typed)) return keep(typed);
  }
}
bool chooseCategory(cd::Item& it) {
  takeSections(true);
  const char* section = choosePlace("CATEGORY", "New category...");
  if (section == nullptr) return false;
  const char* group = "";
  const bool ids = cd::same(section, cd::kCategories[cd::Ids].id);
  takeGroups(section);
  if (ids) {
    for (const char* s : {"Work", "Personal", "Driving"}) addName(s, 0);
  }
  if (ids || (nameCount > 0 && names[0][0] != '\0')) {
    addName("", 0);
    group = choosePlace("GROUP", "New group...");
    if (group == nullptr) return false;
  }
  it.f[cd::Section] = section;
  it.f[cd::Group] = group;
  return true;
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
    if (a == kMove) {
      if (chooseCategory(items[chosen])) save();
      kit::focusId = kMove;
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
      // A licence has nothing to scan: its picture comes first.
      const bool scans = codeOk || !front;
      if (scans) views[viewCount++] = View::Code;
      if (front) views[viewCount++] = View::Front;
      if (it.f[cd::Back][0] != '\0') views[viewCount++] = View::Back;
      if (!scans && it.f[cd::Number][0] != '\0') views[viewCount++] = View::Code;
    }
    if (view >= viewCount) view = 0;
    const View v = views[view];
    told = false;
    if (v == View::Code) prepare(pictures[1], it.badge ? "" : it.f[cd::Logo], ui::width() - 100, 96, false);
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
    while (a == kit::kNothing) a = kit::ask(v == View::Code ? drawCodeView : v == View::Badge ? drawBadgeView : drawPictureView, "Options");
    if (a == kit::kBack) return;
    if (a == kOptions) {
      kit::focus = 0;
      a = kit::ask(drawOptions);
      if (a == kSleep) sleepWith(v);
      if (a == kWake) wakeAndTell();
      if (a == kDetails && !details()) return;
      continue;
    }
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
  if (!kit::type("The number on the card", typed, sizeof typed)) return;
  const char* number = keep(typed);
  if (name == nullptr || number == nullptr) {
    kit::tell(kTitleBar, "There is no room for more cards.");
    return;
  }
  const int barcode = kit::tell(name, "Does it have a barcode?", "YES", "NO");
  if (barcode == kit::kBack) return;
  cd::Item& it = items[count];
  for (const char*& f : it.f) f = "";
  it.badge = false;
  it.f[cd::Store] = name;
  it.f[cd::Number] = number;
  if (barcode == 0) it.f[cd::Kind] = codes::kNames[codes::guess(number)].id;
  chooseCategory(it);
  ++count;
  cd::sort(items, count);
  save();
  for (int i = 0; i < count; ++i) {
    if (items[i].f[cd::Number] == number) {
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
  constexpr uint32_t kPiece = 1024;
  uint8_t* piece = reinterpret_cast<uint8_t*>(codes::work);  // no code is being made now
  int have = 0;
  int next = 0;
  const auto in = [&]() -> int {
    if (next == have) {
      const uint32_t want = left < kPiece ? left : kPiece;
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
  static_assert(sizeof codes::work >= kPiece && sizeof codes::work2 >= 2 * sizeof(typename Work::Codes), "room to unpack in");
  auto* room = reinterpret_cast<typename Work::Codes*>(codes::work2);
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
  } else if (cd::same(s, "_icon.png")) {
    side = cd::Logo;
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
    cd::sortIn(it);
    if (place >= 0) {
      const cd::Item& old = items[place];
      for (const cd::Field f : {cd::Front, cd::Back, cd::Logo}) it.f[f] = old.f[f];
      // Where the card was moved to here counts for more.
      if (old.f[cd::Section][0] != '\0' || old.f[cd::Group][0] != '\0') {
        for (const cd::Field f : {cd::Section, cd::Group}) it.f[f] = old.f[f];
      }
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
  // Pictures go beside the export, under the names Catima gives them.
  const auto pictureName = [](ui::Str<48>& name, const char* id, const cd::Field side) {
    if (catimaFolder) {
      name.add("catima/card_").add(id).add(side == cd::Front ? "_front.png" : side == cd::Back ? "_back.png" : "_icon.png");
    } else {
      name.add("catima-").add(id).add(side == cd::Front ? "-front.png" : side == cd::Back ? "-back.png" : "-icon.png");
    }
  };
  const auto attach = [&photos](cd::Item& it, const cd::Field side, const char* name) {
    if (!cd::same(it.f[side], name)) {
      const char* kept = keep(name);
      if (kept == nullptr) return;
      if (starts(it.f[side], "catima-")) {
        const Path before(it.f[side]);
        dsn_fs_delete(before.s, ui::len(before.s));
      }
      it.f[side] = kept;
    }
    ++photos;
  };
  if (zip && fresh + same > 0) {
    kit::busy("IMPORT", "Unpacking the pictures...");
    cd::entries(size, at, [&](const cd::Entry& e) {
      char id[12];
      cd::Field side = cd::Front;
      if (!cardPicture(e.name, id, side)) return true;
      for (int i = 0; i < count; ++i) {
        if (items[i].badge || !cd::same(items[i].f[cd::Id], id)) continue;
        ui::Str<48> name;
        pictureName(name, id, side);
        const Path to(name.c_str());
        if (unpack(source.s, e, to.s)) attach(items[i], side, name.c_str());
      }
      return true;
    });
  } else if (!zip && catimaFolder) {
    // An export unpacked on a computer: its pictures are there already.
    for (int i = 0; i < count; ++i) {
      if (items[i].badge || items[i].f[cd::Id][0] == '\0') continue;
      for (const cd::Field side : {cd::Front, cd::Back, cd::Logo}) {
        ui::Str<48> name;
        pictureName(name, items[i].f[cd::Id], side);
        const Path there(name.c_str());
        uint8_t b;
        if (readAt(there.s, 0, &b, 1) == 1) attach(items[i], side, name.c_str());
      }
    }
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

// ---- The lists --------------------------------------------------------------------------------

// The cards being looked through: those in a category and a group whose names
// start with a letter. Null or 0 stands for any.
const char* inSection;
const char* inGroup;
char inLetter;
uint8_t shown[kMaxItems];
int shownCount = 0;
int allShown = 0;  // with any letter
static_assert(kMaxItems <= 256, "shown[] holds bytes");

void filter() {
  shownCount = allShown = 0;
  for (int i = 0; i < count; ++i) {
    if (inSection != nullptr && !cd::sameLoosely(cd::section(items[i]), inSection)) continue;
    if (inGroup != nullptr && !cd::sameLoosely(items[i].f[cd::Group], inGroup)) continue;
    ++allShown;
    if (inLetter == 0 || cd::initial(cd::title(items[i])) == inLetter) shown[shownCount++] = static_cast<uint8_t>(i);
  }
}
constexpr int kCardH = 72;
bool manyCards() { return allShown > (kit::bottom() - kit::kBarH - 12) / kCardH; }
const char* placeName() { return inGroup != nullptr ? shownName(inGroup) : inSection != nullptr ? shownName(inSection) : "All cards"; }

bool groupsToo = false;  // the letters offer the category's groups as well
void drawLetters() {
  kit::begin(placeName());
  bool there[28] = {};
  constexpr char kOrder[] = "0ABCDEFGHIJKLMNOPQRSTUVWXYZ#";
  int n = 0;
  for (int k = 0; k < 28; ++k) {
    for (int i = 0; i < shownCount && !there[k]; ++i) there[k] = cd::initial(cd::title(items[shown[i]])) == kOrder[k];
    n += there[k];
  }
  int y = kit::kBarH + 16;
  constexpr int kAcross = 5;
  const int rows = (n + kAcross - 1) / kAcross;
  int h = (kit::bottom() - y - 76) / rows - kit::kGap;
  if (h > 84) h = 84;
  const int w = (kit::inner() - (kAcross - 1) * kit::kGap) / kAcross;
  n = 0;
  for (int k = 0; k < 28; ++k) {
    if (!there[k]) continue;
    const char label[2] = {kOrder[k], '\0'};
    kit::button(ui::Rect{kit::kMargin + n % kAcross * (w + kit::kGap), y + n / kAcross * (h + kit::kGap), w, h}, k == 0 ? "0-9" : label, kLetter + kOrder[k],
                false, k == 0 ? DSN_FONT_BODY : DSN_FONT_TITLE);
    ++n;
  }
  y += rows * (h + kit::kGap);
  ui::Str<24> all;
  all.add("ALL ").add(shownCount);
  const int half = groupsToo ? (kit::inner() - kit::kGap) / 2 : kit::inner();
  kit::button(ui::Rect{kit::kMargin, y, half, 64}, all.c_str(), kAll);
  if (groupsToo) kit::button(ui::Rect{kit::kMargin + half + kit::kGap, y, half, 64}, "GROUPS", kGroups);
}
// Asks for a letter; answers what was picked.
int chooseLetter() {
  const char before = inLetter;
  inLetter = 0;
  filter();
  if (shownCount == 0) return kit::kBack;
  kit::focus = 0;
  int a = kit::kNothing;
  while (a == kit::kNothing) a = kit::ask(drawLetters);
  inLetter = a >= kLetter ? static_cast<char>(a - kLetter) : a == kAll ? '\0' : before;
  return a;
}

// The logos on the page of the list that is shown.
constexpr int kMaxLogos = 12;
constexpr int kLogoW = 84;
Shown logos[kMaxLogos];
int logosFrom = -1;  // the first line they are for
bool anyLogo = false;
void prepareLogos() {
  if (logosFrom == list.top) return;
  logosFrom = list.top;
  anyLogo = told = false;
  for (int i = 0; i < kMaxLogos; ++i) {
    logos[i].ok = false;
    // As many lines as a page of a list has.
    if (i >= (kit::bottom() - kit::kBarH - 12) / kCardH || list.top + i >= shownCount) continue;
    prepare(logos[i], items[shown[list.top + i]].f[cd::Logo], kLogoW, kCardH - 12, false);
    // A BMP is used at its own size, which may be too large here.
    logos[i].ok = logos[i].ok && logos[i].head.p.width <= kLogoW + 2 && logos[i].head.p.height <= kCardH - 10;
    anyLogo = anyLogo || logos[i].ok;
  }
}

void drawCards() {
  const bool many = manyCards();
  ui::Str<80> title;
  title.add(placeName());
  if (inLetter != 0) {
    const char letter[2] = {inLetter, '\0'};
    title.add(": ").add(inLetter == '0' ? "0-9" : letter);
  }
  kit::begin(title.c_str(), many ? "A-Z" : nullptr, many ? static_cast<int>(kLetters) : static_cast<int>(kit::kNothing));
  list.count = shownCount;
  list.draw(kit::kBarH + 8, kit::bottom() - 4, [](const int i) { return cd::title(items[shown[i]]); },
            [](const int i) {
              const cd::Item& it = items[shown[i]];
              return inGroup == nullptr && it.f[cd::Group][0] != '\0' ? shownName(it.f[cd::Group]) : it.f[cd::Company];
            },
            kItem, kCardH, anyLogo ? kLogoW + 8 : 0);
  for (int i = 0; anyLogo && i < list.rows && i < kMaxLogos && list.top + i < shownCount; ++i) {
    drawPicture(logos[i], ui::Rect{kit::kMargin + 4, kit::kBarH + 8 + i * kCardH + 6, kLogoW, kCardH - 13});
  }
}
void openCard(const int i) {
  view = 0;
  show(i);
}
void browse() {
  list.top = 0;
  kit::focus = 0;
  logosFrom = -1;
  for (;;) {
    filter();
    if (shownCount == 0) return;
    if (list.top >= shownCount) list.top = 0;
    prepareLogos();
    const int a = kit::ask(drawCards);
    if (a == kit::kBack) return;
    if (list.turn(a)) continue;
    if (a == kLetters && chooseLetter() != kit::kBack) {
      list.top = kit::focus = 0;
      logosFrom = -1;
    }
    if (a >= kItem && a < kItem + shownCount) {
      openCard(shown[a - kItem]);
      logosFrom = -1;
      kit::focusId = a;
    }
  }
}

void drawGroups() {
  kit::begin(shownName(inSection));
  homeList.count = nameCount + 1;
  homeList.draw(kit::kBarH + 8, kit::bottom() - 4, [](const int i) { return i == nameCount ? "All" : shownName(names[i]); },
                [](const int i) {
                  static ui::Str<12> s;
                  return s.clear().add(i == nameCount ? allShown : counts[i]).c_str();
                },
                kChoice, 84);
}
// The groups in the category: work, personal, driving...
void openGroups() {
  int at = 0;
  homeList.top = 0;
  for (;;) {
    inGroup = nullptr;
    inLetter = 0;
    filter();
    takeGroups(inSection);
    if (shownCount == 0) return;
    kit::focus = 0;
    kit::focusId = at;
    const int a = kit::ask(drawGroups);
    if (a == kit::kBack) return;
    if (homeList.turn(a) || a < kChoice) continue;
    at = a;
    if (a - kChoice < nameCount) inGroup = names[a - kChoice];
    browse();
  }
}
void openSection(const char* section) {
  inSection = section;
  inGroup = nullptr;
  inLetter = 0;
  filter();
  nameCount = 0;
  if (section != nullptr) takeGroups(section);
  const bool grouped = nameCount > 1;
  if (section == nullptr || !cd::same(section, cd::kCategories[cd::Loyalty].id) || !manyCards()) {
    grouped ? openGroups() : browse();
    return;
  }
  // Many shops: a letter first.
  int at = 0;
  for (;;) {
    inGroup = nullptr;
    inLetter = 0;
    groupsToo = grouped;
    kit::focusId = at;
    const int a = chooseLetter();
    groupsToo = false;
    if (a == kit::kBack) return;
    at = a;
    if (a == kGroups) {
      openGroups();
      continue;
    }
    filter();
    if (shownCount == 1) {
      openCard(shown[0]);
    } else {
      browse();
    }
  }
}

void drawHelp() {
  kit::begin("ADDING CARDS");
  ui::Str<900> s;
  s.add("ADD takes a name and a number. From a computer, put these in ").add(folder).add(" on the SD card:\n\n"
        "- catima: a folder for Catima's export (.zip)\n- ids, loyalty, memberships, tickets: folders of card pictures (.png, .jpg)\n"
        "- ids/work, ids/driving...: folders in those make groups\n- badges.csv: badges made from name, role, company, number, type, photo, logo, category, group");
  ui::text(ui::Rect{kit::kMargin, kit::kBarH + 10, kit::inner(), kit::bottom() - kit::kBarH - 20}, s.c_str(), DSN_FONT_BODY,
           DSN_ALIGN_LEFT, 18);
}

void drawHome() {
  kit::begin(kTitleBar, "HELP", kHelp);
  int foot = kit::footerTop() - 8;
  const int wakeY = foot - 76;
  if (asleep) foot = wakeY - 8;
  takeSections(false);
  homeList.count = nameCount + (nameCount > 1);
  if (count == 0) {
    ui::text(ui::Rect{kit::kMargin, kit::kBarH + 10, kit::inner(), foot - kit::kBarH - 20},
             "Your loyalty cards, memberships and badges, ready for the scanner. ADD one by its number, or see HELP for bringing them from a phone.",
             DSN_FONT_BODY, DSN_ALIGN_CENTER, 8);
  } else {
    homeList.draw(kit::kBarH + 8, foot, [](const int i) { return i == nameCount ? "All cards" : shownName(names[i]); },
                  [](const int i) {
                    static ui::Str<12> s;
                    return s.clear().add(i == nameCount ? count : counts[i]).c_str();
                  },
                  kChoice, 84);
  }
  if (asleep) kit::button(ui::Rect{kit::kMargin, wakeY, kit::inner(), kit::kButtonH}, "RETURN WALLPAPERS", kWake);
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
  kit::valueRoom = 12;
  load();
  lookAsleep();
  int homeTop = 0;
  for (;;) {
    homeList.top = homeTop;
    const int a = kit::ask(drawHome);
    if (a == kit::kBack) return 0;
    const bool turned = homeList.turn(a);
    homeTop = homeList.top;
    if (turned) continue;
    if (a == kAdd) add();
    if (a == kWake) wakeAndTell();
    if (a == kImport) {
      import();
      kit::focus = 0;
      continue;
    }
    if (a == kHelp) {
      while (kit::ask(drawHelp) != kit::kBack) {
      }
    }
    if (a >= kChoice) openSection(a - kChoice < nameCount ? names[a - kChoice] : nullptr);
    kit::focusId = a;
  }
}
