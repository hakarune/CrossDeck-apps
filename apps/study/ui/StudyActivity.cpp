// Study: Anki decks on the reader. From CrossRetro. GPL-3.0-or-later.
#include "StudyActivity.h"

#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "../../components/UITheme.h"
#include "../Shelf.h"
#include "../ui/Toybox.h"
#include "../ui/ToyboxFonts.h"
#include "../ui/ToyboxFormat.h"
#include "../ui/ToyboxMetrics.h"
#include "../ui/ToyboxTheme.h"

RETRO_APP(StudyActivity)

namespace {

constexpr const char* kStudyRoot = "/study";
constexpr const char* kFontsDirName = "fonts";

// The footer, one height for both faces, so a card does not move when it is
// revealed.
constexpr int kFooterHeight = 128;

// The word in the header is the button that opens a card's photograph, and
// the same place closes it.
constexpr const char* kPhotoLabel = "PHOTO";
constexpr const char* kBackLabel = "BACK";
constexpr int kPillHeight = 34;
constexpr int kPillPadding = 18;

// The reader's three fonts, largest first: the steps a card takes down when it
// does not fit its body.
constexpr int kReadingFontId = toybox::kDisplayFontId;
constexpr int kMeaningFontId = toybox::kReadingFontId;
constexpr int kSmallFontId = toybox::kTileFontId;
constexpr int kLatinLadder[] = {kReadingFontId, kMeaningFontId, kSmallFontId};
constexpr int kLatinSteps = static_cast<int>(sizeof(kLatinLadder) / sizeof(kLatinLadder[0]));
constexpr int kMaxFontStep = kLatinSteps - 1;

// Where a card's first line starts below the header, and how far above the
// pager a paged face's last line must end.
constexpr int kCardInset = 8;
constexpr int kPagerClearance = 6;

// Longest line the wrapper assembles; two of these are live at once.
constexpr int kLineBytes = 256;

// The day this app was released: no clock can truly read earlier.
constexpr int64_t kReleaseDay = 1796083200;  // 2026-12-01

// xorshift32.
uint32_t nextRandom(uint32_t& state) {
  state ^= state << 13;
  state ^= state >> 17;
  state ^= state << 5;
  return state;
}

// Chinese, Japanese or Korean, which the reader's fonts do not have.
bool ownScript(const char* text) {
  while (const uint32_t codepoint = study::nextCodepoint(text)) {
    if (study::isWideScript(codepoint) || (codepoint >= 0x1100 && codepoint < 0x1200) ||
        (codepoint >= 0xAC00 && codepoint < 0xD7B0)) {
      return true;
    }
  }
  return false;
}

int64_t clockNow() { return static_cast<uint32_t>(dsn_time()); }

}  // namespace

void StudyActivity::onEnter() {
  Activity::onEnter();
  if (findDeckDirs() && openDeckAt(deckIndex_)) {
    beginDeckSession();
    view_ = View::Deck;
    armResume();
  }
  requestUpdate();
}

void StudyActivity::beginDeckSession() {
  fonts_.setRoot(deckDir_);
  fonts_.probe();
  today_ = study::dayNumber(deck_.meta(), clockNow());
  startMinute_ = nowMinute();
  fsrs_ = study::Fsrs(deck_.meta().hasParams() ? deck_.meta().params : nullptr, deck_.meta().desiredRetention);
  fsrs_.setMaximumInterval(deck_.meta().maximumInterval);

  study::Steps steps;
  steps.learnCount = deck_.meta().learnStepCount;
  steps.relearnCount = deck_.meta().relearnStepCount;
  for (int i = 0; i < study::kMaxLearningSteps; ++i) {
    steps.learn[i] = deck_.meta().learnSteps[i];
    steps.relearn[i] = deck_.meta().relearnSteps[i];
  }
  if (steps.learnCount == 0 && steps.relearnCount == 0) steps = study::Steps::defaults();
  scheduler_ = study::Scheduler(fsrs_, steps);

  shuffle_ = static_cast<uint32_t>(today_) * 2654435761u + 1u;
  writeFailed_ = false;
  reviewedThisSession_ = 0;
  againThisSession_ = 0;
  learningCount_ = 0;
  undo_ = Undo{};
  currentIndex_ = -1;
  buildQueue();
  refreshStats();
}

void StudyActivity::closeDeck() {
  fonts_.unload();
  metaFile_.close();
  deckFile_.close();
  cardFile_.close();
  revlogFile_.close();
  imageFile_.close();
  images_ = study::StudyImages{};
  deckDir_[0] = '\0';
}

void StudyActivity::switchDeck() {
  if (deckCount_ < 2) return;
  closeDeck();
  const int next = (deckIndex_ + 1) % deckCount_;
  if (openDeckAt(next)) {
    beginDeckSession();
    view_ = View::Deck;
  } else {
    // It was there when the card was scanned and is not now.
    view_ = View::NoDeck;
  }
  requestUpdate();
}

void StudyActivity::onExit() {
  if (deckDir_[0] != '\0') saveResumeState();
  Activity::onExit();
}

int StudyActivity::nowMinute() const {
  const int64_t now = clockNow();
  const int64_t dayStart = deck_.meta().collectionCreated + static_cast<int64_t>(today_) * 86400;
  const int64_t seconds = now - dayStart;
  if (seconds < 0) return 0;
  const int minutes = static_cast<int>(seconds / 60);
  return minutes > 1439 ? 1439 : minutes;
}

bool StudyActivity::findDeckDirs() {
  // Every directory under /study holding a meta.dat is a deck. Sorted by name
  // so the order is the same on every boot -- openNextFile hands entries back
  // in FAT order, which changes when files do, and a switcher that reshuffles
  // itself between sessions would make "the next deck" mean nothing.
  deckCount_ = 0;
  decksOverCap_ = 0;
  for (std::string& name : Storage.names(kStudyRoot)) {
    // A folder's name ends in '/'. A name longer than a slot cannot be opened.
    if (name.empty() || name.back() != '/') continue;
    name.pop_back();
    if (name.size() >= sizeof(deckNames_[0]) || name == kFontsDirName) continue;
    if (!Storage.exists((std::string(kStudyRoot) + "/" + name + "/meta.dat").c_str())) continue;
    int slot = deckCount_;
    if (deckCount_ >= kMaxDecks) {
      // Full: keep the alphabetically first, so the same decks stay each time.
      slot = 0;
      for (int i = 1; i < deckCount_; ++i) {
        if (std::strcmp(deckNames_[i], deckNames_[slot]) > 0) slot = i;
      }
      ++decksOverCap_;
      if (std::strcmp(name.c_str(), deckNames_[slot]) >= 0) continue;
    } else {
      ++deckCount_;
    }
    std::snprintf(deckNames_[slot], sizeof(deckNames_[0]), "%s", name.c_str());
  }
  for (int i = 1; i < deckCount_; ++i) {
    for (int j = i; j > 0 && std::strcmp(deckNames_[j], deckNames_[j - 1]) < 0; --j) {
      char swap[sizeof(deckNames_[0])];
      std::memcpy(swap, deckNames_[j], sizeof(swap));
      std::memcpy(deckNames_[j], deckNames_[j - 1], sizeof(swap));
      std::memcpy(deckNames_[j - 1], swap, sizeof(swap));
    }
  }

  // Reopen whatever was open last time. A device that greets you with a deck
  // you were not studying feels like someone else's.
  deckIndex_ = 0;
  char last[sizeof(deckNames_[0])] = "";
  HalFile lastFile;
  char lastPath[64];
  std::snprintf(lastPath, sizeof(lastPath), "%s/.last", kStudyRoot);
  if (Storage.openFileForRead("STUDY", lastPath, lastFile)) {
    const int n = lastFile.read(last, sizeof(last) - 1);
    if (n > 0) last[n] = '\0';
    for (int i = 0; i < deckCount_; ++i) {
      if (std::strcmp(deckNames_[i], last) == 0) deckIndex_ = i;
    }
  }
  return deckCount_ > 0;
}

bool StudyActivity::openDeckAt(const int index) {
  if (index < 0 || index >= deckCount_) return false;
  deckIndex_ = index;
  std::snprintf(deckDir_, sizeof(deckDir_), "%s/%s", kStudyRoot, deckNames_[index]);

  char lastPath[64];
  std::snprintf(lastPath, sizeof(lastPath), "%s/.last", kStudyRoot);
  HalFile lastFile;
  if (Storage.openFileForWrite("STUDY", lastPath, lastFile)) {
    lastFile.write(deckNames_[index], std::strlen(deckNames_[index]));
  }
  return openDeck();
}

void StudyActivity::saveResumeState() const {
  char path[80];
  std::snprintf(path, sizeof(path), "%s/.resume", deckDir_);
  if (view_ != View::Card) {
    // Nothing open worth resuming, and a stale record would otherwise outlive
    // the card it names.
    Storage.remove(path);
    return;
  }
  uint8_t bytes[study::kResumeRecordBytes];
  study::writeResumeRecord(bytes, card_.ankiCardId, static_cast<int32_t>(currentIndex_), face_ == Face::Answer ? 1 : 0);
  HalFile file;
  if (!Storage.openFileForWrite("STUDY", path, file)) return;
  file.write(bytes, sizeof(bytes));
}

int64_t StudyActivity::cardIdAt(const int index) {
  if (index < 0 || index >= deck_.noteCount()) return 0;
  // ankiCardId is the first field of the 32-byte record (StudyDeck.h).
  uint8_t record[study::kCardRecordSize];
  if (!cardFile_.read(static_cast<uint32_t>(index) * study::kCardRecordSize, record, sizeof(record))) return 0;
  int64_t id;
  std::memcpy(&id, record, sizeof(id));
  return id;
}

void StudyActivity::armResume() {
  resumeIndex_ = -1;
  char path[80];
  std::snprintf(path, sizeof(path), "%s/.resume", deckDir_);
  HalFile file;
  if (!Storage.openFileForRead("STUDY", path, file)) return;
  uint8_t bytes[study::kResumeRecordBytes];
  if (file.read(bytes, sizeof(bytes)) != static_cast<int>(sizeof(bytes))) return;
  study::ResumeRecord record;
  if (!study::parseResumeRecord(bytes, sizeof(bytes), deck_.noteCount(), record)) return;
  resumeIndex_ = study::resolveResumeIndex(record, deck_.noteCount(), [this](int i) { return cardIdAt(i); });
  resumeFace_ = record.face == 1 ? Face::Answer : Face::Question;
}

bool StudyActivity::openDeck() {
  const std::string dir = std::string(deckDir_) + "/";
  if (!metaFile_.open(dir + "meta.dat") || !deckFile_.open(dir + "deck.dat") || !cardFile_.open(dir + "cards.dat")) {
    return false;
  }
  revlogFile_.open(dir + "revlog.dat", true);
  if (imageFile_.open(dir + "images.dat")) images_.open(imageFile_);
  return deck_.openMeta(metaFile_) && deck_.openDeck(deckFile_);
}

void StudyActivity::buildQueue() {
  queueCount_ = 0;
  queuePos_ = 0;
  dueTotal_ = 0;
  newTotal_ = 0;
  latestReviewDay_ = -1;
  for (int& day : forecast_) day = 0;

  // Read cards.dat in chunks rather than record by record: 5001 records is
  // 5001 seeks otherwise, against a file that is only 156KB.
  constexpr int kChunkRecords = 64;
  uint8_t chunk[kChunkRecords * study::kCardRecordSize];
  const int total = deck_.noteCount();
  const int minute = nowMinute();

  // Counting and queueing are separate passes over the same read, because they
  // stop at different points. The queue fills to the day's limit and to what
  // the session can hold; the counts and the forecast must see *every* record
  // or the screen lies -- "256 DUE" was the queue cap, not the backlog, and
  // the forecast panel was drawn from whatever the first 256 records happened
  // to contain.
  int dueSeen = 0;
  int newSeen = 0;
  for (int base = 0; base < total; base += kChunkRecords) {
    const int count = (total - base) < kChunkRecords ? (total - base) : kChunkRecords;
    const uint32_t bytes = static_cast<uint32_t>(count) * study::kCardRecordSize;
    if (!cardFile_.read(static_cast<uint32_t>(base) * study::kCardRecordSize, chunk, bytes)) break;

    for (int i = 0; i < count; ++i) {
      const uint8_t* record = chunk + i * study::kCardRecordSize;
      study::CardState probe;
      std::memcpy(&probe.dueDay, record + 16, sizeof(probe.dueDay));
      probe.state = record[28];
      probe.dueMinute = static_cast<uint16_t>(record[30] | (record[31] << 8));
      // Every card, suspended ones included: the latest review anywhere in
      // the deck is the floor under today (study::clockBehindDeck).
      int32_t lastReview = -1;
      std::memcpy(&lastReview, record + 20, sizeof(lastReview));
      if (lastReview > latestReviewDay_) latestReviewDay_ = lastReview;

      if (probe.state == static_cast<uint8_t>(study::State::Suspended)) continue;
      if (probe.state == static_cast<uint8_t>(study::State::New)) {
        ++newSeen;
        continue;
      }
      // The forecast panel's data, from the pass that is already reading every
      // record. Anything overdue piles onto today, which is what the user is
      // actually looking at when they open the app.
      const int offset = probe.dueDay - today_;
      if (offset < studyui::kForecastDays) forecast_[offset < 0 ? 0 : offset] += 1;
      if (study::Scheduler::isDue(probe, today_, minute)) ++dueSeen;
    }
  }
  // What the deck screen promises has to be what a session will actually
  // give you, so the same daily limits the queue enforces are applied here.
  // Uncapped, home advertised every available card while the queue handed out
  // only the day's allowance: a deck with 10 due and 23 new under a 20/day
  // limit said 33 TO GO and then finished after 30, and three cards the user
  // was promised vanished with no explanation. For a flashcard app that reads
  // as losing their work, which is the one thing it cannot look like.
  //
  // Anki's own deck list shows the capped counts for the same reason, and this
  // app follows Anki's scheduling semantics everywhere else.
  const int dueCap = deck_.meta().reviewsPerDay;
  const int newCap = deck_.meta().newPerDay;
  dueTotal_ = dueSeen < dueCap ? dueSeen : dueCap;
  newTotal_ = newSeen < newCap ? newSeen : newCap;
  // The queue itself is bounded too, and reviews are taken before new, so a
  // backlog past the queue's size eats into what new cards can be promised.
  if (dueTotal_ > kMaxQueue) dueTotal_ = kMaxQueue;
  if (dueTotal_ + newTotal_ > kMaxQueue) newTotal_ = kMaxQueue - dueTotal_;

  // Now fill the queue itself. Reviews before new is Anki's order and the one
  // that matters: new cards first means the backlog never shrinks.
  for (int pass = 0; pass < 2; ++pass) {
    const int limit = (pass == 0) ? deck_.meta().reviewsPerDay : deck_.meta().newPerDay;
    int taken = 0;
    for (int base = 0; base < total && queueCount_ < kMaxQueue && taken < limit; base += kChunkRecords) {
      const int count = (total - base) < kChunkRecords ? (total - base) : kChunkRecords;
      const uint32_t bytes = static_cast<uint32_t>(count) * study::kCardRecordSize;
      if (!cardFile_.read(static_cast<uint32_t>(base) * study::kCardRecordSize, chunk, bytes)) break;

      for (int i = 0; i < count && queueCount_ < kMaxQueue && taken < limit; ++i) {
        const uint8_t* record = chunk + i * study::kCardRecordSize;
        study::CardState probe;
        std::memcpy(&probe.dueDay, record + 16, sizeof(probe.dueDay));
        probe.state = record[28];
        probe.dueMinute = static_cast<uint16_t>(record[30] | (record[31] << 8));

        if (probe.state == static_cast<uint8_t>(study::State::Suspended)) continue;
        const bool isNew = probe.state == static_cast<uint8_t>(study::State::New);
        if (pass == 0 && (isNew || !study::Scheduler::isDue(probe, today_, minute))) continue;
        if (pass == 1 && !isNew) continue;

        // A card in its steps comes back from there.
        if (inSteps(base + i)) continue;
        queue_[queueCount_++] = base + i;
        ++taken;
      }
    }
  }
  otherWaiting_ = 0;
  for (int i = 0; i < deckCount_; ++i) {
    if (i == deckIndex_) continue;
    otherWaiting_ += countWaitingIn(deckNames_[i]);
  }
  if (study::clockBehindDeck(today_, latestReviewDay_)) {
  }
}

bool StudyActivity::inSteps(const int index) const {
  for (int i = 0; i < learningCount_; ++i) {
    if (learning_[i].index == index) return true;
  }
  return false;
}

bool StudyActivity::takeNext() {
  const int minute = nowMinute();

  // A card whose step has elapsed comes first: that is the whole point of a
  // one-minute step, and letting the main queue run first would turn every
  // learning step into "at the end of the session".
  int best = -1;
  for (int i = 0; i < learningCount_; ++i) {
    study::CardState probe;
    probe.state = static_cast<uint8_t>(study::State::Learning);
    probe.dueDay = learning_[i].dueDay;
    probe.dueMinute = static_cast<uint16_t>(learning_[i].dueMinute);
    if (study::Scheduler::isDue(probe, today_, minute)) {
      best = i;
      break;
    }
  }

  // Nothing ripe: take from the main queue. The card left open last time
  // goes first, once, and only if the scheduler put it in this queue (it is
  // still due, or still new and within the day's allowance); a card the
  // queue does not hold is not resumed, whatever the record says. A ripe
  // step above outranks it, as it outranks everything.
  if (best < 0 && queuePos_ < queueCount_) {
    if (resumeIndex_ >= 0) {
      for (int i = queuePos_; i < queueCount_; ++i) {
        if (queue_[i] != resumeIndex_) continue;
        queue_[i] = queue_[queuePos_];
        queue_[queuePos_] = resumeIndex_;
        break;
      }
    }
    currentIndex_ = queue_[queuePos_++];
    took_ = Took::Queue;
    const bool ok = loadCurrent();
    // loadCurrent() lands on the question face; the saved face is reapplied
    // for the resumed card and for no other.
    if (ok && currentIndex_ == resumeIndex_) face_ = resumeFace_;
    resumeIndex_ = -1;
    return ok;
  }

  // Main queue empty and something is still in a step: show the one closest to
  // due rather than making the user wait out a ten-minute timer holding a
  // device that cannot notify them.
  if (best < 0 && learningCount_ > 0) {
    best = 0;
    for (int i = 1; i < learningCount_; ++i) {
      const bool earlier =
          learning_[i].dueDay < learning_[best].dueDay ||
          (learning_[i].dueDay == learning_[best].dueDay && learning_[i].dueMinute < learning_[best].dueMinute);
      if (earlier) best = i;
    }
  }
  if (best < 0) {
    took_ = Took::Nothing;
    return false;
  }

  currentIndex_ = learning_[best].index;
  learning_[best] = learning_[--learningCount_];
  took_ = Took::Learning;
  return loadCurrent();
}

bool StudyActivity::loadCurrent() {
  if (currentIndex_ < 0) return false;
  if (!deck_.loadNote(deckFile_, currentIndex_, note_)) return false;
  if (!deck_.loadCard(cardFile_, currentIndex_, card_)) return false;

  face_ = Face::Question;
  cardPage_ = 0;
  cardPages_ = 1;
  cardStartPage_ = 0;

  // The face changes per card, so that the reader does not settle into one
  // typeface and find the others hard.
  // The roll is over the families the card actually has (probed at onEnter),
  // not all six names: rolling an absent one and walking forward would favour
  // whichever family follows the gaps. loadPreferred stays as the fallback for
  // a family that is present but will not load -- a corrupt file, mid-copy.
  const int present = fonts_.presentCount();
  if (present > 0) {
    const int pick = fonts_.presentFamily(static_cast<int>(nextRandom(shuffle_) % static_cast<uint32_t>(present)));
    fontsReady_ = fonts_.load(pick) || fonts_.loadPreferred(pick) >= 0;
  } else {
    fontsReady_ = false;  // no families at all: the built-in face draws everything
  }
  image_ = study::ImageRef{};
  if (images_.ready()) {
    image_ = images_.at(imageFile_, currentIndex_);
  }

  placeFocus();
  scheduler_.preview(card_, today_, nowMinute(), preview_);
  return true;
}

bool StudyActivity::persist(const int index, const study::CardState& card, const study::Rating rating,
                            const study::Outcome& outcome, uint32_t& revlogOffset, bool& written) {
  revlogOffset = 0;
  written = false;
  bool ok = deck_.storeCard(cardFile_, index, outcome.card);
  if (!ok)
  // revlog.dat is append-only and never rewritten: it is what deck_to_anki.py
  // replays back into the collection, and what FSRS optimisation would retrain
  // from.
  if (!revlogFile_.isOpen()) {
    // The one file in a deck that has to be CREATED rather than opened, so on
    // a full or failing card it is the one that fails while the others open.
    // Going on would give a session whose answers never reach Anki. Failing here lights the banner the deck screen already has.
    return false;
  }
  {
    uint8_t record[32] = {};
    const int64_t nowS = clockNow();
    if (clockUntrusted()) {
      // No clock yet (a flat battery clears the RTC; joining Wi-Fi sets it),
      // or one months behind the deck. A review logged now is stamped with
      // that date, and deck_to_anki replays it straight into the real
      // collection as the card's last review. Refusing the record loses one
      // answer; writing it corrupts the user's own scheduling history.
      return false;
    }
    const int64_t nowMs = nowS * 1000;
    const int16_t elapsed = static_cast<int16_t>(card.lastReviewDay < 0 ? 0 : today_ - card.lastReviewDay);
    const int32_t interval = outcome.intervalDays > 0 ? outcome.intervalDays : -outcome.delayMinutes * 60;
    std::memcpy(record, &card.ankiCardId, 8);
    std::memcpy(record + 8, &nowMs, 8);
    record[16] = static_cast<uint8_t>(rating);
    record[17] = card.state;  // the state the card was in *before* the review
    std::memcpy(record + 18, &elapsed, 2);
    std::memcpy(record + 20, &interval, 4);
    // tookMs is left zero: nothing here times the user, and inventing a
    // plausible number would poison the data Anki reimports.
    // Append on the record grid, never after a half-written tail. A power cut
    // or an unclean eject can leave revlog.dat a non-multiple of the record
    // size; appending at that length puts every later record off-grid, so the
    // reviews either side of the seam are unreadable by anything that walks
    // the file in strides -- the reader's own stats and the
    // computer's sync alike. Overwriting the partial tail loses only the
    // record that was already incomplete.
    uint32_t at = static_cast<uint32_t>(revlogFile_.size());
    const uint32_t stray = at % study::kRevlogRecordBytes;
    if (stray != 0) {
      at -= stray;
    }
    if (!revlogFile_.write(at, record, sizeof(record))) {
      ok = false;
    } else {
      revlogOffset = at;
      written = true;
    }
  }
  return ok;
}

void StudyActivity::grade(const study::Rating rating) {
  const study::Outcome outcome = scheduler_.answer(card_, rating, today_, nowMinute());

  // Everything undo needs, taken before anything moves. card_ is the state as
  // it was *before* the answer, which is exactly what putting it back means.
  undo_ = Undo{};
  undo_.index = currentIndex_;
  undo_.before = card_;
  undo_.reviewed = reviewedThisSession_;
  undo_.again = againThisSession_;

  if (!persist(currentIndex_, card_, rating, outcome, undo_.revlogOffset, undo_.revlogWritten)) writeFailed_ = true;
  ++reviewedThisSession_;
  if (rating == study::Rating::Again) ++againThisSession_;


  // Still inside a step list: it comes back before the session ends.
  if (outcome.delayMinutes > 0 && learningCount_ < kMaxLearning) {
    learning_[learningCount_++] = {currentIndex_, outcome.card.dueDay, outcome.card.dueMinute};
    undo_.enteredLearning = true;
  }

  const bool more = takeNext();
  undo_.took = took_;
  // Only offer to take it back while the card view is up. Once the session is
  // over the deck screen is showing, and giving that screen a control it does
  // not otherwise need is a bigger change than the one card it would rescue.
  undo_.valid = more;
  if (!more) {
    // Recount before showing the deck screen: dueTotal_/newTotal_ are from
    // session start, and "45 TO GO" over a finished session reads as a broken
    // counter. With zero waiting and reviewedThisSession_ intact, the screen's
    // DONE state -- which was unreachable while this recount was missing --
    // finally renders.
    buildQueue();
    refreshStats();
    view_ = View::Deck;
    retro::focusAt(0, 0);
  }
  requestUpdate();
}

void StudyActivity::undo() {
  if (!undo_.valid) return;

  // Put the card that is on screen back where takeNext() found it, before the
  // undone one displaces it. Nothing has been written for it, so its stored
  // state is still right and the step list can be rebuilt from it.
  switch (undo_.took) {
    case Took::Queue:
      if (queuePos_ > 0) --queuePos_;
      break;
    case Took::Learning:
      if (learningCount_ < kMaxLearning) {
        learning_[learningCount_++] = {currentIndex_, card_.dueDay, static_cast<int>(card_.dueMinute)};
      }
      break;
    case Took::Nothing:
      break;
  }

  // If grading pushed the undone card into a step, take it out again. Search by
  // index rather than trusting a position: takeNext() fills the hole it makes
  // with the last entry, so the one added here may have moved since.
  if (undo_.enteredLearning) {
    for (int i = 0; i < learningCount_; ++i) {
      if (learning_[i].index != undo_.index) continue;
      learning_[i] = learning_[--learningCount_];
      break;
    }
  }

  if (!deck_.storeCard(cardFile_, undo_.index, undo_.before)) {
    writeFailed_ = true;
  }

  // The review itself is struck out rather than removed: revlog.dat is
  // append-only by design, and shrinking it would mean reaching past HalFile
  // into SdFat. Every reader skips a voided record. See StudyStats.h.
  if (undo_.revlogWritten && revlogFile_.isOpen()) {
    uint8_t flags = study::kRevlogVoided;
    const uint32_t at = undo_.revlogOffset + study::kRevlogFlagsOffset;
    if (!revlogFile_.write(at, &flags, 1)) {
      writeFailed_ = true;
    }
  }

  reviewedThisSession_ = undo_.reviewed;
  againThisSession_ = undo_.again;

  // If this ever goes wrong it goes wrong quietly -- a card silently duplicated
  // in the step list, or a queue cursor off by one -- so say what moved.

  currentIndex_ = undo_.index;
  const bool loaded = loadCurrent();
  if (loaded) {
    // Back on the answer, not the question: the user is here to change a grade,
    // and making them reveal the card again would be a step they did not ask
    // for.
    face_ = Face::Answer;
    cardPage_ = study::kAnswerStartPage;
    cardPages_ = 1;
    cardStartPage_ = 0;
    placeFocus();
  } else {
    // The card came back off the deck a moment ago, so this means the card has
    // gone away underneath us. Fall back to the deck screen rather than leave a
    // stale card on screen that grading would apply to the wrong index.
    refreshStats();
    view_ = View::Deck;
  }

  // One level. A second undo would need the state before the previous review,
  // which was not kept.
  undo_ = Undo{};
  requestUpdate();
}

// On a reader worked by its keys the frame starts on the likeliest answer:
// SHOW ANSWER, then GOOD.
void StudyActivity::placeFocus() {
  const int width = renderer.getScreenWidth();
  retro::focusAt(width * 5 / 8, renderer.getScreenHeight() - kFooterHeight / 2);
}

void StudyActivity::loop() {
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    if (view_ == View::Image) {
      view_ = View::Card;
    } else if (view_ == View::Card) {
      // Back to the deck screen, recounted with what was just answered.
      saveResumeState();
      buildQueue();
      refreshStats();
      armResume();
      undo_ = Undo{};
      view_ = View::Deck;
      retro::focusAt(0, 0);
    } else {
      shelf::leave(renderer, mappedInput);
      return;
    }
    requestUpdate();
    return;
  }
  if (view_ == View::Card) {
    // The page keys and a vertical swipe turn a long card's pages, and the
    // keys show the answer from the question's last page.
    const MappedInputManager::SwipeDir swipe = mappedInput.wasSwipe();
    if (mappedInput.wasReleased(MappedInputManager::Button::PageForward)) {
      applyCardInput(study::CardInput::KeyNext);
      return;
    }
    if (mappedInput.wasReleased(MappedInputManager::Button::PageBack)) {
      applyCardInput(study::CardInput::KeyPrevious);
      return;
    }
    if (swipe == MappedInputManager::SwipeDir::Up) {
      applyCardInput(study::CardInput::SwipeNext);
      return;
    }
    if (swipe == MappedInputManager::SwipeDir::Down) {
      applyCardInput(study::CardInput::SwipePrevious);
      return;
    }
  }
  int tapX = 0;
  int tapY = 0;
  if (!mappedInput.wasScreenTapped(tapX, tapY)) return;

  if (view_ == View::Deck) {
    fui::InputSnapshot input;
    input.touchReleased = true;
    input.touchX = static_cast<int16_t>(tapX);
    input.touchY = static_cast<int16_t>(tapY);
    routeAction(interactions_.route(input));
    return;
  }
  if (view_ == View::Image) {
    view_ = View::Card;
    requestUpdate();
    return;
  }
  if (view_ != View::Card) return;

  // Which region the tap is in; what that means on this face is
  // routeCardInput's, in StudyPaging.h.
  const Rect body = cardBody();
  const int footerTop = body.y + body.height;
  if (tapY >= footerTop) {
    // The division that drew the cells.
    const int width = renderer.getScreenWidth();
    applyCardInput(study::CardInput::Footer, width > 0 ? tapX * 4 / width : 0);
    return;
  }
  study::CardInput input = study::CardInput::Body;
  if (cardPages_ > 1) {
    const studyui::CardPagerLayout pager =
        studyui::cardPagerLayout(fui::makeRect(body.x, body.y, body.width, body.height));
    switch (studyui::cardPagerHit(pager, tapX, tapY)) {
      case studyui::CardPagerHit::Previous:
        input = study::CardInput::PagerPrevious;
        break;
      case studyui::CardPagerHit::Next:
        input = study::CardInput::PagerNext;
        break;
      case studyui::CardPagerHit::Between:
        input = study::CardInput::Pager;
        break;
      case studyui::CardPagerHit::Outside:
        break;
    }
  }
  applyCardInput(input);
}

void StudyActivity::applyCardInput(const study::CardInput input, const int footerSlot) {
  study::CardView view;
  view.answer = face_ == Face::Answer;
  view.page = study::resolveCardPage(cardPage_, cardStartPage_, cardPages_);
  view.pages = cardPages_;
  view.canUndo = undo_.valid;
  view.hasPhoto = cardHasImage();
  const study::CardOutcome out = study::routeCardInput(view, input, footerSlot);
  switch (out.action) {
    case study::CardAction::None:
      return;
    case study::CardAction::Turn:
      cardPage_ = out.page;
      requestUpdate();
      return;
    case study::CardAction::Reveal:
      face_ = Face::Answer;
      // Opened where the answer's own text begins, which the answer's paint
      // finds. Until then it has one page: a second press that lands first
      // must not page through the question's count.
      cardPage_ = study::kAnswerStartPage;
      cardPages_ = 1;
      cardStartPage_ = 0;
      placeFocus();
      requestUpdate();
      return;
    case study::CardAction::Undo:
      undo();
      return;
    case study::CardAction::Grade:
      grade(static_cast<study::Rating>(out.rating));
      return;
    case study::CardAction::Photo:
      view_ = View::Image;
      requestUpdate();
      return;
  }
}

int StudyActivity::drawWrapped(const int fontId, const int y, const int maxWidth, const char* text,
                               const bool measureOnly) const {
  return drawWrappedMarked(fontId, y, maxWidth, text, 0, 0, measureOnly);
}

int StudyActivity::drawWrappedUnderlined(const int fontId, const int y, const int maxWidth, const char* text,
                                         const int spanStart, const int spanLength, const bool measureOnly) const {
  return drawWrappedMarked(fontId, y, maxWidth, text, spanStart, spanLength, measureOnly);
}

int StudyActivity::drawWrappedMarked(const int fontId, const int y, const int maxWidth, const char* text,
                                     const int spanStart, const int spanLength, const bool measureOnly) const {
  // The two buffers are the caller's so nothing here allocates and the sizes
  // stay visible next to the stack budget they count against.
  char line[kLineBytes];
  char scratch[kLineBytes];
  // Zero unless this deck shipped a furigana cut, in which case the readings
  // are drawn above their base rather than lost.
  const int rubyFontId = fontsReady_ ? fonts_.rubyFontId() : 0;
  return study::drawWrappedMarked(fonts_, fontId, y, maxWidth, text, spanStart, spanLength, measureOnly, line,
                                  kLineBytes, scratch, rubyFontId, clipBottom_, &clipped_, &textFlow_);
}

bool StudyActivity::fitsAsDrawn(const int fontId, const char* text, const int maxWidth) const {
  // A face without some of the letters gives way to the reader's own, unless
  // the reader's could not draw the rest.
  if (!fonts_.covers(fontId, text) && !ownScript(text)) return false;
  char buffer[kLineBytes];
  return study::fitsAsDrawn(
      fontId, text, maxWidth, [&](const int f, const char* run) { return fonts_.getTextWidth(f, run); }, buffer,
      kLineBytes);
}

int StudyActivity::fieldFont(const int fontId, const char* text, const int maxWidth) const {
  if (fontsReady_ && ownScript(text)) {
    for (const int face : {fonts_.sentenceFontId(), fonts_.rubyFontId()}) {
      if (face != 0 && fonts_.covers(face, text) && fitsAsDrawn(face, text, maxWidth)) return face;
    }
  }
  return sized(fontId);
}

int StudyActivity::layoutClozeCard(const Rect& body, const bool measureOnly) {
  const int maxWidth = renderer.getScreenWidth() - 2 * toybox::kMargin;
  const bool answer = face_ == Face::Answer;
  // A cloze card is a sentence with a hole in it, so it is drawn in the
  // sentence face at sentence size -- not the headword face, which is built
  // as large as a deck's longest single word and would fit about four words
  // of a cloze paragraph on the screen.
  int textFont = fontsReady_ ? fonts_.sentenceFontId() : kMeaningFontId;
  const char* question = note_.field(study::Field::ClozeQuestion);
  const char* revealed = note_.field(study::Field::Sentence);
  const char* shown = answer ? revealed : question;

  // Trusted per card, like the vocabulary face: a deck's custom font is often
  // subset to the words it was built from, and a cloze card carries whole
  // sentences of surrounding text it was never measured against. Both faces
  // are checked, so revealing the answer cannot change the typeface.
  if (fontsReady_ && (!fitsAsDrawn(textFont, question, maxWidth) ||
                      (*revealed != '\0' && !fitsAsDrawn(textFont, revealed, maxWidth)))) {
    textFont = kMeaningFontId;
  }

  int y = body.y + kCardInset;
  if (answer) {
    // The span the converter recorded over the revealed text. Anki paints it;
    // here it is underlined, which is the only mark this panel has that does
    // not cost a second font.
    y = drawWrappedUnderlined(sized(textFont), y, maxWidth, revealed, note_.emphasisOffset(), note_.emphasisLength(),
                              measureOnly);
    // Back Extra, under a hairline, in the same relationship the vocabulary
    // face gives the example sentence: the same rule, so the two card kinds
    // read as one app.
    if (!note_.empty(study::Field::Meaning)) {
      y += 20;
      fieldRule(y, measureOnly);
      y += 20;
      y = drawWrapped(fieldFont(kMeaningFontId, note_.field(study::Field::Meaning), maxWidth), y, maxWidth,
                    note_.field(study::Field::Meaning), measureOnly);
    }
  } else {
    y = drawWrapped(sized(textFont), y, maxWidth, shown, measureOnly);
  }
  return y;
}

void StudyActivity::drawCard(const Rect& body) {
  // Fit before drawing. A face is laid out at the built-in sizes it asks for
  // and, while it would run past the foot of the body or holds a word wider
  // than a line, again one built-in size smaller, down to the smallest. A face still
  // longer than that is read a page at a time.
  //
  // A cloze note has no headword and no example sentence; everything in the
  // vocabulary face reads those two fields. Dispatched here rather than inside
  // each block so there is one place that says which kind of card this is.
  const auto layout = [&](const Rect& area, const bool measureOnly) {
    textFlow_.marking = false;
    textFlow_.markPage = -1;
    return note_.isCloze() ? layoutClozeCard(area, measureOnly) : layoutVocabCard(area, measureOnly);
  };
  const int bottom = body.y + body.height - toybox::kMargin;
  textFlow_ = study::TextFlow{};
  int end = 0;
  // The step is chosen exactly as it always was, by the y a layout returns.
  for (fontStep_ = 0;; ++fontStep_) {
    textFlow_.overlong = false;
    textFlow_.lineEnd = 0;
    end = layout(body, true);
    if ((end <= bottom && !textFlow_.overlong) || fontStep_ == kMaxFontStep) break;
  }
  if (textFlow_.overlong) {
    // A word wider than a line even in the smallest font is broken at the width.
    textFlow_.breakLong = true;
    textFlow_.lineEnd = 0;
    layout(body, true);
  }

  // Longer than the body even so -- by its lines; the gaps a layout leaves
  // after empty fields fitted before and still do: the pager takes the foot
  // of the body, and the face flows onto as many pages of what is left as it
  // needs.
  Rect area = body;
  int foot = bottom;
  int pages = 1;
  if (textFlow_.lineEnd > bottom) {
    area.height = body.height - studyui::kCardPagerBand;
    foot = area.y + area.height - kPagerClearance;
    textFlow_.pages.top = body.y + kCardInset;
    textFlow_.pages.height = foot - textFlow_.pages.top;
    layout(area, true);
    // Whether the answer follows its question or opens its own page is known
    // only once the face is measured; a break moves every later line, so the
    // face is measured again before its pages are counted.
    textFlow_.settleMarkBreak();
    if (textFlow_.breakAtMark) {
      textFlow_.pages.last = -1;
      textFlow_.pages.rule = -1;
      textFlow_.lineEnd = 0;
      layout(area, true);
    }
    pages = textFlow_.pages.count();
    if (pages <= 1) {
      textFlow_.pages = study::TextPages{};
      area = body;
      foot = bottom;
      pages = 1;
    }
  }
  // Where the answer's own text begins: the page a reveal opens on. A
  // question, a cloze answer and a face that fits all start on page 1.
  const int start = pages > 1 && textFlow_.markPage > 0 ? textFlow_.markPage : 0;
  // Stored once, never as a passing 1: the loop task routes keys and taps
  // by these while this paint runs.
  cardPages_ = pages;
  cardStartPage_ = start;
  textFlow_.pages.total = pages;
  // Read, never written back: the loop task owns cardPage_, and a page turn
  // that lands while this paint runs must survive it. The loop resolves the
  // held page the same way, so the page drawn is the page routed from.
  const int page = study::resolveCardPage(cardPage_, start, pages);
  textFlow_.pages.selected = page;
  textFlow_.pages.last = -1;
  textFlow_.pages.rule = -1;

  clipBottom_ = foot;
  clipped_ = false;
  layout(area, false);
  clipBottom_ = INT_MAX;
  if (clipped_) {
    // Only a line taller than a whole page can still be cut: the mark says so
    // rather than letting it print over the pager or the grading buttons.
    // The built-in face has the ellipsis; the toybox cuts do not.
    const char* more = "\xe2\x80\xa6";
    const int width = renderer.getTextWidth(kMeaningFontId, more);
    renderer.drawText(kMeaningFontId, (renderer.getScreenWidth() - width) / 2,
                      foot - renderer.getTextHeight(kMeaningFontId), more, true);
  }
  if (pages > 1) {
    fui::GfxRendererTarget target = toybox::makeTarget(renderer);
    const studyui::CardPagerLayout pager =
        studyui::cardPagerLayout(fui::makeRect(body.x, body.y, body.width, body.height));
    studyui::drawCardPager(target, pager, page, pages);
    if (page > 0) retro::spot(pager.previous);
    if (page < pages - 1) retro::spot(pager.next);
  }
}

void StudyActivity::fieldRule(const int y, const bool measureOnly) {
  if (textFlow_.pages.paging()) {
    textFlow_.pages.rule = y;
    return;
  }
  if (!measureOnly) toybox::rule(renderer, y, toybox::kHairline);
}

Rect StudyActivity::cardBody() const {
  const int footerTop = renderer.getScreenHeight() - kFooterHeight;
  return Rect{0, toybox::kChromeHeight, renderer.getScreenWidth(), footerTop - toybox::kChromeHeight};
}

int StudyActivity::sized(const int fontId) const {
  for (int i = 0; i < kLatinSteps; ++i) {
    if (kLatinLadder[i] == fontId) {
      const int stepped = i + fontStep_;
      return kLatinLadder[stepped < kLatinSteps ? stepped : kLatinSteps - 1];
    }
  }
  return fontId;
}

int StudyActivity::layoutVocabCard(const Rect& body, const bool measureOnly) {
  const int maxWidth = renderer.getScreenWidth() - 2 * toybox::kMargin;
  int headwordFont = fontsReady_ ? fonts_.headwordFontId() : kReadingFontId;
  int sentenceFont = fontsReady_ ? fonts_.sentenceFontId() : kMeaningFontId;
  const bool answer = face_ == Face::Answer;

  // Trust the face per card, not per install. A custom face that cannot draw a
  // single character of this text would leave the card blank -- a missing glyph
  // simply is not painted -- and stale or mis-built fonts on a card are a
  // normal state of someone setting up. Measured width zero means nothing would
  // have appeared; the built-in face always has something to say.
  if (fontsReady_) {
    const char* headwordText = note_.field(study::Field::Headword);
    if (*headwordText != '\0' && !fitsAsDrawn(headwordFont, headwordText, maxWidth)) {
      headwordFont = kReadingFontId;
    }
    const char* sentenceText = note_.field(study::Field::Sentence);
    if (*sentenceText != '\0' && !fitsAsDrawn(sentenceFont, sentenceText, maxWidth)) {
      sentenceFont = kMeaningFontId;
    }
  }

  // Anchored, not centred: a block floating with equal
  // slack above and below reads as unresolved, so the word hangs from the
  // header and the footer is pinned to the bottom, leaving the slack as one
  // deliberate zone -- which is where the sentence image will go when it lands.
  // The theme's header is 13px taller than the one this screen used to assume,
  // and the tallest card had nine pixels spare -- so the inset gives that back.
  int y = body.y + kCardInset;

  y = drawWrapped(sized(headwordFont), y, maxWidth, note_.field(study::Field::Headword), measureOnly);
  // The answer's own text starts below the word, and the page its first line
  // lands on is where a reveal opens (drawCard). It starts a new page only
  // when the question above it already ran past one (StudyText.h TextFlow).
  // A field the question face also showed is drawn unmarked, so the mark
  // cannot land on it.
  textFlow_.marking = answer;
  if (answer) {
    y += 6;
    y = drawWrapped(fieldFont(kReadingFontId, note_.field(study::Field::Reading), maxWidth), y, maxWidth,
                    note_.field(study::Field::Reading), measureOnly);
    y += 2;
    y = drawWrapped(fieldFont(kMeaningFontId, note_.field(study::Field::Meaning), maxWidth), y, maxWidth,
                    note_.field(study::Field::Meaning), measureOnly);
    y = drawWrapped(fieldFont(kSmallFontId, note_.field(study::Field::PartOfSpeech), maxWidth), y, maxWidth,
                    note_.field(study::Field::PartOfSpeech), measureOnly);
  }

  // The sentence follows the deck's own habit: an HSK card wants it in front of
  // you while you read, a vocabulary card wants it kept back with the answer it
  // half gives away. Both used to show it on the question face.
  if (!note_.empty(study::Field::Sentence) && (answer || deck_.meta().sentenceOnQuestion)) {
    // The rule, as the Anki template has it: the word above, the sentence it
    // lives in below. Hairline against the footer's kRule, so the two dividers
    // read as different weights rather than competing.
    y += 20;
    fieldRule(y, measureOnly);
    y += 20;
    // Underlined only on the answer face: on the question face the emphasis
    // is over the very word being asked for, and drawing it there points at
    // the answer.
    if (answer) {
      textFlow_.marking = !deck_.meta().sentenceOnQuestion;
      y = drawWrappedUnderlined(sized(sentenceFont), y, maxWidth, note_.field(study::Field::Sentence),
                                note_.emphasisOffset(), note_.emphasisLength(), measureOnly);
      textFlow_.marking = true;
    } else {
      y = drawWrapped(sized(sentenceFont), y, maxWidth, note_.field(study::Field::Sentence), measureOnly);
    }
    if (answer) {
      y += 6;
      y = drawWrapped(fieldFont(kMeaningFontId, note_.field(study::Field::SentenceReading), maxWidth), y, maxWidth,
                    note_.field(study::Field::SentenceReading), measureOnly);
      y += 2;
      y = drawWrapped(fieldFont(kMeaningFontId, note_.field(study::Field::SentenceMeaning), maxWidth), y, maxWidth,
                    note_.field(study::Field::SentenceMeaning), measureOnly);
    }
  }

  if (answer && !measureOnly) {
    // The card's own record, anchored to the bottom of the body rather than
    // left to float after the sentence. With the content anchored under the
    // header and the footer pinned below, this is the third anchor that turns
    // the leftover space into a composition instead of a gap.
    //
    // It is information, not decoration: how often you have seen this card and
    // how often you have lost it is exactly what you want when deciding
    // between Hard and Good, and it is the one thing on screen that is yours.
    char record[64];
    const study::Memory memory = card_.memory();
    if (memory.learned) {
      char interval[16];
      study::formatDelay(0, fsrs_.intervalDays(memory), interval, sizeof(interval));
      std::snprintf(record, sizeof(record), "SEEN %u   LAPSED %u   NOW %s", card_.reps, card_.lapses, interval);
    } else {
      std::snprintf(record, sizeof(record), "NEW CARD");
    }
    const int recordWidth = renderer.getTextWidth(kSmallFontId, record);
    const int recordY = body.y + body.height - renderer.getTextHeight(kSmallFontId) - toybox::kMargin;
    // On a paged answer it goes on the last page, under what is left there.
    const study::TextPages& pages = textFlow_.pages;
    const bool lastPage = !pages.paging() || pages.selected == pages.total - 1;
    const int end = pages.paging() ? y - pages.selected * pages.height : y;
    // Only if it clears the sentence: a short card must not have its record
    // land on top of its own translation.
    if (lastPage && recordY > end + 12) {
      renderer.drawText(kSmallFontId, (renderer.getScreenWidth() - recordWidth) / 2, recordY, record, true);
    }
  }
  return y;
}

void StudyActivity::drawImage(const Rect& body) {
  if (!image_.valid()) return;
  const int left = body.x + (body.width - image_.width) / 2;
  const int top = body.y + (body.height - image_.height) / 2;
  uint8_t band[study::kImageBandBytes];
  for (int row = 0; row < image_.height;) {
    const int rows = images_.readBand(imageFile_, image_, row, band);
    if (rows <= 0) break;
    const int width = image_.stride * 8;
    dsn_bitmap(static_cast<int16_t>(left), static_cast<int16_t>(top + row), static_cast<int16_t>(width),
               static_cast<int16_t>(rows), band, static_cast<uint32_t>(image_.stride * rows),
               static_cast<uint16_t>(width), static_cast<uint16_t>(rows), 1, 0, DSN_COLOR_BLACK, 0);
    row += rows;
  }
}

void StudyActivity::drawFooter(const Rect& footer) {
  const int width = footer.width;
  renderer.fillRect(0, footer.y, width, toybox::kRule, true);
  const int inner = footer.y + toybox::kRule;
  const int innerHeight = footer.height - toybox::kRule;

  if (face_ == Face::Question) {
    // One control, named: a button is a region, and a
    // control that cannot act dims rather than disappears -- so the four cells
    // are not drawn empty here, they are replaced by the one thing that can
    // happen.
    //
    // Undo is the exception to that rule, and deliberately: it appears only
    // when there is a review to take back. A permanently visible UNDO would be
    // dead for the first card of every session and greyed for most of the rest,
    // which reads as a broken control rather than a resting one.
    if (undo_.valid) {
      // The same division that hit-tests it, so the line lands on the boundary
      // rather than near it.
      const int split = width / kUndoSlots;
      renderer.fillRect(split, inner, toybox::kHairline, innerHeight, true);
      retro::spot(fui::makeRect(0, inner, split, innerHeight));
      retro::spot(fui::makeRect(split, inner, width - split, innerHeight));
      const int undoWidth = renderer.getTextWidth(toybox::kUiFontId, "UNDO");
      drawLabel(toybox::kUiFontId, (split - undoWidth) / 2, inner, innerHeight, "UNDO");
      const int showWidth = renderer.getTextWidth(toybox::kUiFontId, "SHOW ANSWER");
      drawLabel(toybox::kUiFontId, split + (width - split - showWidth) / 2, inner, innerHeight,
                               "SHOW ANSWER");
      return;
    }
    retro::spot(fui::makeRect(0, inner, width, innerHeight));
    drawLabel(toybox::kUiFontId,
                             (width - renderer.getTextWidth(toybox::kUiFontId, "SHOW ANSWER")) / 2, inner, innerHeight,
                             "SHOW ANSWER");
    return;
  }

  static constexpr const char* kLabels[4] = {"AGAIN", "HARD", "GOOD", "EASY"};
  const int slot = width / 4;
  for (int i = 0; i < 4; ++i) {
    const int x = i * slot;
    retro::spot(fui::makeRect(x, inner, slot, innerHeight));
    if (i > 0) renderer.fillRect(x, inner, toybox::kHairline, innerHeight, true);

    char delay[16];
    study::formatDelay(preview_[i].delayMinutes, preview_[i].intervalDays, delay, sizeof(delay));
    const int delayWidth = renderer.getTextWidth(kSmallFontId, delay);
    renderer.drawText(kSmallFontId, x + (slot - delayWidth) / 2, inner + 14, delay, true);

    const int labelWidth = renderer.getTextWidth(toybox::kUiFontId, kLabels[i]);
    drawLabel(toybox::kUiFontId, x + (slot - labelWidth) / 2, inner + 48, innerHeight - 56,
                             kLabels[i]);
  }
}

void StudyActivity::drawLabel(const int fontId, const int x, const int y, const int height, const char* text) const {
  renderer.drawText(fontId, x, y + (height - renderer.getLineHeight(fontId)) / 2, text);
}

void StudyActivity::refreshStats() {
  stats_ = study::Stats{};
  if (revlogFile_.isOpen()) study::readStats(revlogFile_, today_, deck_.meta().collectionCreated, stats_);
}

// Streams another deck's cards.dat at the offsets buildQueue() uses, rather
// than opening that deck. Decks on one card come from one Anki collection, so
// the open deck's day number is theirs too.
int StudyActivity::countWaitingIn(const char* dirName) const {
  char path[96];
  std::snprintf(path, sizeof(path), "%s/%s/cards.dat", kStudyRoot, dirName);
  HalFile file;
  if (!Storage.openFileForRead("STUDY", path, file)) return 0;
  const uint32_t size = static_cast<uint32_t>(file.size());
  const int records = static_cast<int>(size / study::kCardRecordSize);
  int waiting = 0;
  constexpr int kChunk = 64;
  uint8_t buffer[kChunk * study::kCardRecordSize];
  for (int base = 0; base < records; base += kChunk) {
    const int count = (records - base) < kChunk ? (records - base) : kChunk;
    if (!file.seekSet(static_cast<uint32_t>(base) * study::kCardRecordSize)) break;
    if (file.read(buffer, static_cast<size_t>(count) * study::kCardRecordSize) !=
        static_cast<int>(count * study::kCardRecordSize)) {
      break;
    }
    for (int i = 0; i < count; ++i) {
      const uint8_t* record = buffer + i * study::kCardRecordSize;
      const uint8_t state = record[28];
      if (state == static_cast<uint8_t>(study::State::Suspended)) continue;
      if (state == static_cast<uint8_t>(study::State::New)) {
        ++waiting;
        continue;
      }
      int32_t dueDay = 0;
      std::memcpy(&dueDay, record + 16, sizeof(dueDay));
      if (dueDay <= today_) ++waiting;
    }
  }
  return waiting;
}

void StudyActivity::buildDeckModel(studyui::DeckModel& out) const {
  out.otherWaiting = otherWaiting_;
  out.name = deck_.meta().name;
  out.due = dueTotal_;
  out.fresh = newTotal_;
  out.total = deck_.noteCount();
  out.reviewed = reviewedThisSession_;
  out.recalled = reviewedThisSession_ - againThisSession_;
  out.forecast = forecast_;
  out.history = stats_.reviewsPerDay;
  out.streak = stats_.streak;
  out.retention = stats_.retention();
  out.lifetimeReviews = stats_.lifetimeReviews;
  out.deckIndex = deckIndex_;
  out.deckCount = deckCount_;
  out.sessionOver = (queueCount_ - queuePos_) + learningCount_ == 0;
  out.writeFailed = writeFailed_;
  out.clockUnset = clockUntrusted();
  out.decksOverCap = decksOverCap_;
}

void StudyActivity::routeAction(const fui::ActionEvent& event) {
  if (event.action != studyui::ActionStudy) return;
  if (event.value == 3) {
    switchDeck();
    return;
  }
  // Counted again: the day may have turned while this screen was up.
  today_ = study::dayNumber(deck_.meta(), clockNow());
  buildQueue();
  if (!clockUntrusted() && takeNext()) {
    // Only when a session starts, or a tap that finds nothing would wipe the
    // summary it lands back on.
    reviewedThisSession_ = 0;
    againThisSession_ = 0;
    view_ = View::Card;
  }
  requestUpdate();
}

void StudyActivity::render(RenderLock&&) {
  renderer.clearScreen();
  const int width = renderer.getScreenWidth();
  const int height = renderer.getScreenHeight();
  fui::GfxRendererTarget target = toybox::makeTarget(renderer);
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(target, target.deviceContext(), noInput, interactions_);
  toybox::Screen screen(frame);

  if (view_ == View::Deck) {
    studyui::DeckModel model;
    buildDeckModel(model);
    studyui::buildDeck(screen, model);
    renderer.displayBuffer();
    return;
  }

  char title[32] = "Study";
  if (view_ == View::Card || view_ == View::Image) {
    std::snprintf(title, sizeof(title), "%d LEFT", (queueCount_ - queuePos_) + learningCount_ + 1);
  }
  studyui::chrome(screen, title);

  if (view_ == View::NoDeck) {
    studyui::buildNoDeck(screen);
    renderer.displayBuffer();
    return;
  }

  // One control, one place: PHOTO on the answer, BACK on the photograph.
  if (view_ == View::Image || (face_ == Face::Answer && cardHasImage())) {
    const char* label = view_ == View::Image ? kBackLabel : kPhotoLabel;
    const int labelWidth = renderer.getTextWidth(toybox::kUiFontId, label);
    const int pillWidth = labelWidth + 2 * kPillPadding;
    const int pillX = width - toybox::kMargin - pillWidth;
    const int pillY = (toybox::kHeaderHeight - kPillHeight) / 2;
    renderer.fillRoundedRect(pillX, pillY, pillWidth, kPillHeight, kPillHeight / 2, White);
    drawLabel(toybox::kUiFontId, pillX + kPillPadding, pillY, kPillHeight, label);
    retro::spot(fui::makeRect(pillX, pillY, pillWidth, kPillHeight));
  }

  if (view_ == View::Image) {
    drawImage(Rect{0, toybox::kChromeHeight, width, height - toybox::kChromeHeight});
  } else {
    drawCard(cardBody());
    drawFooter(Rect{0, height - kFooterHeight, width, kFooterHeight});
  }
  renderer.displayBuffer();
}

bool StudyActivity::clockUntrusted() const {
  // Two witnesses: the day this app was released, and the deck's last review.
  const int64_t now = clockNow();
  return now < kReleaseDay || study::clockUntrusted(now, today_, latestReviewDay_);
}
