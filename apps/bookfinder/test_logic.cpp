// Host test of Book Finder's reading. With a catalogue file after it, prints
// what it makes of it. GPL-3.0-or-later.
#include "logic.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>

using namespace books;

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

static Book found[kPerPage];
static ListReader list;
static DetailReader reader;
static Details one;

static std::string named(const char* title, const char* author) {
  char out[180];
  fileName(title, author, out, sizeof out);
  return out;
}
static std::string folder(const char* listing) {
  char out[40];
  bookFolder(listing, out, sizeof out);
  return out;
}

int main(int argc, char** argv) {
  if (argc > 1) {
    std::ifstream in(argv[1], std::ios::binary);
    const std::string s((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (argc > 2) {  // another site's answer
      const std::string kind = argv[2];
      static PageReader page;
      static StandardLister standard;
      static JsonLister json;
      static Finder finder;
      int n = 0;
      if (kind == "standard" || kind == "faded") {
        page.open(&one, kind == "faded" ? Faded : Standard);
        page.feed(s.data(), static_cast<int>(s.size()));
        std::printf("title %s\nsummary %s\nsubjects %s\nepub %s\ncover %s\n", one.title, one.summary, one.subjects, one.pictures.url, one.cover);
        return 0;
      }
      if (kind == "standardlist") {
        standard.open(found);
        standard.feed(s.data(), static_cast<int>(s.size()));
        n = standard.count;
        std::printf("answer %d, more %d\n", standard.isAnswer, standard.more);
      } else if (kind == "wikisource") {
        json.open(found);
        json.feed(s.data(), static_cast<int>(s.size()));
        n = json.count;
      } else {  // own, and the words
        finder.open(argv[3]);
        finder.feed(s.data(), static_cast<int>(s.size()));
        std::printf("%d in the title, %d elsewhere\n", finder.inTitle, finder.elsewhere);
        for (; n < finder.count() && n < kPerPage; ++n) readRow(s.c_str() + finder.where(n), found[n]);
      }
      for (int i = 0; i < n; ++i) std::printf("%u | %s | %s | %s\n", static_cast<unsigned>(found[i].number), found[i].id, found[i].title, found[i].author);
      return 0;
    }
    list.open(found);
    list.feed(s.data(), static_cast<int>(s.size()));
    std::printf("%d books, more %d\n", list.count, list.more);
    for (int i = 0; i < list.count; ++i) {
      std::printf("%u | %s | %s | %s\n", static_cast<unsigned>(found[i].number), found[i].title, found[i].author,
                  named(found[i].title, found[i].author).c_str());
    }
    reader.open(&one);
    reader.feed(s.data(), static_cast<int>(s.size()));
    std::printf("title %s\nauthor %s (%u)\nsummary %s\nsubjects %s\nlanguage %s\nlevel %s\ncover %s\npictures %s %u\nwords %s %u\n",
                one.title, one.author, static_cast<unsigned>(one.authorNumber), one.summary, one.subjects, one.language,
                one.level, one.cover, one.pictures.url, static_cast<unsigned>(one.pictures.size), one.words.url,
                static_cast<unsigned>(one.words.size));
    return 0;
  }

  const std::string feed =
      "<?xml version=\"1.0\"?><feed><title>Books: x</title><link rel=\"next\" href=\"/ebooks/search.opds/?query=x&amp;start_index=26\"/>"
      "<entry><title>Authors</title><content type=\"text\">10 names</content><link rel=\"subsection\" href=\"/ebooks/authors/search.opds/\"/></entry>"
      "<entry><title>Tom &amp; Jerry;\n a  tale</title><content type=\"text\">A. &#66;ell</content>"
      "<link rel=\"subsection\" href=\"/ebooks/158.opds\"/><link rel=\"http://opds-spec.org/image/thumbnail\" href=\"data:image/png;base64," +
      std::string(3000, 'A') + "\"/></entry><entry><title>Cut";
  for (const int piece : {1, 7, 5000}) {
    list.open(found);
    for (size_t i = 0; i < feed.size(); i += static_cast<size_t>(piece)) {
      list.feed(feed.data() + i, static_cast<int>(std::min(feed.size() - i, static_cast<size_t>(piece))));
    }
    CHECK(list.isFeed && list.more && list.count == 1 && found[0].number == 158);
    IS(found[0].title, "Tom & Jerry; a tale");
    IS(found[0].author, "A. Bell");
  }

  const std::string book =
      "<feed><title>Not this</title><link rel=\"x\" href=\"/ebooks/author/9.opds\"/><entry><title>Emma</title><content><div>"
      "<p>\nSummary:\nA <a href=\"x\">novel</a> &amp;   more.\n</p><p>Author: Austen, Jane, 1775-1817</p><p>Language: English</p>"
      "<p>Subject: Love</p><p>Subject: England -- Fiction</p></div></content>"
      "<link type=\"application/epub+zip\" rel=\"http://opds-spec.org/acquisition\" length=\"11\" href=\"https://g/1.epub.noimages\"/>"
      "<link type=\"image/jpeg\" rel=\"http://opds-spec.org/image\" href=\"https://g/c.jpg\"/>"
      "<link rel=\"related\" href=\"/ebooks/author/68.opds\"/></entry>"
      "<entry><title>Emma 2</title><content><div><p>Summary: again</p></div></content>"
      "<link type=\"application/epub+zip\" rel=\"http://opds-spec.org/acquisition\" length=\"33\" href=\"https://g/1.epub.images\"/>"
      "<link type=\"application/epub+zip\" rel=\"http://opds-spec.org/acquisition\" length=\"22\" href=\"https://g/1.epub3.images\"/>"
      "</entry></feed>";
  reader.open(&one);
  reader.feed(book.data(), static_cast<int>(book.size()));
  IS(one.title, "Emma");
  IS(one.summary, "A novel & more.");
  IS(one.author, "Austen, Jane, 1775-1817");
  IS(one.subjects, "Love; England -- Fiction");
  IS(one.language, "English");
  IS(one.cover, "https://g/c.jpg");
  IS(one.words.url, "https://g/1.epub.noimages");
  IS(one.pictures.url, "https://g/1.epub3.images");
  CHECK(one.words.size == 11 && one.pictures.size == 22 && one.authorNumber == 68);

  const auto direct = [](const char* s) {
    char url[kUrl];
    copy(url, sizeof url, s);
    straight(url);
    return std::string(url);
  };
  IS(direct("https://www.gutenberg.org/ebooks/84.epub3.images"), "https://www.gutenberg.org/cache/epub/84/pg84-images-3.epub");
  IS(direct("https://www.gutenberg.org/ebooks/84.epub.images"), "https://www.gutenberg.org/cache/epub/84/pg84-images.epub");
  IS(direct("https://www.gutenberg.org/ebooks/84.epub.noimages"), "https://www.gutenberg.org/cache/epub/84/pg84.epub");
  IS(direct("https://www.gutenberg.org/ebooks/84.new"), "https://www.gutenberg.org/ebooks/84.new");
  static JsonLister json;
  const auto feedAll = [](auto& to, const std::string& s, const size_t size) {
    for (size_t i = 0; i < s.size(); i += size) to.feed(s.data() + i, static_cast<int>(std::min(s.size() - i, size)));
  };
  const std::string wiki =
      "{\"batchcomplete\":true,\"continue\":{\"gsroffset\":25,\"continue\":\"gsroffset||\"},\"query\":{\"pages\":["
      "{\"pageid\":7,\"ns\":0,\"title\":\"Emma\",\"index\":3,\"description\":\"a \\\"novel\\\" \\u00e9\"},"
      "{\"pageid\":8,\"ns\":0,\"title\":\"Emma/Chapter 1\",\"index\":2},"
      "{\"pageid\":9,\"ns\":0,\"title\":\"Austen\",\"index\":4,\"pageprops\":{\"disambiguation\":\"\"}},"
      "{\"pageid\":10,\"ns\":0,\"title\":\"Persuasion \\ud83d\\ude00\",\"index\":1}]}}";
  const std::string standardList =
      "<form action=\"/ebooks\" method=\"get\"></form><ol class=\"ebooks-list\"><li about=\"/ebooks/x/y\" class=\"ribbon wanted\"><div class=\"placeholder-cover\"></div><span property=\"schema:name\">Not yet</span></li><li typeof=\"schema:Book\" about=\"/ebooks/jane-austen/emma\">"
      "<a href=\"/ebooks/jane-austen/emma\"></a><p><a><span property=\"schema:name\">Emma &amp; co</span></a></p>"
      "<p class=\"author\"><a><span property=\"schema:name\">Jane Austen</span></a></p><p><span property=\"schema:name\">Other</span></p></li></ol>"
      "<nav><ol><li><a href=\"/ebooks?page=2\" rel=\"next\">Next</a></li></ol></nav>";
  const std::string standardBook =
      "<h1 property=\"schema:name\">Emma</h1><section id=\"description\"><aside><p>Donate</p></aside><div property=\"schema:description\">"
      "<p><i>Emma</i> is one.</p><p>Two.</p></div></section><meta property=\"schema:thumbnailUrl\" content=\"https://s/c.jpg\"/>"
      "<a href=\"/ebooks/a/b/downloads/a_b.epub\" class=\"epub\">x</a><a href=\"/ebooks/a/b/downloads/a_b_advanced.epub\" class=\"epub\">y</a>";
  const std::string fadedBook =
      "<h1 class='title'>Perelandra</h1><table><tr><td>Author:</td><td><table><tr><td><a href=\"/c\">Lewis</a></td></tr></table></td></tr>"
      "<tr><td valign='top'>Tags:</td><td><a href='/t'>fiction</a>, <a>space</a></td></tr><tr><td>Description:</td><td class='w'><p>Lewis&#039;s novel. "
      "<span class='suggest'>[Suggest]</span></td><td>More</td></tr></table><a href='link.php?file=2014.html'>h</a><a href='link.php?file=2014.epub'>e</a>";
  const std::string ownList =
      "F20140326\tOut of the Silent Planet\tC. S. Lewis\t1938\nF2015A\tGemma\tÉmile Zola\t\tEmile\nF20150001\tThe Planet Emma\tX\t1900\n"
      "GERB/Mars & co.epub\tA Princess of Mars\tEdgar Rice Burroughs\t1912\nGa.epub\tAlice’s Emma\t\t1950\tAlices\n";
  static StandardLister standard;
  static PageReader web;
  static Finder finder;
  for (const size_t size : {1u, 5u, 9000u}) {
    json.open(found);
    feedAll(json, wiki, size);
    CHECK(json.isAnswer && json.more && json.count == 2);
    IS(found[0].title, "Persuasion \xF0\x9F\x98\x80");
    IS(found[1].title, "Emma");
    IS(found[1].author, "a \"novel\" \xC3\xA9");
    CHECK(found[1].number == 200000007u);
    json.open(found);
    feedAll(json, "{\"batchcomplete\":true}", size);
    CHECK(json.isAnswer && json.count == 0 && !json.more);
    json.open(found);
    feedAll(json, "<html>busy</html>", size);
    CHECK(!json.isAnswer);
    standard.open(found);
    feedAll(standard, standardList, size);
    CHECK(standard.isAnswer && standard.more && standard.count == 1);
    IS(found[0].id, "/ebooks/jane-austen/emma");
    IS(found[0].title, "Emma & co");
    IS(found[0].author, "Jane Austen");
    web.open(&one, Standard);
    feedAll(web, standardBook, size);
    IS(one.title, "Emma");
    IS(one.summary, "Emma is one. Two.");
    IS(one.cover, "https://s/c.jpg");
    IS(one.pictures.url, "https://standardebooks.org/ebooks/a/b/downloads/a_b.epub?source=download");
    web.open(&one, Faded);
    feedAll(web, fadedBook, size);
    IS(one.title, "Perelandra");
    IS(one.summary, "Lewis's novel.");
    IS(one.subjects, "fiction, space");
    IS(one.pictures.url, "https://www.fadedpage.com/link.php?file=2014.epub");
    const auto look = [&](const char* query) {
      finder.open(query);
      for (size_t i = 0; i < ownList.size();) {  // each piece from the start of a line
        const int took = finder.feed(ownList.data() + i, static_cast<int>(std::min(ownList.size() - i, size + 90)));
        CHECK(took > 0);
        if (took <= 0) break;
        i += static_cast<size_t>(took);
      }
      std::string all;
      for (int i = 0; i < finder.count(); ++i) {
        Book b;
        CHECK(readRow(ownList.c_str() + finder.where(i), b));
        all += std::string(b.title) + " by " + b.author + ";";
      }
      return all;
    };
    IS(look("planet"), "Out of the Silent Planet by C. S. Lewis, 1938;The Planet Emma by X, 1900;");
    IS(look("lewis PLAN"), "Out of the Silent Planet by C. S. Lewis, 1938;");
    IS(look("emma"), "The Planet Emma by X, 1900;Alice\xE2\x80\x99s Emma by 1950;");
    IS(look("emile"), "Gemma by \xC3\x89mile Zola;");
    IS(look("alices"), "Alice\xE2\x80\x99s Emma by 1950;");
    IS(look("mars burroughs"), "A Princess of Mars by Edgar Rice Burroughs, 1912;");
    IS(look(" - "), "");
  }
  Book row;
  CHECK(readRow(ownList.c_str(), row) && row.number == 20140326u);
  CHECK(!readRow("", row));
  char url[kUrl];
  glashan("ERB/Mars & co.epub", url);
  IS(url, "https://freeread.de/@RGLibrary/ERB/Mars%20%26%20co.epub");
  const auto bare = [](const char* s) {
    char name[kAuthor];
    copy(name, sizeof name, s);
    withoutYear(name);
    return std::string(name);
  };
  IS(bare("Edgar Rice Burroughs, 1912"), "Edgar Rice Burroughs");
  IS(bare("1950"), "");
  IS(bare("Louis 14"), "Louis 14");

  {  // the latest books first, wherever the pieces of the file are cut
    std::string s;
    for (int i = 0; i < 1000; ++i) s += "F" + std::to_string(20100000 + (i * 387) % 1000) + "\tBook\tSomeone\t1900\n";
    for (const int step : {4096, 97}) {
      static Finder f;
      f.openNewest();
      for (;;) {
        const int left = static_cast<int>(s.size()) - static_cast<int>(f.at);
        if (left <= 0 || f.feedNewest(s.data() + f.at, std::min(step, left)) == 0) break;
      }
      CHECK(f.count() == Finder::kMost);
      for (int i = 0; i < f.count(); ++i) {
        Book b;
        CHECK(readRow(s.c_str() + f.where(i), b) && b.number == static_cast<uint32_t>(20100999 - i));
      }
    }
  }

  IS(named("Emma", "Jane Austen"), "Emma - Jane Austen.epub");
  IS(named("What? \"Why\": a tale", "A/B"), "What Why - a tale - A - B.epub");
  IS(named("...", ""), "Book.epub");
  IS(named("Notes:", "???"), "Notes.epub");
  IS(named("The works of Samuel Johnson, LL.D. in nine volumes, volume 09 : Journey to the Hebrides. Tales", "Samuel Johnson"),
     "The works of Samuel Johnson, LL.D. in nine volumes, volume 09 - Journey to the Hebrides - Samuel Johnson.epub");
  for (int size = 80; size < 100; ++size) {
    const std::string s = named((std::string(static_cast<size_t>(size), 'x') + " end").c_str(), "Y");
    CHECK(s.size() < 110 && s.find(" - Y.epub") != std::string::npos);
  }
  IS(folder("a.epub\nBOOKS/\nsleep/\n"), "/BOOKS/");
  IS(folder("Library/\neBooks/\n"), "/eBooks/");
  IS(folder("books\nmybooks/\n"), "/");
  IS(folder(""), "/");
  int page = kLastPage;
  int tries = 0;
  while (page >= 0) {
    page = nearer(page);
    ++tries;
  }
  CHECK(tries <= 6);
  char cut[6];
  copy(cut, sizeof cut, "abcd\xC3\xA9");
  IS(cut, "abcd");

  std::printf("bookfinder: %d checks, %d failures\n", checks, failures);
  return failures != 0;
}
