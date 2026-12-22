// Host test of RSS's reading. With file names after it, prints what it makes
// of them. GPL-3.0-or-later.
#include "logic.h"

#include <cstdio>
#include <cstring>
#include <string>

using namespace rss;

static int checks = 0;
static int failures = 0;
#define CHECK(c) (++checks, (c) ? 0 : (++failures, std::printf("FAIL line %d: %s\n", __LINE__, #c)))
static void is(const std::string& got, const std::string& want, const int line) {
  ++checks;
  if (got != want) {
    ++failures;
    std::printf("FAIL line %d: got \"%s\", wanted \"%s\"\n", line, got.c_str(), want.c_str());
  }
}
#define IS(a, b) is(a, b, __LINE__)

static std::string textOf(const std::string& s, const char* root = nullptr, const int cap = 4000) {
  static char out[60000];
  Words w;
  w.open(out, cap, root);
  for (const char c : s) w.put(c);
  return std::string(out, static_cast<size_t>(w.finish()));
}
static std::string inner(const std::string& s) {
  static char out[60000];
  Words w;
  w.open(out, sizeof out, nullptr);
  Inner in;
  in.words = &w;
  for (const char c : s) in.put(c);
  return std::string(out, static_cast<size_t>(w.finish()));
}
static Post posts[kPerFeed];
static Feed feed;
static void read(const std::string& s) {
  feed.open(posts);
  feed.feedBytes(s.data(), static_cast<int>(s.size()));
}

int main(int argc, char** argv) {
  IS(textOf("<p>One &amp; two&hellip;</p>\n<p>Three<br/>four</p>"), "One & two\xE2\x80\xA6\n\nThree\nfour");
  IS(textOf("a &unknown; b & c &#233; &#x20AC; &#8217;AT&T"), "a &unknown; b & c \xC3\xA9 \xE2\x82\xAC \xE2\x80\x99" "AT&T");
  IS(textOf("<ul><li>x</li><li>y</li></ul>z"), "- x\n- y\n\nz");
  IS(textOf("a<script>if (1<2) b='</p>';</script>c<!-- d > e -->f 1 < 2 g"), "acf 1 < 2 g");
  IS(textOf("<a title=\"x > y\" href='q'>link</a>"), "link");
  IS(textOf("<body><header>menu</header><article><header>Title</header><p>Words</p></article>more</body>", "article"),
     "Title\n\nWords");
  IS(textOf("<nav><nav>in</nav>side</nav>out"), "out");
  IS(textOf("caf\xC3\xA9 caf\xC3\xA9", nullptr, 12), "caf\xC3\xA9 c");
  IS(textOf("a<img src='x' title=\"Say &quot;hi&quot;\" alt='no'/>b<img src=y>c"), "a\n\n[Say \"hi\"]\n\nbc");
  IS(inner("<![CDATA[<p>a]] b &amp; c</p>]]>"), "a]] b & c");
  IS(inner("&lt;p&gt;a &amp;amp; b&lt;/p&gt;&lt;p&gt;c"), "a & b\n\nc");

  CHECK(date("Tue, 22 Dec 2026 09:00:00 +0100") == 1797926400u);
  CHECK(date("2026-12-22T08:00:00Z") == 1797926400u && date("2026-12-22T09:00:00.123+01:00") == 1797926400u);
  CHECK(date("22 Dec 26 08:00 GMT") == 1797926400u && date("2026-12-22") == 1797897600u);
  CHECK(date("soon") == 0 && date("") == 0 && date("Tue, 22") == 0 && date("Tue, 22 Foo 2026") == 0);

  const std::string r =
      "<?xml version=\"1.0\"?><rss version=\"2.0\"><channel><title>A &amp; B</title><link>https://a.example/</link>"
      "<item><title><![CDATA[One <i>big</i> thing]]></title><link>https://a.example/1?x=1&amp;y=2</link>"
      "<description>short</description><pubDate>Tue, 22 Dec 2026 08:00:00 GMT</pubDate>"
      "<content:encoded><![CDATA[<p>All of <title>it</title></p>]]></content:encoded></item>"
      "<!-- <item><title>no</title></item> -->"
      "<item><guid isPermaLink=\"false\">z</guid><description>&lt;p&gt;Untitled&lt;/p&gt;</description></item>"
      "<item><title>Cut";
  read(r);
  CHECK(feed.feed && feed.count == 2);
  IS(feed.title, "A & B");
  IS(posts[0].title, "One big thing");
  CHECK(posts[0].date == 1797926400u);
  IS(inner(r.substr(posts[0].text, posts[0].size)), "All of it");
  char line[kUrl];
  plain(r.data() + posts[0].link, posts[0].linkSize, line, kUrl);
  IS(line, "https://a.example/1?x=1&y=2");
  IS(posts[1].title, "(no title)");
  CHECK(posts[1].id == hash("z") && posts[1].linkSize == 0);
  IS(inner(r.substr(posts[1].text, posts[1].size)), "Untitled");

  const std::string a =
      "<feed xmlns=\"http://www.w3.org/2005/Atom\"><title type='text'>Atom</title><entry><title>T</title>"
      "<link rel='self' href='https://s.example/self'/><link href=\"https://s.example/t\" rel=\"alternate\" />"
      "<updated>2026-12-22T08:00:00Z</updated><content type=\"xhtml\"><div><p>Rich</p><p>text</p></div></content>"
      "<summary>less</summary></entry></feed>";
  read(a);
  CHECK(feed.feed && feed.count == 1);
  IS(a.substr(posts[0].link, posts[0].linkSize), "https://s.example/t");
  IS(inner(a.substr(posts[0].text, posts[0].size)), "Rich\n\ntext");
  for (size_t n = 0; n < r.size(); ++n) {
    read(r.substr(0, n));
    ++checks;
  }
  read("<html><head><title>x</title></head></html>");
  CHECK(!feed.feed);

  FeedLink f;
  const std::string page =
      "<link rel=stylesheet href=/a.css><LINK rel=\"alternate\" type=\"application/rss+xml\" title=\"x\" "
      "href=\"/feed?a=1&amp;b=2\">";
  for (const char c : page) f.feedBytes(&c, 1);
  CHECK(f.found);
  IS(f.href, "/feed?a=1&b=2");
  const auto go = [&](const char* base, const char* href) { return resolve(base, href, line) ? std::string(line) : ""; };
  IS(go("https://a.example/x/y?q", "/feed"), "https://a.example/feed");
  IS(go("https://a.example/x/y?q/z", "feed"), "https://a.example/x/feed");
  IS(go("http://a.example", "feed"), "http://a.example/feed");
  IS(go("https://a.example", "//b.example/f"), "https://b.example/f");
  CHECK(address(" example.org/feed ", line));
  IS(line, "https://example.org/feed");
  CHECK(address("feed://x.org", line) && same(line, "https://x.org"));
  CHECK(!address("example", line) && !address("two words.org", line) && !address(std::string(400, 'a').c_str(), line));
  host("https://www.example.org/a", line, 64);
  IS(line, "example.org");

  for (int i = 1; i < argc; ++i) {
    std::FILE* file = std::fopen(argv[i], "rb");
    std::string s;
    char block[4096];
    for (size_t n; file && (n = std::fread(block, 1, sizeof block, file)) > 0;) s.append(block, n);
    if (file) std::fclose(file);
    read(s);
    std::printf("== %s: %d posts of \"%s\"\n", argv[i], feed.count, feed.title);
    for (int k = 0; k < feed.count && k < 3; ++k) {
      plain(s.data() + posts[k].link, posts[k].linkSize, line, kUrl);
      const std::string t = inner(s.substr(posts[k].text, posts[k].size));
      std::printf("  %u %s | %s | %zu: %s\n", posts[k].date, posts[k].title, line, t.size(), t.substr(0, 200).c_str());
    }
    if (feed.count == 0) {
      for (const char* root : {"article", "main", "body"}) {
        const std::string t = textOf(s, root, 40000);
        std::printf("  <%s> %zu: %s\n", root, t.size(), t.substr(0, 300).c_str());
      }
    }
  }
  std::printf("rss: %d checks, %d failed\n", checks, failures);
  return failures != 0;
}
