// Device half of PetReading.h: the reader's session log and its clock.
#include "PetReading.h"

#include <algorithm>
#include <cstring>

#include "deck.h"

namespace petreading {
namespace {
constexpr char kLog[] = "/.crosspoint/reading_sessions.jsonl";
char buffer[2048];

// The number after "key": in one line of the log, or `missing`.
int64_t number(const char* line, const char* key, int64_t missing) {
  const char* at = std::strstr(line, key);
  if (!at) return missing;
  at += std::strlen(key);
  while (*at == ' ') ++at;
  const bool minus = *at == '-';
  if (minus) ++at;
  if (*at < '0' || *at > '9') return missing;
  int64_t value = 0;
  for (; *at >= '0' && *at <= '9' && value < INT64_C(100000000000); ++at) value = value * 10 + (*at - '0');
  return minus ? -value : value;
}
}  // namespace

bool Repository::begin() {
  close();
  return true;
}

void Repository::close() { fileAt = used = 0; }

ScanResult Repository::next(Record& record) {
  for (;;) {
    const char* const end = static_cast<const char*>(std::memchr(buffer, '\n', used));
    if (end) {
      const uint32_t length = uint32_t(end - buffer);
      buffer[length] = '\0';
      const int64_t start = number(buffer, "\"start\":", 0), seconds = number(buffer, "\"secs\":", 0);
      const int64_t zone = number(buffer, "\"tz\":", 0) * 60;
      std::memmove(buffer, end + 1, used - length - 1);
      used -= length + 1;
      // A line that is no session is passed over, as the reader's own totals do.
      if (start < 86400 || start > UINT32_MAX || seconds <= 0 || seconds > UINT32_MAX || zone < -43200 || zone > 50400)
        return ScanResult::More;
      record = fromSession(int32_t((start + zone) / 86400), uint32_t(start), uint32_t(seconds), int32_t(zone));
      return ScanResult::Record;
    }
    if (used == sizeof(buffer)) used = 0;  // no such line is a session
    const int32_t got = dsn_fs_read_at(kLog, sizeof(kLog) - 1, fileAt, buffer + used, uint32_t(sizeof(buffer) - used));
    if (got <= 0) return ScanResult::Finished;  // the end, a line still being written, or no log yet
    fileAt += uint32_t(got);
    used += uint32_t(got);
  }
}

int today() {
  DsnClock clock;
  if (dsn_clock(&clock, sizeof(clock)) < 0 || clock.year < 2020) return 0;
  return dayIndex({clock.year, clock.month, clock.day});
}

}  // namespace petreading

// The C library's time over the reader's clock. The zone in force now also
// stands for past times: a day an hour off a change of clocks can be one out.
extern "C" {
time_t time(time_t* out) {
  const time_t now = time_t(uint32_t(dsn_time()));
  if (out) *out = now;
  return now;
}
struct tm* localtime_r(const time_t* when, struct tm* out) {
  static int64_t zone = INT64_MIN;
  if (zone == INT64_MIN) {
    DsnClock clock;
    const int64_t now = int64_t(time(nullptr));
    zone = 0;
    if (now && dsn_clock(&clock, sizeof(clock)) >= 0) {
      const int64_t local = int64_t(petreading::dayIndex({clock.year, clock.month, clock.day})) * 86400 +
                            clock.hour * 3600 + clock.minute * 60 + clock.second;
      const int64_t quarter = 900;
      zone = (local - now + (local >= now ? quarter / 2 : -quarter / 2)) / quarter * quarter;
    }
  }
  const int64_t local = int64_t(*when) + zone;
  const int day = int(local / 86400), second = int(local % 86400);
  const auto date = petreading::dateFromDay(day);
  *out = {};
  out->tm_year = date.year - 1900;
  out->tm_mon = date.month - 1;
  out->tm_mday = date.day;
  out->tm_hour = second / 3600;
  out->tm_min = second / 60 % 60;
  out->tm_sec = second % 60;
  out->tm_wday = petreading::weekday(day);
  return out;
}
}
