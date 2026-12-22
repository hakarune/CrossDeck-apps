// Flashcards for CrossDeck: decks from plain text files, reviewed on Anki's
// schedule. After CrossRetro's Flashcards. GPL-3.0-or-later.
#include <initializer_list>

#include "kit.h"
#include "logic.h"

namespace {

enum : int { kReview = 1, kNewADay, kReset, kShow, kRate = 10, kDeck = 100 };

constexpr uint32_t kMagic = 0x31434C46u;
constexpr int kMaxCards = 1500;
constexpr int kMaxDecks = 60;
constexpr int kNameMax = 64;
constexpr int kPiece = 2048;

// What is kept of a deck: two files written in turn, so that a power cut
// leaves one of them whole. The newer whole one counts.
struct Head {
  uint32_t magic;
  uint32_t turn;
  uint32_t sum;  // of everything after this
  int32_t newADay;
  flash::Day day;
  int32_t cards;  // in the deck
  int32_t count;  // records that follow: cards answered at least once
};
struct Progress {
  Head head;
  flash::Card cards[kMaxCards];
};

char folder[160];  // "/flashcards/", or the app's own folder when there is none
char decks[kMaxDecks][kNameMax];
int deckCount = 0;
kit::List list;
int deck = 0;
Progress now;
uint32_t place[kMaxCards];  // where each card's row starts in the file
int cardCount = 0;
bool tooMany = false;
int minute = 0;
flash::Rows rows;
char piece[kPiece];
char front[flash::kFace + 8];
char back[flash::kFace + 8];
char both[2 * flash::kFace + 32];
int bothSize = 0;
kit::Pages pages;
int current = -1;
bool turned = false;
flash::Outcome outcomes[4];
int answered = 0;

const char* deckPath(const int d) {
  static ui::Str<260> s;
  return s.clear().add(folder).add(decks[d]).c_str();
}

const char* progressName(const int d, const int which) {
  static ui::Str<32> s;
  s.clear().add("deck-");
  const uint32_t id = flash::hash(decks[d]);
  for (int shift = 28; shift >= 0; shift -= 4) {
    const char digit[2] = {"0123456789abcdef"[id >> shift & 15], '\0'};
    s.add(digit);
  }
  return s.add(which == 0 ? "a.sav" : "b.sav").c_str();
}

uint32_t sumOf(const Progress& p) {
  const uint8_t* from = reinterpret_cast<const uint8_t*>(&p.head.newADay);
  const uint8_t* end = reinterpret_cast<const uint8_t*>(p.cards + p.head.count);
  uint32_t h = 2166136261u;
  // Whole words: this runs after every answer.
  for (; from < end; from += 4) h = (h ^ *reinterpret_cast<const uint32_t*>(from)) * 16777619u;
  return h;
}
int bytesOf(const Progress& p) { return static_cast<int>(sizeof(Head) + sizeof(flash::Card) * static_cast<unsigned>(p.head.count)); }

bool whole(const Progress& p, const int size) {
  return size >= static_cast<int>(sizeof(Head)) && p.head.magic == kMagic && p.head.count >= 0 && p.head.count <= kMaxCards &&
         size == bytesOf(p) && p.head.sum == sumOf(p);
}

// The day changes at four in the morning, as Anki's does. False when the clock
// has not been set.
bool readClock() {
  DsnClock c;
  if (dsn_time() <= 0 || dsn_clock(&c, sizeof c) < 0) return false;
  const int m = c.month;
  const int y = c.year - (m <= 2 ? 1 : 0);
  const int era = y / 400;
  const int yoe = y - era * 400;
  const int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + c.day - 1;
  int day = era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
  minute = c.hour * 60 + c.minute - 240;
  if (minute < 0) {
    minute += 1440;
    --day;
  }
  if (now.head.day.day != day) now.head.day = flash::Day{day, 0, 0};
  return true;
}

// ---- Decks -------------------------------------------------------------------

bool textFile(const char* p, const int n) {
  if (n < 5 || n >= kNameMax || p[0] == '.') return false;
  for (const char* end : {".csv", ".tsv", ".txt"}) {
    bool same = true;
    for (int i = 0; i < 4; ++i) same = same && html::lower(p[n - 4 + i]) == end[i];
    if (same) return true;
  }
  return false;
}

void scan() {
  char* names = reinterpret_cast<char*>(now.cards);
  const int n = dsn_fs_list(folder, ui::len(folder), names, sizeof now.cards);
  deckCount = 0;
  const char* end = names + (n > 0 ? n : 0);
  for (const char* p = names; p < end && deckCount < kMaxDecks;) {
    const char* e = p;
    while (e < end && *e != '\n') ++e;
    const int len = static_cast<int>(e - p);
    if (textFile(p, len)) {
      char made[kNameMax];
      deck_memcpy(made, p, static_cast<size_t>(len));
      made[len] = '\0';
      int at = deckCount++;
      while (at > 0 && deck_compare(decks[at - 1], made) > 0) {
        deck_copy(decks[at], kNameMax, decks[at - 1]);
        --at;
      }
      deck_copy(decks[at], kNameMax, made);
    }
    p = e + 1;
  }
}

const char* deckName(const int i) {
  static char s[kNameMax];
  deck_copy(s, sizeof s, decks[i]);
  s[deck_strlen(s) - 4] = '\0';
  for (char* p = s; *p != '\0'; ++p) {
    if (*p == '_') *p = ' ';
  }
  return s;
}
const char* deckValue(const int i) {
  static ui::Str<24> s;
  Head h;
  int most = 0;
  for (int which = 0; which < 2; ++which) {
    char path[200];
    if (!store::path(path, sizeof path, progressName(i, which))) continue;
    if (dsn_fs_read_at(path, ui::len(path), 0, &h, sizeof h) == static_cast<int>(sizeof h) && h.magic == kMagic) most = h.cards;
  }
  s.clear();
  return most > 0 ? s.add(most).add(" cards").c_str() : "New";
}

void drawDecks() {
  kit::begin("FLASHCARDS");
  if (deckCount == 0) {
    ui::text(ui::Rect{kit::kMargin, kit::kBarH + 20, kit::inner(), kit::bottom() - kit::kBarH - 40},
             "No decks yet. Make a folder named flashcards on the card and put text files in it: one card a line, the "
             "question, a comma or a tab, and the answer. From Anki, export notes as plain text.",
             DSN_FONT_BODY, DSN_ALIGN_CENTER, 12);
    return;
  }
  list.count = deckCount;
  list.draw(kit::kBarH + 8, kit::bottom() - 4, deckName, deckValue, kDeck, 76);
}

void save() {
  // Only cards that have been answered are written. There is no room for a
  // copy, so they are swapped to the front, and put back after writing.
  Progress* const p = &now;
  int k = 0;
  static uint16_t from[kMaxCards];
  for (int i = 0; i < cardCount; ++i) {
    if (p->cards[i].state == flash::New) continue;
    if (i != k) {
      const flash::Card t = p->cards[k];
      p->cards[k] = p->cards[i];
      p->cards[i] = t;
    }
    from[k++] = static_cast<uint16_t>(i);
  }
  p->head.magic = kMagic;
  p->head.cards = cardCount;
  p->head.count = k;
  ++p->head.turn;
  p->head.sum = sumOf(*p);
  const bool ok = store::save(progressName(deck, static_cast<int>(p->head.turn & 1)), p, static_cast<unsigned>(bytesOf(*p)));
  while (k > 0) {
    --k;
    if (from[k] != k) {
      const flash::Card t = p->cards[k];
      p->cards[k] = p->cards[from[k]];
      p->cards[from[k]] = t;
    }
  }
  if (!ok) kit::tell("FLASHCARDS", "Your progress could not be written. The card may be full.");
}

// Reads the file's rows from `at`; `row(start)` is called for each card and
// answers false to stop.
template <class Row>
bool readRows(uint32_t at, Row row) {
  const char* path = deckPath(deck);
  uint32_t start = at;
  bool first = at == 0;
  for (;;) {
    const int n = dsn_fs_read_at(path, ui::len(path), at, piece, kPiece);
    if (n < 0) return false;
    for (int i = 0; i < n; ++i) {
      // A mark some programs put at the start of a file.
      if (first && at + static_cast<uint32_t>(i) < 3 && static_cast<uint8_t>(piece[i]) >= 0xBB) continue;
      if (!rows.put(piece[i])) continue;
      const bool more = !rows.card() || row(start);
      rows.clear();
      start = at + static_cast<uint32_t>(i) + 1;
      if (!more) return true;
    }
    at += static_cast<uint32_t>(n);
    if (n < kPiece) break;
  }
  if (rows.any && rows.end() && rows.card()) row(start);
  return true;
}

// Reads the deck's file and joins what is known of each card to it.
bool load() {
  kit::busy(deckName(deck), "Reading the cards...");
  // The newer whole progress file first.
  uint32_t turn[2] = {0, 0};
  for (int which = 0; which < 2; ++which) {
    const int n = store::load(progressName(deck, which), &now, sizeof now);
    if (whole(now, n)) turn[which] = now.head.turn;
  }
  const int newer = turn[1] > turn[0] ? 1 : 0;
  int known = 0;
  if (turn[newer] > 0) {
    store::load(progressName(deck, newer), &now, sizeof now);
    known = now.head.count;
  } else {
    now.head = Head{};
    now.head.newADay = 20;
  }
  cardCount = 0;
  tooMany = false;
  rows.open();
  const bool ok = readRows(0, [&](const uint32_t start) {
    if (cardCount >= kMaxCards) {
      tooMany = true;
      return false;
    }
    const uint32_t id = flash::hash(rows.face[0]);
    // A card twice in the file is one card.
    for (int i = 0; i < cardCount; ++i) {
      if (now.cards[i].id == id) return true;
    }
    // Known cards wait after the ones already placed; bring this one's forward.
    int at = -1;
    for (int i = cardCount; i < cardCount + known; ++i) {
      if (now.cards[i].id == id) at = i;
    }
    if (at >= 0) {
      const flash::Card c = now.cards[at];
      now.cards[at] = now.cards[cardCount];
      now.cards[cardCount] = c;
      --known;
    } else {
      // Make room by moving the first waiting one to the end.
      if (cardCount + known < kMaxCards) {
        now.cards[cardCount + known] = now.cards[cardCount];
      } else if (known > 0) {
        --known;
      }
      now.cards[cardCount] = flash::Card{};
      now.cards[cardCount].id = id;
    }
    place[cardCount++] = start;
    return true;
  });
  if (!ok || cardCount == 0) {
    kit::tell(deckName(deck), ok ? "There are no cards in this file. Each line needs a question, a comma or a tab, and an answer."
                                 : "The file could not be read.");
    return false;
  }
  if (tooMany) kit::tell(deckName(deck), "This deck is long: its first 1,500 cards are used.");
  return true;
}

void drawDeck() {
  kit::begin(deckName(deck));
  const flash::Counts c = flash::counts(now.cards, cardCount, now.head.day, now.head.newADay);
  const int w = kit::inner() / 3;
  const auto number = [&](const int i, const int v, const char* label) {
    ui::Str<16> s;
    ui::text(ui::Rect{kit::kMargin + i * w, kit::kBarH + 40, w, 70}, s.add(v).c_str(), DSN_FONT_TITLE, DSN_ALIGN_CENTER, 1,
             DSN_TEXT_BOLD);
    ui::text(ui::Rect{kit::kMargin + i * w, kit::kBarH + 110, w, 30}, label, DSN_FONT_SMALL);
  };
  number(0, c.due + c.learning, "To review");
  number(1, c.fresh, "New today");
  number(2, cardCount, "In the deck");
  int y = kit::kBarH + 190;
  if (c.due + c.learning + c.fresh > 0) {
    kit::button(ui::Rect{kit::kMargin, y, kit::inner(), 84}, "START", kReview, true);
  } else {
    ui::text(ui::Rect{kit::kMargin, y, kit::inner(), 84}, "Done for today.", DSN_FONT_BODY);
  }
  y += 104;
  ui::Str<32> s;
  s.add("NEW CARDS A DAY: ").add(now.head.newADay);
  kit::button(ui::Rect{kit::kMargin, y, kit::inner(), 84}, s.c_str(), kNewADay);
  y += 104;
  kit::button(ui::Rect{kit::kMargin, y, kit::inner(), 84}, "START THE DECK OVER", kReset);
}

// ---- Review ------------------------------------------------------------------

bool openCard(const int i) {
  current = i;
  turned = false;
  bool found = false;
  rows.clear();
  readRows(place[i], [&](uint32_t) {
    const int f = flash::words(rows.face[0], front, sizeof front);
    const int b = flash::words(rows.face[1], back, sizeof back);
    // A side that is only a picture or a sound has no words to show.
    if (f == 0) deck_copy(front, sizeof front, "(no words)");
    if (b == 0) deck_copy(back, sizeof back, "(no words)");
    if (rows.cut) deck_append(back, b, sizeof back, "...");
    found = flash::hash(rows.face[0]) == now.cards[i].id;
    return false;
  });
  bothSize = deck_append(both, 0, sizeof both, front);
  pages.open();
  return found;
}

void turn() {
  turned = true;
  bothSize = deck_append(both, bothSize, sizeof both, "\n\n= ");
  bothSize = deck_append(both, bothSize, sizeof both, back);
  for (int r = 0; r < 4; ++r) outcomes[r] = flash::answer(now.cards[current], r + 1, now.head.day.day, minute);
  pages.open();
}

void drawCard() {
  const flash::Counts c = flash::counts(now.cards, cardCount, now.head.day, now.head.newADay);
  ui::Str<32> left;
  left.add(c.due + c.learning + c.fresh).add(" left");
  kit::begin(deckName(deck), left.c_str());
  const int top = kit::kBarH + 16;
  const int foot = kit::footerTop() - (turned ? 44 : 14);
  const int w = kit::inner();
  // Short cards stand in the middle; anything longer is read in pages.
  const int half = (foot - top) * 2 / 5;
  const int lh = ui::lineHeight(DSN_FONT_BODY);
  if (ui::textFits(front, w, half / lh, DSN_FONT_BODY, 0) &&
      ui::textFits(back, w, (foot - top - half - 20) / lh, DSN_FONT_BODY, 0)) {
    ui::text(ui::Rect{kit::kMargin, top, w, half}, front, DSN_FONT_BODY, DSN_ALIGN_CENTER, static_cast<uint8_t>(half / lh));
    if (turned) {
      ui::fill(ui::Rect{kit::kMargin, top + half + 8, w, 2}, DSN_COLOR_BLACK);
      ui::text(ui::Rect{kit::kMargin, top + half + 20, w, foot - top - half - 20}, back, DSN_FONT_BODY, DSN_ALIGN_CENTER,
               static_cast<uint8_t>((foot - top - half - 20) / lh));
    }
  } else {
    pages.draw(both, bothSize, ui::Rect{kit::kMargin, top, w, foot - top}, DSN_FONT_BODY);
  }
  if (!turned) {
    const kit::Choice show[] = {{"SHOW THE ANSWER", kShow, true}};
    kit::footer(show, 1);
    return;
  }
  const kit::Choice rate[] = {{"AGAIN", kRate, false}, {"HARD", kRate + 1, false}, {"GOOD", kRate + 2, true}, {"EASY", kRate + 3, false}};
  const int y = kit::footer(rate, 4);
  const int bw = (w - 3 * kit::kGap) / 4;
  for (int i = 0; i < 4; ++i) {
    char wait[16];
    flash::delay(outcomes[i], wait);
    ui::text(ui::Rect{kit::kMargin + i * (bw + kit::kGap), y - 32, bw, 28}, wait, DSN_FONT_SMALL);
  }
}

void review() {
  answered = 0;
  int last = -1;
  for (;;) {
    readClock();
    const int i = flash::choose(now.cards, cardCount, now.head.day, minute, now.head.newADay, last);
    if (i < 0) {
      ui::Str<96> s;
      s.add("That is all for today. ").add(answered).add(answered == 1 ? " answer." : " answers.");
      kit::tell(deckName(deck), s.c_str());
      return;
    }
    if (!openCard(i)) {
      kit::tell(deckName(deck), "The file has changed or could not be read. Open the deck again.");
      return;
    }
    kit::focus = 0;
    for (;;) {
      const int a = kit::ask(drawCard);
      if (a == kit::kBack) return;
      if (pages.turn(a, bothSize)) continue;
      if (a == kShow) {
        turn();
        kit::focusId = kRate + 2;
        continue;
      }
      if (a < kRate) continue;
      flash::Card& c = now.cards[current];
      if (c.state == flash::New) ++now.head.day.fresh;
      if (c.state == flash::Review) ++now.head.day.reviews;
      c = outcomes[a - kRate].card;
      ++answered;
      save();
      last = current;
      break;
    }
  }
}

void openDeck() {
  if (!load()) return;
  if (!readClock()) {
    kit::tell("FLASHCARDS", "The reader's clock is not set, and the schedule needs it. Join Wi-Fi once in the reader's "
                            "settings to set it.");
    return;
  }
  kit::focus = 0;
  for (;;) {
    readClock();
    const int a = kit::ask(drawDeck);
    if (a == kit::kBack) return;
    if (a == kReview) review();
    if (a == kNewADay) {
      static const int kSteps[] = {5, 10, 20, 30, 50, 100, 0};
      int k = 0;
      while (k < 6 && kSteps[k] != now.head.newADay) ++k;
      now.head.newADay = kSteps[(k + 1) % 7];
      save();
      continue;
    }
    if (a == kReset &&
        kit::tell(deckName(deck), "Forget every answer and start this deck over?", "START OVER", "KEEP") == 0) {
      for (int i = 0; i < cardCount; ++i) {
        const uint32_t id = now.cards[i].id;
        now.cards[i] = flash::Card{};
        now.cards[i].id = id;
      }
      now.head.day.fresh = now.head.day.reviews = 0;
      save();
    }
    kit::focus = 0;
  }
}

}  // namespace

int main() {
  char some[4];
  const int n = dsn_fs_list("/flashcards", 11, some, sizeof some);
  if (n >= 0 || n == DSN_ERR_TOO_BIG) {
    deck_copy(folder, sizeof folder, "/flashcards/");
  } else if (!store::path(folder, sizeof folder, "")) {
    return 1;
  }
  scan();
  for (;;) {
    const int a = kit::ask(drawDecks);
    if (a == kit::kBack) return 0;
    if (list.turn(a) || a < kDeck) continue;
    deck = a - kDeck;
    openDeck();
    kit::focusId = a;
  }
}
