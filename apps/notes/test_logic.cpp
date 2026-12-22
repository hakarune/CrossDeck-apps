// Host test of Notes' rules. GPL-3.0-or-later.
#include "logic.h"

#include <cstdio>
#include <cstring>
#include <string>

using namespace notes;

static int checks = 0;
static int failures = 0;
#define CHECK(c) (++checks, (c) ? 0 : (++failures, std::printf("FAIL line %d: %s\n", __LINE__, #c)))

struct Doc {
  char s[256];
  int n;
  explicit Doc(const std::string& t) : n(static_cast<int>(t.size())) { std::memcpy(s, t.data(), t.size()); }
  std::string str() const { return std::string(s, static_cast<size_t>(n)); }
};

int main() {
  const std::string list = "- [ ] Milk\n- [x] Eggs\r\n\n  * [X] Tea\nBread\n- [ ]\n- [] no\n- [ ]no";
  Doc d(list);
  Counts c = counts(d.s, d.n);
  CHECK(c.total == 6 && c.done == 2 && c.list);
  CHECK(std::string(d.s + c.first, static_cast<size_t>(c.firstLength)) == "Milk");
  CHECK(toggle(d.s, d.n, 256, 0) && d.str().substr(0, 10) == "- [x] Milk");
  CHECK(d.str().substr(10) == list.substr(10));
  CHECK(toggle(d.s, d.n, 256, 0) && d.str() == list);
  const int bread = static_cast<int>(list.find("Bread"));
  CHECK(toggle(d.s, d.n, 256, bread) && d.str().substr(static_cast<size_t>(bread), 12) == "- [x] Bread\n");
  CHECK(d.n == static_cast<int>(list.size()) + 6 && d.str().substr(static_cast<size_t>(bread) + 11) == list.substr(list.find("Bread") + 5));
  Doc full("Bread");
  CHECK(!toggle(full.s, full.n, 10, 0) && full.str() == "Bread");

  Doc e(list);
  e.n = clearChecked(e.s, e.n);
  CHECK(e.str() == "- [ ] Milk\n\nBread\n- [ ]\n- [] no\n- [ ]no");
  Doc f("one\n\n- [x] two\nthree");
  CHECK(addBoxes(f.s, f.n, 256) && f.str() == "- [ ] one\n\n- [x] two\n- [ ] three");
  f.n = stripBoxes(f.s, f.n);
  CHECK(f.str() == "one\n\ntwo\nthree");
  CHECK(!counts(f.s, f.n).list && counts(f.s, f.n).total == 3);
  CHECK(!addBoxes(f.s, f.n, f.n + 17) && f.str() == "one\n\ntwo\nthree");
  CHECK(append(f.s, f.n, 256, "four", true) && f.str() == "one\n\ntwo\nthree\n- [ ] four\n");
  CHECK(!append(f.s, f.n, f.n + 5, "five", false));
  Doc empty("");
  CHECK(counts(empty.s, 0).total == 0 && clearChecked(empty.s, 0) == 0);

  char name[kNameMax];
  CHECK(fileName("  ../My: list? . ", name) && std::strcmp(name, "My list") == 0);
  CHECK(!fileName(" ./.. ", name));
  CHECK(fileName((std::string(46, 'a') + "\xC3\xA9").c_str(), name) && std::strlen(name) == 46);
  CHECK(order("apple", "Banana") < 0 && order("Milk", "milk") == 0 && order("a", "ab") < 0);
  CHECK(stem("Shopping.MD", 11) == 8 && stem(".md", 3) == 0 && stem("a.txt", 5) == 0 && stem("._a.md", 6) == 0);
  CHECK(sealed("words\n#whole", 12) && !sealed("words\n#whol", 11) && !sealed("", 0));
  std::printf("notes: %d checks, %d failed\n", checks, failures);
  return failures != 0;
}
