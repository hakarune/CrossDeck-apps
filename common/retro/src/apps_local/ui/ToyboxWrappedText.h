#pragma once

// Wrapped text measured line by line. From CrossRetro. GPL-3.0-or-later.

#include <FreeInkUI.h>

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace toybox {

namespace fui = freeink::ui;

class WrappedText {
 public:
  uint32_t lineCount(const fui::DrawTarget& target, const int16_t width, const char* text,
                     const fui::TextStyle& style) {
    ensure(target, width, text, style);
    return lineCount_;
  }

  void draw(fui::DrawTarget& target, const fui::Rect rect, const char* text, const fui::TextStyle& style,
            const uint32_t topLine) {
    if (rect.empty()) return;
    if (text == nullptr) text = "";
    const int16_t lh = target.lineHeight(style.font);
    if (lh <= 0) return;
    const uint16_t visible = static_cast<uint16_t>(rect.height / lh);
    if (visible == 0) return;

    fui::TextStyle lineStyle = style;
    lineStyle.maxLines = 1;
    lineStyle.align = fui::TextAlign::Left;

    for (int attempt = 0; attempt < 2; ++attempt) {
      ensure(target, rect.width, text, style);
      if (lineCount_ == 0) return;
      uint32_t firstLine = 0;
      uint32_t expected = 0;
      if (!windowFor(text, topLine, visible, firstLine, expected)) return;

      spans_.clear();
      uint32_t produced = 0;
      bool agrees = true;
      fui::textAreaWalk(target, rect.width, slice_.c_str(), style,
                        [&](const uint32_t idx, const fui::TextAreaLine& ln) {
                          ++produced;
                          const uint32_t line = firstLine + idx;
                          if (line % kStride == 0) {
                            const uint32_t which = line / kStride;
                            if (which >= checkpoints_.size() || checkpoints_[which] != sliceStart_ + ln.start) {
                              agrees = false;
                            }
                          }
                          if (line < topLine || line >= topLine + visible) return;
                          spans_.push_back(Span{ln.start, ln.len});
                        });
      if (produced != expected) agrees = false;

      if (!agrees && attempt == 0) {
        key_.built = false;
        continue;
      }
      char buf[224];
      for (size_t i = 0; i < spans_.size(); ++i) {
        const uint16_t n = spans_[i].len < 220 ? spans_[i].len : 220;
        std::memcpy(buf, slice_.c_str() + spans_[i].start, n);
        buf[n] = '\0';
        const int16_t y = static_cast<int16_t>(rect.y + i * lh);
        target.text(fui::Rect{rect.x, y, rect.width, lh}, buf, lineStyle);
      }
      return;
    }
  }

  uint32_t wraps() const { return wraps_; }

 private:
  static constexpr uint32_t kStride = 16;
  static constexpr uint16_t kAlphabet = 128;

  struct Key {
    uint32_t textHash = 0;
    uint32_t textLen = 0;
    uint32_t metrics = 0;
    int16_t width = 0;
    bool built = false;
  };

  static uint32_t hashBytes(uint32_t h, const void* data, const size_t n) {
    const uint8_t* p = static_cast<const uint8_t*>(data);
    for (size_t i = 0; i < n; ++i) {
      h ^= p[i];
      h *= 16777619u;
    }
    return h;
  }

  void buildAlphabet(const char* text, const uint32_t len) {
    std::memset(ascii_, 0, sizeof(ascii_));
    wideCount_ = 0;
    for (uint32_t i = 0; i < len;) {
      const uint8_t lead = static_cast<uint8_t>(text[i]);
      if (lead < 0x80) {
        ascii_[lead >> 5] |= 1u << (lead & 31);
        ++i;
        continue;
      }
      uint32_t n = 1;
      if ((lead & 0xE0) == 0xC0)
        n = 2;
      else if ((lead & 0xF0) == 0xE0)
        n = 3;
      else if ((lead & 0xF8) == 0xF0)
        n = 4;
      if (i + n > len) n = len - i;
      uint32_t packed = 0;
      for (uint32_t b = 0; b < n && b < 4; ++b)
        packed |= static_cast<uint32_t>(static_cast<uint8_t>(text[i + b])) << (b * 8);
      if (wideCount_ < kAlphabet) {
        bool seen = false;
        for (uint16_t k = 0; k < wideCount_; ++k) {
          if (wide_[k] == packed) {
            seen = true;
            break;
          }
        }
        if (!seen) wide_[wideCount_++] = packed;
      }
      i += n;
    }
  }

  uint32_t metricsOf(const fui::DrawTarget& target, const fui::TextStyle& style) const {
    uint32_t h = 2166136261u;
    const int16_t lh = target.lineHeight(style.font);
    h = hashBytes(h, &lh, sizeof(lh));

    char run[224];
    size_t runLen = 0;
    const auto probe = [&](const char* seq, const size_t n) {
      char one[8];
      std::memcpy(one, seq, n);
      one[n] = '\0';
      const int16_t w = target.measureText(style.font, one, style).width;
      h = hashBytes(h, &w, sizeof(w));
      if (runLen + n >= sizeof(run) - 1) {
        run[runLen] = '\0';
        const int16_t rw = target.measureText(style.font, run, style).width;
        h = hashBytes(h, &rw, sizeof(rw));
        runLen = 0;
      }
      std::memcpy(run + runLen, seq, n);
      runLen += n;
    };

    for (int c = 0; c < 128; ++c) {
      if ((ascii_[c >> 5] & (1u << (c & 31))) == 0) continue;
      if (c == '\n' || c == '\0') continue;  // never measured by the wrap
      const char seq[1] = {static_cast<char>(c)};
      probe(seq, 1);
    }
    for (uint16_t k = 0; k < wideCount_; ++k) {
      char seq[4];
      size_t n = 0;
      for (uint32_t b = 0; b < 4; ++b) {
        const char byte = static_cast<char>((wide_[k] >> (b * 8)) & 0xFF);
        if (byte == '\0') break;
        seq[n++] = byte;
      }
      if (n > 0) probe(seq, n);
    }
    if (runLen > 0) {
      run[runLen] = '\0';
      const int16_t rw = target.measureText(style.font, run, style).width;
      h = hashBytes(h, &rw, sizeof(rw));
    }
    return h;
  }

  void ensure(const fui::DrawTarget& target, const int16_t width, const char* text, const fui::TextStyle& style) {
    if (text == nullptr) text = "";
    const uint32_t len = static_cast<uint32_t>(std::strlen(text));
    const uint32_t textHash = hashBytes(2166136261u, text, len);
    const uint32_t metrics = key_.built ? metricsOf(target, style) : 0;
    if (key_.built && key_.textLen == len && key_.textHash == textHash && key_.metrics == metrics &&
        key_.width == width) {
      return;
    }

    checkpoints_.clear();
    buildAlphabet(text, len);
    lineCount_ = fui::textAreaWalk(target, width, text, style, [&](const uint32_t idx, const fui::TextAreaLine& ln) {
      if (idx % kStride == 0) checkpoints_.push_back(ln.start);
    });
    key_.textLen = len;
    key_.textHash = textHash;
    key_.width = width;
    key_.metrics = metricsOf(target, style);
    key_.built = true;
    ++wraps_;
  }

  bool windowFor(const char* text, const uint32_t topLine, const uint16_t visible, uint32_t& firstLine,
                 uint32_t& expectedLines) {
    if (checkpoints_.empty() || lineCount_ == 0) return false;
    uint32_t first = topLine / kStride;
    if (first >= checkpoints_.size()) first = static_cast<uint32_t>(checkpoints_.size() - 1);
    if (first > 0) --first;
    uint32_t last = (topLine + visible + kStride - 1) / kStride;
    if (last <= first) last = first + 1;

    const uint32_t startByte = checkpoints_[first];
    uint32_t endByte;
    const bool toTheEnd = last >= checkpoints_.size();
    if (!toTheEnd) {
      endByte = checkpoints_[last];
      expectedLines = (last - first) * kStride;
    } else {
      endByte = key_.textLen;
      expectedLines = lineCount_ - first * kStride;
    }
    if (endByte < startByte || endByte > key_.textLen) return false;
    uint32_t n = endByte - startByte;
    if (!toTheEnd && n > 0 && text[startByte + n - 1] == '\n') --n;
    slice_.assign(text + startByte, n);
    sliceStart_ = startByte;
    firstLine = first * kStride;
    return true;
  }

  struct Span {
    uint32_t start;
    uint16_t len;
  };

  Key key_;
  std::string slice_;
  uint32_t sliceStart_ = 0;
  std::vector<uint32_t> checkpoints_;
  std::vector<Span> spans_;
  uint32_t ascii_[4] = {0, 0, 0, 0};
  uint32_t wide_[kAlphabet] = {0};
  uint16_t wideCount_ = 0;
  uint32_t lineCount_ = 0;
  uint32_t wraps_ = 0;
};

}  // namespace toybox
