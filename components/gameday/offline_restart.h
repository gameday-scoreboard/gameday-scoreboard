// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#pragma once

// The restart 90 seconds into a Wi-Fi outage (gd_offline_count in
// gameday-common.yaml). The YAML runs offline_tick() every 10 s while the
// panel is off Wi-Fi and keeps the timer, the log lines and the restart; the
// rule is here so tests/test_offline_restart.cpp can build it on a PC.
//
// A panel with a saved network that can't get back on it has nothing else to
// recover it, so it restarts once it has been off for 90 seconds. Not sooner:
// Bluetooth comes on 30 s into an outage (gd_ble_grace), and from then ESPHome
// waits 30 s between its rounds of tries (WIFI_COOLDOWN_WITH_AP_ACTIVE_MS in
// wifi_component.cpp, 2026.12.2), so a router back after 45 s is only tried
// again at about 67 s. A restart at 60 s came just before that try (bench,
// 2026-12-22). It doesn't count when there is nothing a restart would win
// back:
// - no saved network: a fresh panel, or setup after "Reset Wi-Fi", sits in
//   setup mode on purpose;
// - not on its network yet this boot: after a power cut the panel is up in
//   seconds and the router takes minutes, and ESPHome's own retry is what
//   helps then. The flag isn't kept across a restart, so this also caps it
//   at one restart per outage;
// - a switch to another network running: it goes back to the old one by
//   itself if the new one fails.
// The Game Day app connected over Bluetooth, or handing over a network, holds
// it too and starts the 90 seconds over, so a restart never cuts off an owner
// picking a network or typing a password. So does a press of the top button
// for as long as it keeps setup open (3 minutes, authorized_duration): a
// restart then would close setup on an owner still getting their phone out,
// who would have to press again. And so does a phone on the panel's hotspot,
// which comes up 90 s into an outage (30 with a press): an owner without the
// app is on its setup page, and a restart takes the page away and gives the
// hotspot a new password (components/saved_networks/hotspot_key.h).
// So does a game people are keeping score of on the panel (keep_score.h),
// which a restart would take off the screen in the middle of a point.
// And so does a panel moving to the flash map with the storage area
// (storage_area/storage_move.cpp): if the map didn't write, the next start
// would find none.
//
// Pure, with no ESPHome includes, so the host tests compile it directly.

#include <cstdint>

namespace espn {

static constexpr int OFFLINE_TICK_S = 10;
static constexpr int OFFLINE_RESTART_S = 90;

struct OfflineFacts {
  bool connected;       // on Wi-Fi
  bool has_network;     // a saved network to get back on
  bool ever_connected;  // on its network at some point this boot
  bool switching;       // a switch to another network is running
  bool app;             // the app is connected over Bluetooth or handing over a network
  bool pressed;         // a press of the top button has setup open
  bool hotspot;         // a phone is on the panel's hotspot
  bool playing{false};  // somebody is keeping score on the panel
  bool moving{false};   // the flash map is being changed
};

enum class OfflineStep : uint8_t {
  CLEAR,       // nothing to count: the count goes back to 0
  SETUP_HOLD,  // the app, a press or a phone on the hotspot holds it: the count goes back to 0
  PLAY_HOLD,   // a game holds it, the same way
  COUNT,       // another 10 s off Wi-Fi, short of OFFLINE_RESTART_S
  RESTART,     // OFFLINE_RESTART_S off Wi-Fi: restart
};

struct OfflineTick {
  OfflineStep step;
  // The seconds off Wi-Fi counted with this tick (COUNT and RESTART), else 0.
  int counted;
  // What to keep for the next tick: the count while it runs, 0 otherwise.
  int kept() const { return step == OfflineStep::COUNT ? counted : 0; }
};

// One 10 s tick. seconds: what the last tick kept.
inline OfflineTick offline_tick(const OfflineFacts &f, int seconds) {
  if (f.connected || !f.has_network || !f.ever_connected || f.switching || f.moving)
    return {OfflineStep::CLEAR, 0};
  if (f.app || f.pressed || f.hotspot)
    return {OfflineStep::SETUP_HOLD, 0};
  if (f.playing)
    return {OfflineStep::PLAY_HOLD, 0};
  const int counted = seconds + OFFLINE_TICK_S;
  return {counted >= OFFLINE_RESTART_S ? OfflineStep::RESTART : OfflineStep::COUNT, counted};
}

}  // namespace espn
