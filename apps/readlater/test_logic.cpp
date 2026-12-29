// Host test of Read Later's rules. GPL-3.0-or-later.
#include "logic.h"

#include <cstdio>
#include <cstring>
#include <random>
#include <string>
#include <vector>

using namespace later;

static int checks = 0;
static int failures = 0;
#define CHECK(c) (++checks, (c) ? 0 : (++failures, std::printf("FAIL line %d: %s\n", __LINE__, #c)))

struct Text {
  std::string s;
  size_t at = 0;
  int get() { return at < s.size() ? static_cast<uint8_t>(s[at++]) : -1; }
};

static std::string clean(const std::string& s) {
  Clean c;
  std::string o;
  const auto put = [&o](const char l) { o += l; };
  for (const char l : s) c.put(l, put);
  c.finish(put);
  return o;
}

// Whether every element is closed in its place and every & is an entity.
static bool wellFormed(const std::string& s) {
  std::vector<std::string> open;
  for (size_t i = 0; i < s.size(); ++i) {
    if (s[i] == '&') {
      if (s.compare(i, 5, "&amp;") && s.compare(i, 4, "&lt;") && s.compare(i, 4, "&gt;")) return false;
    }
    if (s[i] == '>') return false;
    if (s[i] != '<') continue;
    const size_t end = s.find('>', i);
    if (end == std::string::npos) return false;
    std::string t = s.substr(i + 1, end - i - 1);
    i = end;
    if (t.empty()) return false;
    if (t.back() == '/') continue;
    if (t[0] != '/') {
      open.push_back(t);
    } else {
      if (open.empty() || open.back() != t.substr(1)) return false;
      open.pop_back();
    }
  }
  return open.empty();
}

static void testLists() {
  // As the three servers write them.
  Text w{R"({"page":1,"limit":2,"pages":3,"total":5,"_links":{"self":{"href":"x"}},"_embedded":{"items":[
    {"is_archived":0,"tags":[{"id":9,"label":"no","title":"Wrong"}],"id":41,"title":"First \u201cone\u201d\n here","url":"http:\/\/a.b",
     "created_at":"2026-12-28T10:00:00+0100","domain_name":"a.example","reading_time":7,"content":"<p>\"long\"<\/p>","headers":{"id":3}},
    {"id":40,"title":null,"created_at":"2026-12-27T10:00:00+0100","domain_name":"b.example","reading_time":0}]}})"};
  Lister<Text> a(w, kWallabag);
  CHECK(a.next() && !std::strcmp(a.a.id, "41") && !std::strcmp(a.a.title, "First \xE2\x80\x9Cone\xE2\x80\x9D here") && a.a.minutes == 7);
  CHECK(!std::strcmp(a.a.site, "a.example") && a.a.created == 1798452000u && a.a.usable);
  CHECK(a.next() && !std::strcmp(a.a.id, "40") && !std::strcmp(a.a.title, "b.example"));
  CHECK(!a.next() && a.whole && a.pages == 3);

  Text r{R"([{"id":"Ab3","title":"One","site_name":"C","created":"2026-12-28T10:00:00.123Z","has_article":true,"reading_time":3,"resources":{"article":{"src":"u"}}},
             {"id":"Ab4","title":"Photo","has_article":false}])"};
  Lister<Text> b(r, kReadeck);
  CHECK(b.next() && !std::strcmp(b.a.id, "Ab3") && b.a.usable && b.a.created == 1798452000u && b.a.minutes == 3);
  CHECK(b.next() && !b.a.usable && !b.next() && b.whole);

  Text d{R"({"count":3,"nextPageCursor":"01abc","results":[{"id":"x1","title":"T","category":"article","site_name":"S","reading_time":"11 mins","parent_id":null,"saved_at":"2026-12-28T10:00:00+00:00","tags":{"id":{"name":"q"}}},
             {"id":"x2","category":"highlight","parent_id":"x1"},{"id":"x3","title":"P","category":"pdf"}]})"};
  Lister<Text> c(d, kReadwise);
  CHECK(c.next() && !std::strcmp(c.a.id, "x1") && c.a.usable && c.a.minutes == 11 && c.a.created == 1798452000u);
  CHECK(c.next() && !c.a.usable && c.next() && !c.a.usable && !c.next() && c.whole && !std::strcmp(c.cursor, "01abc"));

  // An answer cut anywhere is never taken for a whole one.
  for (size_t k = 0; k < r.s.size(); ++k) {
    Text part{r.s.substr(0, k)};
    Lister<Text> l(part, kReadeck);
    while (l.next()) {}
    CHECK(!l.whole);
  }
  Text none{"[]"};
  Lister<Text> e(none, kReadeck);
  CHECK(!e.next() && e.whole);
  Text empty{R"({"page":1,"pages":1,"_embedded":{"items":[]}})"};
  Lister<Text> f(empty, kWallabag);
  CHECK(!f.next() && f.whole);
  Text pair{"\"\\ud83d\\ude00\\u00e9\""};
  Json<Text> j(pair);
  CHECK(j.next() == kString && !std::strcmp(j.text, "\xF0\x9F\x98\x80\xC3\xA9"));
}

static void testClean() {
  CHECK(clean("<p>One<p>Two") == "<p>One</p><p>Two</p>");
  CHECK(clean("<div><div>Plain & simple &eacute;</div></div>") == "<p>Plain &amp; simple \xC3\xA9</p>");
  CHECK(clean("words <b>and <i>more</b> here</i>") == "<p>words <strong>and <em>more</em></strong><em> here</em></p>");
  CHECK(clean("<ul><li>a<li><p>b</p><p>c</p></ul>") == "<ul><li>a</li><li>b<br/>c</li></ul>" || clean("<ul><li>a<li><p>b</p><p>c</p></ul>") == "<ul><li>a</li><li>b<br/>c<br/></li></ul>");
  CHECK(clean("<script>if (a<b) x()</script><p class='a>b'>t</p><!-- <p> -->") == "<p>t</p>");
  CHECK(clean("<img src=\"x\" alt=\"y\"/><h2>Head</h2><hr><table><tr><td>1</td><td>2</td></tr></table>") == "<h2>Head</h2><hr/><p>1 2</p>");
  CHECK(clean("1 < 2 && 3 > 2") == "<p>1 &lt; 2 &amp;&amp; 3 &gt; 2</p>");
  CHECK(clean("<ol><li>a<ul><li>b</li></ul></li><li>c</li></ol>") == "<ol><li>a<ul><li>b</li></ul></li><li>c</li></ol>");
  CHECK(clean("<blockquote>said</blockquote>after") == "<blockquote><p>said</p></blockquote><p>after</p>");
  std::mt19937 g(5);
  const char* const pieces[] = {"<p>", "</p>", "<ul>", "</ul>", "<li>", "</li>", "<b>", "</b>", "<i>", "</i>", "<h2>", "</h2>", "text ", "&amp;", "&", "<", ">",
                                "<blockquote>", "</blockquote>", "<br>", "<hr/>", "<pre>", "</pre>", "<script>", "</script>", "<td>", "<ol>", "</ol>", "<sup>",
                                "</sup>", "<a href='x'>", "</a>", "<!--", "-->", "<div/>", "\"", "</", "<img ", "&#x1F600;", "&bogus;"};
  for (int k = 0; k < 40000; ++k) {
    std::string s;
    for (int i = static_cast<int>(g() % 30); i >= 0; --i) s += pieces[g() % (sizeof pieces / sizeof pieces[0])];
    const std::string o = clean(s);
    const bool ok = wellFormed(o);
    if (!ok) std::printf("  %s\n  -> %s\n", s.c_str(), o.c_str());
    CHECK(ok);
    if (!ok) return;
  }
}

struct Memory {
  std::string s;
  bool write(const int at, const uint8_t* p, const int n) {
    if (at > static_cast<int>(s.size())) return false;
    if (at + n > static_cast<int>(s.size())) s.resize(static_cast<size_t>(at + n));
    s.replace(static_cast<size_t>(at), static_cast<size_t>(n), reinterpret_cast<const char*>(p), static_cast<size_t>(n));
    return true;
  }
};

int main(int argc, char** argv) {
  testLists();
  testClean();
  char name[60];
  fileName("What? A \"title\": with/all... ", name, sizeof name);
  CHECK(!std::strcmp(name, "What A title with all"));
  fileName("...", name, sizeof name);
  CHECK(!std::strcmp(name, "Article"));
  fileName(("\xC3\xA9" + std::string(200, 'x')).c_str(), name, sizeof name);
  CHECK(std::strlen(name) < sizeof name);
  CHECK(seconds("1970-01-02") == 86400 && seconds("soon") == 0 && seconds("") == 0);

  Memory m;
  Book<Memory> b(m);
  b.open("Cats & <dogs>", "a.example", "x\"1");
  const std::string words = clean("<p>Hello</p>" + std::string(2000, 'w'));
  for (const char c : words) b.put(c);
  CHECK(b.close());
  CHECK(m.s.compare(0, 4, "PK\3\4") == 0 && m.s.compare(30, 28, "mimetypeapplication/epub+zip") == 0);
  CHECK(Book<Memory>::crc(0xFFFFFFFFu, 'a') == (0xE8B7BE43u ^ 0xFFFFFFFFu));
  if (argc > 1) {  // for another program to open
    FILE* f = std::fopen(argv[1], "wb");
    std::fwrite(m.s.data(), 1, m.s.size(), f);
    std::fclose(f);
  }
  std::printf("readlater: %d checks, %d failed\n", checks, failures);
  return failures != 0;
}
