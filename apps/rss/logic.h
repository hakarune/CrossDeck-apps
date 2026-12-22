// RSS's reading: feeds, pages and dates, a piece of a file at a time, with
// nothing kept but what a screen needs. GPL-3.0-or-later.
#pragma once

#include <stdint.h>

#include "html.h"

namespace rss {

using namespace html;

constexpr int kFeeds = 12;
constexpr int kPerFeed = 15;
constexpr int kTitle = 120;
constexpr int kUrl = 300;

inline uint32_t hash(const char* s) {
  uint32_t h = 2166136261u;
  for (; *s != '\0'; ++s) h = (h ^ static_cast<uint8_t>(*s)) * 16777619u;
  return h;
}

// ---- Text -------------------------------------------------------------------

// The text of an element of a feed: CDATA as it stands, anything else with its
// entities undone once, which leaves HTML.
struct Inner {
  Words* words;
  Unescape once;
  int matched = 0;  // of "<![CDATA["
  bool data = false;
  int ending = 0;   // of "]]>"
  void raw(const char c) {
    if (!data) {
      once.put(c, [this](const char l) { words->put(l); });
    } else {
      words->put(c);
    }
  }
  void put(const char c) {
    if (data) {
      if (c == ']') {
        if (ending < 2) {
          ++ending;
        } else {
          words->put(']');
        }
        return;
      }
      if (c == '>' && ending == 2) {
        data = false;
        ending = 0;
        return;
      }
      for (; ending > 0; --ending) words->put(']');
      words->put(c);
      return;
    }
    static const char kOpen[] = "<![CDATA[";
    if (c == kOpen[matched]) {
      if (kOpen[++matched] == '\0') {
        data = true;
        matched = 0;
      }
      return;
    }
    const int was = matched;
    matched = 0;
    for (int i = 0; i < was; ++i) raw(kOpen[i]);
    if (c == '<') {
      matched = 1;
    } else {
      raw(c);
    }
  }
};

// A short piece of a feed made one line of words.
inline int plain(const char* s, const int size, char* out, const int cap) {
  Words w;
  w.open(out, cap, nullptr);
  Inner in;
  in.words = &w;
  for (int i = 0; i < size; ++i) in.put(s[i]);
  in.once.end([&w](const char l) { w.put(l); });
  const int n = w.finish();
  for (int i = 0; i < n; ++i) {
    if (out[i] == '\n') out[i] = ' ';
  }
  return n;
}

// ---- Dates ---------------------------------------------------------------------

inline int32_t days(int y, const int m, const int d) {
  y -= m <= 2;
  const int era = y / 400;
  const int yoe = y - era * 400;
  const int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  return era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
}
inline bool digit(const char c) { return c >= '0' && c <= '9'; }
inline int number(const char*& p, const int most) {
  int v = 0;
  for (int i = 0; i < most && digit(*p); ++i) v = v * 10 + (*p++ - '0');
  return v;
}
// "Tue, 22 Dec 2026 09:00:00 +0100" or "2026-12-22T09:00:00Z"; 0 for neither.
inline uint32_t date(const char* p) {
  int y = 0, m = 0, d = 0;
  while (isSpace(*p)) ++p;
  if (digit(p[0]) && digit(p[1]) && digit(p[2]) && digit(p[3]) && p[4] == '-') {
    y = number(p, 4);
    ++p;
    m = number(p, 2);
    if (*p++ != '-') return 0;
    d = number(p, 2);
    if (*p == 'T' || *p == ' ') ++p;
  } else {
    while (*p != '\0' && !digit(*p)) ++p;
    d = number(p, 2);
    while (isSpace(*p) || *p == '-') ++p;
    static const char kMonths[] = "janfebmaraprmayjunjulaugsepoctnovdec";
    for (int i = 0; i < 12; ++i) {
      if (lower(p[0]) == kMonths[i * 3] && lower(p[1]) == kMonths[i * 3 + 1] && lower(p[2]) == kMonths[i * 3 + 2]) m = i + 1;
      if (p[0] == '\0' || p[1] == '\0') return 0;
    }
    while (*p != '\0' && !digit(*p)) ++p;
    y = number(p, 4);
    if (y < 70) {
      y += 2000;
    } else if (y < 100) {
      y += 1900;
    }
    while (isSpace(*p)) ++p;
  }
  if (y < 1970 || y > 2105 || m < 1 || m > 12 || d < 1 || d > 31) return 0;
  int seconds = 0;
  if (digit(*p)) {
    seconds = number(p, 2) * 3600;
    if (*p == ':') seconds += number(++p, 2) * 60;
    if (*p == ':') seconds += number(++p, 2);
    if (*p == '.') {
      ++p;
      while (digit(*p)) ++p;
    }
    while (*p == ' ') ++p;
    if (*p == '+' || *p == '-') {
      const int sign = *p++ == '+' ? -1 : 1;
      seconds += sign * number(p, 2) * 3600;
      if (*p == ':') ++p;
      seconds += sign * number(p, 2) * 60;
    }
  }
  return static_cast<uint32_t>(static_cast<int64_t>(days(y, m, d)) * 86400 + seconds);
}

// ---- Feeds ----------------------------------------------------------------------

struct Post {
  char title[kTitle];
  uint32_t id;
  uint32_t date;
  uint32_t text;  // where the feed's file has the words, and how many bytes
  uint32_t size;
  uint32_t link;  // and the address
  uint32_t source;  // the feed's address, hashed
  uint16_t linkSize;
  uint8_t feed;
  bool read;
};

// Reads a feed fed in pieces: RSS 0.9 to 2.0, RDF and Atom.
struct Feed {
  Post* posts;
  int count;
  char title[64];
  bool feed;       // it is one
  uint32_t at;     // bytes seen
  enum : uint8_t { Text, Tag, Data, Comment } state;
  char tag[700];
  int tagN;
  char quote;
  uint32_t tagAt;
  int match;       // of the ends of CDATA and comments
  bool inItem;
  uint8_t field;   // which element is open; 0 none
  char fieldName[20];
  uint32_t fieldAt;
  char text[600];  // the start of what is in it
  int textN;
  uint8_t bodyRank;
  Post now;

  enum : uint8_t { None, Title, Link, Date, Body, Id };

  void open(Post* to) {
    posts = to;
    count = 0;
    title[0] = '\0';
    feed = inItem = false;
    at = tagAt = fieldAt = 0;
    state = Text;
    tagN = textN = match = 0;
    quote = '\0';
    field = None;
    bodyRank = 0;
  }
  bool full() const { return count >= kPerFeed; }

  static int nameOf(const char* t, char* out, const int cap) {
    int n = 0;
    while (t[n] != '\0' && !isSpace(t[n]) && !(t[n] == '/' && n > 0) && n + 1 < cap) {
      out[n] = lower(t[n]);
      ++n;
    }
    out[n] = '\0';
    return n;
  }

  void endField(const uint32_t end) {
    text[textN] = '\0';
    char line[kUrl];
    switch (field) {
      case Title:
        if (inItem) {
          plain(text, textN, now.title, kTitle);
        } else if (title[0] == '\0') {
          plain(text, textN, title, sizeof title);
        }
        break;
      case Link:
        if (inItem && now.linkSize == 0 && textN > 0) {
          now.link = fieldAt;
          const uint32_t size = end - fieldAt;
          now.linkSize = static_cast<uint16_t>(size < 1000 ? size : 0);
        }
        break;
      case Date:
        if (inItem && now.date == 0) {
          plain(text, textN, line, sizeof line);
          now.date = date(line);
        }
        break;
      case Body:
        if (inItem) {
          now.text = fieldAt;
          now.size = end - fieldAt;
        }
        break;
      case Id:
        if (inItem) now.id = hash(text);
        break;
      default:
        break;
    }
    field = None;
  }

  void endItem() {
    inItem = false;
    if (now.title[0] == '\0') {
      // Some posts have no title: their first words will do when read.
      const char* s = "(no title)";
      int i = 0;
      for (; s[i] != '\0'; ++i) now.title[i] = s[i];
      now.title[i] = '\0';
    }
    if (now.id == 0) now.id = hash(now.title) ^ now.date;
    if (count < kPerFeed) posts[count++] = now;
  }

  void tagDone() {
    tag[tagN] = '\0';
    char name[20];
    nameOf(tag, name, sizeof name);
    const bool empty = tagN > 0 && tag[tagN - 1] == '/';
    const uint32_t after = at + 1;
    if (field != None) {
      if (name[0] == '/' && same(name + 1, fieldName)) endField(tagAt);
      return;
    }
    if (same(name, "rss") || same(name, "feed") || same(name, "rdf:rdf")) feed = true;
    if (same(name, "item") || same(name, "entry")) {
      now = Post{};
      inItem = true;
      bodyRank = 0;
      return;
    }
    if (same(name, "/item") || same(name, "/entry")) {
      if (inItem) endItem();
      return;
    }
    if (name[0] == '/' || name[0] == '?' || name[0] == '!') return;
    if (same(name, "link") && inItem) {
      int from = 0;
      int size = 0;
      int relAt = 0;
      int relSize = 0;
      if (attribute(tag, "href", from, size)) {
        const bool rel = attribute(tag, "rel", relAt, relSize);
        if ((!rel || starts(tag + relAt, "alternate")) && now.linkSize == 0) {
          now.link = tagAt + 1 + static_cast<uint32_t>(from);
          now.linkSize = static_cast<uint16_t>(size);
        }
        return;
      }
    }
    if (empty) return;
    uint8_t f = None;
    if (same(name, "title")) f = Title;
    if (same(name, "link")) f = Link;
    if (same(name, "pubdate") || same(name, "dc:date") || same(name, "published") || same(name, "updated")) f = Date;
    if (same(name, "guid") || same(name, "id")) f = Id;
    // The whole post is better than its summary.
    const uint8_t rank = same(name, "content:encoded") || same(name, "content") ? 2
                         : same(name, "description") || same(name, "summary")   ? 1
                                                                                : 0;
    if (rank > bodyRank && inItem) {
      f = Body;
      bodyRank = rank;
    }
    // A feed's own dates and names are not wanted, only its title.
    if (f == None || (!inItem && f != Title)) return;
    field = f;
    int i = 0;
    for (; name[i] != '\0'; ++i) fieldName[i] = name[i];
    fieldName[i] = '\0';
    fieldAt = after;
    textN = 0;
  }

  void put(const char c) {
    if (field != None && textN + 1 < static_cast<int>(sizeof text)) {
      // The start of a tag is taken back out when it proves to be the end.
      if (state != Tag) text[textN++] = c;
    }
    switch (state) {
      case Text:
        if (c == '<') {
          state = Tag;
          tagAt = at;
          tagN = 0;
          quote = '\0';
          if (field != None && textN > 0 && text[textN - 1] == '<') --textN;
        }
        break;
      case Tag:
        if (quote != '\0') {
          if (c == quote) quote = '\0';
        } else if (c == '>') {
          const uint8_t was = field;
          state = Text;
          tagDone();
          if (field != None && field == was) keepTag();
          break;
        } else if ((c == '"' || c == '\'') && tagN > 0 && tag[0] != '!') {
          quote = c;
        }
        if (tagN + 1 < static_cast<int>(sizeof tag)) tag[tagN++] = c;
        if (tagN == 8 && starts(tag, "![cdata[")) {
          state = Data;
          match = 0;
          keepTag();
        } else if (tagN == 3 && starts(tag, "!--")) {
          state = Comment;
          match = 0;
        }
        break;
      case Data:
        if (c == ']') {
          if (match < 2) ++match;
        } else if (c == '>' && match == 2) {
          state = Text;
        } else {
          match = 0;
        }
        break;
      case Comment:
        if (c == '-') {
          if (match < 2) ++match;
        } else if (c == '>' && match == 2) {
          state = Text;
        } else {
          match = 0;
        }
        break;
    }
    ++at;
  }
  // A tag that was part of the field's text goes into it.
  void keepTag() {
    const auto add = [this](const char c) {
      if (textN + 1 < static_cast<int>(sizeof text)) text[textN++] = c;
    };
    add('<');
    for (int i = 0; i < tagN; ++i) add(tag[i]);
    if (state == Text) add('>');
  }
  void feedBytes(const char* data, const int size) {
    for (int i = 0; i < size && !full(); ++i) put(data[i]);
  }
};

// ---- Addresses --------------------------------------------------------------------

// Looks in a page for the feed it names.
struct FeedLink {
  bool inTag = false;
  char quote = '\0';
  char tag[500];
  int n = 0;
  bool found = false;
  char href[kUrl] = {};
  void feedBytes(const char* data, const int size) {
    for (int i = 0; i < size && !found; ++i) {
      const char c = data[i];
      if (!inTag) {
        if (c == '<') {
          inTag = true;
          n = 0;
        }
        continue;
      }
      if (c != '>') {
        if (n + 1 < static_cast<int>(sizeof tag)) tag[n++] = c;
        continue;
      }
      inTag = false;
      tag[n] = '\0';
      if (!starts(tag, "link") || (!has(tag, "application/rss+xml") && !has(tag, "application/atom+xml"))) continue;
      int at = 0;
      int k = 0;
      if (!attribute(tag, "href", at, k) || k == 0) continue;
      found = plain(tag + at, k, href, kUrl) > 0;
    }
  }
};

inline bool put(char* out, int& n, const char* s, const int size) {
  for (int i = 0; i < size; ++i) {
    if (n + 1 >= kUrl) return false;
    out[n++] = s[i];
  }
  out[n] = '\0';
  return true;
}

// "example.org" as it is typed to an address. False for what cannot be one.
inline bool address(const char* typed, char* out) {
  while (isSpace(*typed)) ++typed;
  int size = length(typed);
  while (size > 0 && isSpace(typed[size - 1])) --size;
  int n = 0;
  out[0] = '\0';
  if (starts(typed, "feed://")) {
    typed += 7;
    size -= 7;
  }
  const bool whole = starts(typed, "http://") || starts(typed, "https://");
  if (!whole && !put(out, n, "https://", 8)) return false;
  if (size < 3 || !put(out, n, typed, size)) return false;
  bool dot = false;
  for (int i = 0; i < n; ++i) {
    if (isSpace(out[i])) return false;
    if (out[i] == '.') dot = true;
  }
  return dot;
}

// Where `href` found on the page `base` leads.
inline bool resolve(const char* base, const char* href, char* out) {
  int n = 0;
  out[0] = '\0';
  if (starts(href, "http://") || starts(href, "https://")) return put(out, n, href, length(href));
  const int scheme = starts(base, "https://") ? 6 : 5;
  if (href[0] == '/' && href[1] == '/') return put(out, n, base, scheme) && put(out, n, href, length(href));
  int host = scheme + 2;
  while (base[host] != '\0' && base[host] != '/' && base[host] != '?' && base[host] != '#') ++host;
  if (href[0] == '/') return put(out, n, base, host) && put(out, n, href, length(href));
  int end = host;
  int slash = host;
  while (base[end] != '\0' && base[end] != '?' && base[end] != '#') {
    if (base[end] == '/') slash = end;
    ++end;
  }
  return put(out, n, base, slash) && put(out, n, "/", 1) && put(out, n, href, length(href));
}

// "example.org" out of an address, for a feed that has no title.
inline void host(const char* url, char* out, const int cap) {
  const char* p = url;
  while (*p != '\0' && !(p[0] == '/' && p[1] == '/')) ++p;
  if (*p != '\0') p += 2;
  if (starts(p, "www.")) p += 4;
  int n = 0;
  while (*p != '\0' && *p != '/' && *p != '?' && n + 1 < cap) out[n++] = *p++;
  out[n] = '\0';
}

// Newest first; posts of one moment stay in their feed's order.
inline void sort(Post* p, const int n) {
  for (int i = 1; i < n; ++i) {
    const Post moving = p[i];
    int k = i;
    while (k > 0 && p[k - 1].date < moving.date) {
      p[k] = p[k - 1];
      --k;
    }
    p[k] = moving;
  }
}

}  // namespace rss
