// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// What the Weather page (firmware/pages/weather.yaml) draws, in the look the
// owner picks (WxLook) or the looks in turns. The sky look: the whole screen
// is the sky as it is outside (weather_sky.h), with the
// temperature, feels like and the words over it, and one line of facts on
// the ground that takes turns, a new one every kWxFactTurnS: the chance of
// rain and the wind, the high and low, the next hours, the humidity, the
// sunset. Rain on the way takes the chance of rain's turn and a live game of
// the owner's comes up every other turn, so neither holds the line. The owner
// can hold the line on one fact instead (WxHold), and then neither shows. A
// 256x64 strip and a 128x128 square keep six columns of the next 12 hours
// too. The big picture look: one large drawing of the weather on black
// (weather_big.h), the same texts beside or under it in plain colors, and
// the same line and columns. The day ahead look: the next 12 hours as a line
// colored by how warm it is (weather_day.h), the weather now above it and a
// small picture in the corner, the hours under the line in place of the
// line of facts. The posters look: a reading at a time, as big as fits
// (weather_posters.h), which draws its own texts. With no forecast to draw, the page is
// a message, whatever the look; with no hours ahead to draw, the day ahead is
// the sky.
//
// Which fact is up (wx_line_facts, wx_line_turn) is kept apart from how it
// is written (wx_fact_text), so a held line reads as its turn does. The
// forecast is the weather card's own read (weather.h); this file turns it
// into words and places them, so the host tests cover every screen.
// Pure, with no ESPHome includes, so the host tests compile it directly.
#pragma once

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <new>

#include "espn_parse.h"
#include "psram.h"
#include "weather.h"
#include "weather_big.h"
#include "weather_day.h"
#include "weather_posters.h"
#include "weather_sky.h"

// Built for size, as weather_sky.h is.
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize("Os")
#endif

namespace espn {

// The line's turns, each this long. Two live games take the live turns in
// turn.
constexpr int64_t kWxFactTurnS = 5;
// Rain on the way: a chance this high in the next this many hours.
constexpr int kWxRainPop = 50;
constexpr int kWxRainHours = 12;
constexpr int16_t kWxFreezing10 = 320;  // tenths of a degree F
// From this hour on (local, 24-hour) the high and low are tomorrow's, until
// midnight.
constexpr int kWxLateHour = 21;
// The next hours: this many columns on a bigger screen, this many hours
// apart. The line's next hours turn on a 64x64 or 128x64 is one of the
// first three, a later one each time the line comes round to it; a held
// line on a 256x64 or 128x128 writes all three.
constexpr size_t kWxCols = 6;
constexpr size_t kWxLineHours = 3;
constexpr int kWxColStep = 2;
// A live game's line in Spleen 5x8: 25 letters from 128 wide, 13 on a 64
// wide screen (the font's last column is blank, so the 13th fits).
constexpr size_t kWxRowWide = 25;
constexpr size_t kWxRowNarrow = 13;

enum class WxPageScreen : uint8_t { MESSAGE, SKY };

// The facts the line takes turns on. A 64 wide screen gives the chance of
// rain and the wind a turn each; so does rain on the way, which takes the
// chance of rain's place.
enum class WxFact : uint8_t { RAIN_WIND, RAIN, WIND, HILO, HOURS, HUMIDITY, SUN, LIVE };
constexpr size_t kWxFacts = 6;

struct WxCol {
  bool on{false};  // the forecast has this hour
  char time[8]{};  // "4PM"
  char temp[16]{};  // "71°", "--" for an hour the read hasn't
  char pop[6]{};   // "20%", "" when unknown
};

// The day ahead's labels: every 4 hours (every 2 on a 256 wide strip), the
// hour under the line and its temperature over it.
constexpr size_t kWxDayMarks = 5;
struct WxDayMark {
  uint8_t at{0};   // hours from now
  char time[6]{};  // "2PM"
  char temp[8]{};  // "73°", "" on a 64 wide screen or for an hour the read hasn't
};

struct WxPageView {
  WxPageScreen screen{WxPageScreen::MESSAGE};
  // MESSAGE: a title and the line under it.
  char title[16]{};
  char sub[40]{};
  // SKY: the look, the weather to draw, and the weather now with it.
  WxLook look{WxLook::SKY};
  WxIcon icon{WxIcon::CLOUD};
  bool night{false};
  char temp[8]{};    // "62", "-4": the page draws the degree ring after it
  char feels[24]{};  // "Feels like 57°", "Feels 57°" (64 wide, and the big picture's strip); "" for none
  char words[20]{};  // "Some clouds"
  // A bigger screen's columns: kWxCols, else 0.
  uint8_t cols{0};
  WxCol col[kWxCols];
  // The day ahead: now and each hour after it in tenths of a degree F
  // (kWxNoFact for an hour the read hasn't), and the labels.
  int16_t day10[kWxDayHours + 1]{};
  uint8_t marks{0};
  WxDayMark mark[kWxDayMarks];
  WxpData posters;  // the posters' readings
  // The line: on the ground under the sky, or under a message for a live
  // game. "" for none, and on the day ahead.
  WxFact fact{WxFact::HILO};
  char line[56]{};
  uint32_t line_rgb{kWxsLight};
};

struct WxPageIn {
  bool town{false};       // a town is set
  const char *addr{nullptr};  // the device page's address ("gameday-74de74.local"), for the ask with no town
  bool not_found{false};  // the lookup answered and knows no such place
  bool fresh{false};      // a forecast read within kWxFreshMs
  Trouble trouble{Trouble::NONE};  // the last read or lookup failed, and why (trouble.h)
  bool fahrenheit{true};
  WxHold hold{WxHold::TURNS};  // the bottom line's setting
  WxLook look{WxLook::SKY};    // the look up now (wx_look_now)
  int16_t press10_3h{kWxNoFact};  // the pressure's change (WxPressure)
  int16_t w{128}, h{64};  // the screen
  int32_t now_min{0};     // the panel's local time, minutes since 1970-01-01
  int64_t epoch{0};       // for the turns
  // Live games of the owner's, theirs first on each: up to two.
  uint8_t n_live{0};
  const GameSnapshot *live[2]{nullptr, nullptr};
};

// Colors of a live game, rain on the way and the chance of rain.
constexpr uint32_t kWxRgbLive = 0xFFFFFF;
constexpr uint32_t kWxRgbRain = 0x50A8FF;
constexpr uint32_t kWxRgbStorm = 0xFFD040;
constexpr uint32_t kWxRgbSnow = 0xD8E8FF;

// A 256x64 strip or a 128x128 square: the hour columns as well as the line.
inline bool wx_page_big(int w, int h) { return h >= 128 || w >= 256; }

// The hour columns a look shows: six on a strip or a square, three on the
// big picture's 192x64 (three modules in a row), in the 64 pixels its
// 128x64 words leave on the right, else none.
constexpr uint8_t kWxColsThreeWide = 3;
inline uint8_t wx_page_cols(int w, int h, WxLook look) {
  if (wx_page_big(w, h))
    return kWxCols;
  return look == WxLook::BIG && w >= 192 ? kWxColsThreeWide : 0;
}

// The line's letters: 12 on a 64 wide screen, else one per 5 pixels.
inline size_t wx_line_max(int w) { return w < 128 ? 12 : (size_t) w / 5; }

// The high and low's letters: 13 on a 64 wide screen. They end in a digit,
// whose last column is blank in Spleen 5x8, so "Hi -23 Lo -29" is whole on
// its 64 pixels.
inline size_t wx_hilo_max(int w) { return w < 128 ? kWxRowNarrow : wx_line_max(w); }

// Letters in UTF-8 text: "°" is one.
inline size_t wx_letters(const char *s) {
  size_t n = 0;
  for (; *s != '\0'; s++)
    n += ((unsigned char) *s & 0xC0) != 0x80;
  return n;
}

// "4PM", "12AM" for a local hour 0 to 23.
inline void wx_hour_text(char *out, size_t n, int hour) {
  hour = ((hour % 24) + 24) % 24;
  snprintf(out, n, "%d%s", hour % 12 == 0 ? 12 : hour % 12, hour < 12 ? "AM" : "PM");
}

// "5:22 PM", or "5:22" without the AM or PM, for minutes into the day.
inline void wx_clock_text(char *out, size_t n, int minutes, bool ampm) {
  const int h = minutes / 60 % 24, m = minutes % 60;
  snprintf(out, n, ampm ? "%d:%02d %s" : "%d:%02d", h % 12 == 0 ? 12 : h % 12, m, h < 12 ? "AM" : "PM");
}

// Local hours since 1970 of a time in local minutes.
inline int32_t wx_now_hour(int32_t now_min) { return now_min >= 0 ? now_min / 60 : (now_min - 59) / 60; }

// The hour h (local hours since 1970) of the forecast, nullptr when the read
// doesn't have it.
inline const WxHourly *wx_hour_at(const WxForecast &f, int32_t h) {
  const int32_t k = h - f.hour0;
  if (f.hour0 == 0 || k < 0 || k >= (int32_t) f.n_hours || f.hours[k].code == 255)
    return nullptr;
  return &f.hours[k];
}

// The hour n hours after hour h (local hours since 1970), counting only the
// hours that come: on the night clocks spring forward, two hours after
// midnight is 3 AM, since the forecast marks 2 AM skipped.
inline int32_t wx_hour_on(const WxForecast &f, int32_t h, int32_t n) {
  while (n > 0) {
    h++;
    const int32_t k = h - f.hour0;
    if (f.hour0 == 0 || k < 0 || k >= (int32_t) f.n_hours || !f.hours[k].skipped)
      n--;
  }
  return h;
}

// The i-th column's hour: 2, 4, 6 ... hours from now.
inline int32_t wx_col_hour(const WxForecast &f, int32_t now_hour, size_t i) {
  return wx_hour_on(f, now_hour, kWxColStep * (int32_t) (i + 1));
}

// The live game's line: "DAL 21 PHI 17  4:12 - 3rd" from 128 wide, ESPN's
// own status after the score while it fits; "DAL 21-17" on a 64 wide
// screen, the owner's side and the score.
inline void wx_live_text(char *out, size_t n, const GameSnapshot &g, bool wide) {
  const size_t max = wide ? kWxRowWide : kWxRowNarrow;
  char score[40];
  if (wide)
    snprintf(score, sizeof(score), "%.6s %d %.6s %d", g.team_abbr.c_str(), g.team_score, g.opp_abbr.c_str(),
             g.opp_score);
  else
    snprintf(score, sizeof(score), "%.6s %d-%d", g.team_abbr.c_str(), g.team_score, g.opp_score);
  const std::string &detail = g.short_detail;
  if (!detail.empty() && strlen(score) + 2 + detail.size() <= max)
    snprintf(out, n, "%s  %s", score, detail.c_str());
  else if (!detail.empty() && strlen(score) + 1 + detail.size() <= max)
    snprintf(out, n, "%s %s", score, detail.c_str());
  else
    snprintf(out, n, "%s", score);
}

// Rain on the way: the first hour in the next kWxRainHours with a chance of
// kWxRainPop or more, "Storms after 4 PM" ("Storms 4 PM" on a 64 wide
// screen), or "Rain now". False when none is that likely. The chance and the
// code come from different models, so a likely hour can be only cloudy: at
// freezing or under, that is snow. Freezing rain has its own codes.
inline bool wx_rain_text(char *out, size_t n, uint32_t &rgb, const WxForecast &f, int32_t now_hour, bool wide) {
  for (int32_t h = now_hour; h < now_hour + kWxRainHours; h++) {
    const WxHourly *w = wx_hour_at(f, h);
    if (w == nullptr || w->pop < kWxRainPop)
      continue;
    WxIcon icon = wx_icon(w->code, false);
    if (w->code < kWxWetCode && w->t10 <= kWxFreezing10)
      icon = WxIcon::SNOW;
    const char *word = icon == WxIcon::STORM ? "Storms" : icon == WxIcon::SNOW ? "Snow" : "Rain";
    rgb = icon == WxIcon::STORM ? kWxRgbStorm : icon == WxIcon::SNOW ? kWxRgbSnow : kWxRgbRain;
    if (h == now_hour) {
      snprintf(out, n, "%s now", word);
      return true;
    }
    const int hour = (int) (h % 24);
    snprintf(out, n, wide ? "%s after %d %s" : "%s %d %s", word, hour % 12 == 0 ? 12 : hour % 12,
             hour < 12 ? "AM" : "PM");
    return true;
  }
  return false;
}

// The highest chance of rain, snow or storms in the next kWxRainHours; -1
// when the read has none of those hours' chances.
inline int wx_pop_ahead(const WxForecast &f, int32_t now_hour) {
  int best = -1;
  for (int32_t h = now_hour; h < now_hour + kWxRainHours; h++) {
    const WxHourly *w = wx_hour_at(f, h);
    if (w != nullptr && w->pop > best)
      best = w->pop;
  }
  return best;
}

// The next sunrise or sunset after now: "Sunset 5:22 PM" ("Sunset 5:22" on
// a 64 wide screen). A sunrise longer than `max` letters is "Rise 10:15":
// from 10:00 on, "Sunrise 10:15" overflows a 64 wide screen's 12 (Anchorage
// in December). False when the forecast has neither ahead.
inline bool wx_sun_text(char *out, size_t n, const WxForecast &f, int32_t now_min, bool wide,
                        size_t max = SIZE_MAX) {
  if (f.day0 == 0)
    return false;
  for (size_t i = 0; i < kWxSunDays; i++) {
    const int32_t day = (f.day0 + (int32_t) i) * 1440;
    const int32_t rise = f.sunrise[i] != kWxNoSun ? day + f.sunrise[i] : 0;
    const int32_t set = f.sunset[i] != kWxNoSun ? day + f.sunset[i] : 0;
    const bool rise_next = rise > now_min && (set <= now_min || rise < set);
    if (rise_next || set > now_min) {
      char t[16];
      wx_clock_text(t, sizeof(t), rise_next ? f.sunrise[i] : f.sunset[i], wide);
      snprintf(out, n, "%s %s", rise_next ? "Sunrise" : "Sunset", t);
      if (rise_next && wx_letters(out) > max)
        snprintf(out, n, "Rise %s", t);
      return true;
    }
  }
  return false;
}

// Tomorrow's high and low: "Tomorrow 81 / 63" ("Tmrw 81/63" on a 64 wide
// screen, "Tmrw-136/-140" when that is over its 13 letters). False when the
// forecast has no tomorrow.
inline bool wx_tomorrow_text(char *out, size_t n, const WxForecast &f, int32_t now_min, bool fahrenheit, bool wide) {
  if (f.day0 == 0)
    return false;
  const int32_t ahead = now_min / 1440 + 1 - f.day0;
  if (ahead < 1 || ahead > 2)
    return false;
  const WxDay &d = f.next[ahead - 1];
  const int hi = wx_deg(d.hi10, fahrenheit), lo = wx_deg(d.lo10, fahrenheit);
  snprintf(out, n, wide ? "Tomorrow %d / %d" : "Tmrw %d/%d", hi, lo);
  if (!wide && wx_letters(out) > kWxRowNarrow)
    snprintf(out, n, "Tmrw%d/%d", hi, lo);
  return true;
}

// The wind in the owner's unit: mph with °F, km/h with °C.
inline int wx_wind(int16_t wind10, bool fahrenheit) {
  if (wind10 < 0)
    return 0;
  return fahrenheit ? (int) (((int32_t) wind10 * 1000 + 8047) / 16093) : (wind10 + 5) / 10;
}

// "Wind 12 mph", "Wind 19 km/h"; without the space when that is too long.
inline void wx_wind_text(char *out, size_t n, int16_t wind10, bool fahrenheit, size_t max) {
  const int v = wx_wind(wind10, fahrenheit);
  const char *unit = fahrenheit ? "mph" : "km/h";
  snprintf(out, n, "Wind %d %s", v, unit);
  if (wx_letters(out) > max)
    snprintf(out, n, "Wind %d%s", v, unit);
}

// The facts the line takes turns on, in order: each only when the read has
// it, and the next hours only where no columns show them.
struct WxLine {
  uint8_t n{0};
  WxFact fact[kWxFacts]{};
};

inline WxLine wx_line_facts(const WxPageIn &in, const WxForecast &f) {
  const int32_t now_hour = wx_now_hour(in.now_min);
  char t[48];
  uint32_t rgb = 0;
  const bool coming = wx_rain_text(t, sizeof(t), rgb, f, now_hour, true);
  const bool pop = wx_pop_ahead(f, now_hour) >= 0, wind = f.wind10 != kWxNoFact;
  WxLine l;
  auto add = [&l](WxFact x) {
    if (l.n < kWxFacts)
      l.fact[l.n++] = x;
  };
  if (in.w < 128 || coming) {
    if (coming || pop)
      add(WxFact::RAIN);
    if (wind)
      add(WxFact::WIND);
  } else if (pop || wind) {
    add(WxFact::RAIN_WIND);
  }
  add(WxFact::HILO);
  if (wx_page_cols(in.w, in.h, in.look) == 0 && wx_hour_at(f, wx_col_hour(f, now_hour, 0)) != nullptr)
    add(WxFact::HOURS);
  if (f.humidity != kWxNoFact)
    add(WxFact::HUMIDITY);
  if (wx_sun_text(t, sizeof(t), f, in.now_min, true))
    add(WxFact::SUN);
  return l;
}

// Which fact is up `epoch` seconds in: each in turn for kWxFactTurnS, and
// with a live game every other turn is the game's, `live` saying which.
struct WxTurn {
  WxFact fact{WxFact::HILO};
  uint8_t live{0};
  uint32_t round{0};  // the times the line has come round to this fact before
};

inline WxTurn wx_line_turn(const WxLine &l, uint8_t n_live, int64_t epoch) {
  const int64_t turn = epoch > 0 ? epoch / kWxFactTurnS : 0;
  WxTurn t;
  if (n_live > 0 && turn % 2 == 1) {
    t.fact = WxFact::LIVE;
    t.live = (uint8_t) ((turn / 2) % n_live);
    return t;
  }
  const int64_t k = n_live > 0 ? turn / 2 : turn;
  if (l.n > 0) {
    t.fact = l.fact[k % l.n];
    t.round = (uint32_t) (k / l.n);
  }
  return t;
}

// The fact a held line stays on. Not for TURNS.
inline WxFact wx_held_fact(WxHold hold) {
  switch (hold) {
    case WxHold::RAIN_WIND:
      return WxFact::RAIN_WIND;
    case WxHold::HOURS:
      return WxFact::HOURS;
    case WxHold::HUMIDITY:
      return WxFact::HUMIDITY;
    case WxHold::SUN:
      return WxFact::SUN;
    default:
      return WxFact::HILO;
  }
}

// The words for a fact (not LIVE: the page has the game), in rgb. "" when
// the read hasn't it. RAIN is rain on the way while there is some; RAIN_WIND
// is always the chance and the wind. `round` picks the next hours turn's
// hour (WxTurn::round).
inline void wx_fact_text(char *out, size_t n, uint32_t &rgb, WxFact fact, const WxPageIn &in, const WxForecast &f,
                         uint32_t round = 0) {
  out[0] = '\0';
  rgb = kWxsLight;
  const bool wide = in.w >= 128, fahr = in.fahrenheit;
  const size_t max = wx_line_max(in.w);
  const int32_t now_hour = wx_now_hour(in.now_min);
  char a[24] = "", b[24] = "";
  switch (fact) {
    case WxFact::RAIN_WIND:
    case WxFact::RAIN: {
      if (fact == WxFact::RAIN && wx_rain_text(out, n, rgb, f, now_hour, wide))
        return;
      const int pop = wx_pop_ahead(f, now_hour);
      if (pop >= 0)
        snprintf(a, sizeof(a), "Rain %d%%", pop);
      if (fact == WxFact::RAIN_WIND && f.wind10 != kWxNoFact)
        wx_wind_text(b, sizeof(b), f.wind10, fahr, max);
      const bool both = a[0] != '\0' && b[0] != '\0';
      snprintf(out, n, "%s%s%s", a, both ? "  " : "", b);
      // Held on a 64 wide screen, both in its 12 letters: "20% 12 mph",
      // "100% 161km/h"
      if (both && wx_letters(out) > max) {
        const int wind = wx_wind(f.wind10, fahr);
        const char *unit = fahr ? "mph" : "km/h";
        snprintf(out, n, "%d%% %d %s", pop, wind, unit);
        if (wx_letters(out) > max)
          snprintf(out, n, "%d%% %d%s", pop, wind, unit);
      }
      return;
    }
    case WxFact::WIND:
      if (f.wind10 != kWxNoFact)
        wx_wind_text(out, n, f.wind10, fahr, max);
      return;
    case WxFact::HILO: {
      const int local_hour = (int) (((now_hour % 24) + 24) % 24);
      if (local_hour >= kWxLateHour && wx_tomorrow_text(out, n, f, in.now_min, fahr, wide))
        return;
      const int hi = wx_deg(f.today.hi10, fahr), lo = wx_deg(f.today.lo10, fahr);
      snprintf(out, n, wide ? "Hi %d  Lo %d" : "Hi %d Lo %d", hi, lo);
      // From -99 to 199 the longest is 13. Only a low of -100 or under is
      // over it ("Hi -90 Lo -105"), and the readers keep -150 to 200 F, so
      // "Hi-150 Lo-150" is the longest left.
      if (wx_letters(out) > wx_hilo_max(in.w))
        snprintf(out, n, "Hi%d Lo%d", hi, lo);
      return;
    }
    case WxFact::HOURS: {
      if (!wx_page_big(in.w, in.h)) {
        // One hour a turn, in 6x12 (wxs_line): "1 PM  68°", "1 PM 68°" on a
        // 64 wide screen, 2 hours out, then 4, then 6, of those the read has
        size_t have = 0;
        while (have < kWxLineHours && wx_hour_at(f, wx_col_hour(f, now_hour, have)) != nullptr)
          have++;
        if (have == 0)
          return;
        const int32_t h = wx_col_hour(f, now_hour, round % have);
        const int hour = (int) (((h % 24) + 24) % 24);
        snprintf(out, n, wide ? "%d %s  %d\xC2\xB0" : "%d %s %d\xC2\xB0", hour % 12 == 0 ? 12 : hour % 12,
                 hour < 12 ? "AM" : "PM", wx_deg(wx_hour_at(f, h)->t10, fahr));
        return;
      }
      // Held on a 256x64 or 128x128: "1PM 68° 3PM 73° 5PM 74°" while it fits
      size_t len = 0;
      for (size_t i = 0; i < kWxLineHours; i++) {
        const int32_t h = wx_col_hour(f, now_hour, i);
        const WxHourly *w = wx_hour_at(f, h);
        if (w == nullptr)
          break;
        const int hour = (int) (((h % 24) + 24) % 24);
        snprintf(a, sizeof(a), "%s%d%s %d\xC2\xB0", len > 0 ? " " : "", hour % 12 == 0 ? 12 : hour % 12,
                 hour < 12 ? "AM" : "PM", wx_deg(w->t10, fahr));
        if (wx_letters(out) + wx_letters(a) > max || len + strlen(a) + 1 > n)
          break;
        memcpy(out + len, a, strlen(a) + 1);
        len += strlen(a);
      }
      return;
    }
    case WxFact::HUMIDITY:
      // "Humid 100%" where "Humidity 100%" is a letter too long
      if (f.humidity != kWxNoFact) {
        snprintf(out, n, "Humidity %d%%", (int) f.humidity);
        if (wx_letters(out) > max)
          snprintf(out, n, "Humid %d%%", (int) f.humidity);
      }
      return;
    case WxFact::SUN:
      wx_sun_text(out, n, f, in.now_min, wide, max);
      return;
    case WxFact::LIVE:
      return;
  }
}

inline void wx_page_message(WxPageView &v, const char *sub) {
  v.screen = WxPageScreen::MESSAGE;
  snprintf(v.title, sizeof(v.title), "Weather");
  snprintf(v.sub, sizeof(v.sub), "%s", sub);
}

// The day ahead's hours and labels. False when the read has no hour after
// now to draw the line to.
inline bool wx_day_fill(WxPageView &v, const WxPageIn &in, const WxForecast &f, int32_t now_hour) {
  int last = 0;
  v.day10[0] = (int16_t) f.t10;
  // The i-th point is the i-th hour that comes (wx_hour_on)
  int32_t hour[kWxDayHours + 1];
  hour[0] = now_hour;
  for (int i = 1; i <= kWxDayHours; i++) {
    hour[i] = wx_hour_on(f, hour[i - 1], 1);
    const WxHourly *w = wx_hour_at(f, hour[i]);
    v.day10[i] = w != nullptr ? w->t10 : kWxNoFact;
    if (w != nullptr)
      last = i;
  }
  if (last == 0)
    return false;
  const int step = in.w >= 256 ? 2 : 4;
  v.marks = 0;
  for (int i = step; i < kWxDayHours && i <= last && v.marks < kWxDayMarks; i += step) {
    WxDayMark &m = v.mark[v.marks++];
    m.at = (uint8_t) i;
    wx_hour_text(m.time, sizeof(m.time), (int) (hour[i] % 24));
    if (in.w >= 128 && v.day10[i] != kWxNoFact)
      snprintf(m.temp, sizeof(m.temp), "%d\xC2\xB0", wx_deg(v.day10[i], in.fahrenheit));
  }
  return true;
}

// The heat with the damp in it, in the shade: Australia's Bureau of
// Meteorology's estimate of the wet bulb globe temperature, C.
inline float wx_heat(float t_c, float vapor_hpa) { return 0.567f * t_c + 0.393f * vapor_hpa + 3.94f; }
inline float wx_vapor(float dew_c) { return 6.105f * expf(17.27f * dew_c / (237.7f + dew_c)); }

// The moon's age as part of its round, 0 new and 0.5 full, from a new moon in
// January 2000. Half a day off at most.
inline float wx_moon_phase(int64_t epoch) {
  constexpr int64_t kNew = 947182440, kRoundS = 2551443;
  const int64_t s = (epoch - kNew) % kRoundS;
  return (float) (s < 0 ? s + kRoundS : s) / (float) kRoundS;
}

// Night at now_min by the day's sunrise and sunset, which a forecast read
// before one of them still has right; its own word without the two.
inline bool wx_night_now(const WxForecast &f, int32_t now_min) {
  const uint32_t day = (uint32_t) (now_min / 1440 - f.day0);
  if (day >= kWxSunDays || f.sunrise[day] == kWxNoSun || f.sunset[day] == kWxNoSun)
    return f.night;
  const int32_t m = now_min % 1440, rise = f.sunrise[day], set = f.sunset[day];
  // The last part turns it around for a sunset past midnight, in the early hours
  return ((m < rise) == (m < set)) != (set < rise);
}

// The posters' readings: what the source gave, and what the panel works out
// itself, the storms from the hours ahead, the heat and the moon.
inline void wx_posters_fill(WxpData &d, const WxPageIn &in, const WxForecast &f, int32_t now_hour) {
  const WxMore &m = f.more;
  auto got = [&d](WxpKind k, int16_t v) {
    if (v != kWxNoFact)
      d.set(k);
    return v != kWxNoFact;
  };
  d.metric = !in.fahrenheit;
  d.night = wx_night_now(f, in.now_min);
  d.code = f.code;
  d.temp = (int16_t) wx_deg(f.t10, in.fahrenheit);
  d.hi = (int16_t) wx_deg(f.today.hi10, in.fahrenheit);
  d.lo = (int16_t) wx_deg(f.today.lo10, in.fahrenheit);
  d.feels_known = f.feel10 != kWxNoFact;
  if (d.feels_known)
    d.feels = (int16_t) wx_deg(f.feel10, in.fahrenheit);
  if (got(WxpKind::UV, m.uv10))
    d.uv = m.uv10 / 10.0f;
  if (got(WxpKind::GUST, m.gust10))
    d.gust = m.gust10 / 16.09344f;
  if (got(WxpKind::DEW, m.dew10)) {
    d.dew = (int16_t) wx_deg(m.dew10, in.fahrenheit);
    d.dew_f = m.dew10 / 10.0f;
  }
  if (got(WxpKind::VISIBILITY, m.sight))
    d.visibility = m.sight / 160.9344f;
  if (got(WxpKind::CLOUDS, m.clouds))
    d.clouds = m.clouds;
  if (got(WxpKind::PRESSURE, m.press10)) {
    d.pressure = m.press10 / 338.639f;
    d.trend_known = in.press10_3h != kWxNoFact;
    if (d.trend_known)
      d.trend = in.press10_3h / 338.639f;
  }
  if (got(WxpKind::RAIN, m.rain100))
    d.rain = m.rain100 / 2540.0f;
  if (m.snow10 != kWxNoFact)
    d.snow = m.snow10 / 254.0f;
  if (got(WxpKind::SNOW, m.depth))
    d.depth = m.depth / 25.4f;
  const float t_c = (f.t10 - 320) / 18.0f;
  if (d.feels_known && (m.dew10 != kWxNoFact || f.humidity != kWxNoFact)) {
    d.set(WxpKind::HEAT);
    d.heat = wx_heat(t_c, m.dew10 != kWxNoFact ? wx_vapor((m.dew10 - 320) / 18.0f) : wx_vapor(t_c) * f.humidity / 100.0f);
  }
  if (in.epoch > 0) {
    d.set(WxpKind::MOON);
    d.moon = wx_moon_phase(in.epoch);
  }
  // The first hour forecast as storms, of the next few. A storm brings rain,
  // so where rain is under 5% likely it isn't one to tell of
  constexpr int kStormHours = 7;
  d.hour = d.storm_hour = (uint8_t) (now_hour % 24);
  int32_t h = now_hour;
  for (int i = 0; i < kStormHours; i++, h = wx_hour_on(f, h, 1)) {
    const WxHourly *w = wx_hour_at(f, h);
    if (w == nullptr || w->code < 95 || w->code > 99 || (w->pop >= 0 && w->pop < 5))
      continue;
    if (!d.has(WxpKind::STORM))
      d.storm_hour = (uint8_t) (h % 24);
    d.set(WxpKind::STORM);
    d.storm = std::max(d.storm, (float) w->pop);
  }
}

// The posters' own memory, one for every page that draws them: only one is up
// at a time. Made the first time, and again for another size of screen,
// which only a host test has.
inline WxpKeep &wx_posters_keep(int w, int h) {
  static WxpKeep *keep = nullptr;
  static int kw = 0, kh = 0;
  if (keep == nullptr)
    keep = new (psram_alloc(sizeof(WxpKeep))) WxpKeep();
  if (kw != w || kh != h) {
    psram_free(keep->old);
    wxp_begin(*keep, psram_alloc(wxp_buffer_bytes(w, h)), w, h);
    kw = w;
    kh = h;
  }
  return *keep;
}

// The page for now.
inline void wx_page_compose(const WxPageIn &in, const WxForecast &f, WxPageView &v) {
  v = WxPageView{};
  const bool wide = in.w >= 128;
  // A message: under it, a live game of the owner's, two in turns, unless
  // the line is held.
  auto live_line = [&](uint8_t i) {
    if (i < in.n_live && in.live[i] != nullptr) {
      wx_live_text(v.line, sizeof(v.line), *in.live[i], wide);
      v.line_rgb = kWxRgbLive;
    }
  };
  char ask[sizeof(v.sub)];
  wx_town_ask(ask, sizeof(ask), in.addr);
  const char *msg = !in.town                   ? ask
                    : in.not_found             ? "Town not found"
                    : !in.fresh || !f.valid    ? (in.trouble != Trouble::NONE ? trouble_head(in.trouble) : "Getting the forecast")
                                               : nullptr;
  if (msg != nullptr) {
    wx_page_message(v, msg);
    if (in.n_live > 0 && in.hold == WxHold::TURNS) {
      v.fact = WxFact::LIVE;
      live_line((uint8_t) ((in.epoch > 0 ? in.epoch / kWxFactTurnS : 0) % in.n_live));
    }
    return;
  }

  v.screen = WxPageScreen::SKY;
  v.look = in.look;
  const bool fahr = in.fahrenheit;
  const int32_t now_hour = wx_now_hour(in.now_min);
  if (v.look == WxLook::DAY && !wx_day_fill(v, in, f, now_hour))
    v.look = WxLook::SKY;
  v.night = f.night;
  v.icon = wx_icon(f.code, f.night);
  snprintf(v.temp, sizeof(v.temp), "%d", wx_deg(f.t10, fahr));
  // The big picture's 128x64 page has 66 pixels beside the picture: "Feels
  // 57°" there. Its square writes "Feels like" over two lines. The day
  // ahead's square has it short, as its sheet does.
  const bool feels_short =
      !wide || (v.look == WxLook::BIG && in.h < 128) || (v.look == WxLook::DAY && in.h >= 128);
  if (f.feel10 != kWxNoFact)
    snprintf(v.feels, sizeof(v.feels), feels_short ? "Feels %d\xC2\xB0" : "Feels like %d\xC2\xB0",
             wx_deg(f.feel10, fahr));
  snprintf(v.words, sizeof(v.words), "%s", wx_words(f.code, false));
  // The day ahead has its hours under the line in place of the line of facts
  if (v.look == WxLook::DAY)
    return;
  if (v.look == WxLook::POSTERS) {
    wx_posters_fill(v.posters, in, f, now_hour);
    snprintf(v.posters.words, sizeof(v.posters.words), "%s", v.words);
    return;
  }

  v.cols = wx_page_cols(in.w, in.h, v.look);
  if (v.cols > 0) {
    for (size_t i = 0; i < v.cols; i++) {
      const int32_t h = wx_col_hour(f, now_hour, i);
      WxCol &c = v.col[i];
      wx_hour_text(c.time, sizeof(c.time), (int) (h % 24));
      const WxHourly *w = wx_hour_at(f, h);
      if (w == nullptr) {
        snprintf(c.temp, sizeof(c.temp), "--");
        continue;
      }
      c.on = true;
      snprintf(c.temp, sizeof(c.temp), "%d\xC2\xB0", wx_deg(w->t10, fahr));
      if (w->pop >= 0)
        snprintf(c.pop, sizeof(c.pop), "%d%%", (int) w->pop);
    }
  }

  if (in.hold != WxHold::TURNS) {
    // Held on the next hours, the hours take turns among themselves
    v.fact = wx_held_fact(in.hold);
    wx_fact_text(v.line, sizeof(v.line), v.line_rgb, v.fact, in, f,
                 (uint32_t) (in.epoch > 0 ? in.epoch / kWxFactTurnS : 0));
    if (v.line[0] == '\0') {
      // The forecast hasn't it (no sunset in a polar winter): the high and
      // low, which every forecast has, rather than bare ground
      v.fact = WxFact::HILO;
      wx_fact_text(v.line, sizeof(v.line), v.line_rgb, v.fact, in, f);
    }
    return;
  }
  const WxTurn t = wx_line_turn(wx_line_facts(in, f), in.n_live, in.epoch);
  v.fact = t.fact;
  if (t.fact == WxFact::LIVE)
    live_line(t.live);
  else
    wx_fact_text(v.line, sizeof(v.line), v.line_rgb, t.fact, in, f, t.round);
}

// ---- On the screen ----------------------------------------------------------

// The page's Spleen fonts: 5x8, 6x12, 8x16, 12x24 (the 64x64 temperature,
// digits and the minus only) and 16x32.
enum class WxsFont : uint8_t { F8, F12, F16, F24, F32 };
inline int wxs_cell_w(WxsFont f) {
  return f == WxsFont::F8 ? 5 : f == WxsFont::F12 ? 6 : f == WxsFont::F16 ? 8 : f == WxsFont::F24 ? 12 : 16;
}
inline int wxs_cell_h(WxsFont f) {
  return f == WxsFont::F8 ? 8 : f == WxsFont::F12 ? 12 : f == WxsFont::F16 ? 16 : f == WxsFont::F24 ? 24 : 32;
}

// A line of text the page draws over the sky, with a one pixel `edge` all
// round when `outlined`.
constexpr uint8_t kWxsTexts = 24;  // the weather now and the line take 4 (5 on the big picture square), six columns 18
struct WxsText {
  int16_t x{0}, y{0};  // its top left
  WxsFont font{WxsFont::F8};
  bool outlined{false};
  uint32_t rgb{0xFFFFFF}, edge{0};
  char s[56]{};
};
struct WxsTexts {
  WxsText t[kWxsTexts]{};
  uint8_t n{0};
};

inline int wxs_text_w(const char *s, WxsFont font) { return (int) wx_letters(s) * wxs_cell_w(font); }

// The blank columns left of the first letter's ink in Spleen, for a line
// that starts with a digit, the minus or a capital, as the weather now
// does. Lines in different fonts start their ink on one edge with it: the
// 16x32 digits have two blank columns where Feels like has none.
inline int wxs_lead(const char *s, WxsFont font) {
  const char c = s[0];
  const bool thin = c == '1' || c == 'I';
  switch (font) {
    case WxsFont::F32:
      return thin ? 3 : (c == 'J' || c == 'T') ? 1 : 2;
    case WxsFont::F24:
      return thin || c == '-' ? 2 : 1;
    case WxsFont::F16:
      return thin || c == '-' ? 1 : 0;
    default:
      return thin ? 1 : 0;
  }
}

inline void wxs_put(WxsTexts &out, int x, int y, const char *s, WxsFont font, uint32_t rgb, uint32_t edge = 0,
                    bool outlined = false) {
  if (out.n >= kWxsTexts || s == nullptr || s[0] == '\0')
    return;
  WxsText &t = out.t[out.n++];
  t.x = (int16_t) x;
  t.y = (int16_t) y;
  t.font = font;
  t.rgb = rgb;
  t.edge = edge;
  t.outlined = outlined;
  snprintf(t.s, sizeof(t.s), "%s", s);
}

// Centered on cx, as the mockup's ctext is.
inline void wxs_put_c(WxsTexts &out, int cx, int y, const char *s, WxsFont font, uint32_t rgb) {
  const int w = wxs_text_w(s, font);
  wxs_put(out, cx - (w >= 0 ? w / 2 : 0), y, s, font, rgb);
}

// Where the sky look's weather now starts its ink: x 5, x 3 on a 64 wide
// screen.
constexpr int kWxsEdge = 5;
constexpr int kWxsEdgeSmall = 3;

// The line of facts along the bottom, centered: 5x8 from h - 9, and the next
// hours turn of a 64x64 or 128x64 in 6x12 a row higher. The hours, AM, PM,
// the digits, the minus and the ring hang nothing below the line, so its ink
// takes the rows h - 9 to h - 2 the 5x8 line uses, on the dark ground.
inline void wxs_line(WxsTexts &out, const F1Frame &f, const WxPageView &v) {
  if (v.fact == WxFact::HOURS && !wx_page_big(f.w, f.h))
    wxs_put_c(out, f.w / 2, f.h - 10, v.line, WxsFont::F12, v.line_rgb);
  else
    wxs_put_c(out, f.w / 2, f.h - 9, v.line, WxsFont::F8, v.line_rgb);
}

// The degree sign after the big temperature: a ring 2r+1 across from (x, y),
// on a disc of the outline one pixel wider all round (none on black).
inline void wxs_degree(F1Frame &f, int x, int y, int r, uint32_t rgb, uint32_t edge, bool disc = true) {
  const float c = (float) r;
  for (int j = -1; j <= 2 * r + 1; j++)
    for (int i = -1; i <= 2 * r + 1; i++) {
      const float d = sqrtf((i - c) * (i - c) + (j - c) * (j - c));
      if (disc && d <= c + 1.3f)
        f1_px(f, x + i, y + j, edge);
      if (d >= c - 0.5f && d <= c + 0.5f)
        f1_px(f, x + i, y + j, rgb);
    }
}

// The six columns: the hour, the temperature and the chance of rain, each
// cw wide from x0, from row y0.
inline void wxs_columns(WxsTexts &out, const WxPageView &v, int x0, int y0, int cw) {
  for (size_t i = 0; i < v.cols && i < kWxCols; i++) {
    const WxCol &c = v.col[i];
    const int cx = x0 + cw * (int) i + cw / 2;
    wxs_put_c(out, cx, y0, c.time, WxsFont::F8, kWxsLight);
    wxs_put_c(out, cx + 1, y0 + 9, c.temp, WxsFont::F8, kWxsWhite);
    wxs_put_c(out, cx + 1, y0 + 18, c.pop, WxsFont::F8, kWxRgbRain);
  }
}

// The big picture page: the picture on black (weather_big.h), the weather
// now beside it (under it on the square) in plain colors, no outline, the
// hour columns on a strip's right half and on the square under the words.
// The places the big picture's sheets were drawn with.
inline void wx_big_page_draw(F1Frame &f, const WxPageView &v, uint32_t ms, WxsTexts &out) {
  wx_big(f, v.icon, v.night, ms);
  const bool square = f.h >= 128, small = f.w < 128;
  const int digits = (int) wx_letters(v.temp);
  if (square) {
    // "104" or "-12" starts further left, so its ring clears "Feels", and
    // the ring sits level with the digits' tops, under the rain and snow
    // falling from the picture's cloud
    const bool three = digits >= 3;
    const int x = three ? 4 : 12;
    wxs_put(out, x, 46, v.temp, WxsFont::F32, kWxsWhite);
    wxs_degree(f, x + 2 + 16 * digits, three ? 52 : 50, 2, kWxsWhite, 0, false);
    // "Feels" over "like 57°"
    const char *rest = strchr(v.feels, ' ');
    if (rest != nullptr) {
      char feels[8];
      snprintf(feels, sizeof(feels), "%.*s", (int) (rest - v.feels), v.feels);
      wxs_put(out, 62, 52, feels, WxsFont::F12, kWxsFeel);
      wxs_put(out, 62, 64, rest + 1, WxsFont::F12, kWxsFeel);
    }
    wxs_put_c(out, 64, 79, v.words, WxsFont::F12, kWxsLight);
    wxs_columns(out, v, 1, 93, 21);
  } else if (small) {
    // Beside the picture, 28 pixels: "104" or "-12" in 12x24 would be 36
    // wide, so three characters take 8x16
    if (digits >= 3) {
      wxs_put(out, 36, 9, v.temp, WxsFont::F16, kWxsWhite);
      wxs_degree(f, 37 + 8 * digits, 11, 1, kWxsWhite, 0, false);
    } else {
      wxs_put(out, 36, 5, v.temp, WxsFont::F24, kWxsWhite);
      wxs_degree(f, 37 + 12 * digits, 8, 1, kWxsWhite, 0, false);
    }
    wxs_put_c(out, 32, 33, v.feels, WxsFont::F12, kWxsFeel);
    wxs_put_c(out, 32, 45, v.words, WxsFont::F8, kWxsLight);
  } else {
    wxs_put(out, 62, -2, v.temp, WxsFont::F32, kWxsWhite);
    wxs_degree(f, 64 + 16 * digits, 2, 2, kWxsWhite, 0, false);
    wxs_put(out, 62, 28, v.feels, WxsFont::F12, kWxsFeel);
    wxs_put(out, 62, 42, v.words, WxsFont::F8, kWxsLight);
    // Six columns on the strip's right half, three on 192x64's right 64
    wxs_columns(out, v, 128, 15, 21);
  }
  wxs_line(out, f, v);
}

// The day ahead page: on black, the line and its fill (weather_day.h), the
// weather now at the top left in plain colors, the picture small in the top
// right corner, the hours under the line and their temperatures over it.
// The places its sheets were drawn with (the Weather page's day ahead look,
// sheets 1 and 2).
inline void wx_day_page_draw(F1Frame &f, const WxPageView &v, uint32_t ms, WxsTexts &out) {
  wxb_clear(f);
  const WxdLine l = wx_day_line(f, v.day10);
  wx_day(f, l, ms);
  const WxbBox b = wx_day_box(f);
  wx_big_in(f, b, v.icon, v.night, ms);
  const bool square = f.h >= 128, strip = !square && f.w >= 256, small = f.w < 128;
  const int d = (int) wx_letters(v.temp);
  if (square) {
    wxs_put(out, 2, 0, v.temp, WxsFont::F32, kWxsWhite);
    wxs_degree(f, 4 + 16 * d, 4, 2, kWxsWhite, 0, false);
    wxs_put(out, 2, 32, v.feels, WxsFont::F12, kWxsFeel);
    wxs_put(out, 2, 46, v.words, WxsFont::F8, kWxsLight);
  } else if (strip) {
    wxs_put(out, 2, 0, v.temp, WxsFont::F24, kWxsWhite);
    wxs_degree(f, 3 + 12 * d, 3, 1, kWxsWhite, 0, false);
    wxs_put(out, 14 + 12 * d, 1, v.feels, WxsFont::F12, kWxsFeel);
    wxs_put(out, 14 + 12 * d, 13, v.words, WxsFont::F8, kWxsLight);
  } else {
    wxs_put(out, 1, 0, v.temp, WxsFont::F16, kWxsWhite);
    wxs_degree(f, 2 + 8 * d, 2, 1, kWxsWhite, 0, false);
    if (small) {
      // No room for the words beside the picture. Two rows under the
      // sheet's 18, so a long one clears the rain falling to the picture's
      // last row and the tips of the sun's rays just under it.
      wxs_put(out, 1, 20, v.feels, WxsFont::F8, kWxsFeel);
    } else {
      // "Feels 104°" where "Feels like 104°" would run into the picture
      const int x = 10 + 8 * d;
      char feels[24];
      snprintf(feels, sizeof(feels), "%s", v.feels);
      if (x + wxs_text_w(feels, WxsFont::F8) > b.x - kWxbSpill && strncmp(feels, "Feels like ", 11) == 0)
        snprintf(feels, sizeof(feels), "Feels %s", v.feels + 11);
      wxs_put(out, x, 1, feels, WxsFont::F8, kWxsFeel);
      wxs_put(out, x, 10, v.words, WxsFont::F8, kWxsLight);
    }
  }
  for (uint8_t i = 0; i < v.marks && i < kWxDayMarks; i++) {
    const WxDayMark &m = v.mark[i];
    const int x = wx_day_x(f, m.at);
    wxs_put_c(out, x, l.a.bot + 2, m.time, WxsFont::F8, kWxdLabel);
    if (m.temp[0] != '\0' && m.at <= kWxDayHours && v.day10[m.at] != kWxNoFact) {
      const int w = wxs_text_w(m.temp, WxsFont::F8);
      const int top = wx_day_top_in(l, x + 2 - w / 2 - 1, x + 2 + w / 2 + 1);
      wxs_put_c(out, x + 2, top - 9, m.temp, WxsFont::F8, wx_day_heat(v.day10[m.at]));
    }
  }
}

// How often the Weather page, and Flights with the weather up, draws: five
// frames a second, and for the posters up to twenty, a third of the panel's
// time at most. pages/weather.yaml and pages/flights.yaml ask every 50 ms.
struct WxPace {
  static constexpr uint32_t kSlowMs = 200, kFastMs = 50, kSlackMs = 10;
  uint32_t at{0}, wait{0};
  bool posters{false};  // wx_page_draw drew them

  bool due(uint32_t ms) {
    if (ms - this->at + kSlackMs < this->wait)
      return false;
    this->at = ms;
    this->posters = false;
    return true;
  }
  void drew(uint32_t ms) {
    const uint32_t took = ms - this->at;
    this->wait = !this->posters ? kSlowMs : std::max(kFastMs, took * 3);
  }
};

// Set by firmware/pages/weather.yaml around a page change the panel makes
// itself (After the game), so the page select's callback doesn't take it
// for somebody picking Weather.
struct WxPageFlags {
  bool own_change{false};
  WxPace pace;
};
inline WxPageFlags &wxp_flags() {
  static WxPageFlags f;
  return f;
}

// The page into the frame, `ms` after the page came up. The sky look: the
// sky, the degree ring, and on a strip the shade behind the hour columns.
// `out` gets the texts the page draws over it, in order. The mockup's
// places: the Weather page's sky look, sheets 3 and 5.
inline void wx_page_draw(F1Frame &f, const WxPageView &v, uint32_t ms, WxsTexts &out) {
  out.n = 0;
  if (v.screen != WxPageScreen::SKY)
    return;
  if (v.look == WxLook::BIG) {
    wx_big_page_draw(f, v, ms, out);
    return;
  }
  if (v.look == WxLook::DAY) {
    wx_day_page_draw(f, v, ms, out);
    return;
  }
  if (v.look == WxLook::POSTERS) {
    wxp_flags().pace.posters = true;
    wx_posters(f, wx_posters_keep(f.w, f.h), v.posters, ms);
    return;
  }
  wx_sky(f, v.icon, v.night, ms);
  const uint32_t edge = wx_sky_outline(v.icon, v.night);
  const bool square = f.h >= 128, strip = !square && f.w >= 256, small = f.w < 128;
  const int digits = (int) wx_letters(v.temp);
  // The temperature, Feels like and the words start their ink on one edge,
  // in from the border; the line under them stays centered
  const int e = small ? kWxsEdgeSmall : kWxsEdge;
  if (square) {
    const int tx = e - wxs_lead(v.temp, WxsFont::F32);
    wxs_put(out, tx, 22, v.temp, WxsFont::F32, kWxsWhite, edge, true);
    wxs_degree(f, tx + 2 + 16 * digits, 26, 2, kWxsWhite, edge);
    wxs_put(out, e - wxs_lead(v.feels, WxsFont::F12), 54, v.feels, WxsFont::F12, kWxsFeel, edge, true);
    wxs_put(out, e - wxs_lead(v.words, WxsFont::F12), 69, v.words, WxsFont::F12, kWxsWhite, edge, true);
    wxs_columns(out, v, 1, wx_sky_ground_top(f), 21);
  } else if (small) {
    const int tx = e - wxs_lead(v.temp, WxsFont::F24);
    wxs_put(out, tx, 0, v.temp, WxsFont::F24, kWxsWhite, edge, true);
    wxs_degree(f, tx + 1 + 12 * digits, 3, 1, kWxsWhite, edge);
    wxs_put(out, e - wxs_lead(v.feels, WxsFont::F12), 25, v.feels, WxsFont::F12, kWxsFeel, edge, true);
    wxs_put(out, e - wxs_lead(v.words, WxsFont::F8), 39, v.words, WxsFont::F8, kWxsWhite, edge, true);
  } else {
    const int tx = e - wxs_lead(v.temp, WxsFont::F32);
    wxs_put(out, tx, -2, v.temp, WxsFont::F32, kWxsWhite, edge, true);
    wxs_degree(f, tx + 2 + 16 * digits, 2, 2, kWxsWhite, edge);
    wxs_put(out, e - wxs_lead(v.feels, WxsFont::F12), 28, v.feels, WxsFont::F12, kWxsFeel, edge, true);
    wxs_put(out, e - wxs_lead(v.words, WxsFont::F8), 42, v.words, WxsFont::F8, kWxsWhite, edge, true);
    if (strip) {
      // The right of the strip: a shade of the outline behind the columns
      WxsBlend shade(edge, 0.72f);
      for (int y = 12; y < 46; y++)
        for (int x = 123; x < 254; x++)
          shade(f.px[y * (f.stride > 0 ? f.stride : f.w) + x]);
      wxs_columns(out, v, 123, 15, 22);
    }
  }
  wxs_line(out, f, v);
}


}  // namespace espn

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif
