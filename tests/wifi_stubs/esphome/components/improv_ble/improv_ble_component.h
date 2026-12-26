// Host stand-in for components/improv_ble, for test_saved_networks.cpp: a
// setup from the app over Bluetooth, as far as it touches the Wi-Fi
// component. send() is the app's name and password arriving
// (process_incoming_data_()), give_up() its 30 second timeout
// (on_wifi_connect_timeout_(), but not after "Reset Wi-Fi") and
// succeeded() the join it reports (check_wifi_connection_()). The test moves
// the clock between them.
#pragma once

#include <functional>
#include <string>

#include "app_handover.h"
#include "esphome/components/wifi/wifi_component.h"
#include "lost_reason.h"
#include "setup_network.h"

namespace esphome::improv {
enum State { STATE_STOPPED, STATE_AWAITING_AUTHORIZATION, STATE_AUTHORIZED, STATE_PROVISIONING, STATE_PROVISIONED };
}  // namespace esphome::improv

namespace esphome::improv_ble {

class ImprovBLEComponent {
 public:
  void set_restore_networks(std::function<bool()> &&restore) { this->restore_networks_ = std::move(restore); }
  void set_on_saved(void (*on_saved)()) { this->on_saved_ = on_saved; }
  void set_setup_mode(bool) {}
  void set_has_saved_network(bool) {}
  void remember_sta(const wifi::WiFiAP &) {}
  improv::State get_improv_state() const { return this->state_; }
  // What each scan off Wi-Fi told the advert (lost_reason.h), counted.
  void note_lost_scan(bool seen, bool hidden) {
    (seen ? this->scans_seen : hidden ? this->scans_only_hidden : this->scans_not_seen)++;
  }
  int scans_seen{0};
  int scans_not_seen{0};
  int scans_only_hidden{0};
  // Whether a network not saved yet is being tried, which keeps its failed
  // joins out of the advert (lost_reason.h), and how many tries began. A
  // restart ends one too.
  void set_trying_unsaved(bool trying) {
    if (trying)
      this->unsaved_tries++;
    this->unsaved = trying;
  }
  bool unsaved{false};
  int unsaved_tries{0};
  // Stepped by the test: only the driver's events reach it on the panel.
  uint8_t lost_state{0};
  wifi_list::LostReason lost_reason() const { return wifi_list::lost_reason(this->lost_state); }

  void send(const char *ssid, const char *password) {
    auto *w = wifi::global_wifi_component;
    this->connecting_.set_ssid(ssid);
    this->connecting_.set_password(password);
    if (this->state_ != improv::STATE_PROVISIONING)
      this->restore_ = w->get_sta();
    w->set_sta(this->connecting_);
    w->radio = this->connecting_;  // start_connecting()
    this->joined_since_ = false;
    this->state_ = improv::STATE_PROVISIONING;
  }
  // The panel joined a network, the app's or another (on_wifi_connect_state()).
  void joined() { this->joined_since_ = true; }
  // Keep in step with on_wifi_connect_timeout_() in
  // components/improv_ble/improv_ble_component.cpp.
  void give_up() {
    auto *w = wifi::global_wifi_component;
    if (wifi_list::on_another_network(this->joined_since_, w->is_connected(), w->on_air.c_str(),
                                      this->connecting_.get_ssid().c_str())) {
      this->state_ = improv::STATE_PROVISIONED;
      return;
    }
    if (this->restore_.get_ssid().empty()) {
      // A new panel: the setup network, unless the hotspot page got one
      // during the try, and the join under way goes on.
      if (!this->restore_networks_ || !this->restore_networks_())
        w->set_sta(saved_networks::setup_network());
      this->state_ = improv::STATE_AUTHORIZED;
      return;
    }
    wifi::WiFiAP back = this->restore_;
    if (this->restore_networks_) {
      // A hand-back that ended the hotspot page's try goes to the front
      // saved network, not the network typed there. No list handed back:
      // the network the setup began on becomes the live list.
      const bool was_unsaved = this->unsaved;
      if (!this->restore_networks_())
        w->set_sta(this->restore_);
      if (was_unsaved && !this->unsaved && !w->get_sta().get_ssid().empty())
        back = w->get_sta();
    } else {
      w->set_sta(this->restore_);
    }
    w->radio = back;  // start_connecting()
    this->state_ = improv::STATE_AUTHORIZED;
  }
  void succeeded() {
    wifi::global_wifi_component->save_wifi_sta(this->connecting_.get_ssid().c_str(),
                                               this->connecting_.get_password().c_str());
    if (this->on_saved_ != nullptr)
      this->on_saved_();
    this->state_ = improv::STATE_PROVISIONED;
  }

 protected:
  improv::State state_{improv::STATE_AUTHORIZED};
  wifi::WiFiAP connecting_;
  wifi::WiFiAP restore_;
  bool joined_since_{false};
  std::function<bool()> restore_networks_;
  void (*on_saved_)(){nullptr};
};

inline ImprovBLEComponent *global_improv_component = nullptr;

}  // namespace esphome::improv_ble
