// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#pragma once

#include <cstddef>
#include <cstdint>

// Which copy of a setting wins when flash holds two.
//
// ESPHome 2026.12 saves each entity's value (here the screen's brightness and
// on or off, Scroll Speed and the remote's address) under a new key. At
// start it copies the value from the old key once, and never again while the
// new key holds anything (core/preferences.cpp, migrate_preference: "never
// overwrite newer data with the old copy"). A release built on ESPHome
// 2026.11 or earlier, v2026.12.1 and before, reads and writes only the old
// key. So a panel taken back to one, changed there and updated again came up
// with what the newer build last saved: on 2026-12-30 a panel set to
// brightness 180 and Scroll Speed 6 on v2026.12.1 showed 255 and 10 after the
// update to 2027.1.0-beta.4644.
//
// The firmware keeps a mark of each old copy as it last saw it. An old copy
// that differs at the next start was changed by an older release, so it is
// the newer one: the new key is erased and ESPHome copies the old one over.
// No ESPHome includes, so the host tests build this too.
namespace espn {

constexpr size_t kMovedSettings = 3;  // the screen, Scroll Speed, the remote's address

// The old copies as last seen, saved. 0 is "none there".
struct MovedSeen {
  uint32_t mark[kMovedSettings];
  uint32_t spare;
};
static_assert(sizeof(MovedSeen) == 16,
              "MovedSeen is saved: a new size needs a new preference key or a migration, not a new number");

// A mark of an old copy's bytes (FNV-1a), never 0.
inline uint32_t moved_mark(const uint8_t *data, size_t len) {
  uint32_t h = 2166136261u;
  for (size_t i = 0; i < len; i++)
    h = (h ^ data[i]) * 16777619u;
  return h != 0 ? h : 1;
}

// Whether the build in the other firmware slot saved under the old keys, from
// its ESP-IDF version ("v5.5.6", "6.1.1"): ESPHome moved to the new keys in
// 2026.12, the release that went from ESP-IDF 5.5 to 6.1. Text that names no
// version says nothing, so the answer is no.
inline bool saved_under_old_keys(const char *idf_ver) {
  if (idf_ver == nullptr)
    return false;
  if (*idf_ver == 'v' || *idf_ver == 'V')
    idf_ver++;
  int major = 0, digits = 0;
  for (; *idf_ver >= '0' && *idf_ver <= '9' && digits < 4; idf_ver++, digits++)
    major = major * 10 + (*idf_ver - '0');
  return digits > 0 && *idf_ver == '.' && major > 0 && major < 6;
}

// Whether the old copy is the newer one. old_mark is the old copy now (0:
// none); seen is the mark saved at the last start, when has_seen.
//  - no old copy: nothing to take.
//  - a mark was saved: the old copy wins when it has changed since.
//  - no mark yet (the first start on firmware that keeps one): the old copy
//    wins when the panel came from a build that saved under the old keys,
//    since that build was showing it.
// The value is taken as it stands. A ticker speed set on a release from
// before v2026.12.0, on the old 1 to 10 scale, comes over unconverted: the
// one-time move to 1 to 20 (scroll_scale.cpp) has already run, and nothing
// here says which release wrote the old copy.
inline bool old_copy_wins(bool has_seen, uint32_t seen, uint32_t old_mark, bool from_old_keys) {
  if (old_mark == 0)
    return false;
  return has_seen ? old_mark != seen : from_old_keys;
}

}  // namespace espn

#ifdef USE_ESP32
namespace esphome {
class EntityBase;
namespace text {
class Text;
}
namespace gameday {

// Lets an old copy an older release changed win (above), for the screen,
// Scroll Speed and the remote's address. Call it before the three set up
// (on_boot at priority 1000 in gameday-common.yaml): each reads its saved
// value in its own setup. Any of them may be null.
void settle_moved_settings(EntityBase *screen, EntityBase *scroll, text::Text *remote);

}  // namespace gameday
}  // namespace esphome
#endif
