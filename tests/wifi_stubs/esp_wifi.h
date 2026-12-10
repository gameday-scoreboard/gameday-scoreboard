// Host stand-in for the ESP-IDF Wi-Fi calls saved_networks.cpp makes.
#pragma once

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
struct wifi_ap_record_t {
  uint8_t ssid[33];
};

inline const char *esp_err_to_name(esp_err_t) { return ""; }
inline esp_err_t esp_wifi_scan_start(const wifi_scan_config_t *, bool) { return ESP_OK; }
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
