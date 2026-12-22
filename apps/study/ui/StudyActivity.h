#pragma once

// The flashcard app: reads a deck converted from an Anki collection off the
// card, schedules with FSRS and Anki's learning steps, and draws the card. The
// rules (StudyFsrs, StudyScheduler, StudyDeck, StudyStats, StudyPaging,
// StudyText) are built for the host tests too. From CrossRetro.
// GPL-3.0-or-later.

#include <climits>

#include "../../activities/Activity.h"
#include "CardFile.h"
#include "StudyDeck.h"
#include "StudyFonts.h"
#include "StudyFsrs.h"
#include "StudyImages.h"
#include "StudyPaging.h"
#include "StudyScheduler.h"
#include "StudyScreens.h"
#include "StudyStats.h"
#include "StudyText.h"

struct Rect;

class StudyActivity final : public Activity {
 public:
  StudyActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("Study", renderer, mappedInput),
        fonts_(renderer),
        fsrs_(nullptr),
        scheduler_(fsrs_, study::Steps::defaults()) {}

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  // A day's session is tens of cards. Holding all 5001 indices to show forty
  // of them would be 20KB for nothing, and the scan is cheap to repeat.
  static constexpr int kMaxQueue = 256;
  // Cards inside a learning step come back within the session. This is how
  // many can be in flight at once -- past that, the next one waits its turn in
  // the main queue rather than being dropped.
  static constexpr int kMaxLearning = 32;

  // Deck is the front door and also the end state: one screen that reflects
  // where the session is, rather than a separate 'finished' page that says
  // the same things with none of the same context.
  enum class View : uint8_t { Deck, Card, Image, NoDeck };
  enum class Face : uint8_t { Question, Answer };

  bool openDeck();
  void buildQueue();
  bool loadCurrent();
  void grade(study::Rating rating);
  // Save the graded card and append to the review log. Returns false if either
  // write failed, which is surfaced rather than swallowed: a review the user
  // gave that did not reach the card is worse than an error.
  // `revlogOffset` comes back as the byte position of the record appended, so
  // undo can find it again. `written` says whether it means anything: offset 0
  // is where the very first review of a new log goes.
  bool persist(int index, const study::CardState& card, study::Rating rating, const study::Outcome& outcome,
               uint32_t& revlogOffset, bool& written);
  // Pick the next card: a learning card whose minute has come, else the queue,
  // else the learning card that is closest to due.
  bool findDeckDirs();
  void beginDeckSession();
  bool openDeckAt(int index);
  void closeDeck();
  void switchDeck();
  // The card left open last time, if any. saveResumeState() runs from
  // onExit(): the card on screen and its face, by Anki id, or nothing when no
  // card is up. armResume() runs from onEnter() and only remembers which
  // index to hand out first; takeNext() does that once, if the scheduler has
  // the card in its queue, and restores the face. No screen asks: the queue
  // would have shown that card next anyway (StudyDeck.h says why).
  void saveResumeState() const;
  void armResume();
  int64_t cardIdAt(int index);
  bool takeNext();
  // Take back the last answer. One level only: "I meant Good, not Again" is the
  // case that matters, and a deeper stack would need the queue's whole history
  // to unwind rather than one card's.
  void undo();
  void placeFocus();
  int nowMinute() const;

  void refreshStats();
  void buildDeckModel(studyui::DeckModel& out) const;
  void routeAction(const fui::ActionEvent& event);

  bool fitsAsDrawn(int fontId, const char* text, int maxWidth) const;
  // The font for a field that asks for one of the reader's: one of the deck's
  // instead when the text is in a script the reader's have no letters for.
  int fieldFont(int fontId, const char* text, int maxWidth) const;
  void drawCard(const Rect& body);
  void drawImage(const Rect& body);
  bool cardHasImage() const { return image_.valid(); }
  void drawFooter(const Rect& footer);
  // Centred on the height of its button.
  void drawLabel(int fontId, int x, int y, int height, const char* text) const;
  int drawWrapped(int fontId, int y, int maxWidth, const char* text, bool measureOnly = false) const;
  // The same wrap, with one run of codepoints underlined. Anki marks a cloze
  // answer in colour and bolds the target word in an example sentence; this
  // panel has neither colour nor a bold CJK face, so the mark is a rule under
  // the glyphs. `spanLength` of 0 draws exactly what drawWrapped would.
  int drawWrappedUnderlined(int fontId, int y, int maxWidth, const char* text, int spanStart, int spanLength,
                            bool measureOnly = false) const;
  // The one body behind both. Kept private and named for what it does rather
  // than folded into drawWrapped with two defaulted arguments: every call
  // site says whether it is marking something, and "0, 0, false" at the end
  // of a draw call says nothing to anybody.
  int drawWrappedMarked(int fontId, int y, int maxWidth, const char* text, int spanStart, int spanLength,
                        bool measureOnly) const;
  // The two faces, laid out from the top of the body. Each returns where its
  // content ends; with measureOnly nothing is drawn, so drawCard can find the
  // largest type that fits before it draws anything.
  int layoutVocabCard(const Rect& body, bool measureOnly);
  // The cloze face, drawn instead of the vocabulary one when the note carries
  // a cloze question. Split out because the two share only the body rect: a
  // cloze card has no headword, no reading and no example sentence, and
  // threading four more conditionals through drawCard hid both.
  int layoutClozeCard(const Rect& body, bool measureOnly);
  // A built-in size, `fontStep_` steps smaller, or the 10pt cut when the
  // card holds a word wider than a line even at 12pt; a deck's own face as
  // it is, since it is subset to the deck and has no smaller cut.
  int sized(int fontId) const;
  // The hairline between two fields: drawn at once on a face that fits, and
  // handed to the next line on a paged one, so it lands on that line's page.
  void fieldRule(int y, bool measureOnly);
  // How far down the built-in sizes the current card had to step to fit,
  // the last row its text may reach, and whether anything was left below it.
  int fontStep_ = 0;
  int clipBottom_ = INT_MAX;
  mutable bool clipped_ = false;
  // The face's pages, and what a word wider than a line does (StudyText.h).
  // Unpaged (height 0) whenever the face fits its body.
  mutable study::TextFlow textFlow_;
  // The page on screen, counted from 0 (or study::kAnswerStartPage), and how
  // many the face has. The count is the one the last paint drew; a reveal or
  // a new card resets it until the next paint measures again.
  int cardPage_ = 0;
  int cardPages_ = 1;
  // The page the answer's own text begins on, below the repeated question;
  // where a reveal opens (study::kAnswerStartPage). Written by the paint.
  int cardStartPage_ = 0;

  // The card body: between the header and the footer. One place, so the
  // pager the paint draws and the pager a tap is tested against are the same.
  Rect cardBody() const;
  // A press, a swipe or a tap on the card view, routed by StudyPaging.h.
  void applyCardInput(study::CardInput input, int footerSlot = 0);

  study::CardFile deckFile_;
  study::CardFile cardFile_;
  study::CardFile metaFile_;
  study::CardFile revlogFile_;
  study::CardFile imageFile_;

  study::StudyDeck deck_;
  study::StudyFonts fonts_;
  study::Fsrs fsrs_;
  study::Scheduler scheduler_;
  study::Stats stats_;
  study::StudyImages images_;
  study::ImageRef image_;
  study::Note note_;
  study::CardState card_;
  study::Outcome preview_[4];

  int queue_[kMaxQueue] = {};
  int queueCount_ = 0;
  int queuePos_ = 0;

  // Cards mid-step, with the minute each becomes due again.
  struct Pending {
    int index;
    int dueDay;
    int dueMinute;
  };
  Pending learning_[kMaxLearning] = {};
  int learningCount_ = 0;

  // Everything the last answer changed, so it can be put back exactly. The
  // revlog record is voided in place rather than removed: the file is
  // append-only by design and shrinking it would mean reaching past HalFile.
  // Where takeNext() got the card it is showing. Undo has to put that card
  // back before it can show the previous one again, and the two sources are put
  // back differently: the main queue by rewinding a cursor, the step list by
  // pushing an entry on again.
  enum class Took : uint8_t { Nothing, Queue, Learning };
  Took took_ = Took::Nothing;

  struct Undo {
    bool valid = false;
    int index = -1;
    study::CardState before;
    // Where that review's record starts. Offset 0 is a real position -- it is
    // the first review of a brand new log -- so validity needs its own flag
    // rather than a sentinel value.
    uint32_t revlogOffset = 0;
    bool revlogWritten = false;
    Took took = Took::Nothing;     // where the card now on screen came from
    bool enteredLearning = false;  // grading put it into the step list
    int reviewed = 0;
    int again = 0;
  };
  Undo undo_;

  // Undo takes the leftmost quarter of the footer: the same width as one rating
  // cell on the answer side, so the two faces divide the same bar the same way.
  static constexpr int kUndoSlots = 4;

  // Every deck on the card, found at onEnter.
  static constexpr int kMaxDecks = 16;
  char deckNames_[kMaxDecks][48] = {};
  int deckCount_ = 0;
  // Deck folders beyond those: the deck screen says so.
  int decksOverCap_ = 0;
  int deckIndex_ = 0;
  // The open deck's directory, /study/<name>; empty until a deck is open.
  char deckDir_[64] = "";  // "/study/" + a 40-char slug, with room to spare

  // Armed by armResume(): the queue index to hand out first, once, and the
  // face it was left on. -1 when there is nothing to resume.
  int resumeIndex_ = -1;
  Face resumeFace_ = Face::Question;

  int currentIndex_ = -1;
  int today_ = 0;
  // The latest day any card in the open deck was reviewed, -1 for none; the
  // evidence study::clockUntrusted weighs today_ against. Set by buildQueue().
  int latestReviewDay_ = -1;
  int startMinute_ = 0;
  int forecast_[studyui::kForecastDays] = {};
  int dueTotal_ = 0;
  int newTotal_ = 0;
  int reviewedThisSession_ = 0;
  int againThisSession_ = 0;
  bool writeFailed_ = false;

  toybox::Interactions interactions_;

  View view_ = View::NoDeck;
  Face face_ = Face::Question;
  bool fontsReady_ = false;
  uint32_t shuffle_ = 0;

  bool clockUntrusted() const;
  bool inSteps(int index) const;
  // Cards waiting in the card's other decks, counted with the queue.
  int countWaitingIn(const char* dirName) const;
  int otherWaiting_ = 0;
};
