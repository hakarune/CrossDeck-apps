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
