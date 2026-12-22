// Notes' rules. A note is a text file, and a line that starts "- [ ] " can be
// ticked; a note with any such line is a list, otherwise it is a page of
// words. The rules and the file format are CrossRetro's. GPL-3.0-or-later.
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace notes {

constexpr int kNameMax = 48;

struct Line {
  int begin;  // the line's first byte
  int end;    // one past its last, without the newline
  int text;   // where the words start, past "- [ ] "
  int mark;   // the ' ' or 'x' between the brackets, or -1
  bool checked;
};

// The line that starts at `at`; `next` is where the one after starts, past
// the text's end for the last.
inline Line line(const char* s, const int size, const int at, int& next) {
  int end = at;
  while (end < size && s[end] != '\n') ++end;
  next = end + 1;
  if (end > at && s[end - 1] == '\r') --end;
  Line l{at, end, at, -1, false};
  int i = at;
  while (i < end && (s[i] == ' ' || s[i] == '\t')) ++i;
  if (i + 5 > end || (s[i] != '-' && s[i] != '*' && s[i] != '+') || s[i + 1] != ' ' || s[i + 2] != '[' ||
      s[i + 4] != ']') {
    return l;
  }
  const char m = s[i + 3];
  if (m != ' ' && m != 'x' && m != 'X') return l;
  if (i + 5 < end && s[i + 5] != ' ') return l;
  l.mark = i + 3;
  l.checked = m != ' ';
  l.text = i + 5 < end ? i + 6 : end;
  return l;
}

// A line with nothing to read is spacing: not drawn, not counted.
inline bool blank(const char* s, const Line& l) {
  for (int i = l.text; i < l.end; ++i) {
    if (s[i] != ' ' && s[i] != '\t') return false;
  }
  return true;
}

struct Counts {
  int total;
  int done;
  bool list;
  int first;  // where the first words are, and their length
  int firstLength;
};
inline Counts counts(const char* s, const int size) {
  Counts c{0, 0, false, 0, 0};
  for (int at = 0, next = 0; at < size; at = next) {
    const Line l = line(s, size, at, next);
    if (l.mark >= 0) c.list = true;
    if (blank(s, l)) continue;
    if (c.total++ == 0) {
      c.first = l.text;
      c.firstLength = l.end - l.text;
    }
    if (l.checked) ++c.done;
  }
  return c;
}

// Ticks or unticks the line at `at`. A line without a box gets one, ticked,
// which takes six bytes more. False when they do not fit.
inline bool toggle(char* s, int& size, const int cap, const int at) {
  int next = 0;
  const Line l = line(s, size, at, next);
  if (l.mark >= 0) {
    s[l.mark] = l.checked ? ' ' : 'x';
    return true;
  }
  if (size + 6 > cap) return false;
  for (int i = size - 1; i >= at; --i) s[i + 6] = s[i];
  const char* box = "- [x] ";
  for (int i = 0; i < 6; ++i) s[at + i] = box[i];
  size += 6;
  return true;
}

// Takes the ticked lines out, newlines and all.
inline int clearChecked(char* s, const int size) {
  int out = 0;
  for (int at = 0, next = 0; at < size; at = next) {
    const Line l = line(s, size, at, next);
    if (l.checked) continue;
    for (int i = at; i < next && i < size; ++i) s[out++] = s[i];
  }
  return out;
}

// A list made a page: the boxes go, the words stay.
inline int stripBoxes(char* s, const int size) {
  int out = 0;
  for (int at = 0, next = 0; at < size; at = next) {
    const Line l = line(s, size, at, next);
    for (int i = l.text; i < next && i < size; ++i) s[out++] = s[i];
  }
  return out;
}

// A page made a list: every line with words gets a box. False, and nothing
// changed, when it would not fit.
inline bool addBoxes(char* s, int& size, const int cap) {
  int more = 0;
  for (int at = 0, next = 0; at < size; at = next) {
    const Line l = line(s, size, at, next);
    if (l.mark < 0 && !blank(s, l)) more += 6;
  }
  if (size + more > cap) return false;
  for (int i = size - 1; i >= 0; --i) s[i + more] = s[i];
  const int from = more;
  const int end = size + more;
  int out = 0;
  for (int at = from, next = 0; at < end; at = next) {
    const Line l = line(s, end, at, next);
    if (l.mark < 0 && !blank(s, l)) {
      const char* box = "- [ ] ";
      for (int i = 0; i < 6; ++i) s[out++] = box[i];
    }
    for (int i = at; i < next && i < end; ++i) s[out++] = s[i];
  }
  size = out;
  return true;
}

// Adds a line at the end.
inline bool append(char* s, int& size, const int cap, const char* words, const bool boxed) {
  int n = 0;
  while (words[n] != '\0') ++n;
  if (size + n + 8 > cap) return false;
  if (size > 0 && s[size - 1] != '\n') s[size++] = '\n';
  if (boxed) {
    const char* box = "- [ ] ";
    for (int i = 0; i < 6; ++i) s[size++] = box[i];
  }
  for (int i = 0; i < n; ++i) s[size++] = words[i] == '\n' ? ' ' : words[i];
  s[size++] = '\n';
  return true;
}

// A typed name made fit for a file: no separators or wildcards, no spaces at
// the ends, no dot at the start or the end.
inline bool fileName(const char* in, char* out) {
  int n = 0;
  for (const char* p = in; *p != '\0'; ++p) {
    const char c = *p;
    if (static_cast<unsigned char>(c) < 0x20 || c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' || c == '"' ||
        c == '<' || c == '>' || c == '|') {
      continue;
    }
    if (n == 0 && (c == ' ' || c == '.')) continue;
    if (n + 1 >= kNameMax) break;
    out[n++] = c;
  }
  // A letter of several bytes is kept whole or not at all.
  if (n + 1 >= kNameMax) {
    while (n > 0 && (out[n - 1] & 0xC0) == 0x80) --n;
    if (n > 0 && (out[n - 1] & 0x80) != 0) --n;
  }
  while (n > 0 && (out[n - 1] == ' ' || out[n - 1] == '.')) --n;
  out[n] = '\0';
  return n > 0;
}

inline char lower(const char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; }
// The card does not tell capitals from small letters, so neither does this.
inline int order(const char* a, const char* b) {
  while (*a != '\0' && lower(*a) == lower(*b)) ++a, ++b;
  return static_cast<unsigned char>(lower(*a)) - static_cast<unsigned char>(lower(*b));
}

// "Shopping.md" is the note Shopping. 0 when the name is no note, else the
// length without the ending.
inline int stem(const char* name, const int n) {
  if (n > 3 && n - 3 < kNameMax && name[0] != '.' && name[n - 3] == '.' && lower(name[n - 2]) == 'm' &&
      lower(name[n - 1]) == 'd') {
    return n - 3;
  }
  return 0;
}

// ---- Writing without losing a note ------------------------------------------
// A note is first written whole to a spare file that ends with this seal, and
// only then in place. If the power goes, one of the two is whole.
constexpr char kSeal[] = "\n#whole";
constexpr int kSealLength = 7;
inline bool sealed(const char* s, const int size) {
  if (size < kSealLength) return false;
  for (int i = 0; i < kSealLength; ++i) {
    if (s[size - kSealLength + i] != kSeal[i]) return false;
  }
  return true;
}

}  // namespace notes
