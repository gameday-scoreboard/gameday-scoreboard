// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#ifdef USE_ESP32

#include <esp_wifi.h>

#include "saved_networks.h"

// ESPHome (2026.11.3, WiFiComponent::check_connecting_finished()) takes the
// hotspot down in the same pass that sees the join, with no option to wait,
// so a phone on the hotspot page could never hear that it worked. The build
// wraps esp_wifi_set_mode (-Wl,--wrap=esp_wifi_set_mode, __init__.py) and
// leaves the hotspot on while that page is waiting. SavedNetworks takes it
// down seconds later. ESPHome reads the mode back from the driver before each
// change, so a hotspot still up doesn't confuse it.

extern "C" esp_err_t __real_esp_wifi_set_mode(wifi_mode_t mode);

extern "C" esp_err_t __wrap_esp_wifi_set_mode(wifi_mode_t mode) {
  auto *nets = esphome::saved_networks::global_saved_networks;
  wifi_mode_t now;
  if (mode == WIFI_MODE_STA && nets != nullptr && esp_wifi_get_mode(&now) == ESP_OK && now == WIFI_MODE_APSTA &&
      nets->hold_hotspot())
    return ESP_OK;
  return __real_esp_wifi_set_mode(mode);
}

#endif  // USE_ESP32
