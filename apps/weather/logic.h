// Weather's data: Open-Meteo's answers, read into plain records. The words and
// the choice of pictures are CrossRetro's. GPL-3.0-or-later.
#pragma once

#include <stdint.h>

#include "json.h"

namespace weather {

constexpr int kDays = 7;
constexpr int kMatches = 8;
constexpr int kNone = -9999;  // a number the answer did not give

struct Place {
  char name[64];
  char region[64];   // what tells it from another of the name
  int32_t lat;       // degrees x 10,000
  int32_t lon;
  char country[4];
};

struct Day {
  int16_t year;
  int8_t month;
  int8_t day;
  int16_t code;
  int16_t high;  // tenths of a degree Celsius
  int16_t low;
  int16_t rain;  // per cent
};

struct Forecast {
  int16_t now;
  int16_t code;
  bool isDay;
  int8_t hour;  // when it was read, in the place's own time
  int8_t minute;
  int32_t offset;  // seconds from UTC
  int8_t days;
  Day day[kDays];
};

enum class Icon : uint8_t { None, Sun, Moon, CloudSun, CloudMoon, Cloud, Fog, Drizzle, Rain, Snow, Thunder };

inline Icon icon(const int code, const bool isDay) {
  if (code == 0 || code == 1) return isDay ? Icon::Sun : Icon::Moon;
  if (code == 2) return isDay ? Icon::CloudSun : Icon::CloudMoon;
  if (code == 3) return Icon::Cloud;
  if (code == 45 || code == 48) return Icon::Fog;
  if (code >= 51 && code <= 57) return Icon::Drizzle;
  if ((code >= 61 && code <= 67) || (code >= 80 && code <= 82)) return Icon::Rain;
  if ((code >= 71 && code <= 77) || code == 85 || code == 86) return Icon::Snow;
  if (code >= 95 && code <= 99) return Icon::Thunder;
  return Icon::None;
}

inline bool snowy(const int code) { return icon(code, true) == Icon::Snow; }

inline const char* words(const int code) {
  switch (code) {
    case 0: return "Clear";
    case 1: return "Mostly clear";
    case 2: return "Partly cloudy";
    case 3: return "Overcast";
    case 45:
    case 48: return "Fog";
    case 51: return "Light drizzle";
    case 53: return "Drizzle";
    case 55: return "Heavy drizzle";
    case 56:
    case 57: return "Freezing drizzle";
    case 61: return "Light rain";
    case 63: return "Rain";
    case 65: return "Heavy rain";
    case 66:
    case 67: return "Freezing rain";
    case 71: return "Light snow";
    case 73: return "Snow";
    case 75: return "Heavy snow";
    case 77: return "Snow grains";
    case 80: return "Light showers";
    case 81: return "Showers";
    case 82: return "Heavy showers";
    case 85:
    case 86: return "Snow showers";
    case 95: return "Thunderstorm";
    case 96:
    case 99: return "Thunder and hail";
    default: return "";
  }
}

// Whole degrees, half away from zero.
inline int degrees(const int tenthsC, const bool fahrenheit) {
  int t = fahrenheit ? tenthsC * 18 + 3200 : tenthsC * 10;  // hundredths
  return t >= 0 ? (t + 50) / 100 : -((-t + 50) / 100);
}

inline bool usesFahrenheit(const char* country) {
  static const char* const kList[] = {"US", "PR", "GU", "VI", "AS", "MP", "BS", "BZ", "KY", "PW", "LR", "MH", "FM"};
  for (const char* c : kList) {
    if (c[0] == country[0] && c[1] == country[1]) return true;
  }
  return false;
}

// 0 for Sunday.
inline int weekday(int y, const int m, const int d) {
  static const int kShift[12] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
  if (m < 3) --y;
  return (y + y / 4 - y / 100 + y / 400 + kShift[m - 1] + d) % 7;
}

// "2026-12-22T09:15" or just the date.
inline bool date(const char* p, int& y, int& m, int& d, int& hour, int& minute) {
  char s[24];
  const int n = json::text(p, s, sizeof s);
  const auto two = [&](const int i) { return (s[i] - '0') * 10 + (s[i + 1] - '0'); };
  if (n < 10 || s[4] != '-' || s[7] != '-') return false;
  y = two(0) * 100 + two(2);
  m = two(5);
  d = two(8);
  hour = n >= 16 ? two(11) : 0;
  minute = n >= 16 ? two(14) : 0;
  return m >= 1 && m <= 12 && d >= 1 && d <= 31;
}

inline bool same(const char* a, const char* b) {
  while (*a != '\0' && *a == *b) ++a, ++b;
  return *a == *b;
}

inline int places(const char* answer, Place* out, const int cap) {
  int n = 0;
  for (const char* r = json::first(json::get(answer, "results")); r != nullptr && n < cap; r = json::next(r)) {
    Place& p = out[n];
    p = Place{};
    if (json::text(json::get(r, "name"), p.name, sizeof p.name) == 0) continue;
    if (json::isNull(json::get(r, "latitude")) || json::isNull(json::get(r, "longitude"))) continue;
    p.lat = json::number(json::get(r, "latitude"), 4);
    p.lon = json::number(json::get(r, "longitude"), 4);
    json::text(json::get(r, "country_code"), p.country, sizeof p.country);
    char region[40];
    char country[40];
    json::text(json::get(r, "admin1"), region, sizeof region);
    json::text(json::get(r, "country"), country, sizeof country);
    int k = 0;
    const auto add = [&](const char* s) {
      while (*s != '\0' && k + 1 < static_cast<int>(sizeof p.region)) p.region[k++] = *s++;
      p.region[k] = '\0';
    };
    if (region[0] != '\0' && !same(region, p.name)) add(region);
    if (country[0] != '\0') {
      if (k > 0) add(", ");
      add(country);
    }
    ++n;
  }
  return n;
}

inline bool forecast(const char* answer, Forecast& out) {
  out = Forecast{};
  const char* now = json::get(answer, "current");
  const char* daily = json::get(answer, "daily");
  if (now == nullptr || daily == nullptr) return false;
  int y = 0, m = 0, d = 0, hour = 0, minute = 0;
  if (!date(json::get(now, "time"), y, m, d, hour, minute)) return false;
  out.hour = static_cast<int8_t>(hour);
  out.minute = static_cast<int8_t>(minute);
  out.now = static_cast<int16_t>(json::number(json::get(now, "temperature_2m"), 1, kNone));
  out.code = static_cast<int16_t>(json::number(json::get(now, "weather_code"), 0, -1));
  out.isDay = json::number(json::get(now, "is_day"), 0, 1) != 0;
  out.offset = json::number(json::get(answer, "utc_offset_seconds"));
  const char* time = json::first(json::get(daily, "time"));
  const char* code = json::first(json::get(daily, "weather_code"));
  const char* high = json::first(json::get(daily, "temperature_2m_max"));
  const char* low = json::first(json::get(daily, "temperature_2m_min"));
  const char* rain = json::first(json::get(daily, "precipitation_probability_max"));
  while (time != nullptr && out.days < kDays) {
    if (!date(time, y, m, d, hour, minute)) return false;
    Day& day = out.day[out.days++];
    day.year = static_cast<int16_t>(y);
    day.month = static_cast<int8_t>(m);
    day.day = static_cast<int8_t>(d);
    day.code = static_cast<int16_t>(json::number(code, 0, -1));
    day.high = static_cast<int16_t>(json::number(high, 1, kNone));
    day.low = static_cast<int16_t>(json::number(low, 1, kNone));
    day.rain = static_cast<int16_t>(json::number(rain, 0, kNone));
    time = json::next(time);
    code = json::next(code);
    high = json::next(high);
    low = json::next(low);
    rain = json::next(rain);
  }
  return out.days > 0;
}

// Days since 1970.
inline int32_t dayNumber(int y, const int m, const int d) {
  y -= m <= 2;
  const int era = y / 400;
  const int yoe = y - era * 400;
  const int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  return era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
}

// Which of the forecast's days is today: 0 when the clock is not set, -1 when
// all of them are past.
inline int today(const Forecast& f, const int32_t unixTime) {
  if (unixTime <= 0) return 0;
  const int32_t now = (unixTime + f.offset) / 86400;
  for (int i = 0; i < f.days; ++i) {
    if (dayNumber(f.day[i].year, f.day[i].month, f.day[i].day) >= now) return i;
  }
  return -1;
}

}  // namespace weather
