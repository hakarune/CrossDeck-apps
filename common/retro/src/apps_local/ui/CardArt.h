#pragma once

// Pictures an app keeps on the card. A CNART003 pack is a 24-byte header, one
// 16-byte record a picture (offset, width, height, bytes, CRC-32), then rows of
// two-bit ink. Read a band of rows at a time, so no picture is ever whole in
// memory.
#include <FreeInkUI.h>
#include <HalStorage.h>

#include <algorithm>
#include <cstdint>
#include <cstring>

namespace cardart {
inline constexpr uint32_t HEADER_BYTES = 24, RECORD_BYTES = 16;
inline constexpr uint16_t PACK_MAX_WIDTH = 280, PACK_MAX_HEIGHT = 512;
struct Image {
  uint32_t offset = 0, bytes = 0, checksum = 0;
  uint16_t width = 0, height = 0;
};
class Pack {
 public:
  bool open(const char* path, uint32_t expectedCount);
  void close();
  bool ready() const { return valid; }
  Image image(uint32_t index);
  void draw(freeink::ui::DrawTarget&, freeink::ui::Rect, uint32_t index,
            freeink::ui::BitmapMode = freeink::ui::BitmapMode::Contain, freeink::ui::Color = freeink::ui::Color::Black);

 private:
  HalFile file;
  uint32_t count = 0;
  bool valid = false;
  bool fail();
};

namespace detail {
inline constexpr int BAND_ROWS = 24;
inline constexpr int GRAY_STRIDE = (PACK_MAX_WIDTH * 2 + 7) / 8, INK_STRIDE = (PACK_MAX_WIDTH + 7) / 8;
// One band of a picture, then the same band as one bitmap for each shade.
inline uint8_t rows[GRAY_STRIDE * BAND_ROWS];
inline uint8_t planes[3][INK_STRIDE * BAND_ROWS];

inline uint16_t le16(const uint8_t* p) { return uint16_t(p[0] | p[1] << 8); }
inline uint32_t le32(const uint8_t* p) { return uint32_t(le16(p)) | uint32_t(le16(p + 2)) << 16; }

inline uint32_t crc32(uint32_t crc, const uint8_t* data, size_t size) {
  static uint32_t table[256];
  if (!table[1]) {
    for (uint32_t i = 0; i < 256; ++i) {
      uint32_t value = i;
      for (int bit = 0; bit < 8; ++bit) value = (value >> 1) ^ ((value & 1) ? 0xedb88320U : 0U);
      table[i] = value;
    }
  }
  crc = ~crc;
  while (size--) crc = (crc >> 8) ^ table[(crc ^ *data++) & 255];
  return ~crc;
}

// A byte holds four pixels of two bits. Their low bits gathered into the low
// half, their high bits into the high half, looked up: a picture has thousands.
inline const uint8_t* gathered() {
  static uint8_t table[256];
  if (!table[1]) {
    for (int value = 0; value < 256; ++value) {
      for (int bit = 0; bit < 4; ++bit) {
        table[value] |= uint8_t((value >> (bit * 2) & 1) << bit | (value >> (bit * 2 + 1) & 1) << (bit + 4));
      }
    }
  }
  return table;
}
}  // namespace detail

inline void Pack::close() {
  valid = false;
  count = 0;
  file.close();
}
inline bool Pack::fail() {
  close();
  return false;
}
inline bool Pack::open(const char* path, uint32_t expectedCount) {
  using namespace detail;
  close();
  uint8_t header[HEADER_BYTES];
  if (!Storage.openFileForRead("SDART", path, file)) return false;
  if (file.read(header, sizeof(header)) != int(sizeof(header)) || std::memcmp(header, "CNART003", 8) != 0 ||
      le32(header + 8) != expectedCount)
    return fail();
  uint32_t left = expectedCount * RECORD_BYTES, crc = 0;
  while (left) {
    const uint32_t bytes = std::min<uint32_t>(left, sizeof(rows));
    if (file.read(rows, bytes) != int(bytes)) return fail();
    crc = crc32(crc, rows, bytes);
    left -= bytes;
  }
  // The last byte is there: the file was not cut short.
  if (crc != le32(header + 20) || !file.seek(le32(header + 12) - 1) || file.read() < 0) return fail();
  count = expectedCount;
  return valid = true;
}
inline Image Pack::image(uint32_t index) {
  using namespace detail;
  Image result;
  if (!valid) return result;
  uint8_t record[RECORD_BYTES];
  if (index >= count || !file.seek(HEADER_BYTES + index * RECORD_BYTES) ||
      file.read(record, sizeof(record)) != int(sizeof(record))) {
    fail();
    return result;
  }
  result.offset = le32(record);
  result.width = le16(record + 4);
  result.height = le16(record + 6);
  result.bytes = le32(record + 8);
  result.checksum = le32(record + 12);
  if (!result.width || result.width > PACK_MAX_WIDTH || !result.height || result.height > PACK_MAX_HEIGHT ||
      result.bytes != uint32_t((result.width * 2 + 7) / 8) * result.height) {
    fail();
    return {};
  }
  return result;
}
inline void Pack::draw(freeink::ui::DrawTarget& target, freeink::ui::Rect area, uint32_t index, freeink::ui::BitmapMode mode,
                freeink::ui::Color color) {
  using namespace detail;
  namespace fui = freeink::ui;
  if (!valid || area.empty()) return;
  const auto entry = image(index);
  if (!valid) return;
  auto rect = area;
  if (mode == fui::BitmapMode::Contain) {
    const int width = std::min(int(area.width), int(area.height) * entry.width / entry.height);
    const int height = width * entry.height / entry.width;
    rect = fui::makeRect(area.x + (area.width - width) / 2, area.y + (area.height - height) / 2, width, height);
  }
  if (rect.empty()) return;
  const auto clip = target.clipRect();
  if (rect.x >= clip.right() || rect.right() <= clip.x || rect.y >= clip.bottom() || rect.bottom() <= clip.y) return;
  if (!file.seek(entry.offset)) {
    fail();
    return;
  }
  const int stride = (entry.width * 2 + 7) / 8, inkStride = (entry.width + 7) / 8;
  const uint8_t* const table = gathered();
  uint32_t crc = 0;
  for (int y = 0; y < entry.height; y += BAND_ROWS) {
    const int band = std::min(BAND_ROWS, entry.height - y);
    if (file.read(rows, size_t(band * stride)) != band * stride) {
      fail();
      return;
    }
    crc = crc32(crc, rows, size_t(band * stride));
    // Edges rounded up match the reader's own stretching, which rounds down
    // from the screen to the picture.
    const int top = rect.y + (y * rect.height + entry.height - 1) / entry.height;
    const int bottom = rect.y + ((y + band) * rect.height + entry.height - 1) / entry.height;
    if (bottom <= top || bottom <= clip.y || top >= clip.bottom()) continue;
    unsigned used[3] = {};
    std::memset(planes, 0, sizeof(planes));
    for (int row = 0; row < band; ++row) {
      const uint8_t* source = rows + row * stride;
      const uint8_t* const end = source + stride;
      for (int at = row * inkStride; source < end; ++at, source += 2) {
        const unsigned a = source[0], b = source + 1 < end ? source[1] : 0;
        if ((a | b) == 0) continue;
        const unsigned first = table[a], second = table[b];
        const unsigned low = (first << 4 | (second & 15)) & 255, high = (first & 240) | second >> 4;
        used[0] |= planes[0][at] = uint8_t(low & ~high);
        used[1] |= planes[1][at] = uint8_t(high & ~low);
        used[2] |= planes[2][at] = uint8_t(low & high);
      }
    }
    static constexpr fui::Color shades[] = {fui::Color::White, fui::Color::LightGray, fui::Color::DarkGray,
                                            fui::Color::Black};
    for (int n = 0; n < 3; ++n) {
      if (!used[n]) continue;
      const auto shade = color == fui::Color::Black   ? shades[n + 1]
                         : color == fui::Color::White ? shades[2 - n]
                                                      : color;
      target.bitmap(fui::makeRect(rect.x, top, rect.width, bottom - top),
                    {planes[n], entry.width, uint16_t(band), fui::BitmapFormat::BW1}, fui::BitmapMode::Stretch,
                    fui::Paint::dither(shade));
    }
  }
  if (crc != entry.checksum) fail();
}
}  // namespace cardart
