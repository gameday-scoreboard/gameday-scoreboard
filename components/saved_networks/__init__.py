# SPDX-License-Identifier: GPL-3.0-only
# Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
"""saved_networks: the panel remembers up to five Wi-Fi networks instead of
ESPHome's one, and tries the last one that worked first."""

import esphome.codegen as cg
from esphome.components import wifi
import esphome.config_validation as cv
from esphome.const import CONF_ID

CODEOWNERS = ["@bharvey88"]
DEPENDENCIES = ["wifi"]

saved_networks_ns = cg.esphome_ns.namespace("saved_networks")
SavedNetworks = saved_networks_ns.class_("SavedNetworks", cg.Component)

# ESPHome station slots the panel needs: one per saved network (MAX_NETWORKS
# in network_list.h) plus one for a network set up since the last boot, which
# saved_networks.cpp tries first with all five behind it. saved_networks.cpp
# asserts it is enough, and tests/Makefile builds the host test with it.
STATION_SLOTS = 6

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(): cv.declare_id(SavedNetworks),
    }
).extend(cv.COMPONENT_SCHEMA)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    # The gameday component serves the list over /gameday/wifi when this is built in.
    cg.add_define("USE_GAMEDAY_SAVED_NETWORKS")
    # ESPHome's first scan starts before this component hands over the list,
    # while its one slot is the only network. With one network and no
    # USE_WIFI_MULTI_SSID it has the driver keep only that name's access
    # points, so the other saved networks are not found until a second scan.
    # wifi defines this itself when the YAML lists more than one network.
    cg.add_define("USE_WIFI_MULTI_SSID")
    # hotspot_hold.cpp keeps the hotspot up for a moment after a join.
    cg.add_build_flag("-Wl,--wrap=esp_wifi_set_mode")
    # And it has the panel's own tries wait while a phone is on the hotspot:
    # esphome::ota::UpdateLock::any_held().
    cg.add_build_flag("-Wl,--wrap=_ZN7esphome3ota10UpdateLock8any_heldEv")
    cg.add_build_flag("-Wl,--wrap=esp_wifi_scan_start")
    # It tries the password typed there on one access point.
    cg.add_build_flag("-Wl,--wrap=esp_wifi_set_config")
    # Scan results say which saved networks are in range, so the device page
    # can offer to switch to one just added.
    wifi.request_wifi_scan_results_listener()
    # Since ESPHome 2026.12 the station list is sized at build time from the
    # networks in the YAML, and ours lists none, so ask for STATION_SLOTS.
    # Older ESPHome grows the list at run time and has no helper.
    if hasattr(wifi, "request_wifi_network_slots"):
        wifi.request_wifi_network_slots(STATION_SLOTS)
