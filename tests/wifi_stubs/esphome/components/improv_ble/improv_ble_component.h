// Host stand-in for components/improv_ble, for test_saved_networks.cpp: a
// setup from the app over Bluetooth, as far as it touches the Wi-Fi
// component. send() is the app's name and password arriving
// (process_incoming_data_()), give_up() its 30 second timeout
// (on_wifi_connect_timeout_()) and check_connection() the look at the Wi-Fi
// component each pass of the loop takes (check_wifi_connection_()). The test
// moves the clock between them. What to do in each is decided in
// components/improv_ble/app_handover.h, which the panel's code calls too: a
// decision goes there, not here.
#pragma once

#include <functional>
#include <string>

#include "app_handover.h"
#include "esp_wifi.h"
#include "esphome/components/wifi/wifi_component.h"
#include "fix_step.h"
#include "lost_reason.h"
#include "setup_network.h"

namespace esphome::improv {
enum State { STATE_STOPPED, STATE_AWAITING_AUTHORIZATION, STATE_AUTHORIZED, STATE_PROVISIONING, STATE_PROVISIONED };
}  // namespace esphome::improv

namespace esphome::esp32_ble_server {
struct BLEServer {
  uint32_t clients{0};
  uint32_t get_connected_client_count() const { return this->clients; }
};
inline BLEServer *global_ble_server = nullptr;
}  // namespace esphome::esp32_ble_server

namespace esphome::improv_ble {

class ImprovBLEComponent {
 public:
  void set_restore_networks(std::function<wifi_list::HandedBack()> &&restore) {
    this->restore_networks_ = std::move(restore);
  }
  void set_on_saved(void (*on_saved)()) { this->on_saved_ = on_saved; }
  void set_setup_mode(bool setup) { this->setup_mode_ = setup; }
  void set_has_saved_network(bool) {}
  void remember_sta(const wifi::WiFiAP &ap) { this->last_connected_ = ap; }
  improv::State get_improv_state() const { return this->state_; }
  bool press_open(uint32_t now) const { return this->pressed_until != 0 && now < this->pressed_until; }
  uint32_t pressed_until{0};
  // What each scan off Wi-Fi told the advert (lost_reason.h), counted.
  void note_lost_scan(bool seen, bool hidden) {
    (seen ? this->scans_seen : hidden ? this->scans_only_hidden : this->scans_not_seen)++;
  }
  int scans_seen{0};
  int scans_not_seen{0};
  int scans_only_hidden{0};
  // Whether a network not saved yet is being tried, which keeps its failed
  // joins out of the advert (lost_reason.h), and how many tries began. A
  // restart ends one too. tried: the name a try started on, which its
  // "didn't join" names (the station list can be blank by its end).
  // again: the last try began with the name and password of the one going.
  void set_trying_unsaved(bool trying, const char *ssid = nullptr, bool again = false) {
    this->again = trying && again;
    if (trying) {
      this->unsaved_tries++;
      this->typed_.start(again);
    } else if (this->unsaved) {
      this->typed_.over();
    }
    if (trying && ssid != nullptr)
      this->tried = ssid;
    this->unsaved = trying;
  }
  // The network the last "didn't join" was about, as the panel picks it.
  const std::string &failed_ssid() const { return this->typed_.named ? this->tried : this->failed_ssid_; }
  bool unsaved{false};
  int unsaved_tries{0};
  bool again{false};
  std::string tried;
  // Stepped by the test: only the driver's events reach it on the panel.
  uint8_t lost_state{0};
  wifi_list::LostReason lost_reason() const { return wifi_list::lost_reason(this->lost_state); }

  // A restart: all of this is in RAM. The counters above are the test's.
  void restart() {
    this->unsaved = false;
    this->typed_ = {};
    this->failed_ssid_.clear();
    this->setup_mode_ = false;
    this->joined_since_ = false;
    this->last_connected_ = {};
    this->connecting_ = {};
    this->restore_ = {};
    this->state_ = improv::STATE_AUTHORIZED;
  }
  void send(const char *ssid, const char *password) {
    auto *w = wifi::global_wifi_component;
    this->connecting_.set_ssid(ssid);
    this->connecting_.set_password(password);
    this->restore_ = wifi_list::named_or(w->get_sta(), this->last_connected_);
    w->set_sta(this->connecting_);
    w->start_connecting(this->connecting_);
    this->joined_since_ = false;
    this->state_ = improv::STATE_PROVISIONING;
  }
  // The panel joined a network, the app's or another (on_wifi_connect_state()).
  void joined() { this->joined_since_ = true; }
  void give_up() {
    auto *w = wifi::global_wifi_component;
    if (wifi_list::on_another_network(this->joined_since_, w->is_connected(), w->on_air.c_str(),
                                      this->connecting_.get_ssid().c_str())) {
      this->state_ = improv::STATE_PROVISIONED;
      return;
    }
    this->failed_ssid_ = this->connecting_.get_ssid().str();
    const wifi_list::GoBack back = wifi_list::go_back(
        this->setup_mode_, !this->restore_.get_ssid().empty(),
        [this]() { return this->restore_networks_ ? this->restore_networks_() : wifi_list::HandedBack::NOTHING; },
        [this]() { return this->unsaved; });
    this->typed_.app_failed();
    if (back.live == wifi_list::LiveList::BEFORE)
      w->set_sta(this->restore_);
    else if (back.live == wifi_list::LiveList::SETUP)
      w->set_sta(saved_networks::setup_network());
    if (back.join == wifi_list::JoinNow::FRONT)
      w->start_connecting(wifi_list::named_or(w->get_sta(), this->restore_));
    else if (back.join == wifi_list::JoinNow::BEFORE)
      w->start_connecting(this->restore_);
    this->state_ = improv::STATE_AUTHORIZED;
  }
  void check_connection() {
    auto *w = wifi::global_wifi_component;
    if (!w->is_connected())
      return;
    if (this->state_ == improv::STATE_PROVISIONING) {
      if (!wifi_list::on_sent_network(this->joined_since_, w->on_air.c_str(), this->connecting_.get_ssid().c_str()))
        return;
      wifi_config_t conf{};
      if (esp_wifi_get_config(WIFI_IF_STA, &conf) != ESP_OK ||
          wifi_list::on_sent_password(conf.sta.password, this->connecting_.get_password().c_str())) {
        w->save_wifi_sta(this->connecting_.get_ssid().c_str(), this->connecting_.get_password().c_str());
        if (this->on_saved_ != nullptr)
          this->on_saved_();
      }
    }
    this->state_ = improv::STATE_PROVISIONED;
  }

 protected:
  improv::State state_{improv::STATE_AUTHORIZED};
  wifi_list::HandTyped typed_;
  std::string failed_ssid_;
  wifi::WiFiAP connecting_;
  wifi::WiFiAP restore_;
  wifi::WiFiAP last_connected_;
  bool setup_mode_{false};
  bool joined_since_{false};
  std::function<wifi_list::HandedBack()> restore_networks_;
  void (*on_saved_)(){nullptr};
};

inline ImprovBLEComponent *global_improv_component = nullptr;

}  // namespace esphome::improv_ble
