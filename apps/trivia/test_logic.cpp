// Host test of Trivia's reading of a batch. GPL-3.0-or-later.
#include "logic.h"

#include <cstdio>
#include <cstring>
#include <string>

using namespace trivia;

static int checks = 0;
static int failures = 0;
#define CHECK(c) (++checks, (c) ? 0 : (++failures, std::printf("FAIL line %d: %s\n", __LINE__, #c)))

int main() {
  const char* batch =
      "{\"response_code\":0,\"results\":[{\"type\":\"multiple\",\"difficulty\":\"easy\",\"category\":\"Science%3A%20"
      "Nature\",\"question\":\"What%27s%20H%E2%82%82O%3F\",\"correct_answer\":\"Water\",\"incorrect_answers\":"
      "[\"Salt\",\"Air%20%26%20ash\",\"Tin\"]},{\"type\":\"multiple\",\"difficulty\":\"hard\",\"category\":\"Art\","
      "\"question\":\"Second%3F\",\"correct_answer\":\"Yes\",\"incorrect_answers\":[\"No\",\"Maybe\"]}]}";
  CHECK(count(batch) == 2);
  Finder found;
  for (const char* p = batch; *p != '\0'; ++p) found.feed(p, 1);
  CHECK(found.count == 2 && batch[found.start[0]] == '{' && batch[found.start[1]] == '{');
  CHECK(found.start[1] > found.start[0] && batch[found.start[2] - 1] == '}');
  bool places[4] = {};
  for (uint32_t seed = 0; seed < 200; ++seed) {
    Question q;
    CHECK(read(batch, 0, seed * 7919u, q));
    CHECK(std::strcmp(q.text, "What's H\xE2\x82\x82O?") == 0);
    CHECK(std::strcmp(q.category, "Science: Nature") == 0);
    CHECK(q.level == Level::Easy);
    CHECK(std::strcmp(q.answer[q.right], "Water") == 0);
    places[q.right] = true;
    std::string all;
    for (const auto& a : q.answer) all += std::string("|") + a + "|";
    for (const char* a : {"|Water|", "|Salt|", "|Air & ash|", "|Tin|"}) CHECK(all.find(a) != std::string::npos);
  }
  for (const bool p : places) CHECK(p);
  Question q;
  CHECK(!read(batch, 1, 1, q));  // only two wrong answers
  CHECK(!read(batch, 2, 1, q));
  CHECK(!read("{\"results\":[", 0, 1, q));
  CHECK(!read("", 0, 1, q));
  const std::string longText = "{\"results\":[{\"question\":\"" + std::string(500, 'a') +
                               "\",\"correct_answer\":\"a\",\"incorrect_answers\":[\"b\",\"c\",\"d\"]}]}";
  CHECK(!read(longText.c_str(), 0, 1, q));

  // Numbers and names as Open-Meteo and others write them.
  const char* j = " { \"a\" : -1.25 , \"b\":[1,2.5,null], \"c\":{}, \"d\":[], \"e\":\"x\\u00e9\\\"y\\ud83d\\ude00\" }";
  CHECK(json::number(json::get(j, "a"), 1) == -13);
  CHECK(json::number(json::get(j, "a"), 4) == -12500);
  CHECK(json::number(json::at(json::get(j, "b"), 1), 0) == 3);
  CHECK(json::isNull(json::at(json::get(j, "b"), 2)));
  CHECK(json::at(json::get(j, "b"), 3) == nullptr);
  CHECK(json::first(json::get(j, "d")) == nullptr);
  CHECK(json::get(json::get(j, "c"), "z") == nullptr);
  char out[32];
  json::text(json::get(j, "e"), out, sizeof out);
  CHECK(std::strcmp(out, "x\xC3\xA9\"y\xF0\x9F\x98\x80") == 0);
  json::text(json::get(j, "e"), out, 5);
  CHECK(std::strcmp(out, "x\xC3\xA9\"") == 0);

  State s = {};
  s.batches = 2;
  s.size[0] = 50;
  s.size[1] = 10;
  mark(s.seen[0], 49);
  mark(s.hidden[0], 0);
  mark(s.hidden[0], 49);
  CHECK(total(s) == 60);
  CHECK(unseen(s) == 58);
  // A batch cut off anywhere is read without running past its end.
  const std::string whole = batch;
  for (size_t n = 0; n < whole.size(); ++n) {
    const std::string part = whole.substr(0, n);
    count(part.c_str());
    read(part.c_str(), 0, 3, q);
    ++checks;
  }
  std::printf("trivia: %d checks, %d failed\n", checks, failures);
  return failures != 0;
}
