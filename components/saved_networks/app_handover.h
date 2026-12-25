// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#pragma once

// What the 30 second limit on a network sent from the app over Bluetooth does
// (improv_ble's on_wifi_connect_timeout_()). Plain C++ with no ESPHome in it,
// so the host stand-in for improv_ble runs the same decision.

#include <cstring>

namespace wifi_list {

// Whether the panel got on another network while the app's was being tried:
// one saved on the hotspot page meanwhile. The limit then has nothing to give
// up on, and going back to the network from before would take a working panel
// off Wi-Fi. joined_since: the panel joined a network after the app sent its
// own. Until then "connected" can be the link it had before. connected and
// on_air: the network it is on now. sent: the app's.
inline bool on_another_network(bool joined_since, bool connected, const char *on_air, const char *sent) {
  return joined_since && connected && on_air[0] != '\0' && strcmp(on_air, sent) != 0;
}

}  // namespace wifi_list
