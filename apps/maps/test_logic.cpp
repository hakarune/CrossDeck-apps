// Host test for Maps: tiles, places, distances and the file's header.
// GPL-3.0-or-later.
#include <cstdio>
#include <cstring>
#include <string>

#include "logic.h"

static int checks = 0, failures = 0;
#define CHECK(c)                                       \
  do {                                                 \
    ++checks;                                          \
    if (!(c)) {                                        \
      ++failures;                                      \
      std::printf("FAIL line %d: %s\n", __LINE__, #c); \
    }                                                  \
  } while (0)

using namespace maps;

alignas(4) static uint8_t out[kTileBytes];

static void tiles() {
  // 128 bytes of AA, then nothing but the same again.
  uint8_t in[200];
  int n = 0;
  in[n++] = 129;
  in[n++] = 0xAA;
  for (int i = 0; i < 63; ++i) {
    in[n++] = 129;
    in[n++] = 0;
  }
  CHECK(expand(in, n, out));
  bool same = true;
  for (const uint8_t b : out) same = same && b == 0xAA;
  CHECK(same);
  CHECK(!expand(in, n - 1, out));  // cut short
  CHECK(!expand(in, n - 2, out));
  in[n++] = 0;
  in[n++] = 1;
  CHECK(!expand(in, n, out));  // too much
  // Bytes as they are, mixed with the ones four rows above.
  n = 0;
  in[n++] = 1;
  in[n++] = 0x0F;
  in[n++] = 0xF0;
  in[n++] = 131;  // 126 more: 128
  in[n++] = 0;
  in[n++] = 0;
  in[n++] = 0xFF;
  in[n++] = 130;  // 127 more: 256
  in[n++] = 0;
  for (int i = 0; i < 62; ++i) {
    in[n++] = 129;
    in[n++] = 0;
  }
  CHECK(expand(in, n, out));
  CHECK(out[0] == 0x0F && out[1] == 0xF0 && out[2] == 0 && out[128] == 0xF0 && out[129] == 0xF0 && out[8191 - 127] == 0xF0);
  static uint8_t raw[kTileBytes];
  raw[5] = 7;
  raw[8191] = 9;
  CHECK(expand(raw, kTileBytes, out) && out[5] == 7 && out[133] == 0 && out[8191] == 9);
}

static void search() {
  char w[32];
  CHECK(fold("Zürich Straße ", w, sizeof w) == 14 && std::strcmp(w, "zurich strasse") == 0);
  CHECK(fold("ÉCOLE Æble Ñ", w, sizeof w) > 0 && std::strcmp(w, "ecole aeble n") == 0);
  CHECK(fold("abcdefghij", w, 6) < 6);
  const auto m = [](const char* name, const char* want) {
    return match(name, static_cast<int>(std::strlen(name)), want, static_cast<int>(std::strlen(want)));
  };
  CHECK(m("Main Street", "main") == 0 && m("Main Street", "street") == 1 && m("Main Street", "tree") == 2);
  CHECK(m("Main Street", "streets") == -1 && m("Airmail Mail", "mail") == 1 && m("a", "ab") == -1);

  Best<3> best;
  best.add(50, 1, 0, 0, "c", 1);
  best.add(10, 1, 0, 0, "a", 1);
  best.add(70, 1, 0, 0, "d", 1);
  best.add(30, 1, 0, 0, "b", 1);
  best.add(90, 1, 0, 0, "e", 1);
  CHECK(best.count == 3 && best.place[0].name[0] == 'a' && best.place[1].name[0] == 'b' && best.place[2].name[0] == 'c');

  const uint8_t data[] = {2, 4, 4, 1, 0, 0, 0, 0xFF, 0xFF, 0xFF, 0xFF, 'C', 'A', 'F', 'E', 'c', 'a', 'f', 'e'};
  Record r;
  CHECK(record(data, 10, r) == 0 && record(data, 18, r) == 0);
  CHECK(record(data, 19, r) == 19 && r.kind == 2 && r.x == 1 && r.y == -1 && r.nameSize == 4 && r.search[0] == 'c');
}

static std::string said(const uint32_t m, const bool miles) {
  char s[20];
  say(m, miles, s, sizeof s);
  return s;
}

static void distances() {
  CHECK(distance(3, -4) == 5 && distance(0, 0) == 0 && distance(30000000, 40000000) == 50000000);
  for (int x = 1; x < 2000; x += 37) {
    for (int y = 0; y < 2000; y += 41) {
      CHECK(roughly(x, y) / 8 * 7 <= distance(x, y));
    }
  }
  CHECK(said(0, false) == "0 m" && said(347, false) == "350 m" && said(949, false) == "950 m" && said(980, false) == "1 km");
  CHECK(said(1240, false) == "1.2 km" && said(17400, false) == "17 km");
  CHECK(said(100, true) == "330 ft" && said(161, true) == "0.1 mi" && said(1609, true) == "1 mi" && said(40234, true) == "25 mi");
  CHECK(towards(0, -5) == 0 && towards(5, -5) == 1 && towards(5, 0) == 2 && towards(5, 5) == 3 && towards(0, 5) == 4 &&
        towards(-5, 5) == 5 && towards(-5, 0) == 6 && towards(-5, -5) == 7);
  Scale s = scaleBar(1500000, false, 120);
  CHECK(s.pixels == 66 && std::strcmp(s.label, "100 m") == 0);
  s = scaleBar(1000000, true, 160);
  CHECK(s.pixels == 152 && std::strcmp(s.label, "500 ft") == 0);
  for (uint32_t u = 300000; u < 800000000; u = u * 3 / 2) {
    CHECK(scaleBar(u, false, 120).pixels > 0 && scaleBar(u, true, 120).pixels <= 510);
  }
}

static void header() {
  static uint8_t data[kHeaderBytes + 2 * kLevelBytes];
  std::memcpy(data, "CDMAP1", 6);
  data[8] = 2;
  data[9] = 1;
  data[12] = 64;
  std::memcpy(data + 40, "Town", 4);
  for (int i = 0; i < 2; ++i) {
    uint8_t* p = data + kHeaderBytes + i * kLevelBytes;
    p[0] = static_cast<uint8_t>(15 + i);
    p[12] = static_cast<uint8_t>(3 + 3 * i);
    p[14] = 2;
  }
  Header h;
  CHECK(parse(data, sizeof data, h) && h.levels == 2 && h.miles && h.shift(0) == 1 && h.shift(1) == 0 && h.last().cols == 6);
  CHECK(std::strcmp(h.title, "Town") == 0);
  CHECK(!parse(data, sizeof data - 1, h));
  data[kHeaderBytes + kLevelBytes] = 17;  // a level missing
  CHECK(!parse(data, sizeof data, h));
  data[kHeaderBytes + kLevelBytes] = 16;
  data[0] = 'X';
  CHECK(!parse(data, sizeof data, h));
  CHECK(isMap("Town.cdmap", 10) && isMap("T.CDMAP", 7) && !isMap(".cdmap", 6) && !isMap("._Town.cdmap", 12) && !isMap("Town.zip", 8));
  CHECK(compare("a", "b") < 0 && compare("b", "a") > 0 && compare("ab", "ab") == 0 && hash("a") != hash("b"));
}

int main() {
  tiles();
  search();
  distances();
  header();
  std::printf("maps: %d checks, %d failures\n", checks, failures);
  return failures != 0;
}
