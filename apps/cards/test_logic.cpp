// Host test of Cards' barcodes and files. GPL-3.0-or-later.
#include "logic.h"
#include "letters.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "test_zip.h"

using namespace cards;

static int checks_ = 0;
static int failures = 0;
#define CHECK(c) (++checks_, (c) ? 0 : (++failures, std::printf("FAIL line %d: %s\n", __LINE__, #c)))
static void is(const std::string& got, const std::string& want, const int line) {
  ++checks_;
  if (got != want) {
    ++failures;
    std::printf("FAIL line %d: got \"%s\", wanted \"%s\"\n", line, got.c_str(), want.c_str());
  }
}
#define IS(a, b) is(a, b, __LINE__)

// A code's size and the sum of its picture. The sums below were taken when
// ZXing read every one of these codes back.
static std::string sum(const codes::Type t, const std::string& s) {
  static codes::Picture p;
  if (!codes::make(t, s.c_str(), p)) return "no";
  uint32_t h = 2166136261u;
  for (int y = 0; y < p.h; ++y) {
    for (int x = 0; x < p.w; ++x) h = (h ^ (p.at(x, y) ? 1u : 0u)) * 16777619u;
  }
  char out[40];
  std::snprintf(out, sizeof out, "%dx%d %08x", p.w, p.h, static_cast<unsigned>(h));
  return out;
}

static std::string date(const char* s) {
  char out[24];
  day(s, out, sizeof out);
  return out;
}

int main(int argc, char**) {
  using namespace codes;
  const struct {
    Type type;
    std::string text;
    const char* want;
  } kCodes[] = {
#include "test_codes.inc"
  };
  for (const auto& c : kCodes) {
    if (argc > 1) {
      std::printf("%d\t%s\t%s\n", c.type, c.text.c_str(), sum(c.type, c.text).c_str());
    } else {
      IS(sum(c.type, c.text), c.want);
    }
  }
  if (argc > 1) return 0;
  IS(sum(Ean13, "4006381333932"), "no");  // a wrong check digit
  IS(sum(Ean13, "400638133393"), sum(Ean13, "4006381333931"));
  IS(sum(Code39, "abc"), "no");
  IS(sum(Itf, "12a"), "no");
  IS(sum(Qr, ""), "no");
  IS(sum(Qr, std::string(2000, 'x')), "no");
  IS(sum(None, "1"), "no");
  CHECK(guess("4006381333931") == Ean13 && guess("4006381333932") == Code128 && guess("036000291452") == UpcA);
  CHECK(guess("https://example.org/member/1234567") == Qr && guess("A-12") == Code128);

  char text[] =
      "2\r\n\r\n_id\r\nFood\r\nstore\r\n\r\n_id,store,note,validfrom,expiry,balance,balancetype,cardid,barcodeid,barcodetype,headercolor,"
      "starstatus,lastused,archive\r\n"
      "1,\"Shop, the\",\"two\nlines \"\"q\"\"\",,1453633200000,0,,qw,,,-45147,1,1730493938,0\r\n"
      "2,Zoo,,,,12.5,EUR,98765432,123,CODE_128,-1,0,1,1\r\n\r\ncardId,groupId\r\n1,Food\r\n";
  Item it[10];
  CHECK(parse(text, it, 10, false) == 2);
  IS(it[0].f[Store], "Shop, the");
  IS(it[0].f[Note], "two\nlines \"q\"");
  IS(it[0].f[Number], "qw");
  IS(it[0].f[Id], "1");
  IS(it[0].f[Group], "Food");
  IS(it[1].f[Group], "");
  IS(date(it[0].f[Expiry]), "2016-01-24");
  CHECK(kind(it[0].f[Kind]) == None && kind(it[1].f[Kind]) == Code128 && it[1].f[Archive][0] == '1');
  IS(coded(it[0]), "qw");
  IS(coded(it[1]), "123");
  char out[1000];
  int n = writeHead(out, sizeof out);
  n = writeItem(out, n, sizeof out, it[0]);
  n = writeItem(out, n, sizeof out, it[1]);
  CHECK(n > 0 && static_cast<size_t>(n) == std::strlen(out));
  Item back[10];
  CHECK(parse(out, back, 10, false) == 2);
  for (int f = 0; f < kSaved; ++f) {
    IS(back[0].f[f], it[0].f[f]);
    IS(back[1].f[f], it[1].f[f]);
  }
  CHECK(writeItem(out, 0, 20, it[0]) == -1);
  char badges[] = "\xEF\xBB\xBFName,Role,Company,ID,Photo\nAda Lovelace,Analyst,Engines Ltd,42,ada.jpg\n\nBob,,,,";
  CHECK(parse(badges, it, 10, true) == 2 && it[0].badge);
  IS(it[0].f[Note], "Analyst");
  IS(it[0].f[Number], "42");
  IS(it[0].f[Photo], "ada.jpg");
  char filed[] = "name,number,category,group\nPool,77,Memberships,\nPermit,12,ids,Work\n";
  CHECK(parse(filed, it, 10, false) == 2 && !it[0].badge && kind(it[0].f[Kind]) == None);
  IS(section(it[1]), "IDs");
  IS(it[1].f[Group], "Work");
  char nothing[] = "just some words\n";
  CHECK(parse(nothing, it, 10, false) == 0);
  char open[] = "store,cardid\n\"never closed,1\n";
  CHECK(parse(open, it, 10, false) == 1);
  IS(date("2027-01-31"), "2027-01-31");
  IS(date("1709164800000"), "2024-02-29");
  IS(date(""), "");

  for (Item& i : it) {
    for (const char*& f : i.f) f = "";
    i.badge = false;
  }
  it[0].f[Store] = "b";
  it[1].f[Store] = "A";
  it[2].f[Store] = "z";
  it[2].badge = true;
  sort(it, 3);
  IS(std::string(it[0].f[Store]) + it[1].f[Store] + it[2].f[Store], "Abz");
  IS(section(it[2]), "IDs");
  IS(section(it[0]), "Loyalty");
  it[0].f[Section] = "Library membership";
  IS(sectionTitle(section(it[0])), "Memberships");
  it[0].f[Section] = "Gym";
  IS(sectionTitle(section(it[0])), "Gym");
  CHECK(known("ids") == Ids && known("Driving licence") == Ids && known("Passport") == Ids && known("Rewards") == Loyalty);
  CHECK(known("Bus passes") == Tickets && known("Video") == -1 && known("") == -1);
  const auto sorted = [](const char* store, const char* group) {
    Item card;
    for (const char*& f : card.f) f = "";
    card.badge = false;
    card.f[Store] = store;
    card.f[Group] = group;
    sortIn(card);
    return std::string(section(card)) + "/" + card.f[Group];
  };
  IS(sorted("Driver's License", ""), "IDs/Driving");
  IS(sorted("Gun license", ""), "IDs/Personal");
  IS(sorted("Voter Card", ""), "IDs/Personal");
  IS(sorted("Car Insurance", ""), "IDs/Driving");
  IS(sorted("Health insurance card", ""), "IDs/Personal");
  IS(sorted("Fred Meyer", ""), "Loyalty/");
  IS(sorted("AMC", "Memberships"), "Memberships/");
  IS(sorted("Regal", "Movies"), "Loyalty/Movies");
  IS(sorted("Driver's License", "My IDs"), "IDs/Driving");
  IS(sorted("Range card", "ids"), "IDs/");
  IS(sorted("Office door", "Work"), "IDs/Work");
  IS(sorted("Pool membership", ""), "Memberships/");
  CHECK(initial("fred") == 'F' && initial(" 7 Days") == '0' && initial("\xC3\x89t\xC3\xA9") == '#' && initial("") == '#');
  CHECK(isPicture("a.PNG") && isPicture("b.jpeg") && !isPicture("c.csv"));

  // Letters that are all 10 wide, and a band of a picture.
  static letters::Glyph glyphs[191 * 3 + 95];
  for (letters::Glyph& g : glyphs) g = letters::Glyph{0, 10, 10, 0, 10};
  const letters::Index index{glyphs};
  const char* words = "1234 5678-90 1234567890123";
  CHECK(index.line(words, 100, letters::Body) == words + 10);
  CHECK(index.line(words + 13, 100, letters::Body) == words + 23);
  CHECK(index.lines(words, 100, letters::Body) == 4 && index.lines("", 100, letters::Body) == 0);
  CHECK(index.line(words, 5, letters::Body) == words + 1);
  const char* odd = "\xC3\xA9\xE2\x80\x99\xF0\x9F\x98\x80\xE2";
  CHECK(letters::next(odd, letters::Body) == 0xE9 - 160 + 95 && letters::next(odd, letters::Body) == '\'' - 32);
  CHECK(letters::next(odd, letters::Body) == '?' - 32 && letters::next(odd, letters::Body) == '?' - 32 && *odd == '\0');
  static uint8_t whole[40 * 4];
  static uint8_t parts[40 * 4];
  const uint8_t mark[] = {0xC0, 0x80, 0x80, 0x40};  // 10 wide, 2 high
  const auto paint = [&](letters::Band b) {
    b.clear();
    b.picture(-3, 5, mark, 2, 10, 2, 3, 4);
    b.picture(20, 9, mark, 2, 10, 2, 2, 3, true);
    b.fill(25, 30, 30, 30);
    b.fill(27, 31, 2, 2, false);
  };
  paint(letters::Band{whole, 31, 4, 0, 40});
  for (int y = 0; y < 40; y += 7) paint(letters::Band{parts + y * 4, 31, 4, y, y + 7 > 40 ? 40 - y : 7});
  CHECK(std::memcmp(whole, parts, sizeof whole) == 0);
  const auto ink = [&](const int x, const int y) { return (whole[y * 4 + x / 8] >> (7 - x % 8) & 1) != 0; };
  CHECK(ink(2, 5) && !ink(3, 5) && ink(24, 9) && ink(23, 27 - 1) && ink(25, 30) && !ink(27, 32) && !ink(31, 35) && ink(30, 39));

  // A zip with a stored, a fixed and a dynamic file.
  const auto at = [](const uint32_t from, uint8_t* to, const uint32_t size) {
    int k = 0;
    for (; k < static_cast<int>(size) && from + static_cast<uint32_t>(k) < sizeof kZip; ++k) to[k] = kZip[from + static_cast<uint32_t>(k)];
    return k;
  };
  static uint8_t window[kWindow];
  int files = 0;
  CHECK(entries(sizeof kZip, at, [&](const Entry& e) {
    ++files;
    uint8_t head[30];
    at(e.header, head, 30);
    uint32_t pos = e.header + 30 + le(head + 26, 2) + le(head + 28, 2);
    std::string got;
    if (e.method == 0) {
      got.assign(reinterpret_cast<const char*>(kZip) + pos, e.size);
    } else {
      const auto in = [&]() { return pos < sizeof kZip ? kZip[pos++] : -1; };
      const auto keep = [&](const uint8_t* s, const int size) {
        got.append(reinterpret_cast<const char*>(s), static_cast<size_t>(size));
        return true;
      };
      Inflate<decltype(in), decltype(keep)> i{in, keep, window};
      static decltype(i)::Codes room[2];
      CHECK(i.run(room));
    }
    std::string want;
    if (same(e.name, "stored.txt")) want = "as it is";
    if (same(e.name, "short.txt")) want = "abcabcabcabcabc";
    if (same(e.name, "long.txt")) {
      std::string part;
      for (int k = 0; k < 500; ++k) part += std::to_string(k * 7919 % 10007) + "\n";
      want = part + std::string(29000, 'x') + part + std::string(5000, 'y') + part;
    }
    CHECK(got == want && got.size() == e.size);
    return true;
  }));
  CHECK(files == 3);
  CHECK(!entries(100, at, [](const Entry&) { return true; }));

  int w = 0;
  int h = 0;
  const uint8_t png[26] = {0x89, 'P', 'N', 'G', 13, 10, 26, 10, 0, 0, 0, 13, 'I', 'H', 'D', 'R', 0, 0, 4, 0, 0, 0, 2, 0x58, 8, 2};
  CHECK(pictureSize([&](uint32_t, uint8_t* to, uint32_t size) { std::memcpy(to, png, size); return static_cast<int>(size); }, w, h));
  CHECK(w == 1024 && h == 600);
  // Asking for this height makes the picture as large as the box allows.
  for (const int pw : {100, 480, 1024, 2000}) {
    for (const int ph : {90, 800, 1500}) {
      const int ask = heightToAsk(pw, ph, 480, 700);
      const double scale = std::max(ask * 0.6 / pw, static_cast<double>(ask) / ph);
      CHECK(pw * scale <= 480.5 && ph * scale <= 700.5 && (pw * scale > 460 || ph * scale > 680));
    }
  }

  // Badges: logo, company, photo, words and code, one under the other.
  Parts b;
  b.logo = 264, b.photo = 320;  // 800 x 490 across the badge
  b.company = b.name = b.role = b.number = b.code = b.square = true;
  Shape s = shape(b, 758);
  CHECK(s.logo >= 250 && s.photo >= 150 && s.code == 170 && s.letters == 0 && !s.headline);
  // The room of a missing company is the logo's, that of a missing number the code's.
  b.logo = 320;
  const int logo = shape(b, 758).logo;
  b.company = false;
  CHECK(shape(b, 758).logo >= logo + 40);
  b.company = true, b.number = false;
  CHECK(shape(b, 758).code >= 200);
  b.number = true, b.logo = 264;
  // Without the photo the logo is as wide as the badge, and the letters grow.
  b.photo = 0;
  s = shape(b, 758);
  CHECK(s.logo == 264 && s.letters > 0 && s.code >= 170);
  // Without the logo the company takes its place, and the photo grows.
  b.logo = 0, b.photo = 320;
  s = shape(b, 758);
  CHECK(s.headline && s.company == 96 && s.photo > 230 && s.code == 200);
  // Nothing is taller than the badge, whatever it has.
  for (int bits = 0; bits < 256; ++bits) {
    for (const int room : {678, 704, 728, 760, 768}) {
      const auto on = [bits](const int k) { return (bits >> k & 1) != 0; };
      b.logo = on(0) ? 300 : 0;
      b.photo = on(1) ? 320 : 0;
      b.company = on(2), b.name = on(3), b.role = on(4), b.number = on(5), b.code = on(6), b.square = on(7);
      s = shape(b, room);
      CHECK(s.logo + s.photo + s.company + s.name + s.role + s.number + s.code + 6 * kBadgeGap <= room);
      CHECK((s.logo > 0) == (b.logo > 0) && (s.photo >= 130) == (b.photo > 0) && (s.code > 0) == b.code);
    }
  }
  CHECK(look("") == Plain && look("Dots") == Dots && look("backgrounds/sea.png") == kLooks && look("nonsense") == Plain);

  std::printf("cards: %d checks, %d failures\n", checks_, failures);
  return failures != 0;
}
