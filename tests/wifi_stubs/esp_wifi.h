// Host stand-in for the ESP-IDF Wi-Fi calls saved_networks.cpp makes.
#pragma once

#include <algorithm>
#include <cstdint>
#include <cstring>

#include "esphome/components/wifi/wifi_component.h"

using esp_err_t = int;
static constexpr esp_err_t ESP_OK = 0;
static constexpr esp_err_t ESP_FAIL = -1;
enum { WIFI_SCAN_TYPE_ACTIVE };

struct wifi_scan_config_t {
  bool show_hidden;
  int scan_type;
  struct {
    struct {
      uint32_t min;
      uint32_t max;
    } active;
  } scan_time;
};
enum wifi_interface_t { WIFI_IF_STA };
// ESP-IDF's sizes: neither field has room for a terminator when it is full.
enum wifi_scan_method_t { WIFI_FAST_SCAN, WIFI_ALL_CHANNEL_SCAN };
struct wifi_sta_config_t {
  uint8_t ssid[32];
  uint8_t password[64];
  wifi_scan_method_t scan_method;
  bool bssid_set;
  uint8_t bssid[6];
  uint8_t channel;
};
enum wifi_second_chan_t { WIFI_SECOND_CHAN_NONE };
inline uint8_t radio_channel = 1;
inline esp_err_t esp_wifi_get_channel(uint8_t *primary, wifi_second_chan_t *second) {
  *primary = radio_channel;
  *second = WIFI_SECOND_CHAN_NONE;
  return ESP_OK;
}
union wifi_config_t {
  wifi_sta_config_t sta;
};
struct wifi_ap_record_t {
  uint8_t ssid[33];
};

enum wifi_mode_t { WIFI_MODE_NULL, WIFI_MODE_STA, WIFI_MODE_AP, WIFI_MODE_APSTA };
// The driver's mode: APSTA while the hotspot is up. A test takes the hotspot
// down the way the firmware does, through SavedNetworks::hold_hotspot().
inline wifi_mode_t radio_mode = WIFI_MODE_STA;
inline esp_err_t esp_wifi_get_mode(wifi_mode_t *mode) {
  *mode = radio_mode;
  return ESP_OK;
}
inline int set_mode_failures = 0;  // how many of the next calls fail
inline esp_err_t esp_wifi_set_mode(wifi_mode_t mode) {
  if (set_mode_failures > 0) {
    set_mode_failures--;
    return ESP_FAIL;
  }
  radio_mode = mode;
  return ESP_OK;
}

// The phones on the hotspot. The driver has no list with the hotspot down.
struct wifi_sta_list_t {
  int num;
};
inline int hotspot_phones = 0;
inline esp_err_t esp_wifi_ap_get_sta_list(wifi_sta_list_t *list) {
  if (radio_mode != WIFI_MODE_APSTA)
    return ESP_FAIL;
  list->num = hotspot_phones;
  return ESP_OK;
}

inline const char *esp_err_to_name(esp_err_t) { return ""; }
// The settings of the last scan started, and how many were.
inline wifi_scan_config_t last_scan_config{};
inline int scans_started = 0;
inline esp_err_t esp_wifi_scan_start(const wifi_scan_config_t *config, bool) {
  last_scan_config = *config;
  scans_started++;
  return ESP_OK;
}
inline esp_err_t esp_wifi_disconnect() {
  auto *w = esphome::wifi::global_wifi_component;
  w->on_air.clear();
  w->disconnects++;
  return ESP_OK;
}
inline esp_err_t esp_wifi_sta_get_ap_info(wifi_ap_record_t *ap) {
  auto *w = esphome::wifi::global_wifi_component;
  if (w->on_air.empty())
    return ESP_FAIL;
  strncpy(reinterpret_cast<char *>(ap->ssid), w->on_air.c_str(), sizeof(ap->ssid) - 1);
  return ESP_OK;
}
inline bool get_config_fails = false;
inline esp_err_t esp_wifi_get_config(wifi_interface_t, wifi_config_t *conf) {
  if (get_config_fails)
    return ESP_FAIL;
  auto *w = esphome::wifi::global_wifi_component;
  memset(conf, 0, sizeof(*conf));
  const auto ssid = w->radio.get_ssid();
  const auto password = w->radio.get_password();
  memcpy(conf->sta.ssid, ssid.c_str(), std::min(ssid.size(), sizeof(conf->sta.ssid)));
  memcpy(conf->sta.password, password.c_str(), std::min(password.size(), sizeof(conf->sta.password)));
  return ESP_OK;
}
