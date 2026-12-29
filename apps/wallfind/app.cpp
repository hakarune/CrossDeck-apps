// Wallpaper Finder for CrossDeck: a picture at a time from four sites that
// make them for e-paper, saved as sleep screens. After CrossRetro's Wallpaper
// Finder. GPL-3.0-or-later.
#include "kit.h"
#include "logic.h"

namespace wf = wallfind;

namespace {

enum : int { kNext = 1, kSave, kSites, kFind, kSite = 100 };
constexpr uint32_t kMagic = 0x31465757u;
constexpr int kFileMax = 52 * 1024;  // a 1-bit picture of 480 x 800, and some
constexpr int kRoom = 8 * 1024;

struct Saved {
  uint32_t magic;
  bool on[wf::kSites];
};

Saved saved;
wf::Picks picks[wf::kSites];
bool failed[wf::kSites];
wf::Reader reader;
wf::LinkFinder finder;
uint8_t file[kRoom];  // a piece of a file
wf::Picture picture;
int fileSize = 0;
bool shown = false;  // there is a picture to see
bool kept = false;   // and it has been saved
wf::Site from;
char link[wf::kMaxUrl];
char web[200];  // the last file fetched
char bmp[200];

void save() { store::save("wallfind.sav", &saved, sizeof saved); }

// Reads the fetched file a piece at a time into something with feed().
template <class T>
void readWeb(T& into) {
  for (uint32_t at = 0;;) {
    const int n = dsn_fs_read_at(web, ui::len(web), at, file, 8192);
    if (n <= 0) return;
    into.feed(reinterpret_cast<const char*>(file), n);
    at += static_cast<uint32_t>(n);
    if (n < 8192) return;
  }
}

// One try at a picture. 1 for a picture, 0 for none this time, or
// DSN_ERR_CANCELLED.
int attempt() {
  int on[wf::kSites];
  int n = 0;
  for (int i = 0; i < wf::kSites; ++i) {
    if (saved.on[i] && !failed[i]) on[n++] = i;
  }
  if (n == 0) return DSN_ERR_IO;
  const int s = on[dsn_random() % static_cast<uint32_t>(n)];
  const wf::Site site = static_cast<wf::Site>(s);
  if (picks[s].count == 0) {
    picks[s].open(dsn_random());
    const int got = kit::fetch(wf::kInfo[s].list, web);
    if (got == DSN_ERR_CANCELLED) return got;
    if (got > 0) {
      reader.open(site, picks[s]);
      readWeb(reader);
    }
    if (picks[s].count == 0) {
      failed[s] = true;
      return 0;
    }
  }
  picks[s].take(link);
  const char* image = link;
  if (site == wf::Site::ReaderBackdrops) {
    const int got = kit::fetch(link, web);
    if (got == DSN_ERR_CANCELLED) return got;
    finder = wf::LinkFinder{};
    if (got > 0) readWeb(finder);
    if (!finder.found) return 0;
    image = finder.url;
  }
  const int got = kit::fetch(image, web);
  if (got == DSN_ERR_CANCELLED) return got;
  if (got <= 0) return 0;
  shown = false;
  const int made = dsn_image_convert(web, ui::len(web), bmp, ui::len(bmp), 800);
  if (made <= 0 || made > kFileMax) return 0;
  const int size = dsn_fs_read_at(bmp, ui::len(bmp), 0, file, 256);
  if (size < 62 || !wf::readBmp(file, size, made, picture)) return 0;
  fileSize = made;
  shown = true;
  kept = false;
  from = site;
  return 1;
}

void find() {
  int enabled = 0;
  for (int i = 0; i < wf::kSites; ++i) enabled += saved.on[i];
  if (enabled == 0) {
    kit::tell("WALLPAPER FINDER", "Every site is turned off. Turn one on under SITES.");
    return;
  }
  if (!kit::online("WALLPAPER FINDER")) return;
  for (int k = 0; k < 8; ++k) {
    kit::busy("WALLPAPER FINDER", k == 0 ? "Looking for a picture..." : "That one did not work. Trying another...");
    const int r = attempt();
    if (r == DSN_ERR_CANCELLED) return;
    if (r == 1) {
      kit::finish = true;
      return;
    }
    if (r < 0) break;
  }
  for (bool& f : failed) f = false;
  kit::tell("WALLPAPER FINDER", "No picture arrived. The sites may be busy, or the reader could not use what they sent.");
}

void drawPicture() {
  dsn_clear();
  kit::targetCount = 0;
  kit::pages = false;
  dsn_back_button(0, 0, 0, 0);
  const int h = ui::height();
  const int across = picture.stride * 8;
  // Down to the buttons, which cover the rest.
  const int top = kit::footerTop() - 40;
  const int above = (h - picture.height) / 2;
  const int shownRows = picture.height < top - above ? picture.height : top - above;
  const int band = kRoom / picture.stride;
  for (int y = 0; y < shownRows; y += band) {
    const int rows = shownRows - y < band ? shownRows - y : band;
    // The file may have its lowest row first.
    const int first = picture.topDown ? y : picture.height - y - rows;
    const int size = rows * picture.stride;
    if (dsn_fs_read_at(bmp, ui::len(bmp), static_cast<uint32_t>(picture.from + first * picture.stride), file,
                       static_cast<uint32_t>(size)) != size) {
      break;
    }
    wf::turn(file, rows, picture);
    ui::picture(ui::Rect{(ui::width() - picture.width) / 2, above + y, across, rows}, file, across, rows);
  }
  ui::fill(ui::Rect{0, top, ui::width(), h - top}, DSN_COLOR_WHITE);
  ui::fill(ui::Rect{0, top, ui::width(), 2}, DSN_COLOR_BLACK);
  ui::Str<64> s;
  s.add("From ").add(wf::kInfo[static_cast<int>(from)].host);
  if (kept) s.add(". Saved.");
  ui::text(ui::Rect{kit::kMargin, top + 6, kit::inner(), 28}, s.c_str(), DSN_FONT_SMALL);
  const kit::Choice c[] = {{"NEXT", kNext, true}, {"SAVE", kSave, false}, {"SITES", kSites, false}};
  kit::footer(c, 3);
}

void drawStart() {
  kit::begin("WALLPAPER FINDER");
  ui::text(ui::Rect{kit::kMargin, kit::kBarH + 20, kit::inner(), 260},
           "Shows one picture at a time from sites that make them for e-paper. Save the ones you like as sleep screens.",
           DSN_FONT_BODY, DSN_ALIGN_CENTER, 7);
  const kit::Choice c[] = {{"FIND ONE", kFind, true}, {"SITES", kSites, false}};
  kit::footer(c, 2);
}

void drawSites() {
  kit::begin("SITES");
  for (int i = 0; i < wf::kSites; ++i) {
    kit::row(ui::Rect{kit::kMargin, kit::kBarH + 10 + i * 84, kit::inner(), 84}, wf::kInfo[i].title,
             saved.on[i] ? "ON" : "OFF", kSite + i);
  }
  ui::text(ui::Rect{kit::kMargin, kit::kBarH + 10 + 4 * 84 + 14, kit::inner(), 170},
           "Pictures belong to the people who made them. Each site is asked only when you want a picture.",
           DSN_FONT_SMALL, DSN_ALIGN_LEFT, 5);
}

bool copyTo(const char* path) {
  for (int at = 0; at < fileSize;) {
    const int n = dsn_fs_read_at(bmp, ui::len(bmp), static_cast<uint32_t>(at), file, kRoom);
    if (n <= 0) return false;
    const int put = at == 0 ? dsn_fs_write(path, ui::len(path), file, static_cast<uint32_t>(n))
                            : dsn_fs_write_at(path, ui::len(path), static_cast<uint32_t>(at), file, static_cast<uint32_t>(n));
    if (put != n) return false;
    at += n;
  }
  return true;
}

void keep() {
  char path[96];
  static char names[4096];
  const int listed = dsn_fs_list("/sleep", 6, names, sizeof names);
  if (listed >= 0 || listed == DSN_ERR_TOO_BIG) {
    if (wf::saveName(from, link, path, sizeof path) && copyTo(path)) {
      kept = true;
      kit::tell("SAVED", "It is in the sleep folder on the card. To see it, set the sleep screen to Custom in the "
                         "reader's settings.");
      return;
    }
  } else {
    // An app cannot make a folder, but the reader also takes one picture from
    // the card's top level.
    uint8_t head[2];
    if (dsn_fs_read_at("/sleep.bmp", 10, 0, head, 2) == 2 &&
        kit::tell("SAVE", "The card has no sleep folder, so there is room for one picture only. Replace the one there?",
                  "REPLACE", "KEEP IT") != 0) {
      return;
    }
    if (copyTo("/sleep.bmp")) {
      kept = true;
      kit::tell("SAVED", "It is sleep.bmp on the card. Set the sleep screen to Custom in the reader's settings to see "
                         "it. To keep more than one, make a folder named sleep on the card.");
      return;
    }
  }
  kit::tell("SAVE", "The picture could not be written. The card may be full.");
}

}  // namespace

int main() {
  if (store::load("wallfind.sav", &saved, sizeof saved) != static_cast<int>(sizeof saved) || saved.magic != kMagic) {
    saved.magic = kMagic;
    for (bool& on : saved.on) on = true;
  }
  if (!store::path(web, sizeof web, "web.tmp") || !store::path(bmp, sizeof bmp, "picture.bmp")) return 1;
  for (;;) {
    const int a = kit::ask(shown ? drawPicture : drawStart);
    if (a == kit::kBack) break;
    if (a == kNext || a == kFind) {
      find();
      kit::focusId = shown ? kNext : kFind;
    } else if (a == kSave) {
      keep();
      kit::focusId = kNext;
    } else if (a == kSites) {
      kit::focus = 0;
      for (int b = kit::ask(drawSites, "Change"); b != kit::kBack; b = kit::ask(drawSites, "Change")) {
        if (b < kSite) continue;
        saved.on[b - kSite] = !saved.on[b - kSite];
        failed[b - kSite] = false;
        save();
      }
      kit::focus = 0;
    }
  }
  store::remove("web.tmp");
  store::remove("picture.bmp");
  return 0;
}
