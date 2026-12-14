// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The media library: the owner's own GIFs and pictures, kept in a flash
// area of their own on boards whose map has one (the Waveshare media map,
// firmware/partitions-waveshare-media.csv). Each picture has play rules
// that say when it comes up. The rules, pure, with no ESPHome includes, so
// the host tests run them; media_store.h keeps the files.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace espn {

constexpr int kLibMax = 200;                    // pictures kept, at most
constexpr size_t kLibMaxBytes = 1024 * 1024;    // one file
constexpr uint32_t kLibMaxFrames = 1500;        // one GIF
constexpr int kLibNameLen = 32;                 // with its terminating zero
// Left free in the media area, so LittleFS always has blocks to move
// files around in (it writes a changed block somewhere new first).
constexpr size_t kLibReserve = 64 * 1024;

// When a picture plays. More than one may be on.
enum LibRule : uint8_t {
  LIB_BETWEEN = 1,   // takes turns between games, as the picture card does
  LIB_WIN = 2,       // after the owner's team wins
  LIB_MORNING = 4,   // takes turns on the morning of a day one of the teams plays
  LIB_TIME = 8,      // at a time of day (tod), once a day
  LIB_DATE = 16,     // takes turns, first, all day on a date (month, day)
  LIB_PIN = 32,      // stays up between games, as the idle screen
};
constexpr uint8_t kLibRuleMask = 63;

// One picture in the library, as kept in its index file (media_store.cpp).
struct LibItem {
  uint32_t id{0};       // never 0, never reused while the library lives
  uint8_t kind{0};      // PicKind
  uint8_t rules{LIB_BETWEEN};
  uint8_t keep{1};      // kept through a factory reset
  uint8_t month{0};     // LIB_DATE: 1 to 12
  uint8_t day{0};       // LIB_DATE: 1 to 31
  uint8_t spare{0};
  uint16_t tod{0};      // LIB_TIME: minute of the day, 0 to 1439
  uint16_t w{0}, h{0};
  uint16_t frames{0};
  uint16_t spare2{0};
  uint32_t bytes{0};
  uint32_t loop_ms{0};  // one pass of a GIF, 0 for a still picture
  char name[kLibNameLen]{};
};
static_assert(sizeof(LibItem) == 60, "LibItem is saved in the index file: a new size needs a new index version");

// The index file's header: magic, version, count.
constexpr uint32_t kLibIndexMagic = 0x4C424447;  // "GDBL"
constexpr uint16_t kLibIndexVersion = 1;

// A name as the owner gave it, cut to fit, with control characters and
// quotes dropped (the list goes out as JSON, the page shows it as text).
inline void lib_set_name(LibItem &it, const char *name) {
  size_t o = 0;
  for (size_t i = 0; name != nullptr && name[i] != '\0' && o + 1 < (size_t) kLibNameLen; i++) {
    const unsigned char c = (unsigned char) name[i];
    if (c < 0x20 || c == '"' || c == '\\' || c == 0x7F)
      continue;
    it.name[o++] = (char) c;
  }
  it.name[o] = '\0';
  if (o == 0)
    std::strcpy(it.name, "Picture");
}

// Fixes rule fields that can't be met: a date that isn't one, a time past
// midnight. A rule left without what it needs is turned off.
inline void lib_clean_rules(LibItem &it) {
  it.rules &= kLibRuleMask;
  if (it.tod > 1439)
    it.tod = 0;
  static const uint8_t kDays[13] = {0, 31, 29, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  if (it.month < 1 || it.month > 12 || it.day < 1 || it.day > kDays[it.month]) {
    it.month = 0;
    it.day = 0;
    it.rules &= (uint8_t) ~LIB_DATE;
  }
  it.keep = it.keep ? 1 : 0;
}

// What the panel knows right now, for the rules.
struct LibNow {
  bool clock_ok{false};  // the time is set; the time and date rules need it
  int month{0}, day{0};  // local date
  int minute{-1};        // local minute of the day
  bool morning{false};   // a team the board follows plays today, and it is morning before the game
};

// Whether a picture takes turns between games right now.
inline bool lib_in_turns(const LibItem &it, const LibNow &now) {
  if (it.rules & LIB_BETWEEN)
    return true;
  if ((it.rules & LIB_MORNING) && now.morning)
    return true;
  return (it.rules & LIB_DATE) && now.clock_ok && it.month == now.month && it.day == now.day;
}

inline bool lib_date_today(const LibItem &it, const LibNow &now) {
  return (it.rules & LIB_DATE) && now.clock_ok && it.month == now.month && it.day == now.day;
}

// The next picture to take a turn after index `after` (-1 for the first),
// or -1. A picture whose date is today comes before every other: a
// birthday GIF plays every turn that day, taking turns with any other
// picture dated today.
inline int lib_next_turn(const LibItem *items, int n, int after, const LibNow &now) {
  if (n <= 0)
    return -1;
  const int start = after < 0 || after >= n ? -1 : after;
  for (int pass = 0; pass < 2; pass++) {
    for (int i = 1; i <= n; i++) {
      const int k = (start + i + n) % n;
      const bool ok = pass == 0 ? lib_date_today(items[k], now) : lib_in_turns(items[k], now);
      if (ok)
        return k;
    }
  }
  return -1;
}

// The first pinned picture, or -1.
inline int lib_pinned(const LibItem *items, int n) {
  for (int i = 0; i < n; i++)
    if (items[i].rules & LIB_PIN)
      return i;
  return -1;
}

// The next picture after `after` with a rule bit on, or -1.
inline int lib_next_with(const LibItem *items, int n, int after, uint8_t rule) {
  if (n <= 0)
    return -1;
  const int start = after < 0 || after >= n ? -1 : after;
  for (int i = 1; i <= n; i++) {
    const int k = (start + i + n) % n;
    if (items[k].rules & rule)
      return k;
  }
  return -1;
}

// A picture whose time of day is this minute, or -1. fired_day is the day
// of the year (any number that changes at midnight) each picture last
// fired on; the caller keeps it beside the list and sets it when it shows
// the picture, so each fires once a day.
inline int lib_time_due(const LibItem *items, int n, const LibNow &now, const uint16_t *fired_day, uint16_t today) {
  if (!now.clock_ok || now.minute < 0)
    return -1;
  for (int i = 0; i < n; i++)
    if ((items[i].rules & LIB_TIME) && items[i].tod == now.minute && fired_day[i] != today)
      return i;
  return -1;
}

// How long a library picture stays up: a still picture 10 s, a GIF whole
// passes until 10 s are up, and a long GIF one pass, up to a minute (the
// picture card's own cap is 30 s; the library takes longer GIFs).
constexpr uint32_t kLibPageMs = 10 * 1000;
constexpr uint32_t kLibMaxPageMs = 60 * 1000;
inline uint32_t lib_page_ms(uint32_t loop_ms) {
  if (loop_ms == 0)
    return kLibPageMs;
  uint32_t ms = loop_ms;
  while (ms < kLibPageMs)
    ms += loop_ms;
  return ms > kLibMaxPageMs ? kLibMaxPageMs : ms;
}

// Room for a file of `bytes` given what the media area has free.
inline bool lib_fits(size_t bytes, size_t free_bytes) {
  // LittleFS keeps a file in whole 4 KB blocks, plus its metadata pair.
  const size_t need = ((bytes + 4095) / 4096 + 2) * 4096;
  return free_bytes >= need && free_bytes - need >= kLibReserve;
}

}  // namespace espn
