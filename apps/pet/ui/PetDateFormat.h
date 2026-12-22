#pragma once

// From CrossNext src/util/DateFormat.h. CrossBoy has no date-format setting,
// so PET always uses day-month-year, the order the fork's other dates use.
#include <cstddef>
#include <cstdint>
#include <cstdio>

#include "PetStrings.h"

namespace petdate {
enum class Order : uint8_t { DayMonthYear, MonthDayYear, YearMonthDay };

inline void format(char* out, size_t size, unsigned day, unsigned month, unsigned year, Order order,
                   bool compact = false) {
  const unsigned displayedYear = compact ? year % 100 : year;
  switch (order) {
    case Order::DayMonthYear:
      std::snprintf(out, size, compact ? PET_TR(PSTR_DATE_VALUE_SHORT) : PET_TR(PSTR_DATE_VALUE_DMY), day, month,
                    displayedYear);
      return;
    case Order::MonthDayYear:
      std::snprintf(out, size, compact ? PET_TR(PSTR_DATE_VALUE_SHORT) : PET_TR(PSTR_DATE_VALUE_MDY), month, day,
                    displayedYear);
      return;
    case Order::YearMonthDay:
      std::snprintf(out, size, compact ? PET_TR(PSTR_DATE_VALUE_SHORT) : PET_TR(PSTR_DATE_VALUE_YMD), displayedYear,
                    month, day);
      return;
  }
}
}  // namespace petdate
