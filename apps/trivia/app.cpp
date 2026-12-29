// Trivia for CrossDeck: questions from Open Trivia DB (opentdb.com, CC BY-SA
// 4.0), kept on the card. After CrossRetro's Trivia. GPL-3.0-or-later.
#include "kit.h"
#include "logic.h"

namespace tv = trivia;

namespace {

enum : int { kSolo = 1, kHost, kLevel, kGet, kAbout, kReveal, kNextQ, kHide, kEnd, kAnswer = 100 };

constexpr uint32_t kMagic = 0x31565254u;
constexpr int kMaxOne = 4 * 1024;  // one question, escaped
constexpr int kAsk = 8;  // requests in one GET: 400 questions

tv::State state;
tv::Finder found;  // where the questions of the batch in hand are
char one[kMaxOne + 20];  // one of them, dressed as a batch
int loaded = -1;
tv::Question question;
int at = -1;      // the question's place in its batch
int chosen = -1;  // the answer picked, or -1
bool solo = true;
bool shown = false;
int roundAsked = 0;
int roundRight = 0;

void save() { store::save("trivia.sav", &state, sizeof state); }

const char* batchName(const int b) {
  static ui::Str<24> s;
  return s.clear().add("questions").add(b).add(".json").c_str();
}

bool loadBatch(const int b) {
  if (loaded == b) return true;
  loaded = -1;
  char path[200];
  if (!store::path(path, sizeof path, batchName(b))) return false;
  found = tv::Finder{};
  for (;;) {
    const int n = dsn_fs_read_at(path, ui::len(path), found.at, one, 2048);
    if (n < 0) return false;
    if (n == 0) break;
    found.feed(one, n);
  }
  if (found.count == 0) return false;
  loaded = b;
  return true;
}

// Reads question i of the loaded batch into `one`.
bool loadOne(const int i) {
  static const char kHead[] = "{\"results\":[";
  char path[200];
  if (i >= found.count || !store::path(path, sizeof path, batchName(loaded))) return false;
  const int size = static_cast<int>(found.start[i + 1] - found.start[i]);
  const int head = deck_copy(one, sizeof one, kHead);
  if (size <= 0 || size > kMaxOne ||
      dsn_fs_read_at(path, ui::len(path), found.start[i], one + head, static_cast<uint32_t>(size)) != size) {
    return false;
  }
  // The comma before the next question, if it came along, does no harm.
  deck_copy(one + head + size, 3, "]}");
  return true;
}

// Picks a question not asked before, of the level wanted. False when none is
// left.
bool deal() {
  const int start = static_cast<int>(dsn_random() % static_cast<uint32_t>(state.batches > 0 ? state.batches : 1));
  for (int k = 0; k < state.batches; ++k) {
    const int b = (start + k) % state.batches;
    if (tv::unseen(state, b) == 0 || !loadBatch(b)) continue;
    const int first = static_cast<int>(dsn_random() % state.size[b]);
    for (int j = 0; j < state.size[b]; ++j) {
      const int i = (first + j) % state.size[b];
      if (tv::bit(state.seen[b], i) || tv::bit(state.hidden[b], i)) continue;
      if (!loadOne(i)) continue;
      const char* q = json::at(json::get(one, "results"), 0);
      if (state.level != 0 && static_cast<uint8_t>(tv::levelOf(q)) != state.level) continue;
      tv::mark(state.seen[b], i);
      if (!tv::read(one, 0, dsn_random(), question)) continue;
      at = i;
      chosen = -1;
      shown = false;
      save();
      return true;
    }
  }
  return false;
}

const char* levelName() {
  static const char* const kNames[4] = {"ANY LEVEL", "EASY", "MEDIUM", "HARD"};
  return kNames[state.level & 3];
}

void drawMenu() {
  ui::Str<32> right;
  right.add(tv::unseen(state)).add(" LEFT");
  kit::begin("TRIVIA", state.batches > 0 ? right.c_str() : nullptr);
  const int h = 84;
  int y = kit::kBarH + 24;
  const auto add = [&](const char* label, const int id, const bool filled) {
    kit::button(ui::Rect{kit::kMargin, y, kit::inner(), h}, label, id, filled);
    y += h + 16;
  };
  if (state.batches > 0) {
    add("SOLO: FOUR ANSWERS", kSolo, true);
    add("QUIZMASTER: READ IT OUT", kHost, true);
    ui::Str<32> level;
    level.add("LEVEL: ").add(levelName());
    add(level.c_str(), kLevel, false);
  } else {
    ui::text(ui::Rect{kit::kMargin, y, kit::inner(), 180},
             "There are no questions on the card yet. Get some from Open Trivia DB over Wi-Fi.", DSN_FONT_BODY,
             DSN_ALIGN_CENTER, 4);
    y += 196;
  }
  add(state.batches > 0 ? "GET MORE QUESTIONS" : "GET QUESTIONS", kGet, state.batches == 0);
  add("ABOUT", kAbout, false);
  if (state.asked > 0) {
    ui::Str<64> s;
    s.add("SOLO SO FAR: ").add(static_cast<int>(state.right)).add(" RIGHT OF ").add(static_cast<int>(state.asked));
    ui::text(ui::Rect{kit::kMargin, kit::bottom() - 44, kit::inner(), 30}, s.c_str(), DSN_FONT_SMALL);
  }
}

void drawQuestion() {
  ui::Str<32> right;
  if (solo) right.add(roundRight).add(" / ").add(roundAsked);
  kit::begin(solo ? "SOLO" : "QUIZMASTER", right.c_str());
  const int w = kit::inner();
  ui::text(ui::Rect{kit::kMargin, kit::kBarH + 8, w, 28}, question.category, DSN_FONT_SMALL, DSN_ALIGN_LEFT);
  int foot = kit::bottom() - kit::kButtonH - 10;
  const bool done = solo ? chosen >= 0 : shown;
  if (done) {
    const kit::Choice c[] = {{"NEXT", kNextQ, true}, {"HIDE", kHide, false}, {"END", kEnd, false}};
    foot = kit::footer(c, 3);
  } else if (!solo) {
    const kit::Choice c[] = {{"SHOW THE ANSWER", kReveal, true}};
    foot = kit::footer(c, 1);
  } else {
    foot = kit::bottom() - 4;
  }
  const int top = kit::kBarH + 40;
  if (solo) {
    const int h = 74;
    const int listTop = foot - 8 - 4 * (h + 8);
    ui::text(ui::Rect{kit::kMargin, top, w, listTop - top - 10}, question.text, DSN_FONT_BODY, DSN_ALIGN_LEFT, 12);
    for (int i = 0; i < 4; ++i) {
      const ui::Rect r{kit::kMargin, listTop + i * (h + 8), w, h};
      const bool right = done && i == question.right;
      if (right) {
        ui::fill(r, DSN_COLOR_BLACK);
      } else {
        ui::frame(r, DSN_COLOR_BLACK, 2);
      }
      const int mark = done && i == chosen && !right ? 110 : 0;
      ui::text(ui::Rect{r.x + 14, r.y + 5, r.w - 28 - mark, r.h - 10}, question.answer[i], DSN_FONT_BODY,
               DSN_ALIGN_LEFT, 2, right ? DSN_TEXT_INVERTED : 0);
      if (mark != 0) {
        ui::text(ui::Rect{r.x + r.w - mark - 10, r.y + 5, mark, r.h - 10}, "YOUR PICK", DSN_FONT_SMALL,
                 DSN_ALIGN_RIGHT);
      }
      if (!done) kit::pick(r, kAnswer + i);
    }
  } else {
    const int half = (foot - top) * 3 / 5;
    ui::text(ui::Rect{kit::kMargin, top, w, half - 10}, question.text, DSN_FONT_BODY, DSN_ALIGN_CENTER, 12);
    if (shown) {
      ui::fill(ui::Rect{kit::kMargin, top + half, w, 2}, DSN_COLOR_BLACK);
      ui::text(ui::Rect{kit::kMargin, top + half + 10, w, foot - top - half - 20}, question.answer[question.right],
               DSN_FONT_TITLE, DSN_ALIGN_CENTER, 3);
    }
  }
}

void play(const bool alone) {
  solo = alone;
  roundAsked = roundRight = 0;
  for (;;) {
    if (!deal()) {
      kit::tell("TRIVIA", state.level != 0 ? "No new questions are left at this level. Get more, or choose another level."
                                           : "You have seen every question. Get more from the menu.");
      return;
    }
    kit::focus = 0;
    for (bool next = false; !next;) {
      const int a = kit::ask(drawQuestion);
      if (a == kit::kBack || a == kEnd) return;
      if (a >= kAnswer) {
        chosen = a - kAnswer;
        ++roundAsked;
        ++state.asked;
        if (chosen == question.right) ++roundRight, ++state.right;
        save();
        kit::focus = 0;
      } else if (a == kReveal) {
        shown = true;
        kit::focus = 0;
      } else if (a == kHide) {
        tv::mark(state.hidden[loaded], at);
        save();
        next = true;
      } else if (a == kNextQ) {
        next = true;
      }
    }
  }
}

// Five seconds between requests, as the service asks. False on Back.
bool pause() {
  for (int k = 0; k < 11; ++k) {
    if (DSN_EV_TYPE(dsn_wait_event_timeout(500)) == DSN_EV_BACK) return false;
  }
  return true;
}

void get() {
  if (state.batches >= tv::kBatches) {
    if (kit::tell("TRIVIA", "The card holds 2,000 questions, the most Trivia keeps. Remove them all and start again?",
                  "REMOVE", "KEEP") != 0) {
      return;
    }
    for (int b = 0; b < state.batches; ++b) store::remove(batchName(b));
    state.batches = 0;
    for (auto& s : state.seen) deck_memset(s, 0, sizeof s);
    for (auto& s : state.hidden) deck_memset(s, 0, sizeof s);
    loaded = -1;
    save();
  }
  if (!kit::online("TRIVIA")) return;
  // A token keeps the batches from repeating a question.
  char token[100] = "";
  if (kit::get("https://opentdb.com/api_token.php?command=request", one, sizeof one) > 0) {
    json::text(json::get(one, "token"), token, sizeof token);
  }
  loaded = -1;
  int got = 0;
  int failed = 0;
  for (int k = 0; k < kAsk && state.batches < tv::kBatches; ++k) {
    ui::Str<96> s;
    s.add(got).add(" QUESTIONS SO FAR. Getting more, fifty at a time. Back stops and keeps them.");
    kit::busy("TRIVIA", s.c_str());
    if (!pause()) break;
    ui::Str<240> url;
    url.add("https://opentdb.com/api.php?amount=50&type=multiple&encode=url3986");
    if (token[0] != '\0') url.add("&token=").add(token);
    char path[200];
    const int n = store::path(path, sizeof path, batchName(state.batches)) ? kit::fetch(url.c_str(), path) : 0;
    if (n == DSN_ERR_CANCELLED) break;
    loaded = -1;
    const int c = n > 0 && loadBatch(state.batches) ? found.count : 0;
    if (c == 0) {
      store::remove(batchName(state.batches));
      if (++failed > 2) break;
      continue;
    }
    state.size[state.batches] = static_cast<uint8_t>(c);
    deck_memset(state.seen[state.batches], 0, sizeof state.seen[0]);
    deck_memset(state.hidden[state.batches], 0, sizeof state.hidden[0]);
    ++state.batches;
    got += c;
    save();
  }
  ui::Str<96> s;
  if (got > 0) {
    s.add(got).add(" new questions are on the card.");
  } else {
    s.add("No questions arrived. Open Trivia DB may be busy: try again in a while.");
  }
  kit::tell("TRIVIA", s.c_str());
}

}  // namespace

int main() {
  if (store::load("trivia.sav", &state, sizeof state) != static_cast<int>(sizeof state) || state.magic != kMagic ||
      state.batches > tv::kBatches) {
    state = tv::State{};
    state.magic = kMagic;
  }
  for (;;) {
    const int a = kit::ask(drawMenu);
    if (a == kit::kBack) return 0;
    if (a == kSolo || a == kHost) play(a == kSolo);
    if (a == kLevel) {
      state.level = static_cast<uint8_t>((state.level + 1) & 3);
      save();
      continue;
    }
    if (a == kGet) get();
    if (a == kAbout) {
      kit::tell("ABOUT", "The questions come from Open Trivia DB, opentdb.com, whose writers share them under CC BY-SA "
                         "4.0. HIDE keeps a bad one from coming back. In QUIZMASTER one person reads out and "
                         "the room answers.");
    }
    kit::focus = 0;
  }
}
