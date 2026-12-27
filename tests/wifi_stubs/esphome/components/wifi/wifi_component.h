// Host stand-in for ESPHome 2026.11's WiFiComponent, for
// test_saved_networks.cpp. It keeps the live list and the one saved slot the
// way the real one does: set_sta() replaces the list with one network and
// selects it, and save_wifi_sta() writes the slot and then does the same.
// Built with WIFI_NETWORK_COUNT it is 2026.12's instead: the list holds that
// many and add_sta() drops a network past them (a StaticVector, sized from
// request_wifi_network_slots()), and there is no init_sta(). The
// radio is the test's: on_air is the network it is on, radio is the network
// and password the driver was last told to join (esp_wifi_get_config()), and
// esp_wifi_disconnect() takes it off and counts.
#pragma once

#include <array>
#include <cstdint>
#include <cstring>
#include <span>
#include <string>
#include <vector>

namespace esphome::wifi {

static constexpr size_t SSID_BUFFER_SIZE = 33;
using bssid_t = std::array<uint8_t, 6>;
template<typename T> using wifi_scan_vector_t = std::vector<T>;

// ESPHome's CompactString, as far as saved_networks uses it.
class CompactString {
 public:
  CompactString() = default;
  CompactString(std::string s) : s_(std::move(s)) {}
  const char *c_str() const { return this->s_.c_str(); }
  size_t size() const { return this->s_.size(); }
  bool empty() const { return this->s_.empty(); }
  std::string str() const { return this->s_; }

 protected:
  std::string s_;
};

class WiFiAP {
 public:
  void set_ssid(const std::string &ssid) { this->ssid_ = ssid; }
  void set_password(const std::string &password) { this->password_ = password; }
  void set_bssid(const bssid_t &bssid) { this->bssid_ = bssid; }
  void set_priority(int8_t priority) { this->priority_ = priority; }
  int8_t get_priority() const { return this->priority_; }
  CompactString get_ssid() const { return this->ssid_; }
  CompactString get_password() const { return this->password_; }

 protected:
  std::string ssid_;
  std::string password_;
  bssid_t bssid_{};
  int8_t priority_{0};
};

class WiFiScanResult {
 public:
  WiFiScanResult() = default;
  WiFiScanResult(std::string ssid, int8_t rssi, uint8_t channel = 1, uint8_t last = 0)
      : ssid_(std::move(ssid)), rssi_(rssi), channel_(channel), bssid_{0, 0, 0, 0, 0, last} {}
  CompactString get_ssid() const { return this->ssid_; }
  bool get_is_hidden() const { return false; }
  bool get_with_auth() const { return true; }
  int8_t get_rssi() const { return this->rssi_; }
  uint8_t get_channel() const { return this->channel_; }
  const bssid_t &get_bssid() const { return this->bssid_; }

 protected:
  std::string ssid_;
  int8_t rssi_{0};
  uint8_t channel_{1};
  bssid_t bssid_{};
};

class WiFiComponent;
class ScanResultsLock {
 public:
  explicit ScanResultsLock(WiFiComponent *) {}
};

class WiFiScanResultsListener {
 public:
  virtual ~WiFiScanResultsListener() = default;
  virtual void on_wifi_scan_results(const wifi_scan_vector_t<WiFiScanResult> &results) = 0;
};

class WiFiComponent {
 public:
  std::vector<WiFiAP> live;  // the networks ESPHome tries
  WiFiAP slot;               // the one it saves
  std::string on_air;        // the network the radio is on, blank for none
  WiFiAP radio;              // what the driver was last told to join
  void start_connecting(const WiFiAP &ap) { this->radio = ap; }
  int disconnects{0};
  int retries{0};
  uint32_t ap_timeout{90000};
  void set_ap_timeout(uint32_t ms) { this->ap_timeout = ms; }
  void retry_connect() { this->retries++; }
  bool no_wait{false};       // the next join starts at once
  // Between two tries, while it scans: no network is selected, and get_sta()
  // is blank with the live list as it was.
  bool rescanning{false};

  WiFiAP ap;                 // the setup hotspot
  WiFiAP get_ap() { return this->ap; }
  void set_ap(const WiFiAP &a) { this->ap = a; }

  void clear_sta() { this->live.clear(); }
  bool has_sta() const { return !this->live.empty(); }
  WiFiAP get_sta() const { return this->live.empty() || this->rescanning ? WiFiAP{} : this->live[0]; }
  // The real one ends the wait before the next join.
  void set_sta(const WiFiAP &ap) {
    this->live = {ap};
    this->rescanning = false;
    this->no_wait = true;
  }
#ifdef WIFI_NETWORK_COUNT
  void add_sta(const WiFiAP &ap) {
    if (this->live.size() < WIFI_NETWORK_COUNT)
      this->live.push_back(ap);
  }
#else
  void init_sta(size_t) { this->live.clear(); }
  void add_sta(const WiFiAP &ap) { this->live.push_back(ap); }
#endif
  void save_wifi_sta(const char *ssid, const char *password) {
    this->slot.set_ssid(ssid);
    this->slot.set_password(password);
    this->set_sta(this->slot);
  }
  bool is_connected() const { return !this->on_air.empty(); }
  const char *wifi_ssid_to(std::span<char, SSID_BUFFER_SIZE> buffer) {
    strncpy(buffer.data(), this->on_air.c_str(), buffer.size() - 1);
    buffer[buffer.size() - 1] = '\0';
    return buffer.data();
  }
  void add_scan_results_listener(WiFiScanResultsListener *) {}
  void set_keep_scan_results(bool) {}
  const wifi_scan_vector_t<WiFiScanResult> &get_scan_result() const { return this->results; }
  wifi_scan_vector_t<WiFiScanResult> results;
};

inline WiFiComponent *global_wifi_component = nullptr;

}  // namespace esphome::wifi
