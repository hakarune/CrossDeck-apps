// Host test of Wallpaper Finder's list reading. GPL-3.0-or-later.
#include "logic.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

using namespace wallfind;

static int checks = 0;
static int failures = 0;
#define CHECK(c) (++checks, (c) ? 0 : (++failures, std::printf("FAIL line %d: %s\n", __LINE__, #c)))

static Picks picks;
static Reader reader;

static int read(const Site s, const std::string& text, const size_t step) {
  picks.open(7);
  reader.open(s, picks);
  for (size_t i = 0; i < text.size(); i += step) {
    const std::string part = text.substr(i, step);
    reader.feed(part.data(), static_cast<int>(part.size()));
  }
  return reader.offered;
}

int main(int argc, char** argv) {
  const std::string wall =
      "{ \"data\": [ {\"id\":1, \"url\": \"https:\\/\\/img.einkwall.ink/a/one.png\", \"category\":\"black-and-white\"},"
      "{\"category\":\"black-and-white\",\"title\":\"a \\\"url\\\" : x\",\"url\":\"https://img.einkwall.ink/two.JPG\"},"
      "{\"url\":\"https://img.einkwall.ink/three.png\",\"category\":\"colour\"},"
      "{\"url\":\"https://img.einkwall.ink/four.webp\",\"category\":\"black-and-white\"},"
      "{\"url\":\"http://img.einkwall.ink/five.png\",\"category\":\"black-and-white\"}]}";
  const std::string deck =
      "{\"images\":[{\"image_url\":\"https://images.einkdeck.com/u/1.png\",\"tags\":[\"image_url\",\"b\"]},"
      "{\"image_url\":\"https://elsewhere.example/2.png\"},{\"image_url\":\"https://images.einkdeck.com/3.png?x=1\"}]}";
  const std::string dash =
      "<img src=\"/wallpapers/gallery/020-reeds-240.webp\"><img src=/wallpapers/evergreen/a-240.webp >"
      "<a href=\"/wallpapers/other/b-240.webp\">/wallpapers//wallpapers/gallery/c-480.webp\"";
  const std::string back =
      "<a href=\"/backgrounds/abc123abc123abc\"></a><a href=\"/backgrounds/new\"></a><a "
      "href=\"/backgrounds/zzz123abc123abc?x\"></a><a href=\"/backgrounds/abc123abc123abc\">";
  for (const size_t step : {size_t{1}, size_t{7}, size_t{4096}}) {
    CHECK(read(Site::EinkWall, wall, step) == 2 && picks.count == 2);
    CHECK(std::strcmp(picks.url[0], "https://img.einkwall.ink/a/one.png") == 0);
    CHECK(read(Site::EinkDeck, deck, step) == 1);
    CHECK(std::strstr(picks.url[0], "/u/1.png?width=480&height=800") != nullptr);
    CHECK(read(Site::EinkDashboard, dash, step) == 2);
    CHECK(std::strcmp(picks.url[0], "https://einkdashboard.com/wallpapers/gallery/020-reeds.jpg") == 0);
    CHECK(read(Site::ReaderBackdrops, back, step) == 3 && picks.count == 2);
  }
  LinkFinder f;
  const std::string page = "{\"@type\":\"x\",\"contentUrl\":\"\"contentUrl\":\"https://a.example/full.png\",\"";
  for (const char c : page) f.feed(&c, 1);
  CHECK(f.found && std::strcmp(f.url, "https://a.example/full.png") == 0);

  // Every link is as likely to be kept as any other.
  std::vector<int> kept(60);
  for (uint32_t seed = 1; seed <= 6000; ++seed) {
    picks.open(seed * 2654435761u);
    for (int i = 0; i < 60; ++i) picks.offer(("https://x/" + std::to_string(i)).c_str());
    char url[kMaxUrl];
    while (picks.take(url)) ++kept[static_cast<size_t>(std::stoi(url + 10))];
  }
  for (const int k : kept) CHECK(k > 450 && k < 750);

  char name[96];
  CHECK(saveName(Site::EinkWall, "https://x/y/RB_hf40.v2.png?w=1", name, 96));
  CHECK(std::strcmp(name, "/sleep/einkwall-rb-hf40-v2.bmp") == 0);
  CHECK(!saveName(Site::EinkDeck, "https://x/y/", name, 96));

  // A 10 x 2 picture, bottom row first, white as 1.
  std::vector<uint8_t> bmp(62 + 8);
  bmp[0] = 'B', bmp[1] = 'M', bmp[10] = 62, bmp[14] = 40, bmp[18] = 10, bmp[22] = 2, bmp[28] = 1;
  bmp[58] = bmp[59] = bmp[60] = 255;
  bmp[62] = 0xFF, bmp[63] = 0xC0, bmp[66] = 0x7F, bmp[67] = 0xC0;
  const std::vector<uint8_t> before = bmp;
  Picture p;
  CHECK(readBmp(bmp.data(), 66, 70, p) && p.width == 10 && p.height == 2 && p.stride == 4 && p.from == 62);
  turn(bmp.data() + p.from, 2, p);
  CHECK(bmp[62] == 0x80 && bmp[63] == 0 && bmp[66] == 0 && bmp[67] == 0 && bmp[68] == 0);
  turn(bmp.data() + p.from, 2, p);
  CHECK(bmp == before);
  CHECK(!readBmp(bmp.data(), 66, 69, p));

  // The sites' own answers, when given: folder with wall.json and so on.
  if (argc > 1) {
    const char* names[] = {"wall.json", "deck.json", "dash.html", "back.html"};
    for (int i = 0; i < 4; ++i) {
      std::FILE* file = std::fopen((std::string(argv[1]) + "/" + names[i]).c_str(), "rb");
      std::string text;
      char block[4096];
      for (size_t n; file && (n = std::fread(block, 1, sizeof block, file)) > 0;) text.append(block, n);
      if (file) std::fclose(file);
      const int offered = read(static_cast<Site>(i), text, 4096);
      std::printf("%s: %d pictures, such as %s\n", names[i], offered, picks.url[0]);
    }
  }
  std::printf("wallfind: %d checks, %d failed\n", checks, failures);
  return failures != 0;
}
