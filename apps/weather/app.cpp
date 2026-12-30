// Weather for CrossDeck: today and the next days for one place, from
// Open-Meteo (CC BY 4.0). After CrossRetro's Weather. GPL-3.0-or-later.
#include "icons.h"
#include "kit.h"
#include "logic.h"

namespace wx = weather;

namespace {

enum : int { kMenu = 1, kPlace, kUnits, kUpdate, kAbout, kFound = 100 };
constexpr uint32_t kMagic = 0x31485457u;

struct Saved {
  uint32_t magic;
  bool hasPlace;
  bool hasForecast;
  bool fahrenheit;
  wx::Place place;
  wx::Forecast forecast;
};

Saved saved;
char answer[12 * 1024];
wx::Place found[wx::kMatches];
int foundCount = 0;
const char* const kWeekdays[7] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
const char* const kMonths[12] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};

void save() { store::save("weather.sav", &saved, sizeof saved); }

void picture(const ui::Rect& r, const wx::Icon icon, const bool big) {
  static const uint8_t* const kSmall[] = {nullptr, icon_wx_sun_32_bits, icon_wx_moon_32_bits, icon_wx_cloud_sun_32_bits,
                                          icon_wx_cloud_moon_32_bits, icon_wx_cloud_32_bits, icon_wx_fog_32_bits,
                                          icon_wx_drizzle_32_bits, icon_wx_rain_32_bits, icon_wx_snow_32_bits,
                                          icon_wx_thunder_32_bits};
  static const uint8_t* const kBig[] = {nullptr, icon_wx_sun_88_bits, icon_wx_moon_88_bits, icon_wx_cloud_sun_88_bits,
                                        icon_wx_cloud_moon_88_bits, icon_wx_cloud_88_bits, icon_wx_fog_88_bits,
                                        icon_wx_drizzle_88_bits, icon_wx_rain_88_bits, icon_wx_snow_88_bits,
                                        icon_wx_thunder_88_bits};
  if (icon == wx::Icon::None) return;
  const int side = big ? 88 : 32;
  const uint8_t* from = (big ? kBig : kSmall)[static_cast<int>(icon)];
  uint8_t bits[11 * 88];
  for (int i = 0; i < side / 8 * side; ++i) bits[i] = static_cast<uint8_t>(~from[i]);
  ui::picture(r, bits, side, side);
}

ui::Str<16>& temp(ui::Str<16>& s, const int tenths) {
  if (tenths == wx::kNone) return s.add("--");
  return s.add(wx::degrees(tenths, saved.fahrenheit)).add("\xC2\xB0");
}

void drawWeek() {
  kit::begin(saved.place.name, "MENU", kMenu);
  const int w = kit::inner();
  const int m = kit::kMargin;
  int y = kit::kBarH + 6;
  ui::text(ui::Rect{m, y, w, 28}, saved.place.region, DSN_FONT_SMALL, DSN_ALIGN_LEFT);
  y += 32;
  if (!saved.hasForecast) {
    ui::text(ui::Rect{m, y, w, 300}, "No forecast yet. Open the menu and choose UPDATE NOW.", DSN_FONT_BODY,
             DSN_ALIGN_CENTER, 4);
    return;
  }
  const wx::Forecast& f = saved.forecast;
  const int first = wx::today(f, dsn_time());
  if (first < 0) {
    ui::text(ui::Rect{m, y, w, 300}, "The forecast on the card is over a week old. Open the menu and choose UPDATE NOW.",
             DSN_FONT_BODY, DSN_ALIGN_CENTER, 5);
    return;
  }
  const wx::Day& now = f.day[first];
  const int code = first == 0 ? f.code : now.code;
  picture(ui::Rect{m, y + 10, 100, 100}, wx::icon(code, first != 0 || f.isDay), true);
  ui::Str<16> t;
  if (first == 0) {
    ui::text(ui::Rect{m + 120, y + 4, 150, 60}, temp(t, f.now).c_str(), DSN_FONT_TITLE, DSN_ALIGN_LEFT, 1, DSN_TEXT_BOLD);
  } else {
    ui::text(ui::Rect{m + 120, y + 4, 150, 60}, "Today", DSN_FONT_TITLE, DSN_ALIGN_LEFT);
  }
  ui::text(ui::Rect{m + 120, y + 64, w - 120, 44}, wx::words(code), DSN_FONT_BODY, DSN_ALIGN_LEFT);
  ui::Str<16> high;
  ui::Str<16> low;
  ui::Str<48> range;
  range.add("High ").add(temp(high, now.high).c_str()).add("  Low ").add(temp(low, now.low).c_str());
  ui::text(ui::Rect{m + 230, y + 4, w - 230, 30}, range.c_str(), DSN_FONT_SMALL, DSN_ALIGN_RIGHT);
  if (now.rain != wx::kNone) {
    ui::Str<48> rain;
    rain.add(wx::snowy(now.code) ? "Snow " : "Rain ").add(now.rain).add("%");
    ui::text(ui::Rect{m + 230, y + 34, w - 230, 30}, rain.c_str(), DSN_FONT_SMALL, DSN_ALIGN_RIGHT);
  }
  y += 124;
  ui::fill(ui::Rect{m, y, w, 2}, DSN_COLOR_BLACK);

  // The days after, each with a bar from its low to its high on one scale.
  int least = 32000;
  int most = -32000;
  for (int i = first + 1; i < f.days; ++i) {
    if (f.day[i].low != wx::kNone && f.day[i].low < least) least = f.day[i].low;
    if (f.day[i].high != wx::kNone && f.day[i].high > most) most = f.day[i].high;
  }
  const int span = most > least ? most - least : 1;
  const int foot = kit::bottom() - 34;
  const int h = (foot - y - 6) / (wx::kDays - 1);
  for (int i = first + 1; i < f.days; ++i) {
    const wx::Day& d = f.day[i];
    const int ry = y + 4 + (i - first - 1) * h;
    ui::text(ui::Rect{m, ry, 70, h}, kWeekdays[wx::weekday(d.year, d.month, d.day)], DSN_FONT_BODY, DSN_ALIGN_LEFT);
    picture(ui::Rect{m + 74, ry + (h - 32) / 2, 32, 32}, wx::icon(d.code, true), false);
    if (d.rain != wx::kNone && d.rain > 0) {
      ui::Str<16> r;
      ui::text(ui::Rect{m + 110, ry, 62, h}, r.add(d.rain).add("%").c_str(), DSN_FONT_SMALL, DSN_ALIGN_RIGHT);
    }
    ui::Str<16> lo;
    ui::Str<16> hi;
    ui::text(ui::Rect{m + 176, ry, 56, h}, temp(lo, d.low).c_str(), DSN_FONT_SMALL, DSN_ALIGN_RIGHT);
    ui::text(ui::Rect{m + w - 56, ry, 56, h}, temp(hi, d.high).c_str(), DSN_FONT_SMALL, DSN_ALIGN_RIGHT);
    const int bx = m + 242;
    const int bw = w - 242 - 62;
    ui::fill(ui::Rect{bx, ry + h / 2 - 1, bw, 2}, DSN_COLOR_LIGHT_GRAY);
    if (d.low != wx::kNone && d.high != wx::kNone && bw > 20) {
      const int x0 = (d.low - least) * (bw - 10) / span;
      const int x1 = (d.high - least) * (bw - 10) / span + 10;
      dsn_fill_round(static_cast<int16_t>(bx + x0), static_cast<int16_t>(ry + h / 2 - 5), static_cast<int16_t>(x1 - x0), 10,
                     DSN_COLOR_BLACK, 5, 15);
    }
  }
  ui::Str<64> read;
  read.add("Read on ").add(f.day[0].day).add(" ").add(kMonths[f.day[0].month - 1]).add(" at ").add(f.hour);
  read.add(f.minute < 10 ? ":0" : ":").add(f.minute).add(", from Open-Meteo");
  ui::text(ui::Rect{m, foot, w, 28}, read.c_str(), DSN_FONT_SMALL);
}

void drawMenu() {
  kit::begin("WEATHER");
  int y = kit::kBarH + 24;
  const auto add = [&](const char* label, const int id, const bool filled) {
    kit::button(ui::Rect{kit::kMargin, y, kit::inner(), 84}, label, id, filled);
    y += 100;
  };
  if (saved.hasPlace) add("UPDATE NOW", kUpdate, true);
  add(saved.hasPlace ? "CHANGE THE PLACE" : "CHOOSE A PLACE", kPlace, !saved.hasPlace);
  add(saved.fahrenheit ? "DEGREES: FAHRENHEIT" : "DEGREES: CELSIUS", kUnits, false);
  add("ABOUT", kAbout, false);
}

void drawFound() {
  kit::begin("WHICH ONE?");
  const int h = (kit::bottom() - kit::kBarH - 20) / wx::kMatches;
  for (int i = 0; i < foundCount; ++i) {
    const ui::Rect r{kit::kMargin, kit::kBarH + 10 + i * h, kit::inner(), h};
    ui::text(ui::Rect{r.x + 8, r.y + 2, r.w - 16, 42}, found[i].name, DSN_FONT_BODY, DSN_ALIGN_LEFT);
    ui::text(ui::Rect{r.x + 8, r.y + 42, r.w - 16, 28}, found[i].region, DSN_FONT_SMALL, DSN_ALIGN_LEFT);
    ui::fill(ui::Rect{r.x, r.y + r.h - 1, r.w, 1}, DSN_COLOR_BLACK);
    kit::pick(r, kFound + i);
  }
}

template <unsigned N>
void addCoordinate(ui::Str<N>& s, int32_t v) {
  if (v < 0) {
    s.add("-");
    v = -v;
  }
  s.add(static_cast<int>(v / 10000)).add(".");
  for (int32_t unit = 1000; unit > 0; unit /= 10) s.add(static_cast<int>(v / unit % 10));
}

bool update() {
  if (!saved.hasPlace || !kit::online("WEATHER")) return false;
  kit::busy("WEATHER", "Reading the forecast...");
  ui::Str<400> url;
  url.add("https://api.open-meteo.com/v1/forecast?latitude=");
  addCoordinate(url, saved.place.lat);
  url.add("&longitude=");
  addCoordinate(url, saved.place.lon);
  url.add("&current=temperature_2m,weather_code,is_day&daily=weather_code,temperature_2m_max,temperature_2m_min,"
          "precipitation_probability_max&timezone=auto&forecast_days=7");
  wx::Forecast f;
  if (kit::get(url.c_str(), answer, sizeof answer) <= 0 || !wx::forecast(answer, f)) {
    kit::tell("WEATHER", "The forecast could not be read. The one on the card is kept.");
    return false;
  }
  saved.forecast = f;
  saved.hasForecast = true;
  save();
  return true;
}

bool choose() {
  char query[48];
  if (!kit::type("Town or city", query, sizeof query)) return false;
  if (!kit::online("WEATHER")) return false;
  kit::busy("WEATHER", "Looking for it...");
  char url[320];
  int n = deck_append(url, 0, sizeof url, "https://geocoding-api.open-meteo.com/v1/search?name=");
  n = kit::addEscaped(url, n, 240, query);
  deck_append(url, n, sizeof url, "&count=8&language=en&format=json");
  foundCount = 0;
  if (kit::get(url, answer, sizeof answer) > 0) foundCount = wx::places(answer, found, wx::kMatches);
  if (foundCount == 0) {
    kit::tell("WEATHER", "No place of that name was found.");
    return false;
  }
  kit::focus = 0;
  for (;;) {
    const int a = kit::ask(drawFound);
    if (a == kit::kBack) return false;
    if (a < kFound) continue;
    saved.place = found[a - kFound];
    if (!saved.hasPlace) saved.fahrenheit = wx::usesFahrenheit(saved.place.country);
    saved.hasPlace = true;
    saved.hasForecast = false;
    save();
    update();
    return true;
  }
}

}  // namespace

int main() {
  if (store::load("weather.sav", &saved, sizeof saved) != static_cast<int>(sizeof saved) || saved.magic != kMagic) {
    saved = Saved{};
    saved.magic = kMagic;
  }
  bool menu = !saved.hasPlace;
  for (;;) {
    const int a = kit::ask(menu ? drawMenu : drawWeek);
    if (a == kit::kBack) {
      if (!menu || !saved.hasPlace) return 0;
      menu = false;
    } else if (a == kMenu) {
      menu = true;
      kit::focus = 0;
    } else if (a == kUpdate) {
      if (update()) menu = false;
    } else if (a == kPlace) {
      if (choose()) menu = false;
    } else if (a == kUnits) {
      saved.fahrenheit = !saved.fahrenheit;
      save();
    } else if (a == kAbout) {
      kit::tell("ABOUT", "Forecasts and place names come from Open-Meteo, open-meteo.com, under CC BY 4.0. It is asked "
                         "when you choose UPDATE NOW or a new place, and by the Weather widget while Home shows it. "
                         "It is told the place and nothing else.");
    }
  }
}
