#pragma once

// The reading totals Reading Quest scores against, in the shape CrossNext's
// Quest was written for (its readingstats::Summary, MIT), fed from the
// reader's own log of sessions.
//
// Freestanding C++17, for the host tests. QuestReading.h holds the card side.

#include <cstddef>
#include <cstdint>

namespace questreading {

constexpr int kHistoryDays = 730;

struct Date {
  int year = 0, month = 0, day = 0;
};
int daysInMonth(int year, int month);
// Days since 1970-01-01, the count the sessions use.
int dayIndex(Date date);
Date dateFromDay(int day);
int weekday(int day);
int weekStart(int day, bool sunday);

enum class RecordKind : uint8_t { Session, Completion, Reopen };

// One reading session as the Quest sees it. The log's pages are not used,
// so `pages` is always 0 here and page goals simply do not advance.
struct Record {
  struct {
    char document[33]{};
  } book;
  uint32_t seconds = 0, pages = 0;
  int localDay = 0;
  uint32_t secondOfDay = 0;
  bool firstCompletion = false;
  RecordKind kind = RecordKind::Session;
  int reversedCompletionDay = 0;
};

// A session of the log, turned into a Record. `utcOffsetSeconds` recovers the local start time, so a
// session that runs past midnight splits across the two days.
Record fromSession(int32_t day, uint32_t startUtc, uint32_t seconds, uint32_t book, bool finished,
                   int32_t utcOffsetSeconds);

struct Summary {
  uint64_t seconds = 0, pages = 0;
  uint32_t sessions = 0, completed = 0, totalDays = 0;
  uint32_t dailySeconds[kHistoryDays]{};
  int anchorDay = 0;
  int lastReadDay = 0;
  uint32_t run = 0, longest = 0;
  // Records must arrive oldest first, as readingstats::SessionCursor gives them.
  void add(const Record& record);
  uint32_t onDay(int day) const;
  uint32_t currentStreak(int today) const;
  uint32_t daysRead() const;
};

// FNV-1a, CrossNext's save checksum.
uint32_t checksum(const uint8_t* bytes, size_t length);

}  // namespace questreading
