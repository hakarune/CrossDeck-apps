// Freestanding half of PetReading.h: calendar arithmetic and the daily tally.
#include <algorithm>

#include "PetReading.h"

namespace petreading {
namespace {
bool leap(int year) { return (year % 4 == 0 && year % 100 != 0) || year % 400 == 0; }
int daysInMonth(int year, int month) {
  static constexpr int kDays[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  return month == 2 && leap(year) ? 29 : kDays[month - 1];
}
}  // namespace

int dayIndex(Date d) {
  if (d.year < 1970 || d.year > 2199 || d.month < 1 || d.month > 12 || d.day < 1 ||
      d.day > daysInMonth(d.year, d.month))
    return 0;
  const int y = d.year - (d.month <= 2);
  const int era = y / 400;
  const unsigned yoe = static_cast<unsigned>(y - era * 400);
  const unsigned doy = (153 * (d.month + (d.month > 2 ? -3 : 9)) + 2) / 5 + d.day - 1;
  return era * 146097 + static_cast<int>(yoe * 365 + yoe / 4 - yoe / 100 + doy) - 719468;
}

Date dateFromDay(int day) {
  if (day < 0 || day > 84005) return {};
  const int z = day + 719468;
  const int era = z / 146097;
  const unsigned doe = static_cast<unsigned>(z - era * 146097);
  const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  const int y = static_cast<int>(yoe) + era * 400;
  const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  const unsigned mp = (5 * doy + 2) / 153;
  const int d = static_cast<int>(doy - (153 * mp + 2) / 5 + 1);
  const int m = static_cast<int>(mp) + (mp < 10 ? 3 : -9);
  return {y + (m <= 2), m, d};
}

int weekday(int day) { return ((day % 7) + 11) % 7; }  // 1970-01-01 was a Thursday
int weekStart(int day, bool sunday) { return day - (weekday(day) + (sunday ? 0 : 6)) % 7; }

void Summary::add(const Record& r) {
  seconds = seconds + r.seconds < seconds ? UINT64_MAX : seconds + r.seconds;
  if (!r.seconds || r.kind != RecordKind::Session) return;
  // A session that runs past midnight spills its seconds onto the next day.
  uint64_t left = r.seconds;
  int day = r.localDay;
  uint32_t at = std::min<uint32_t>(r.secondOfDay, 86399);
  while (left > 0 && day <= anchorDay) {
    const uint64_t room = 86400 - at;
    const uint64_t part = std::min(left, room);
    const int n = anchorDay - day;
    if (n >= 0 && n < kHistoryDays) {
      const uint64_t sum = uint64_t(dailySeconds[n]) + part;
      dailySeconds[n] = sum > UINT32_MAX ? UINT32_MAX : uint32_t(sum);
    }
    left -= part;
    ++day;
    at = 0;
  }
}

uint32_t Summary::onDay(int day) const {
  const int n = anchorDay - day;
  return n >= 0 && n < kHistoryDays ? dailySeconds[n] : 0;
}

Record fromSession(int32_t day, uint32_t start, uint32_t seconds, int32_t utcOffset) {
  Record r;
  r.epoch = start;
  r.seconds = seconds;
  r.localDay = day;
  const int64_t local = int64_t(start) + utcOffset - int64_t(day) * 86400;
  r.secondOfDay = uint32_t(std::clamp<int64_t>(local, 0, 86399));
  r.book.lastEpoch = int64_t(start) + seconds;
  r.kind = RecordKind::Session;
  return r;
}

}  // namespace petreading
