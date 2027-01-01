// Host tests for Drawing's canvas, undo, BMP files and names.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "logic.h"

using namespace drawing;

static int failures = 0;
static void check(const bool ok, const char* what) {
  if (ok) return;
  ++failures;
  std::printf("FAIL %s\n", what);
}

static uint8_t* take(const size_t n) { return static_cast<uint8_t*>(std::malloc(n)); }
static void give(uint8_t* p) { std::free(p); }

static int ink(const Canvas& c) {
  int n = 0;
  for (int y = 0; y < c.height(); ++y) {
    for (int x = 0; x < c.width(); ++x) n += c.getPixel(x, y);
  }
  return n;
}

static bool same(const Canvas& a, const Canvas& b) { return std::memcmp(a.data(), b.data(), a.sizeBytes()) == 0; }

// A file made as the app makes it: header, then the rows from the bottom up.
static std::vector<uint8_t> file(const Canvas& c) {
  std::vector<uint8_t> out(bmpFileSize(c.width(), c.height()), 0xFF);
  buildBmpHeader(c.width(), c.height(), out.data());
  for (int y = 0; y < c.height(); ++y) {
    std::memcpy(out.data() + kBmpHeaderSize + static_cast<size_t>(y) * bmpRowStride(c.width()),
                c.data() + static_cast<size_t>(c.height() - 1 - y) * static_cast<size_t>(c.rowBytes()),
                static_cast<size_t>(c.rowBytes()));
  }
  return out;
}

int main() {
  Canvas c;
  check(c.init(456, 640, take, give) && c.isBlank(), "a new canvas is blank");
  c.stampDisc(100, 100, 4, true);
  check(c.getPixel(100, 96) && c.getPixel(104, 100) && !c.getPixel(104, 104), "a round dot");
  c.stampDisc(0, 0, 20, true);
  c.stampDisc(455, 639, 20, true);
  c.stampDisc(-50, 900, 20, true);
  check(c.getPixel(0, 0) && c.getPixel(455, 639), "dots at the edges");
  c.clear();
  c.drawSegment(10, 10, 300, 500, 2, true);
  bool joined = true;
  for (int y = 10; y <= 500; ++y) {
    bool any = false;
    for (int x = 0; x < 456; ++x) any = any || c.getPixel(x, y);
    joined = joined && any;
  }
  check(joined, "a fast stroke has no gaps");
  c.drawSegment(10, 10, 300, 500, 20, false);
  check(c.isBlank(), "the eraser takes the stroke away");

  // Undo and redo, further back than is kept.
  History h;
  h.configure(c.sizeBytes(), take, give);
  std::vector<std::vector<uint8_t>> steps;
  for (int i = 0; i < kMaxUndo + 5; ++i) {
    steps.emplace_back(c.data(), c.data() + c.sizeBytes());
    h.pushUndo(c);
    c.stampDisc(20 + i * 20, 50, 4, true);
  }
  Canvas last;
  last.init(456, 640, take, give);
  std::memcpy(last.data(), c.data(), c.sizeBytes());
  int undone = 0;
  while (h.undo(c)) {
    ++undone;
    check(std::memcmp(c.data(), steps[steps.size() - static_cast<size_t>(undone)].data(), c.sizeBytes()) == 0, "undo step");
  }
  check(undone == kMaxUndo, "twelve steps back");
  while (h.redo(c)) {
  }
  check(same(c, last), "all the way forward again");
  h.undo(c);
  h.pushUndo(c);
  check(!h.canRedo(), "a new stroke ends redo");

  // Files.
  std::vector<uint8_t> f = file(last);
  Canvas back;
  back.init(456, 640, take, give);
  check(decodeBmp1Bit(f.data(), f.size(), back) && same(back, last), "a file read back");
  check(!decodeBmp1Bit(f.data(), f.size() - 1, back), "a cut file is refused");
  check(!decodeBmp1Bit(f.data(), 40, back), "a cut header is refused");
  Canvas other;
  other.init(520, 600, take, give);
  check(decodeBmp1Bit(f.data(), f.size(), other) && ink(other) == ink(last), "another reader's size is centred");
  Canvas thin;
  thin.init(456, 640, take, give);
  thin.drawSegment(0, 320, 455, 320, 0, true);
  f = file(thin);
  Canvas small;
  small.init(150, 210, take, give);
  check(downsampleBmpToCanvas(f.data(), f.size(), small) && ink(small) >= 150, "thin lines stay in the small picture");
  for (int i = 0; i < 20000; ++i) {
    std::vector<uint8_t> bad(f.begin(), f.begin() + 200);
    for (int k = 0; k < 6; ++k) bad[static_cast<size_t>(std::rand() % 62)] = static_cast<uint8_t>(std::rand());
    decodeBmp1Bit(bad.data(), bad.size(), back);
    downsampleBmpToCanvas(bad.data(), bad.size(), small);
  }

  // Names.
  char p[32];
  for (const int id : {1, 42, 999, 1000, 9999}) {
    pathOf("/sketches/", id, p);
    check(parseName(p + 10, static_cast<int>(std::strlen(p + 10))) == id, "a name read back");
  }
  pathOf("/sketches/", 7, p);
  check(std::strcmp(p, "/sketches/sketch-007.bmp") == 0, "a drawing's file");
  check(parseName("SKETCH-012.BMP", 14) == 12, "capitals");
  for (const char* bad : {"sketch-.bmp", "sketch-000.bmp", "sketch-12.png", "sketch-12.bmp.part", "sketch-12345.bmp", "cat.bmp", ""}) {
    check(parseName(bad, static_cast<int>(std::strlen(bad))) == -1, "another file");
  }
  if (failures == 0) std::printf("drawing: all tests passed\n");
  return failures == 0 ? 0 : 1;
}
