// Four Groups for CrossDeck: sixteen words, four hidden groups of four. The
// rules are CrossRetro's; the puzzles are this app's own. GPL-3.0-or-later.
#include "kit.h"
#include "puzzle.h"

namespace fg = fourgroups;

namespace {

enum : int { kPlay = 1, kAll, kHow, kSubmit, kClear, kShuffle, kNext, kMenu, kTile = 100, kPuzzle = 200 };
enum : uint8_t { kOpen = 0, kWon = 1, kLost = 2 };

struct Saved {
  uint32_t magic;
  uint8_t done[128];
  int16_t playing;  // -1 when no puzzle is under way
  fg::Game::Save game;
};
constexpr uint32_t kMagic = 0x31475246u;

Saved saved;
fg::Puzzle puzzle;
fg::Game game;
int current = 0;
const char* note = "";
kit::List list;

void save() { store::save("fourgroups.sav", &saved, sizeof saved); }

void keep() {
  if (game.result() == fg::Result::Playing) {
    saved.playing = static_cast<int16_t>(current);
    saved.game = game.save();
  } else {
    saved.playing = -1;
    if (game.result() == fg::Result::Won) saved.done[current] = kWon;
    if (game.result() == fg::Result::Lost && saved.done[current] != kWon) saved.done[current] = kLost;
  }
  save();
}

int nextOpen() {
  for (int i = 0; i < fg::kPuzzles; ++i) {
    if (saved.done[i] == kOpen) return i;
  }
  return -1;
}

int solvedCount() {
  int n = 0;
  for (int i = 0; i < fg::kPuzzles; ++i) n += saved.done[i] == kWon;
  return n;
}

void open(const int index) {
  current = index;
  fg::load(index, puzzle);
  game.start(puzzle, dsn_random());
  note = "";
  if (saved.playing == index) game.restore(saved.game);
  keep();
}

void drawMenu() {
  ui::Str<24> right;
  right.add(solvedCount()).add(" / ").add(fg::kPuzzles);
  kit::begin("FOUR GROUPS", right.c_str());
  ui::text(ui::Rect{kit::kMargin, 110, kit::inner(), 200},
           "Sixteen words hide four groups of four. Find what each four have in common.", DSN_FONT_BODY,
           DSN_ALIGN_CENTER, 5);
  const int next = saved.playing >= 0 ? saved.playing : nextOpen();
  ui::Str<32> play;
  play.add(saved.playing >= 0 ? "CONTINUE PUZZLE " : "PLAY PUZZLE ").add((next < 0 ? 0 : next) + 1);
  int y = 350;
  const int h = 84;
  kit::button(ui::Rect{kit::kMargin, y, kit::inner(), h}, play.c_str(), kPlay, true);
  kit::button(ui::Rect{kit::kMargin, y += h + 16, kit::inner(), h}, "ALL PUZZLES", kAll);
  kit::button(ui::Rect{kit::kMargin, y += h + 16, kit::inner(), h}, "HOW TO PLAY", kHow);
}

const char* puzzleName(const int i) {
  static ui::Str<24> s;
  return s.clear().add("PUZZLE ").add(i + 1).c_str();
}
const char* puzzleState(const int i) {
  return saved.playing == i ? "PLAYING" : saved.done[i] == kWon ? "SOLVED" : saved.done[i] == kLost ? "MISSED" : "";
}
void drawAll() {
  kit::begin("ALL PUZZLES");
  list.count = fg::kPuzzles;
  list.draw(kit::kBarH + 8, kit::bottom() - 8, puzzleName, puzzleState, kPuzzle);
}

void drawGroup(const ui::Rect& r, const fg::Group& g) {
  dsn_fill_round(static_cast<int16_t>(r.x), static_cast<int16_t>(r.y), static_cast<int16_t>(r.w),
                 static_cast<int16_t>(r.h), DSN_COLOR_BLACK, 10, 15);
  ui::text(ui::Rect{r.x + 8, r.y + 6, r.w - 16, r.h / 2 - 4}, g.name, DSN_FONT_BODY, DSN_ALIGN_CENTER, 1,
           DSN_TEXT_INVERTED);
  ui::Str<96> words;
  for (int m = 0; m < fg::kMembers; ++m) words.add(m ? ", " : "").add(g.members[m]);
  ui::text(ui::Rect{r.x + 8, r.y + r.h / 2, r.w - 16, r.h / 2 - 6}, words.c_str(), DSN_FONT_SMALL, DSN_ALIGN_CENTER, 2,
           DSN_TEXT_INVERTED);
}

void drawGame() {
  ui::Str<24> title;
  title.add("PUZZLE ").add(current + 1);
  kit::begin(title.c_str());
  const bool playing = game.result() == fg::Result::Playing;
  const int foot = kit::bottom() - kit::kButtonH - 10;
  const int statusH = 34;
  const int top = kit::kBarH + 8 + statusH;
  const int rowH = (foot - 8 - top) / 8;

  ui::Str<48> status;
  if (note[0] != '\0') status.add(note);
  if (playing) {
    status.add(note[0] != '\0' ? "  " : "").add(game.mistakesLeft()).add(game.mistakesLeft() == 1 ? " MISTAKE LEFT" : " MISTAKES LEFT");
  }
  ui::text(ui::Rect{kit::kMargin, kit::kBarH + 4, kit::inner(), statusH}, status.c_str(), DSN_FONT_SMALL);

  int y = top;
  const int shown = game.revealedCount();
  for (int i = 0; i < shown; ++i, y += 2 * rowH) {
    drawGroup(ui::Rect{kit::kMargin, y + 3, kit::inner(), 2 * rowH - 6}, game.solvedGroup(i));
  }
  if (playing) {
    const int w = (kit::inner() - 8) / 2;
    for (int i = 0; i < game.tileCount(); ++i) {
      const ui::Rect r{kit::kMargin + (i % 2) * (w + 8), y + i / 2 * rowH + 3, w, rowH - 6};
      const bool on = game.isSelected(i);
      if (on) {
        ui::fill(r, DSN_COLOR_BLACK);
      } else {
        ui::frame(r, DSN_COLOR_BLACK, 1);
      }
      ui::text(ui::Rect{r.x + 6, r.y + 2, r.w - 12, r.h - 4}, game.tileWord(i), DSN_FONT_BODY, DSN_ALIGN_CENTER, 1,
               on ? DSN_TEXT_INVERTED : 0);
      kit::pick(r, kTile + i, on);
    }
    const kit::Choice c[] = {{"SUBMIT", kSubmit, true}, {"CLEAR", kClear, false}, {"SHUFFLE", kShuffle, false}};
    kit::footer(c, 3);
  } else {
    const kit::Choice c[] = {{"NEXT PUZZLE", kNext, true}, {"MENU", kMenu, false}};
    kit::footer(c, 2);
  }
}

void play(int index) {
  open(index);
  kit::focus = 0;
  for (;;) {
    const int a = kit::ask(drawGame);
    if (a == kit::kBack || a == kMenu) return;
    note = "";
    if (a >= kTile && a < kTile + fg::kTiles) {
      if (!game.isSelected(a - kTile) && game.selectedCount() == 4) note = "FOUR ARE PICKED.";
      game.toggleTile(a - kTile);
    } else if (a == kClear) {
      game.deselectAll();
    } else if (a == kShuffle) {
      game.shuffle(dsn_random());
      keep();
    } else if (a == kSubmit) {
      switch (game.submit()) {
        case fg::Guess::Invalid:
          note = "PICK FOUR WORDS.";
          continue;
        case fg::Guess::Wrong:
          note = "NOT A GROUP.";
          break;
        case fg::Guess::OneAway:
          note = "ONE AWAY.";
          break;
        case fg::Guess::AlreadyGuessed:
          note = "ALREADY TRIED.";
          break;
        case fg::Guess::Solved:
          note = "A GROUP!";
          kit::focus = 0;
          break;
      }
      if (game.result() == fg::Result::Won) note = game.mistakes() == 0 ? "PERFECT!" : "SOLVED!";
      if (game.result() == fg::Result::Lost) note = "THE GROUPS WERE:";
      if (game.result() != fg::Result::Playing) kit::finish = true;
      keep();
    } else if (a == kNext) {
      index = nextOpen();
      if (index < 0) {
        kit::tell("FOUR GROUPS", "You have played every puzzle. Any of them can be played again.");
        return;
      }
      open(index);
      kit::focus = 0;
    }
  }
}

}  // namespace

int main() {
  if (store::load("fourgroups.sav", &saved, sizeof saved) != static_cast<int>(sizeof saved) || saved.magic != kMagic ||
      saved.playing >= fg::kPuzzles) {
    saved = Saved{};
    saved.magic = kMagic;
    saved.playing = -1;
  }
  for (;;) {
    const int a = kit::ask(drawMenu);
    if (a == kit::kBack) return 0;
    if (a == kPlay) {
      const int next = saved.playing >= 0 ? saved.playing : nextOpen();
      play(next < 0 ? 0 : next);
    } else if (a == kHow) {
      kit::tell("HOW TO PLAY", ui::say("Tap four words that belong together, then SUBMIT. ONE AWAY means three of the "
                                       "four are right. Four wrong guesses end the puzzle. Some words seem to fit "
                                       "two groups.",
                                       "Pick four words that belong together, then SUBMIT. ONE AWAY means three of "
                                       "the four are right. Four wrong guesses end the puzzle. Some words seem to "
                                       "fit two groups."));
    } else if (a == kAll) {
      kit::focus = 0;
      for (;;) {
        const int b = kit::ask(drawAll);
        if (b == kit::kBack) break;
        if (list.turn(b)) continue;
        if (b >= kPuzzle) play(b - kPuzzle);
      }
    }
    kit::focus = 0;
  }
}
