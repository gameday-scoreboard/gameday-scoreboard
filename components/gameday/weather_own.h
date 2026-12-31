// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// What the weather sources an owner can pick share (pirate.h, tomorrow_io.h):
// their times, hours and suns as the panel's forecast keeps them, and the
// waits after a failed read. While one fails, the panel reads its usual
// sources instead. Pure, with no ESPHome includes, so the host tests compile
// it directly.
#pragma once

#include "poll_timing.h"
#include "weather.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace espn {

// An epoch on the panel's clock, as minutes since 1970-01-01, or 0 when it
// isn't a time.
inline int32_t own_minutes(int64_t at, WxUtcOffset offset) {
  if (at <= 0 || at > 32503680000LL)  // the year 3000
    return 0;
  return (int32_t) ((at + offset(at)) / 60);
}

// "2026-12-23T07:00:00-06:00", or with a Z for UTC, as an epoch; 0 when it
// isn't one.
inline int64_t own_epoch(const char *t) {
  const int32_t local = wx_local_minutes(t);
  // "2026-1-2T3:4" is a time too, and ends before the zone would start
  const char *zone = local == 0 || strlen(t) < 16 ? nullptr : strpbrk(t + 16, "Z+-");
  if (zone == nullptr)
    return 0;
  int h = 0, m = 0;
  if (*zone != 'Z') {
    char *end = nullptr;
    h = (int) strtol(zone + 1, &end, 10);
    if (end != zone + 3 || *end != ':')
      return 0;
    m = (int) strtol(zone + 4, &end, 10);
    if (end != zone + 6 || h < 0 || h > 14 || m < 0 || m > 59)
      return 0;
  }
  return ((int64_t) local - (*zone == '-' ? -1 : 1) * (h * 60 + m)) * 60;
}

// Day i's sunrise and sunset; date is the day's, as days since 1970-01-01.
inline void own_suns(WxForecast &f, size_t i, int32_t date, int64_t sunrise, int64_t sunset, WxUtcOffset offset) {
  const int32_t rise = own_minutes(sunrise, offset) - date * 1440;
  const int32_t set = own_minutes(sunset, offset) - date * 1440;
  if (rise >= 0 && rise < 1440)
    f.sunrise[i] = (int16_t) rise;
  if (set >= 0 && set < 1440)
    f.sunset[i] = (int16_t) set;
}

// The hours, on the panel's clock. In the fall two are 1 AM and the first is
// kept; in the spring 2 AM never comes and is marked skipped (wx_hour_on).
class OwnHours {
 public:
  OwnHours(WxForecast &f, WxUtcOffset offset, float lat, float lon) : f_(f), offset_(offset), lat_(lat), lon_(lon) {}
  // The next one, with its chance of rain in percent. False once there is no
  // room for more.
  bool add(int64_t at, JsonVariantConst temperature, uint8_t code, float pop) {
    WxForecast &f = this->f_;
    const int32_t minutes = own_minutes(at, this->offset_);
    if (this->last_ < 0)
      f.hour0 = minutes / 60;
    const int32_t k = minutes / 60 - f.hour0;
    if (f.hour0 == 0 || minutes == 0 || k >= (int32_t) kWxHours)
      return false;
    if (k <= this->last_)
      return true;
    const int32_t before = (int32_t) ((at - 3600 + this->offset_(at - 3600)) / 3600) - f.hour0;
    if (this->last_ >= 0 && k == this->last_ + 2 && before == this->last_)
      f.hours[k - 1].skipped = true;
    this->last_ = k;
    f.n_hours = (uint8_t) (k + 1);
    int t10 = 0;
    if (!detail::wx_degrees(temperature, t10))
      return true;
    WxHourly &h = f.hours[k];
    h.t10 = (int16_t) t10;
    h.code = code;
    h.pop = (int8_t) (pop >= 0.0f && pop <= 100.0f ? (int) (pop + 0.5f) : -1);
    h.night = wx_sun_down(at, this->lat_, this->lon_);
    return true;
  }

 protected:
  WxForecast &f_;
  WxUtcOffset offset_;
  float lat_, lon_;
  int32_t last_{-1};
};

// Its name, and the state's word for it (wx.src).
inline const char *wx_src_name(uint8_t src) {
  return src == kWxSrcPirate ? "Pirate Weather" : src == kWxSrcTomorrow ? "Tomorrow.io" : "the usual sources";
}
inline const char *wx_src_key(uint8_t src) { return src == kWxSrcTomorrow ? "tomorrow" : "pirate"; }

// Whether to ask Open-Meteo for the height of the town alone: Flights is up and
// doesn't know it, and the owner's source has the forecast but sent no height
// (Tomorrow.io never does). `asked`: an answer came for this town already.
inline bool wx_height_due(const WxForecast &f, bool flights_up, bool home_known, bool asked, bool waiting) {
  return flights_up && !home_known && !asked && !waiting && f.valid && f.own != 0 && f.elev_m == kWxNoFact;
}

// How the owner's source is doing. In PSRAM, main loop only.
struct WxOwnReads {
  int status{-1};        // the last read's HTTP status, 0 no answer, -1 none yet
  uint32_t fail_ms{0};   // millis() of the last failure, 0 for none since a good read
  uint32_t backoff_ms{0};
  Backoff fail;          // failed reads in a row

  bool ready(uint32_t now) const { return this->fail_ms == 0 || now - this->fail_ms >= this->backoff_ms; }
  void answered() {
    *this = WxOwnReads{};
    this->status = 200;
  }
  // A key it doesn't take (401) waits like a used-up one (429), up to 5
  // minutes at first and an hour at most, however long its Retry-After: a new
  // key can take 20 minutes to start working.
  void failed(int http_status, uint32_t retry_after_ms, uint32_t now, uint32_t rnd) {
    this->status = http_status;
    this->backoff_ms = std::min(
        this->fail.fail(http_status == 401 || is_throttle_status(http_status), retry_after_ms, rnd), kThrottleCapMs);
    this->fail_ms = now == 0 ? 1 : now;
  }
};

}  // namespace espn
