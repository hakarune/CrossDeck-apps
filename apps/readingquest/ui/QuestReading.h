#pragma once

// Where Reading Quest's minutes come from: the reader's own session log, oldest
// first, one Record a line.
#include "QuestReadingCore.h"

namespace questreading {

enum class ScanResult { More, Record, Finished };

class Repository {
 public:
  // With no log yet, next() says Finished straight away: an empty history.
  void begin();
  ScanResult next(Record& record);
  void close();

 private:
  uint32_t fileAt = 0, used = 0;
};

// Today's local day, or 0 while the clock is not set.
int today();

}  // namespace questreading
