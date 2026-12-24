// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#ifdef USE_ESP32

#include <esp_event.h>
#include <esp_wifi.h>

#include "esphome/core/log.h"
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

#ifdef USE_OTA
// ESPHome (2026.12.2, WiFiComponent::ota_hold_()) stops trying networks during
// an upload over the hotspot, because a try moves the channel and drops the
// uploader. This is the question it asks, and only the Wi-Fi component asks
// it, so a phone on the hotspot page gets the same quiet and an upload is
// still accepted. A renamed function fails the link here.
extern "C" bool __real__ZN7esphome3ota10UpdateLock8any_heldEv();

extern "C" bool __wrap__ZN7esphome3ota10UpdateLock8any_heldEv() {
  auto *nets = esphome::saved_networks::global_saved_networks;
  return __real__ZN7esphome3ota10UpdateLock8any_heldEv() || (nets != nullptr && nets->tries_held());
}
#endif

// A scan with the hotspot up goes back to its channel between the others.
// ESPHome (2026.12.2) leaves for up to 300 ms and the driver returns for 30,
// and a phone that joined during a scan lost the hotspot. At most 110 ms away
// and 150 back, a phone hears a beacon (every 102 ms) between any two.
// Channels 12 to 14 are only listened to, for the passive time (360 ms unless
// set), also in an active scan.
extern "C" esp_err_t __real_esp_wifi_scan_start(const wifi_scan_config_t *config, bool block);

extern "C" esp_err_t __wrap_esp_wifi_scan_start(const wifi_scan_config_t *config, bool block) {
  wifi_mode_t mode;
  if (config == nullptr || esp_wifi_get_mode(&mode) != ESP_OK || mode != WIFI_MODE_APSTA)
    return __real_esp_wifi_scan_start(config, block);
  wifi_scan_config_t slow = *config;
  slow.home_chan_dwell_time = 150;
  slow.scan_time.passive = 110;
  if (slow.scan_type == WIFI_SCAN_TYPE_ACTIVE)
    slow.scan_time.active.max = 100;
  const esp_err_t err = __real_esp_wifi_scan_start(&slow, block);
  return err == ESP_ERR_INVALID_ARG ? __real_esp_wifi_scan_start(config, block) : err;
}

// A password typed on the hotspot page is tried on one access point.
// ESPHome (2026.12.2, build_params_for_current_phase_()) clears the channel
// for a try with the hotspot up, so the driver scans every channel and goes
// through each access point of the network in turn, and the hotspot moves
// with it.
extern "C" esp_err_t __real_esp_wifi_set_config(wifi_interface_t interface, wifi_config_t *conf);

extern "C" esp_err_t __wrap_esp_wifi_set_config(wifi_interface_t interface, wifi_config_t *conf) {
  auto *nets = esphome::saved_networks::global_saved_networks;
  if (interface == WIFI_IF_STA && conf != nullptr && nets != nullptr)
    nets->pin_hotspot_try(&conf->sta);
  return __real_esp_wifi_set_config(interface, conf);
}

namespace esphome::saved_networks {

static void on_hotspot_event(void *arg, esp_event_base_t base, int32_t id, void *data) {
  if (id == WIFI_EVENT_STA_DISCONNECTED)
    static_cast<SavedNetworks *>(arg)->note_join_failed();
  if (id == WIFI_EVENT_AP_START)
    static_cast<SavedNetworks *>(arg)->note_hotspot_up();
  if (id != WIFI_EVENT_AP_STACONNECTED && id != WIFI_EVENT_AP_STADISCONNECTED && id != WIFI_EVENT_AP_STOP)
    return;
  wifi_sta_list_t phones{};
  if (id != WIFI_EVENT_AP_STOP && esp_wifi_ap_get_sta_list(&phones) != ESP_OK)
    return;
  static_cast<SavedNetworks *>(arg)->note_hotspot_phones(phones.num);
}

void SavedNetworks::watch_hotspot_() {
  const esp_err_t err =
      esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &on_hotspot_event, this, nullptr);
  if (err != ESP_OK)
    ESP_LOGW("saved_networks", "No word of phones on the hotspot (%s)", esp_err_to_name(err));
}

}  // namespace esphome::saved_networks

#endif  // USE_ESP32
