// Host test of Weather's reading of Open-Meteo's answers. GPL-3.0-or-later.
#include "logic.h"

#include <cstdio>
#include <cstring>
#include <string>

using namespace weather;

static int checks = 0;
static int failures = 0;
#define CHECK(c) (++checks, (c) ? 0 : (++failures, std::printf("FAIL line %d: %s\n", __LINE__, #c)))

int main() {
  const std::string places2 =
      "{\"results\":[{\"id\":1,\"name\":\"Paris\",\"latitude\":48.85341,\"longitude\":2.3488,\"country_code\":\"FR\","
      "\"postcodes\":[\"75001\",\"75020\"],\"country\":\"France\",\"admin1\":\"\xC3\x8Ele-de-France\"},"
      "{\"name\":\"Paris\",\"latitude\":33.66094,\"longitude\":-95.55551,\"country_code\":\"US\","
      "\"country\":\"United States\",\"admin1\":\"Texas\"}],\"generationtime_ms\":0.11}";
  Place p[4];
  CHECK(places(places2.c_str(), p, 4) == 2);
  CHECK(p[0].lat == 488534 && p[0].lon == 23488);
  CHECK(p[1].lon == -955555);
  CHECK(std::strcmp(p[1].region, "Texas, United States") == 0);
  CHECK(!usesFahrenheit(p[0].country) && usesFahrenheit(p[1].country));
  CHECK(places("{\"generationtime_ms\":0.1}", p, 4) == 0);

  const std::string f1 =
      "{\"latitude\":48.8,\"utc_offset_seconds\":3600,\"current\":{\"time\":\"2026-12-22T09:15\",\"temperature_2m\":"
      "-0.5,\"weather_code\":3,\"is_day\":0},\"daily\":{\"time\":[\"2026-12-22\",\"2026-12-23\"],\"weather_code\":[63,"
      "null],\"temperature_2m_max\":[9.4,10],\"temperature_2m_min\":[-6.0,null],\"precipitation_probability_max\":"
      "[100,25]}}";
  Forecast f;
  CHECK(forecast(f1.c_str(), f));
  CHECK(f.now == -5 && f.code == 3 && !f.isDay && f.hour == 9 && f.minute == 15 && f.offset == 3600);
  CHECK(f.days == 2 && f.day[0].high == 94 && f.day[0].low == -60 && f.day[0].rain == 100);
  CHECK(f.day[1].code == -1 && f.day[1].low == kNone && f.day[1].high == 100);
  CHECK(today(f, 0) == 0);
  // 23:30 UTC on the 22nd is already the 23rd an hour east.
  const int32_t noon = dayNumber(2026, 12, 22) * 86400 + 43200;
  CHECK(today(f, noon) == 0);
  CHECK(today(f, noon + 11 * 3600 + 1800) == 1);
  CHECK(today(f, noon + 3 * 86400) == -1);

  CHECK(degrees(-5, false) == -1 && degrees(4, false) == 0 && degrees(-4, false) == 0);
  CHECK(degrees(0, true) == 32 && degrees(-400, true) == -40 && degrees(215, true) == 71);
  CHECK(weekday(2026, 12, 22) == 2 && weekday(2024, 2, 29) == 4 && weekday(2000, 1, 1) == 6);
  CHECK(dayNumber(1970, 1, 1) == 0 && dayNumber(2026, 12, 22) == 20809);
  for (int code = 0; code < 100; ++code) CHECK((words(code)[0] != '\0') == (icon(code, true) != Icon::None) || code > 50);

  // An answer cut off anywhere is refused or read, never run past.
  for (size_t n = 0; n < f1.size(); ++n) {
    forecast(f1.substr(0, n).c_str(), f);
    places(places2.substr(0, n < places2.size() ? n : 0).c_str(), p, 4);
    ++checks;
  }
  std::printf("weather: %d checks, %d failed\n", checks, failures);
  return failures != 0;
}
