// GPL-3.0-or-later.
#include "StudyFonts.h"

#include <cstdio>
#include <cstring>

#include "StudyText.h"

namespace study {

namespace {

// The families CrossRetro's converter builds. "Custom" is a face of the
// owner's own.
constexpr const char* kFamilies[StudyFonts::kFamilyCount] = {
    "SimSun", "SimHei", "MicrosoftYaHei", "KaiTi", "FangSong", "Custom",
};
// The converter's sizes: the word, the sentence, and the readings above.
constexpr int kSizes[3] = {50, 17, 10};
constexpr const char* kSharedRoot = "/study/fonts";

std::string pathOf(const char* root, const int family, const int size) {
  char path[160];
  std::snprintf(path, sizeof(path), "%s/%s/%s_%d.cpfont", root, kFamilies[family], kFamilies[family], size);
  return path;
}

bool anyFamilyUnder(const char* root) {
  for (int i = 0; i < StudyFonts::kFamilyCount; ++i) {
    if (Storage.exists(pathOf(root, i, kSizes[0]).c_str())) return true;
  }
  return false;
}

uint32_t u32(const uint8_t* p) { return p[0] | p[1] << 8 | p[2] << 16 | static_cast<uint32_t>(p[3]) << 24; }
int16_t i16(const uint8_t* p) { return static_cast<int16_t>(p[0] | p[1] << 8); }

}  // namespace

// ---- One size of one face ----------------------------------------------------

bool CardFont::open(const std::string& path) {
  close();
  if (!file_.open(path)) return false;
  // The header, then a table of styles; a deck's face has the regular one.
  uint8_t head[64];
  if (!file_.read(0, head, sizeof(head)) || std::memcmp(head, "CPFONT\0\0", 8) != 0 || i16(head + 8) != 4 ||
      (head[10] & 1) == 0 || head[12] == 0) {
    close();
    return false;
  }
  const uint8_t* style = head + 32;
  intervals_ = u32(style + 4);
  glyphs_ = u32(style + 8);
  ascender_ = i16(style + 13);
  descender_ = i16(style + 15);
  const uint32_t kernLeft = static_cast<uint16_t>(i16(style + 17));
  const uint32_t kernRight = static_cast<uint16_t>(i16(style + 19));
  const uint32_t kernPairs = static_cast<uint32_t>(style[21]) * style[22];
  const uint32_t ligatures = style[23];
  intervalsAt_ = u32(style + 24);
  if (intervals_ == 0 || intervals_ > 20000 || glyphs_ > 70000 || ascender_ <= 0) {
    close();
    return false;
  }
  glyphsAt_ = intervalsAt_ + intervals_ * 12;
  bitmapsAt_ = glyphsAt_ + glyphs_ * sizeof(Glyph) + (kernLeft + kernRight) * 3 + kernPairs + ligatures * 8;
  index_.reserve((intervals_ + kStride - 1) / kStride);
  for (uint32_t i = 0; i < intervals_; i += kStride) {
    uint8_t first[4];
    if (!file_.read(intervalsAt_ + i * 12, first, sizeof(first))) {
      close();
      return false;
    }
    index_.push_back(u32(first));
  }
  return true;
}

void CardFont::close() {
  file_.close();
  std::vector<uint32_t>().swap(index_);
  std::vector<Known>().swap(known_);
}

const CardFont::Glyph* CardFont::find(const uint32_t codepoint) {
  for (const Known& k : known_) {
    if (k.codepoint == codepoint) return k.present ? &k.glyph : nullptr;
  }
  if (known_.size() >= kMostKnown) known_.clear();
  Known found{};
  found.codepoint = codepoint;
  size_t low = 0;
  size_t high = index_.size();
  while (low < high) {
    const size_t mid = (low + high) / 2;
    if (index_[mid] <= codepoint) low = mid + 1;
    else high = mid;
  }
  if (low > 0) {
    const uint32_t from = static_cast<uint32_t>(low - 1) * kStride;
    const uint32_t count = intervals_ - from < kStride ? intervals_ - from : kStride;
    uint8_t rows[kStride * 12];
    if (file_.read(intervalsAt_ + from * 12, rows, count * 12)) {
      for (uint32_t i = 0; i < count; ++i) {
        const uint32_t first = u32(rows + i * 12);
        if (codepoint < first || codepoint > u32(rows + i * 12 + 4)) continue;
        const uint32_t at = u32(rows + i * 12 + 8) + codepoint - first;
        found.present = at < glyphs_ && file_.read(glyphsAt_ + at * sizeof(Glyph), &found.glyph, sizeof(Glyph));
        break;
      }
    }
  }
  known_.push_back(found);
  return found.present ? &known_.back().glyph : nullptr;
}

int CardFont::width(const char* text) {
  uint32_t total = 0;
  while (const uint32_t codepoint = nextCodepoint(text)) {
    if (const Glyph* g = find(codepoint)) total += g->advance;
  }
  return static_cast<int>((total + 8) / 16);
}

bool CardFont::covers(const char* text) {
  while (const uint32_t codepoint = nextCodepoint(text)) {
    if (codepoint > ' ' && find(codepoint) == nullptr) return false;
  }
  return true;
}

void CardFont::draw(const int x, const int y, const char* text, const bool ink) {
  uint32_t pen = static_cast<uint32_t>(x) * 16 + 8;
  std::vector<uint8_t> grey;
  std::vector<uint8_t> rows;
  while (const uint32_t codepoint = nextCodepoint(text)) {
    const Glyph* const known = find(codepoint);
    if (known == nullptr) continue;
    const Glyph g = *known;
    if (g.length > 0 && g.length >= (g.width * g.height + 3) / 4) {
      grey.resize(g.length);
      if (file_.read(bitmapsAt_ + g.offset, grey.data(), g.length)) {
        // Two bits a pixel, packed on across the rows; the darker half is ink.
        const int stride = (g.width + 7) / 8;
        rows.assign(static_cast<size_t>(stride * g.height), 0);
        int at = 0;
        for (int row = 0; row < g.height; ++row) {
          for (int column = 0; column < g.width; ++column, ++at) {
            if ((grey[at >> 2] >> (6 - (at & 3) * 2)) & 2) rows[row * stride + (column >> 3)] |= 0x80 >> (column & 7);
          }
        }
        dsn_bitmap(static_cast<int16_t>(static_cast<int>(pen / 16) + g.left),
                   static_cast<int16_t>(y + ascender_ - g.top), g.width, g.height, rows.data(),
                   static_cast<uint32_t>(rows.size()), g.width, g.height, 1, 0,
                   ink ? DSN_COLOR_BLACK : DSN_COLOR_WHITE, 0);
      }
    }
    pen += g.advance;
  }
}

// ---- The families ------------------------------------------------------------

void StudyFonts::setRoot(const char* deckDir) {
  std::snprintf(root_, sizeof(root_), "%s/fonts", deckDir);
  if (!anyFamilyUnder(root_) && anyFamilyUnder(kSharedRoot)) std::snprintf(root_, sizeof(root_), "%s", kSharedRoot);
}

void StudyFonts::probe() {
  presentCount_ = 0;
  for (int i = 0; i < kFamilyCount; ++i) {
    if (Storage.exists(pathOf(root_, i, kSizes[0]).c_str())) present_[presentCount_++] = i;
  }
}

bool StudyFonts::load(const int familyIndex) {
  if (familyIndex < 0 || familyIndex >= kFamilyCount) return false;
  if (familyIndex == familyIndex_) return true;
  unload();
  for (int i = 0; i < 3; ++i) {
    // Only a deck with readings has the third size.
    if (!faces_[i].open(pathOf(root_, familyIndex, kSizes[i])) && i < 2) {
      unload();
      return false;
    }
  }
  familyIndex_ = familyIndex;
  return true;
}

int StudyFonts::loadPreferred(const int preferred) {
  for (int i = 0; i < kFamilyCount; ++i) {
    const int index = (preferred + i) % kFamilyCount;
    if (load(index)) return index;
  }
  return -1;
}

void StudyFonts::unload() {
  for (CardFont& face : faces_) face.close();
  familyIndex_ = -1;
}

int StudyFonts::getTextWidth(const int fontId, const char* text) const {
  return deckFace(fontId) ? faces_[fontId - kHeadwordFont].width(text) : renderer_.getTextWidth(fontId, text);
}

int StudyFonts::getTextHeight(const int fontId) const {
  return deckFace(fontId) ? faces_[fontId - kHeadwordFont].height() : renderer_.getTextHeight(fontId);
}

void StudyFonts::drawText(const int fontId, const int x, const int y, const char* text, const bool ink) const {
  if (deckFace(fontId)) faces_[fontId - kHeadwordFont].draw(x, y, text, ink);
  else renderer_.drawText(fontId, x, y, text, ink);
}

}  // namespace study
