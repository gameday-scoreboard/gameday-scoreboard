// SPDX-License-Identifier: GPL-3.0-only
#pragma once

// Local override of ESPHome 2026.10.0 esphome/components/improv_ble
// (ESPHome is GPLv3 for C++, MIT for Python; https://github.com/esphome/esphome).
// Game Day changes: answers Improv RPC 0x04 (Get Wi-Fi Networks) over BLE, keeps
// the password out of the log, goes back to the saved network after a failed handover,
// says in the advert whether the panel has a saved network and why it can't
// get back on it, sends the lost Wi-Fi fix's step, and after the button press
// tells the app the saved networks' names.
// Every change from upstream sits between "GAMEDAY: begin" and "GAMEDAY: end".

#include "esphome/core/component.h"
#include "esphome/core/defines.h"
#include "esphome/core/helpers.h"
#include "esphome/core/preferences.h"

#include "esphome/components/improv_base/improv_base.h"
#include "esphome/components/wifi/wifi_component.h"

#ifdef USE_IMPROV_BLE_STATE_CALLBACK
#include "esphome/core/automation.h"
#endif

#ifdef USE_BINARY_SENSOR
#include "esphome/components/binary_sensor/binary_sensor.h"
#endif

#ifdef USE_OUTPUT
#include "esphome/components/output/binary_output.h"
#endif

#include <atomic>
#include <functional>
#include <span>
#include <vector>

// ESP-IDF is currently the only target platform with a BLE GATT server, so it is
// the only backend this component has. The Python side keeps the platform table
// (BLE_SERVER_BACKENDS in __init__.py); a second backend adds another arm here.
#ifdef USE_ESP32

#include "esphome/components/esp32_ble_server/ble_characteristic.h"
#include "esphome/components/esp32_ble_server/ble_server.h"

#include <improv.h>

// GAMEDAY: begin
#ifdef USE_GAMEDAY_SAVED_NETWORKS
#include "esphome/components/saved_networks/fix_step.h"
#include "esphome/components/saved_networks/lost_reason.h"
#endif
// GAMEDAY: end

namespace esphome::improv_ble {

using namespace esp32_ble_server;

// GAMEDAY: begin (scan results listener base)
class ImprovBLEComponent final : public Component,
                                 public improv_base::ImprovBase,
                                 public wifi::WiFiScanResultsListener,
                                 public wifi::WiFiConnectStateListener {
 public:
  void on_wifi_scan_results(const wifi::wifi_scan_vector_t<wifi::WiFiScanResult> &results) override;
  void on_wifi_connect_state(StringRef ssid, std::span<const uint8_t, 6> bssid) override;  // GAMEDAY
  // GAMEDAY: end
  ImprovBLEComponent();
  void dump_config() override;
  void loop() override;
  void setup() override;
  void setup_characteristics();

  float get_setup_priority() const override;
  void start();
  void stop();
  bool is_active() const { return this->state_ != improv::STATE_STOPPED; }
  bool should_start() const { return this->should_start_; }

#ifdef USE_IMPROV_BLE_STATE_CALLBACK
  template<typename F> void add_on_state_callback(F &&callback) {
    this->state_callback_.add(std::forward<F>(callback));
  }
#endif
#ifdef USE_BINARY_SENSOR
  void set_authorizer(binary_sensor::BinarySensor *authorizer) { this->authorizer_ = authorizer; }
#endif
#ifdef USE_OUTPUT
  void set_status_indicator(output::BinaryOutput *status_indicator) { this->status_indicator_ = status_indicator; }
#endif
  void set_identify_duration(uint32_t identify_duration) { this->identify_duration_ = identify_duration; }
  void set_authorized_duration(uint32_t authorized_duration) { this->authorized_duration_ = authorized_duration; }

  // GAMEDAY: begin
  // The network to go back to after a failed handover. Set on every Wi-Fi connect.
  void remember_sta(const wifi::WiFiAP &ap) { this->last_connected_sta_ = ap; }
  // Advertised so the app can tell a panel that lost its network from a new one.
  // Set from on_boot and on every Wi-Fi connect.
  void set_has_saved_network(bool saved);
  // The boot after "Reset Wi-Fi": a failed handover puts the blank network
  // back, so the panel stays in setup with Bluetooth up for another try
  // instead of joining a saved network (which turns Bluetooth off).
  void set_setup_mode(bool setup) { this->setup_mode_ = setup; }
  // A handover from the app timed out this boot (gd_setup_window).
  bool handover_failed() const { return this->handover_failed_; }
  // The network the last failed handover tried, and millis() when it failed
  // (0 for none). The setup screen says so for a while (pages/boot.yaml).
  // GAMEDAY: also the network of the latest try of one not saved yet
  // (set_trying_unsaved()), named from its start, so its "didn't join"
  // doesn't read a station list ESPHome blanks while it rescans.
  const std::string &failed_ssid() const { return this->failed_ssid_; }
  // GAMEDAY: that network while its try goes on, else nullptr.
  const char *unsaved_ssid() const { return this->lost_unsaved_.load() ? this->failed_ssid_.c_str() : nullptr; }
  uint32_t failed_ms() const { return this->failed_ms_; }
  // Bluetooth links open right now, as Bluedroid counts them; 0 while
  // Bluedroid is down. A phone's link can outlast its BLE server client by a
  // moment after a hangup, so this, not the client count, says when turning
  // Bluetooth off won't stall (gd_ble_off in gameday-common.yaml).
  static uint16_t open_links();
  // Hang up on every phone connected to the BLE server.
  static void hang_up();
  // Stop advertising before Bluetooth goes off, so no phone connects while
  // Bluedroid shuts down: a link made then crashes it (gd_ble_off in
  // gameday-common.yaml). Stays off until resume_advertising(), whatever
  // Improv does meanwhile. True when the panel was advertising. Main loop only.
  bool pause_advertising();
  // Advertise again if Improv still wants to: Wi-Fi dropped again before
  // Bluetooth was off, or this is the next outage. Main loop only.
  void resume_advertising();
  // Called after a failed handover to hand the Wi-Fi component every saved
  // network again (components/saved_networks), not just the one put back.
  // It returns false when it left the live list alone (nothing saved), and
  // the network put back becomes the list.
  void set_restore_networks(std::function<bool()> &&restore) { this->restore_networks_ = std::move(restore); }
  // Called once a handover has joined and been saved, which leaves the Wi-Fi
  // component with that network alone (components/saved_networks). A plain
  // pointer: 4 bytes of internal RAM, where a std::function takes 16.
  void set_on_saved(void (*on_saved)()) { this->on_saved_ = on_saved; }
#ifdef USE_GAMEDAY_SAVED_NETWORKS
  // A Wi-Fi scan finished while off Wi-Fi; seen: one of the saved networks
  // was in it; hidden: a network that hides its name was. From
  // components/saved_networks, on the main loop.
  void note_lost_scan(bool seen, bool hidden) {
    this->lost_note_(seen     ? wifi_list::LostEvent::SCAN_SEEN
                     : hidden ? wifi_list::LostEvent::SCAN_ONLY_HIDDEN
                              : wifi_list::LostEvent::SCAN_NOT_SEEN);
  }
  // A network that isn't saved yet is being tried (true), or that try is
  // over (false): the hotspot page's Save, or one saved there before a
  // restart. Its failed joins are kept out of the advert's reason, which is
  // about the saved networks only. From components/saved_networks, on the
  // main loop, which ends it once that network is out of the live list or
  // saved. ssid names the network a try starts on (nullptr to end one).
  void set_trying_unsaved(bool trying, const char *ssid = nullptr);
  // A network typed by hand (the hotspot page, or sent over USB) is being
  // joined, or millis() when its join failed (0 for none), as the start-up
  // screen works it out (components/gameday/typed_join.h). Main loop only.
  void note_typed_join(bool joining, uint32_t failed_ms);
  // Which step of fixing a lost Wi-Fi network the panel is on
  // (components/saved_networks/fix_step.h): what the Bluetooth advert and the
  // step characteristic carry, and what the start-up screen shows, so the
  // panel and the app never disagree. Main loop only.
  uint8_t fix_step();
  // millis() when the latest press of the authorizer was accepted, 0 for
  // none: a press while setup is open starts its window again. Main loop
  // only.
  uint32_t press_start_ms() const { return this->authorized_start_; }
  // Why the panel can't get back on. Safe from any task.
  wifi_list::LostReason lost_reason() const { return wifi_list::lost_reason(this->lost_state_.load()); }
#endif
  // Whether setup over Bluetooth waits for a press of the authorizer (the
  // button on top of the panel). Only a panel that has a saved network and is
  // not in setup after "Reset Wi-Fi" asks: a new panel and one being set up
  // again from its own button take the app at once, so the first setup and
  // the printed setup sheet need no press. Without this, anyone in Bluetooth
  // range could move a set-up panel onto their own network while its Wi-Fi
  // was down (for the 30 s it takes Bluetooth to come on).
  bool needs_button() const;
  // Whether a press of the authorizer has setup open now: from the press, also
  // before Bluetooth is on, until authorized_duration_ runs out, and longer
  // while a phone is connected. Main loop only.
  bool press_open(uint32_t now) const;
  // True once after a press of the authorizer that counts for setup (off
  // Wi-Fi, on a panel that asks for it), so the button's own click (the
  // display toggle) can skip that press.
  bool take_authorizing_press() {
    const bool took = this->authorizing_press_;
    this->authorizing_press_ = false;
    return took;
  }
  // GAMEDAY: end
  void set_wifi_timeout(uint32_t wifi_timeout) { this->wifi_timeout_ = wifi_timeout; }
  uint32_t get_wifi_timeout() const { return this->wifi_timeout_; }

  improv::State get_improv_state() const { return this->state_; }
  improv::Error get_improv_error_state() const { return this->error_state_; }

 protected:
  uint32_t identify_start_{0};
  uint32_t identify_duration_;
  uint32_t authorized_start_{0};
  uint32_t authorized_duration_;

  uint32_t wifi_timeout_{};

  std::vector<uint8_t> incoming_data_;
  wifi::WiFiAP connecting_sta_;
  // Single byte fields here fill the alignment gap between connecting_sta_ and the next pointer
  improv::State state_{improv::STATE_STOPPED};
  improv::Error error_state_{improv::ERROR_NONE};
  bool should_start_{false};
  bool setup_complete_{false};
  bool status_indicator_state_{false};
  bool advertising_device_name_{false};
  bool advertising_requested_{false};
  // GAMEDAY: note_typed_join()'s facts, in the gap before restore_sta_. Main
  // loop only. typed_failed_: the hand-typed join tried now failed, and its
  // "didn't join" is already marked; set once a try. typed_stale_: a try
  // started while the screen still reported an earlier one's failure (the
  // same name and password saved again), which isn't this try's.
  bool typed_joining_ : 1 {false};
  bool typed_failed_ : 1 {false};
  bool typed_stale_ : 1 {false};
  // GAMEDAY: begin
  // The network the panel was using before a handover, put back if the new
  // one fails, so a wrong password does not leave the panel with none.
  wifi::WiFiAP restore_sta_;
  wifi::WiFiAP last_connected_sta_;  // see remember_sta()
  bool has_saved_network_{false};    // see set_has_saved_network()
  bool setup_mode_{false};           // see set_setup_mode()
  bool authorizing_press_{false};    // see take_authorizing_press()
  bool handover_failed_{false};      // see handover_failed()
  bool advertising_paused_{false};   // see pause_advertising()
  uint32_t failed_ms_{0};            // see failed_ms()
  std::string failed_ssid_;          // see failed_ssid()
  std::function<bool()> restore_networks_;  // see set_restore_networks()
  void (*on_saved_)(){nullptr};      // see set_on_saved()
#ifdef USE_GAMEDAY_SAVED_NETWORKS
  // Why the panel can't get back on (components/saved_networks/lost_reason.h),
  // as a wifi_list::lost_step() state. Stepped by note_lost_scan() and the
  // handover on the main loop, and by on_wifi_event_() on the event task (a
  // failed join, a scan that found nothing), so atomic; lost_event_() steps it
  // with compare-exchange.
  std::atomic<uint8_t> lost_state_{0};
  // The wifi_list::LostGate fields, read by both tasks: handover and unsaved
  // written by the main loop (the handover's start, its timeout, a join,
  // set_trying_unsaved()), link_up by the event task (station connected and
  // disconnected). quiet is set by the main loop when a try ends and cleared
  // by either: on a join, and by lost_note_() once it is over, with
  // compare-exchange so a quiet set meanwhile stays.
  std::atomic<bool> lost_handover_{false};
  std::atomic<bool> lost_unsaved_{false};
  std::atomic<bool> lost_link_up_{false};
  std::atomic<uint32_t> lost_quiet_until_{0};
  // The reason in the advert now. Main loop only.
  wifi_list::LostReason advertised_lost_{wifi_list::LostReason::UNKNOWN};
  void lost_event_(wifi_list::LostEvent e);
  // lost_event_() for the events wifi_list::lost_counts() lets through.
  // True when it went through.
  bool lost_note_(wifi_list::LostEvent e);
  // The fix step's facts, gathered now (wifi_list::FixFacts).
  wifi_list::FixFacts fix_facts_(uint32_t now);
  // Works out which step of fixing a lost Wi-Fi network the panel is on
  // (components/saved_networks/fix_step.h) and sends it when it changed: on
  // the step characteristic and in the advert. Main loop only.
  void update_fix_step_(bool advertise);
  // millis() when the panel joined a network after an outage
  // (fix_back_on()), or, with fix_mark_failed_, when a network handed over
  // this outage failed to join (the app's or the hotspot page's); 0 for
  // none. One field for both: "back on" only
  // counts on Wi-Fi and "didn't join" only off it.
  uint32_t fix_mark_ms_{0};
  // The answer to the app's request for the saved names (RPC 0xA0).
  void handle_saved_names_();
  // Puts a new reason in the advert. Main loop only.
  void check_lost_reason_();
  // Every Wi-Fi driver event, on the event task.
  static void on_wifi_event_(void *arg, const char *base, int32_t id, void *data);
#endif
  // The panel joined a network since the handover began. Until then a
  // connection is the one it already had, still up for a moment.
  bool joined_since_handover_{false};
  // stop() took the service down. BLEService only restarts from CREATED by
  // itself, so loop() starts a stopped one again (service_stopped_ms_ is
  // when it was stopped).
  bool service_stopped_{false};
  // The fix step's: on a network at some point this boot, and the step last
  // sent (wifi_list::fix_step_byte()), in the advert and on the step
  // characteristic (FIX_STEP_UUID, looked up when it changes). Main loop
  // only. Here for the alignment gap before the next word.
  bool fix_was_on_{false};
  uint8_t fix_sent_{0x80};
  uint32_t service_stopped_ms_{0};
  // GAMEDAY: end

  BLEService *service_{nullptr};
  BLECharacteristic *status_{nullptr};
  BLECharacteristic *error_{nullptr};
  BLECharacteristic *rpc_{nullptr};
  BLECharacteristic *rpc_response_{nullptr};
  BLECharacteristic *capabilities_{nullptr};

#ifdef USE_BINARY_SENSOR
  binary_sensor::BinarySensor *authorizer_{nullptr};
#endif
#ifdef USE_OUTPUT
  output::BinaryOutput *status_indicator_{nullptr};
#endif

#ifdef USE_IMPROV_BLE_STATE_CALLBACK
  CallbackManager<void(improv::State, improv::Error)> state_callback_{};
#endif

  uint32_t last_name_adv_time_{0};
  void set_status_indicator_state_(bool state);
  void update_advertising_type_();
  void request_advertising_();
  void release_advertising_();

  void set_state_(improv::State state, bool update_advertising = true);
  void set_error_(improv::Error error);
  improv::State get_initial_state_() const;
  void send_response_(std::span<const uint8_t> response);
  void process_incoming_data_();
  void on_wifi_connect_timeout_();
  void check_wifi_connection_();
  bool check_identify_();
  void advertise_service_data_();

  // GAMEDAY: begin (Get Wi-Fi Networks, RPC 0x04)
  void handle_get_wifi_networks_();
  void queue_wifi_networks_();
  void send_next_wifi_network_(uint32_t now);
  void cancel_wifi_networks_();
  // One pre-built RPC result per network, sent one per notification.
  std::vector<std::vector<uint8_t>> networks_to_send_;
  size_t networks_sent_{0};
  bool networks_pending_{false};     // list queued, terminator not sent yet
  bool networks_wait_scan_{false};   // 0x04 received, waiting for a scan to finish
  bool fix_mark_failed_{false};      // GAMEDAY: see fix_mark_ms_; in the gap before the next word
  uint32_t networks_scan_start_{0};  // when we started waiting for that scan
  uint32_t networks_last_sent_{0};
  // A scan ended with no results, which the Wi-Fi component does not pass to
  // its listeners. Set on the event task, read in loop().
  std::atomic<bool> networks_scan_empty_{false};
  bool networks_scan_handler_{false};  // the event handler is registered
  // This connection already asked once, so another ask is a refresh.
  bool networks_answered_{false};
  // GAMEDAY: millis() / FIX_CHECK_MS, low byte, when loop() last worked the
  // fix step out. One byte, in the gap before the next word.
  uint8_t fix_tick_{0};
  // GAMEDAY: the app asked for the saved names (0xA0) while a network list
  // was going out; the answer follows the list's end marker, since each
  // result replaces the last on the one characteristic. In the same gap.
  bool names_after_list_{false};
  // millis() of the last scan results the Wi-Fi component passed on, from its
  // own scans or ours.
  uint32_t networks_results_at_{0};
  bool networks_results_seen_{false};
  // GAMEDAY: end
#if ESPHOME_LOG_LEVEL >= ESPHOME_LOG_LEVEL_DEBUG
  const char *state_to_string_(improv::State state);
#endif
};

// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables)
extern ImprovBLEComponent *global_improv_component;

}  // namespace esphome::improv_ble

#endif
