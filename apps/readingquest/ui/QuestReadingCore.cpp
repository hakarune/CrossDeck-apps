#include "QuestReadingCore.h"

#include <algorithm>
#include <cstdio>

// Ported from CrossNext src/apps_local/reading/ReadingStatsCore.cpp (MIT).
namespace questreading {

namespace {
uint64_t sum(uint64_t a, uint64_t b) { return b > UINT64_MAX - a ? UINT64_MAX : a + b; }
uint32_t sum32(uint32_t a, uint32_t b) { return b > UINT32_MAX - a ? UINT32_MAX : a + b; }
}  // namespace

int daysInMonth(int year, int month) {
  static constexpr int days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  if (month < 1 || month > 12) return 0;
  return days[month - 1] + (month == 2 && year % 4 == 0 && (year % 100 != 0 || year % 400 == 0));
}

int dayIndex(Date d) {
  if (d.year < 1970 || d.year > 2199 || d.month < 1 || d.month > 12 || d.day < 1 ||
      d.day > daysInMonth(d.year, d.month))
    return 0;
  int y = d.year - (d.month <= 2);
  const int era = y / 400;
  const unsigned yoe = static_cast<unsigned>(y - era * 400);
  const unsigned doy = (153 * (d.month + (d.month > 2 ? -3 : 9)) + 2) / 5 + d.day - 1;
  return era * 146097 + static_cast<int>(yoe * 365 + yoe / 4 - yoe / 100 + doy) - 719468;
}

Date dateFromDay(int day) {
  if (day < 0 || day > 84005) return {};
  int z = day + 719468;
  const int era = z / 146097;
  const unsigned doe = static_cast<unsigned>(z - era * 146097);
  const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  int y = static_cast<int>(yoe) + era * 400;
  const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  const unsigned mp = (5 * doy + 2) / 153;
  const int d = static_cast<int>(doy - (153 * mp + 2) / 5 + 1);
  const int m = static_cast<int>(mp) + (mp < 10 ? 3 : -9);
  return {y + (m <= 2), m, d};
}

int weekday(int day) { return (day + 3) % 7; }
int weekStart(int day, bool sunday) { return day - (weekday(day) + (sunday ? 1 : 0)) % 7; }

Record fromSession(const int32_t day, const uint32_t startUtc, const uint32_t seconds, const uint32_t book,
                   const bool finished, const int32_t utcOffsetSeconds) {
  Record r;
  std::snprintf(r.book.document, sizeof(r.book.document), "%08lx", static_cast<unsigned long>(book));
  r.seconds = seconds;
  r.localDay = day;
  const int64_t local = int64_t(startUtc) + utcOffsetSeconds;
  r.secondOfDay = static_cast<uint32_t>(((local % 86400) + 86400) % 86400);
  r.firstCompletion = finished;
  return r;
}

void Summary::add(const Record& r) {
  seconds = sum(seconds, r.seconds);
  pages = sum(pages, r.pages);
  sessions = sum32(sessions, r.kind == RecordKind::Session ? 1 : 0);
  if (r.kind == RecordKind::Reopen && r.reversedCompletionDay && completed)
    --completed;
  else
    completed = sum32(completed, r.firstCompletion ? 1 : 0);
  if (!r.seconds) return;
  const int end = r.localDay + static_cast<int>((uint64_t(r.secondOfDay) + r.seconds - 1) / 86400);
  const int first = std::max(r.localDay, anchorDay - kHistoryDays + 1);
  const int last = std::min(end, anchorDay);
  for (int day = first; day <= last; ++day) {
    const int64_t start = int64_t(day - r.localDay) * 86400 - r.secondOfDay;
    const auto from = std::max<int64_t>(0, start);
    const auto to = std::min<int64_t>(r.seconds, start + 86400);
    if (to > from)
      dailySeconds[anchorDay - day] =
          std::min<uint32_t>(86400, sum32(dailySeconds[anchorDay - day], static_cast<uint32_t>(to - from)));
  }
  if (end > lastReadDay) {
    totalDays = sum32(totalDays, static_cast<uint32_t>(end - std::max(r.localDay - 1, lastReadDay)));
    if (!lastReadDay || r.localDay > lastReadDay + 1)
      run = static_cast<uint32_t>(end - r.localDay + 1);
    else
      run = sum32(run, static_cast<uint32_t>(end - lastReadDay));
    lastReadDay = end;
    longest = std::max(longest, run);
  }
}

uint32_t Summary::onDay(int day) const {
  const int n = anchorDay - day;
  return n >= 0 && n < kHistoryDays ? dailySeconds[n] : 0;
}

uint32_t Summary::currentStreak(int today) const {
  if (lastReadDay == today || lastReadDay == today - 1) return run;
  return 0;
}

uint32_t Summary::daysRead() const { return totalDays; }

uint32_t checksum(const uint8_t* bytes, size_t length) {
  uint32_t v = 2166136261u;
  while (length--) v = (v ^ *bytes++) * 16777619u;
  return v;
}

}  // namespace questreading
