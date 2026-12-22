// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#pragma once

// The restart one minute into a Wi-Fi outage (gd_offline_count in
// gameday-common.yaml). The YAML runs offline_tick() every 10 s while the
// panel is off Wi-Fi and keeps the timer, the log lines and the restart; the
// rule is here so tests/test_offline_restart.cpp can build it on a PC.
//
// A panel with a saved network that can't get back on it has nothing else to
// recover it, so it restarts once it has been off for a minute. It doesn't
// count when there is nothing a restart would win back:
// - no saved network: a fresh panel, or setup after "Reset Wi-Fi", sits in
//   setup mode on purpose;
// - not on its network yet this boot: after a power cut the panel is up in
//   seconds and the router takes minutes, and ESPHome's own retry is what
//   helps then. The flag isn't kept across a restart, so this also caps it
//   at one restart per outage;
// - a switch to another network running: it goes back to the old one by
//   itself if the new one fails.
// The Game Day app connected over Bluetooth, or handing over a network, holds
// it too and starts the minute over, so a restart never cuts off an owner
// picking a network or typing a password. So does a game people are keeping
// score of on the panel (keep_score.h), which a restart would take off the
// screen in the middle of a point.
//
// Pure, with no ESPHome includes, so the host tests compile it directly.

#include <cstdint>

namespace espn {

static constexpr int OFFLINE_TICK_S = 10;
static constexpr int OFFLINE_RESTART_S = 60;

struct OfflineFacts {
  bool connected;       // on Wi-Fi
  bool has_network;     // a saved network to get back on
  bool ever_connected;  // on its network at some point this boot
  bool switching;       // a switch to another network is running
  bool app;             // the app is connected over Bluetooth or handing over a network
  bool playing{false};  // somebody is keeping score on the panel
};

enum class OfflineStep : uint8_t {
  CLEAR,     // nothing to count: the count goes back to 0
  APP_HOLD,  // the app holds it: the count goes back to 0
  PLAY_HOLD,  // a game holds it, the same way
  COUNT,     // another 10 s off Wi-Fi, short of the minute
  RESTART,   // a minute off Wi-Fi: restart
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
  if (f.connected || !f.has_network || !f.ever_connected || f.switching)
    return {OfflineStep::CLEAR, 0};
  if (f.app)
    return {OfflineStep::APP_HOLD, 0};
  if (f.playing)
    return {OfflineStep::PLAY_HOLD, 0};
  const int counted = seconds + OFFLINE_TICK_S;
  return {counted >= OFFLINE_RESTART_S ? OfflineStep::RESTART : OfflineStep::COUNT, counted};
}

}  // namespace espn
