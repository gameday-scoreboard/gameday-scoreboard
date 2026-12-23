// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The effect, speed and intensity the Effects page is set to, kept through a
// restart: wled_fx starts every time on the effect named in the YAML. The
// palette isn't kept, since every start is on the team's colors (fx_theme.h).
//
// The panel keeps what its effect controls say, whoever set them (the device
// page, the app, Home Assistant, a remote), except while an effect playlist
// or a holiday has them. Pure, with no ESPHome includes, so the host tests
// compile it directly.
#pragma once

#include <cstdint>
#include <cstdio>
#include <cstring>

#include "fx_playlists.h"
#include "health.h"

namespace espn {

// Saved to flash as it is. The effect by its name, as in FxEntry.
struct FxKept {
  char effect[kFxEffectNameMax + 1];  // terminated; "" when nothing was kept
  uint8_t speed;
  uint8_t intensity;
  uint8_t spare[2];
};
static_assert(sizeof(FxKept) == 24,
              "FxKept is saved: a new size needs a new preference key or a migration, not a new number");

inline FxKept fx_kept(const char *effect, int speed, int intensity) {
  FxKept k{};
  snprintf(k.effect, sizeof(k.effect), "%s", effect);
  k.speed = (uint8_t) speed;
  k.intensity = (uint8_t) intensity;
  return k;
}

inline bool fx_kept_same(const FxKept &a, const FxKept &b) {
  return strcmp(a.effect, b.effect) == 0 && a.speed == b.speed && a.intensity == b.intensity;
}

// How long the controls hold still before they are saved, so dragging a
// slider is one flash write.
constexpr uint32_t kFxKeepMs = 2000;

struct FxKeeper {
  FxKept last{};  // what the panel started on, then what was last saved
  FxKept seen{};  // a change waiting out kFxKeepMs
  uint32_t seen_ms{0};
  bool waiting{false};
};

// One look at the controls. True when now should be saved. busy: a playlist
// or a holiday has the controls, so they aren't the owner's.
inline bool fx_keep_step(FxKeeper &k, const FxKept &now, bool busy, uint32_t ms) {
  if (busy || now.effect[0] == '\0' || fx_kept_same(now, k.last)) {
    k.waiting = false;
    return false;
  }
  if (!k.waiting || !fx_kept_same(now, k.seen)) {
    k.waiting = true;
    k.seen = now;
    k.seen_ms = ms;
    return false;
  }
  if (ms - k.seen_ms < kFxKeepMs)
    return false;
  k.waiting = false;
  k.last = now;
  return true;
}

// On the way down from a restart the firmware asked for (Reboot, an update
// install): a change still waiting out kFxKeepMs, or made since the last
// look, would be lost, so it is saved now. True when now should be saved.
inline bool fx_keep_flush(FxKeeper &k, const FxKept &now, bool busy) {
  k.waiting = false;
  if (busy || now.effect[0] == '\0' || fx_kept_same(now, k.last))
    return false;
  k.last = now;
  return true;
}

// A crash or a freeze may have been the effect's, and After the game can put
// it back up by itself, so that start is on the effect the firmware comes
// with. What was saved stays saved for the next start.
inline bool fx_kept_comes_back(const FxKept &saved, Restart why) {
  return saved.effect[0] != '\0' && why != Restart::CRASH && why != Restart::WATCHDOG;
}

// Puts a saved setup on the controls. set_effect says whether this build has
// the effect; speed and intensity read the control, which the effect has just
// set to its own default. A value that is already right isn't written:
// wled_fx carries a written speed over to every effect picked after it.
template<typename SetEffect, typename Speed, typename SetSpeed, typename Intensity, typename SetIntensity>
bool fx_kept_restore(const FxKept &saved, SetEffect set_effect, Speed speed, SetSpeed set_speed, Intensity intensity,
                     SetIntensity set_intensity) {
  if (!set_effect(saved.effect))
    return false;
  if (speed() != saved.speed)
    set_speed(saved.speed);
  if (intensity() != saved.intensity)
    set_intensity(saved.intensity);
  return true;
}

}  // namespace espn
