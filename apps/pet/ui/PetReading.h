#pragma once

// PET's view of reading time: the reader's own session log, oldest first, one
// Record a line, in the shape the game was written against.
//
// The day helpers are freestanding (host-tests/pet compiles them); only
// Repository and today() touch the card and the clock.

#include <cstdint>
#include <ctime>

namespace petreading {

constexpr int kHistoryDays = 730;

enum class RecordKind : uint8_t { Session, Completion, Reopen };
enum class ScanResult { More, Record, Finished, Error };

struct Date {
  int year = 0, month = 0, day = 0;
};
// Days since 1970-01-01, the numbering CrossBoy's records already use.
int dayIndex(Date date);
Date dateFromDay(int day);
int weekday(int day);  // 0 = Sunday
int weekStart(int day, bool sunday);

struct BookTimes {
  int64_t lastEpoch = 0;
};
struct Record {
  BookTimes book;
  int64_t epoch = 0;
  uint32_t seconds = 0;
  int localDay = 0;
  uint32_t secondOfDay = 0;
  RecordKind kind = RecordKind::Session;
};

// Seconds of reading per local day for the last kHistoryDays days, plus the
// running total since the first record.
struct Summary {
  uint64_t seconds = 0;
  uint32_t dailySeconds[kHistoryDays]{};
  int anchorDay = 0;
  void add(const Record& record);
  uint32_t onDay(int day) const;
};

// One reading session in CrossBoy's record as a PET Record. `utcOffset` is the
// zone used to recover the local second of day the session started at.
Record fromSession(int32_t day, uint32_t start, uint32_t seconds, int32_t utcOffset);

class Repository {
 public:
  bool begin();
  ScanResult next(Record& record);
  void close();

 private:
  uint32_t fileAt = 0, used = 0;
};

// Today's local day, or 0 while the clock is not trusted.
int today();

}  // namespace petreading
