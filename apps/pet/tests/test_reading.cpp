// PET's reading adapter: CrossBoy's session records as PET's reading time.
#include <cassert>
#include <cstdio>

#include "../ui/PetReading.h"

using namespace petreading;

namespace {
void days() {
  assert(dayIndex({1970, 1, 1}) == 0);
  assert(dayIndex({2026, 12, 12}) == 20799);
  const Date d = dateFromDay(20799);
  assert(d.year == 2026 && d.month == 12 && d.day == 12);
  assert(dayIndex({2026, 2, 30}) == 0);
  // 2026-12-12 is a Saturday; its week starts Sunday 6 Dec, or Monday 7 Dec.
  assert(weekday(20799) == 6);
  assert(weekStart(20799, true) == 20793);
  assert(weekStart(20799, false) == 20794);
}

void fromSessions() {
  // 09:30 local in UTC+2, on day 20799.
  const uint32_t start = 20799u * 86400u + 7u * 3600u + 30u * 60u;
  const Record r = fromSession(20799, start, 1200, 2 * 3600);
  assert(r.localDay == 20799 && r.seconds == 1200);
  assert(r.secondOfDay == 9 * 3600 + 30 * 60);
  assert(r.book.lastEpoch == int64_t(start) + 1200);
  assert(r.kind == RecordKind::Session);
}

void summary() {
  static Summary s;
  s.anchorDay = 20799;
  s.add(fromSession(20799, 20799u * 86400u + 3600u, 600, 0));
  s.add(fromSession(20798, 20798u * 86400u + 3600u, 300, 0));
  // 23:50 on the 20797th day, 30 minutes: 600 s that day, 1200 s the next.
  s.add(fromSession(20797, 20797u * 86400u + 23u * 3600u + 50u * 60u, 1800, 0));
  assert(s.seconds == 2700);
  assert(s.onDay(20799) == 600);
  assert(s.onDay(20798) == 300 + 1200);
  assert(s.onDay(20797) == 600);
  assert(s.onDay(20800) == 0 && s.onDay(20799 - kHistoryDays) == 0);
  // Older than the window still counts toward the total.
  s.add(fromSession(10000, 10000u * 86400u, 60, 0));
  assert(s.seconds == 2760);
}
}  // namespace

int main() {
  days();
  fromSessions();
  summary();
  std::puts("pet reading: ok");
  return 0;
}
