#pragma once

// Fitting a title or lines to a width. From CrossRetro. GPL-3.0-or-later.

#include <FreeInkUI.h>

#include <string>

namespace toybox {

inline std::string fitLines(const freeink::ui::DrawTarget& target, const char* text, const int16_t width,
                            const int lines, const freeink::ui::TextStyle& style) {
  if (text == nullptr || width <= 0 || lines <= 0) return std::string();

  const std::string whole(text);
  const auto fits = [&target, &style, width](const std::string& run) {
    return target.measureText(style.font, run.c_str(), style).width <= width;
  };

  std::string line;          // the line being filled
  size_t lineStart = 0;      // where it begins in `whole`
  size_t consumed = 0;       // end of the last word that fitted anywhere
  size_t lastLineStart = 0;  // where the final drawn line begins
  int lineNumber = 1;
  bool overflowed = false;

  size_t i = 0;
  while (i <= whole.size()) {
    const size_t space = whole.find(' ', i);
    const size_t end = space == std::string::npos ? whole.size() : space;
    const std::string word = whole.substr(i, end - i);
    const std::string candidate = line.empty() ? word : line + " " + word;

    if (fits(candidate)) {
      line = candidate;
      consumed = end;
      lastLineStart = lineStart;
    } else if (lineNumber < lines) {
      ++lineNumber;
      lineStart = i;
      line = word;
      if (fits(word)) {
        consumed = end;
        lastLineStart = lineStart;
      }
    } else {
      overflowed = true;
      break;
    }

    if (end == whole.size()) break;
    i = end + 1;
  }

  if (!overflowed && consumed >= whole.size()) return whole;

  if (consumed == 0) {
    static constexpr const char* kEllipsis = "...";
    std::string cut = whole;
    while (!cut.empty() && !fits(cut + kEllipsis)) cut.pop_back();
    return cut.empty() ? std::string() : cut + kEllipsis;
  }

  std::string kept = whole.substr(0, consumed);
  while (!kept.empty() && kept.back() == ' ') kept.pop_back();
  if (lastLineStart > kept.size()) lastLineStart = 0;

  static constexpr const char* kEllipsis = "...";
  while (kept.size() > lastLineStart && !fits(kept.substr(lastLineStart) + kEllipsis)) {
    const size_t space = kept.rfind(' ');
    if (space == std::string::npos || space < lastLineStart) break;
    kept.resize(space);
  }
  return kept + kEllipsis;
}

inline std::string fittedTitle(const freeink::ui::DrawTarget& target, const char* text, const int16_t width,
                               freeink::ui::TextStyle& style) {
  namespace fui = freeink::ui;
  if (text == nullptr || *text == '\0' || width <= 0) return std::string(text == nullptr ? "" : text);

  const fui::FontId slots[4] = {style.font, fui::FONT_SLOT_TITLE, fui::FONT_SLOT_BODY, fui::FONT_SLOT_SMALL};
  fui::FontId rungs[4] = {};
  int16_t heights[4] = {};
  int count = 0;
  const int16_t ceiling = target.lineHeight(style.font);
  for (const fui::FontId slot : slots) {
    const int16_t height = target.lineHeight(slot);
    if (height > ceiling) continue;  // fitting only ever goes down
    bool seen = false;
    for (int i = 0; i < count; ++i) seen = seen || rungs[i] == slot;
    if (seen) continue;
    rungs[count] = slot;
    heights[count] = height;
    ++count;
  }
  for (int i = 1; i < count; ++i) {
    for (int j = i; j > 0 && heights[j] > heights[j - 1]; --j) {
      const fui::FontId font = rungs[j];
      const int16_t height = heights[j];
      rungs[j] = rungs[j - 1];
      heights[j] = heights[j - 1];
      rungs[j - 1] = font;
      heights[j - 1] = height;
    }
  }

  const int lines = style.maxLines > 0 ? style.maxLines : 1;
  fui::TextStyle probe = style;
  for (int i = 0; i < count; ++i) {
    probe.font = rungs[i];
    if (target.measureText(rungs[i], text, probe).width <= width) {
      style.font = rungs[i];
      return std::string(text);
    }
    if (lines > 1 && fitLines(target, text, width, lines, probe) == text) {
      style.font = rungs[i];
      return std::string(text);
    }
  }

  if (count > 0) style.font = rungs[count - 1];
  return fitLines(target, text, width, lines, style);
}

}  // namespace toybox
