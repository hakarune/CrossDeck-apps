// The reader's session log and its clock.
#include "QuestReading.h"

#include <algorithm>
#include <cstring>

#include "deck.h"

namespace questreading {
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

void Repository::begin() { close(); }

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
      // The session that reached the end of a book counts as finishing it.
      const bool finished = number(buffer, "\"to\":", 0) == 10000 && number(buffer, "\"from\":", 10000) < 10000 &&
                            !std::strstr(buffer, "\"path\":\"/Read Later/");  // an article is no book
      record = fromSession(int32_t((start + zone) / 86400), uint32_t(start), uint32_t(seconds), 0, finished,
                           int32_t(zone));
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

}  // namespace questreading
