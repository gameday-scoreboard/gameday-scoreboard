// SPDX-License-Identifier: GPL-3.0-only
// Local override of ESPHome 2026.10.0 esphome/components/improv_ble
// (ESPHome is GPLv3 for C++, MIT for Python; https://github.com/esphome/esphome).
// Game Day changes: answers Improv RPC 0x04 (Get Wi-Fi Networks) over BLE, keeps
// the password out of the log, goes back to the saved network after a failed handover,
// says in the advert whether the panel has a saved network and why it can't
// get back on it, sends the lost Wi-Fi fix's step (in the advert and on a
// characteristic of its own), tells the app the saved networks' names after
// the button press, and stops advertising, hangs up on phones and counts open
// links so Bluetooth can be turned off without a stall or a crash.
// Every change from upstream sits between "GAMEDAY: begin" and "GAMEDAY: end".

#include "improv_ble_component.h"

#include <array>

#include "esphome/core/application.h"
#include "esphome/core/helpers.h"
#include "esphome/core/log.h"

#ifdef USE_PROVISIONING
#include "esphome/components/provisioning/provisioning.h"
#endif
// GAMEDAY: begin
#ifdef USE_GAMEDAY_SAVED_NETWORKS
#include "esphome/components/saved_networks/app_handover.h"
#include "esphome/components/saved_networks/saved_networks.h"
#include "esphome/components/saved_networks/setup_network.h"
#endif
// GAMEDAY: end

#ifdef USE_ESP32

#include "esphome/components/bytebuffer/bytebuffer.h"
#include "esphome/components/esp32_ble/ble.h"
#include "esphome/components/esp32_ble_server/ble_2902.h"

// GAMEDAY: begin
#include <esp_bt_main.h>
#include <esp_event.h>
#include <esp_gatts_api.h>
#include <esp_wifi.h>

#include <algorithm>

// Bluedroid's count of open links (stack/btm_api.h, outside its public API).
extern "C" uint16_t BTM_GetNumAclLinks(void);
// GAMEDAY: end

namespace esphome::improv_ble {

using namespace bytebuffer;

static const char *const TAG = "improv_ble.component";
static constexpr size_t IMPROV_MAX_LOG_BYTES = 128;
static constexpr char ESPHOME_MY_LINK[] = "https://my.home-assistant.io/redirect/config_flow_start?domain=esphome";
// command + data length + trailing byte
static constexpr size_t RPC_RESPONSE_OVERHEAD = 3;
// Reserves the ESPHOME_MY_LINK entry; a maximal next URL displaces only the
// lower value web server URL
static constexpr size_t MAX_NEXT_URL_LEN =
    improv::RPC_RESPONSE_MAX_SIZE - RPC_RESPONSE_OVERHEAD - 1 - sizeof(ESPHOME_MY_LINK);
static constexpr uint16_t STOP_ADVERTISING_DELAY =
    10000;  // Delay (ms) before stopping service to allow BLE clients to read the final state
static constexpr uint16_t NAME_ADVERTISING_INTERVAL = 60000;  // Advertise name every 60 seconds
static constexpr uint16_t NAME_ADVERTISING_DURATION = 1000;   // Advertise name for 1 second

// Improv service data constants
static constexpr uint8_t IMPROV_SERVICE_DATA_SIZE = 8;
static constexpr uint8_t IMPROV_PROTOCOL_ID_1 = 0x77;  // 'P' << 1 | 'R' >> 7
static constexpr uint8_t IMPROV_PROTOCOL_ID_2 = 0x46;  // 'I' << 1 | 'M' >> 7

// GAMEDAY: begin (Get Wi-Fi Networks, RPC 0x04)
// Give up waiting for a scan after this long and send whatever results exist.
static constexpr uint32_t NETWORKS_SCAN_TIMEOUT_MS = 10000;
// Every result goes out on the same characteristic, so each notification
// replaces the last one. Leave the phone time to receive each before the next.
static constexpr uint32_t NETWORKS_SEND_INTERVAL_MS = 100;
static constexpr size_t NETWORKS_MAX = 20;
// A second request on the same connection (the app's refresh) scans again when
// the results are older than this. A phone's Personal Hotspot only shows up
// while its settings screen is open, so the list from the last scan can miss it.
static constexpr uint32_t NETWORKS_REFRESH_AGE_MS = 10000;
// GAMEDAY: end

// GAMEDAY: begin
// Wait this long after stop() took the service down before starting it
// again. Bluedroid's STOP event comes back in milliseconds; BLEService has no
// getter for STOPPING or STOPPED, so the delay stands in for it.
static constexpr uint32_t SERVICE_RESTART_DELAY = 500;

// WIFI_EVENT_SCAN_DONE, on the event task: flags a scan that found nothing.
static void on_scan_done(void *arg, esp_event_base_t base, int32_t id, void *data) {
  const auto *done = static_cast<const wifi_event_sta_scan_done_t *>(data);
  if (done != nullptr && (done->status != 0 || done->number == 0))
    static_cast<std::atomic<bool> *>(arg)->store(true);
}
// GAMEDAY: end

// GAMEDAY: begin (saved-network flag and lost reason in the advert)
// The last reserved service data byte. Bit 7 says this firmware fills the
// byte, so the app can tell "no saved network" from older firmware that
// leaves it 0. Bit 0 says the panel has a saved network it is trying to reach,
// and bits 1 and 2 why it can't (wifi_list::advert_flags() in
// components/saved_networks/lost_reason.h).
static constexpr uint8_t ADV_FLAGS_INDEX = 7;
static constexpr uint8_t ADV_FLAGS_PRESENT = 0x80;
static constexpr uint8_t ADV_FLAG_SAVED_NETWORK = 0x01;
// The first reserved service data byte: the lost Wi-Fi fix's step
// (wifi_list::fix_step_byte()), so the app shows the same step as the panel
// before it connects. While a phone is connected the advert can stop, so the
// step characteristic carries the same byte, with a notification at each
// change.
static constexpr uint8_t ADV_STEP_INDEX = 4;
static constexpr char FIX_STEP_UUID[] = "3bc2a95e-941e-4a1a-88d0-54b8188232e4";
// Improv's five characteristics with a descriptor each take 16 handles with
// the service's own; the step characteristic takes 3 more. ESPHome's default
// is 15.
static constexpr uint16_t SERVICE_HANDLES = 20;
// How often loop() works the step out again: some facts only change with
// time (the press runs out, "back on" and "didn't join" end).
static constexpr uint32_t FIX_CHECK_MS = 250;
// GAMEDAY: end

ImprovBLEComponent::ImprovBLEComponent() { global_improv_component = this; }

void ImprovBLEComponent::setup() {
#ifdef USE_BINARY_SENSOR
  if (this->authorizer_ != nullptr) {
    this->authorizer_->add_on_state_callback([this](bool state) {
      if (state) {
        // GAMEDAY: a press while the panel is on its Wi-Fi is for the screen
        // and opens nothing. Counted, it kept setup open for 3 minutes into
        // an outage that began soon after, with no press at the panel (bench,
        // 2026-12-18: a press 16 s before the outage).
        // A press after the drop counts, also before Bluetooth is on.
        // Every press that counts is for setup, not the display: also one
        // before Bluetooth is on, and one with setup already open.
        const bool on_wifi = wifi::global_wifi_component->is_connected();
        this->authorizing_press_ = !on_wifi && this->needs_button();
        if (on_wifi)
          return;
        if (this->state_ == improv::STATE_AWAITING_AUTHORIZATION && this->needs_button())
          ESP_LOGI(TAG, "Button pressed, setup over Bluetooth is open");
        this->authorized_start_ = millis();
        this->identify_start_ = 0;
#ifdef USE_GAMEDAY_SAVED_NETWORKS
        if (this->authorizing_press_ && saved_networks::global_saved_networks != nullptr)
          saved_networks::global_saved_networks->note_hotspot_press();
#endif
      }
    });
  }
#endif
  global_ble_server->on_disconnect([this](uint16_t conn_id) {
    this->set_error_(improv::ERROR_NONE);
    // GAMEDAY: begin
    this->cancel_wifi_networks_();
    this->networks_answered_ = false;  // the next phone's first ask uses the last scan
    // Half a command from a phone that left must not prefix the next one's.
    this->incoming_data_.clear();
    // The last answer stays readable on the characteristic, and the saved
    // names (0xA0) are only for the phone that was there after the press:
    // the next one starts with nothing to read.
    if (this->rpc_response_ != nullptr)
      this->rpc_response_->set_value(std::vector<uint8_t>{});
    // GAMEDAY: end
  });
  // GAMEDAY: begin
  wifi::global_wifi_component->add_scan_results_listener(this);
  wifi::global_wifi_component->add_connect_state_listener(this);
#ifdef USE_GAMEDAY_SAVED_NETWORKS
  // Failed joins and empty scans, for the advert's reason. The Wi-Fi
  // component tells no listener why a join failed, nor about a scan that
  // found nothing.
  if (esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &ImprovBLEComponent::on_wifi_event_, this,
                                          nullptr) != ESP_OK)
    ESP_LOGW(TAG, "No Wi-Fi events; the advert won't say why Wi-Fi is lost");
#endif
  // GAMEDAY: end

#ifdef USE_PROVISIONING
  if (provisioning::global_provisioning_manager != nullptr) {
    provisioning::global_provisioning_manager->add_on_closed_callback([this]() {
      ESP_LOGD(TAG, "Provisioning window closed; stopping Improv");
      this->stop();
    });
  }
#endif

  // Start with loop disabled - will be enabled by start() when needed
  this->disable_loop();
}

void ImprovBLEComponent::setup_characteristics() {
  this->status_ = this->service_->create_characteristic(
      improv::STATUS_UUID, BLECharacteristic::PROPERTY_READ | BLECharacteristic::PROPERTY_NOTIFY);
  BLEDescriptor *status_descriptor = new BLE2902();
  this->status_->add_descriptor(status_descriptor);

  this->error_ = this->service_->create_characteristic(
      improv::ERROR_UUID, BLECharacteristic::PROPERTY_READ | BLECharacteristic::PROPERTY_NOTIFY);
  BLEDescriptor *error_descriptor = new BLE2902();
  this->error_->add_descriptor(error_descriptor);

  this->rpc_ = this->service_->create_characteristic(improv::RPC_COMMAND_UUID, BLECharacteristic::PROPERTY_WRITE);
  this->rpc_->on_write([this](std::span<const uint8_t> data, uint16_t id) {
    if (!data.empty()) {
      this->incoming_data_.insert(this->incoming_data_.end(), data.begin(), data.end());
    }
  });
  BLEDescriptor *rpc_descriptor = new BLE2902();
  this->rpc_->add_descriptor(rpc_descriptor);

  this->rpc_response_ = this->service_->create_characteristic(
      improv::RPC_RESULT_UUID, BLECharacteristic::PROPERTY_READ | BLECharacteristic::PROPERTY_NOTIFY);
  BLEDescriptor *rpc_response_descriptor = new BLE2902();
  this->rpc_response_->add_descriptor(rpc_response_descriptor);

  this->capabilities_ =
      this->service_->create_characteristic(improv::CAPABILITIES_UUID, BLECharacteristic::PROPERTY_READ);
  BLEDescriptor *capabilities_descriptor = new BLE2902();
  this->capabilities_->add_descriptor(capabilities_descriptor);
  uint8_t capabilities = 0x00;
#ifdef USE_OUTPUT
  if (this->status_indicator_ != nullptr)
    capabilities |= improv::CAPABILITY_IDENTIFY;
#endif
  this->capabilities_->set_value(ByteBuffer::wrap(capabilities));
  // GAMEDAY: begin
  BLECharacteristic *step = this->service_->create_characteristic(
      ESPBTUUID::from_raw(FIX_STEP_UUID), BLECharacteristic::PROPERTY_READ | BLECharacteristic::PROPERTY_NOTIFY);
  step->add_descriptor(new BLE2902());
  step->set_value(ByteBuffer::wrap(this->fix_sent_));
  // GAMEDAY: end
  this->setup_complete_ = true;
}

void ImprovBLEComponent::loop() {
  if (!global_ble_server->is_running()) {
    if (this->state_ != improv::STATE_STOPPED) {
      this->state_ = improv::STATE_STOPPED;
#ifdef USE_IMPROV_BLE_STATE_CALLBACK
      this->state_callback_.call(this->state_, this->error_state_);
#endif
    }
    this->release_advertising_();
    this->incoming_data_.clear();
    this->cancel_wifi_networks_();  // GAMEDAY
    return;
  }
  if (this->service_ == nullptr) {
    // Setup the service
    ESP_LOGD(TAG, "Creating Improv service");
    // GAMEDAY: room for the step characteristic (SERVICE_HANDLES)
    this->service_ =
        global_ble_server->create_service(ESPBTUUID::from_raw(improv::SERVICE_UUID), true, SERVICE_HANDLES);
    this->setup_characteristics();
  }

  if (!this->incoming_data_.empty())
    this->process_incoming_data_();
  uint32_t now = App.get_loop_component_start_time();

  // GAMEDAY: begin
  if (this->networks_wait_scan_ && this->networks_scan_empty_.exchange(false)) {
    ESP_LOGD(TAG, "Wi-Fi scan found no networks");
    this->queue_wifi_networks_();
  }
  if (this->networks_wait_scan_ && now - this->networks_scan_start_ > NETWORKS_SCAN_TIMEOUT_MS) {
    ESP_LOGW(TAG, "Wi-Fi scan did not finish; sending the last results");
    this->queue_wifi_networks_();
  }
  if (this->networks_pending_)
    this->send_next_wifi_network_(now);
#ifdef USE_GAMEDAY_SAVED_NETWORKS
  this->check_lost_reason_();
  const uint8_t fix_tick = (uint8_t) (now / FIX_CHECK_MS);
  if (fix_tick != this->fix_tick_) {
    this->fix_tick_ = fix_tick;
    this->update_fix_step_(true);
  }
#endif
  // GAMEDAY: end

  // Check if we need to update advertising type
  if (this->state_ != improv::STATE_STOPPED && this->state_ != improv::STATE_PROVISIONED) {
    this->update_advertising_type_();
  }

  switch (this->state_) {
    case improv::STATE_STOPPED:
      this->set_status_indicator_state_(false);

      if (this->should_start_ && this->setup_complete_) {
        if (this->service_->is_created()) {
          this->service_->start();
        } else if (this->service_->is_running()) {
          // Start by advertising the device name first BEFORE setting any state
          ESP_LOGV(TAG, "Starting with device name advertising");
          this->advertising_device_name_ = true;
          this->last_name_adv_time_ = App.get_loop_component_start_time();
          // Set the payload before requesting, so advertising starts exactly once
          esp32_ble::global_ble->advertising_set_service_data_and_name(std::span<const uint8_t>{}, true);
          this->request_advertising_();

          // Set initial state based on whether we have an authorizer
          this->set_state_(this->get_initial_state_(), false);
          this->set_error_(improv::ERROR_NONE);
          this->should_start_ = false;  // Clear flag after starting
          ESP_LOGD(TAG, "Service started!");
          // GAMEDAY: begin
        } else if (this->service_stopped_ && !this->service_->is_starting() &&
                   millis() - this->service_stopped_ms_ >= SERVICE_RESTART_DELAY) {
          // Stopped by stop() with Bluetooth left on (a phone kept its link
          // through gd_ble_off): neither branch above starts it again, so the
          // app could not find the panel after a later Wi-Fi drop. The delay
          // lets the stop finish in Bluedroid first.
          ESP_LOGD(TAG, "Restarting the stopped service");
          this->service_stopped_ = false;
          this->service_->start();
          // GAMEDAY: end
        }
      }
      break;
    case improv::STATE_AWAITING_AUTHORIZATION: {
#ifdef USE_BINARY_SENSOR
      if (!this->needs_button() ||  // GAMEDAY: was this->authorizer_ == nullptr
          (this->authorized_start_ != 0 && ((now - this->authorized_start_) < this->authorized_duration_))) {
        this->set_state_(improv::STATE_AUTHORIZED);
      } else {
        if (!this->check_identify_())
          this->set_status_indicator_state_(true);
      }
#else
      this->set_state_(improv::STATE_AUTHORIZED);
#endif
      this->check_wifi_connection_();
      break;
    }
    case improv::STATE_AUTHORIZED: {
#ifdef USE_BINARY_SENSOR
      // GAMEDAY: only a panel that asks for the button times out, and never
      // while a phone is connected, so an owner typing a password isn't cut
      // off (upstream: this->authorizer_ != nullptr).
      if (this->needs_button() && open_links() == 0 &&
          (this->authorized_start_ == 0 || now - this->authorized_start_ > this->authorized_duration_)) {
        ESP_LOGD(TAG, "Authorization timeout");
        this->set_state_(improv::STATE_AWAITING_AUTHORIZATION);
        return;
      }
#endif
      if (!this->check_identify_()) {
        this->set_status_indicator_state_((now % 1000) < 500);
      }
      this->check_wifi_connection_();
      break;
    }
    case improv::STATE_PROVISIONING: {
      this->set_status_indicator_state_((now % 200) < 100);
      this->check_wifi_connection_();
      break;
    }
    case improv::STATE_PROVISIONED: {
      this->incoming_data_.clear();
      this->cancel_wifi_networks_();  // GAMEDAY
      this->set_status_indicator_state_(false);
      // Provisioning complete, no further loop execution needed
      this->disable_loop();
      break;
    }
  }
}

void ImprovBLEComponent::set_status_indicator_state_(bool state) {
#ifdef USE_OUTPUT
  if (this->status_indicator_ == nullptr)
    return;
  if (this->status_indicator_state_ == state)
    return;
  this->status_indicator_state_ = state;
  this->status_indicator_->set_state(state);
#endif
}

#if ESPHOME_LOG_LEVEL >= ESPHOME_LOG_LEVEL_DEBUG
const char *ImprovBLEComponent::state_to_string_(improv::State state) {
  switch (state) {
    case improv::STATE_STOPPED:
      return "STOPPED";
    case improv::STATE_AWAITING_AUTHORIZATION:
      return "AWAITING_AUTHORIZATION";
    case improv::STATE_AUTHORIZED:
      return "AUTHORIZED";
    case improv::STATE_PROVISIONING:
      return "PROVISIONING";
    case improv::STATE_PROVISIONED:
      return "PROVISIONED";
    default:
      return "UNKNOWN";
  }
}
#endif

bool ImprovBLEComponent::check_identify_() {
  uint32_t now = millis();

  bool identify = this->identify_start_ != 0 && now - this->identify_start_ <= this->identify_duration_;

  if (identify) {
    uint32_t time = now % 1000;
    this->set_status_indicator_state_(time < 600 && time % 200 < 100);
  }
  return identify;
}

void ImprovBLEComponent::set_state_(improv::State state, bool update_advertising) {
  // Skip if state hasn't changed
  if (this->state_ == state) {
    return;
  }

#if ESPHOME_LOG_LEVEL >= ESPHOME_LOG_LEVEL_DEBUG
  ESP_LOGD(TAG, "State transition: %s (0x%02X) -> %s (0x%02X)", this->state_to_string_(this->state_), this->state_,
           this->state_to_string_(state), state);
#endif
  this->state_ = state;
#ifdef USE_GAMEDAY_SAVED_NETWORKS
  // GAMEDAY: a new state can be a new step; the advert below carries it.
  this->update_fix_step_(false);
#endif
  if (this->status_ != nullptr && (this->status_->get_value().empty() || this->status_->get_value()[0] != state)) {
    this->status_->set_value(ByteBuffer::wrap(static_cast<uint8_t>(state)));
    if (state != improv::STATE_STOPPED)
      this->status_->notify();
  }
  // Only advertise valid Improv states (0x01-0x04).
  // STATE_STOPPED (0x00) is internal only and not part of the Improv spec.
  // Advertising 0x00 causes undefined behavior in some clients and makes them
  // repeatedly connect trying to determine the actual state.
  if (state != improv::STATE_STOPPED && update_advertising) {
    // State change always overrides name advertising and resets the timer
    this->advertising_device_name_ = false;
    // Reset the timer so we wait another 60 seconds before advertising name
    this->last_name_adv_time_ = App.get_loop_component_start_time();
    // Advertise the new state via service data
    this->advertise_service_data_();
  }
#ifdef USE_IMPROV_BLE_STATE_CALLBACK
  this->state_callback_.call(this->state_, this->error_state_);
#endif
}

void ImprovBLEComponent::set_error_(improv::Error error) {
  if (error != improv::ERROR_NONE) {
    ESP_LOGE(TAG, "Error: %d", error);
  }
  // The error_ characteristic is initialized in setup_characteristics() which is called
  // from the loop, while the BLE disconnect callback is registered in setup().
  // error_ can be nullptr if:
  // 1. A client connects/disconnects before setup_characteristics() is called
  // 2. The device is already provisioned so the service never starts (should_start_ is false)
  if (this->error_ != nullptr && (this->error_->get_value().empty() || this->error_->get_value()[0] != error)) {
    this->error_->set_value(ByteBuffer::wrap(static_cast<uint8_t>(error)));
    if (this->state_ != improv::STATE_STOPPED)
      this->error_->notify();
  }
}

void ImprovBLEComponent::send_response_(std::span<const uint8_t> response) {
  // The BLE characteristic owns its value, so one exact-size copy is required here
  this->rpc_response_->set_value(std::vector<uint8_t>(response.begin(), response.end()));
  if (this->state_ != improv::STATE_STOPPED)
    this->rpc_response_->notify();
}

void ImprovBLEComponent::start() {
  if (this->should_start_ || this->state_ != improv::STATE_STOPPED)
    return;

#ifdef USE_PROVISIONING
  // Don't (re)start advertising once the provisioning window has closed - e.g. when
  // wifi tries to restart Improv after the window expired at runtime.
  if (provisioning::global_provisioning_manager != nullptr && provisioning::global_provisioning_manager->closed()) {
    ESP_LOGD(TAG, "Provisioning window closed; not starting Improv");
    return;
  }
#endif

  ESP_LOGD(TAG, "Setting Improv to start");
  this->should_start_ = true;
  this->enable_loop();
}

void ImprovBLEComponent::stop() {
  this->should_start_ = false;
  // Wait before stopping the service to ensure all BLE clients see the state change.
  // This prevents clients from repeatedly reconnecting and wasting resources by allowing
  // them to observe that the device is provisioned before the service disappears.
  this->set_timeout("end-service", STOP_ADVERTISING_DELAY, [this] {
    if (this->state_ == improv::STATE_STOPPED || this->service_ == nullptr)
      return;
    // Release first so removing the service UUID does not restart advertising on the way out
    this->release_advertising_();
    this->service_->stop();
    // GAMEDAY: begin
    this->service_stopped_ = true;
    this->service_stopped_ms_ = millis();
    // GAMEDAY: end
    this->set_state_(improv::STATE_STOPPED);
  });
}

float ImprovBLEComponent::get_setup_priority() const { return setup_priority::AFTER_BLUETOOTH; }

void ImprovBLEComponent::dump_config() {
  ESP_LOGCONFIG(TAG, "Improv BLE:");
#ifdef USE_BINARY_SENSOR
  LOG_BINARY_SENSOR("  ", "Authorizer", this->authorizer_);
#endif
#ifdef USE_OUTPUT
  ESP_LOGCONFIG(TAG, "  Status Indicator: '%s'", YESNO(this->status_indicator_ != nullptr));
#endif
}

void ImprovBLEComponent::process_incoming_data_() {
  if (this->incoming_data_.size() < 3)
    return;
  uint8_t length = this->incoming_data_[1];

#if ESPHOME_LOG_LEVEL >= ESPHOME_LOG_LEVEL_VERBOSE
  char hex_buf[format_hex_pretty_size(IMPROV_MAX_LOG_BYTES)];
  ESP_LOGV(TAG, "Processing bytes - %s",
           format_hex_pretty_to(hex_buf, this->incoming_data_.data(), this->incoming_data_.size()));
#endif
  if (this->incoming_data_.size() - 3 == length) {
    this->set_error_(improv::ERROR_NONE);
    improv::ImprovCommand command = improv::parse_improv_data(this->incoming_data_);
    switch (command.command) {
      case improv::BAD_CHECKSUM:
        ESP_LOGW(TAG, "Error decoding Improv payload");
        this->set_error_(improv::ERROR_INVALID_RPC);
        this->incoming_data_.clear();
        break;
      case improv::WIFI_SETTINGS: {
        if (this->state_ != improv::STATE_AUTHORIZED) {
          ESP_LOGW(TAG, "Settings received, but not authorized");
          this->set_error_(improv::ERROR_NOT_AUTHORIZED);
          this->incoming_data_.clear();
          return;
        }
#ifdef USE_PROVISIONING
        if (provisioning::global_provisioning_manager != nullptr &&
            provisioning::global_provisioning_manager->closed()) {
          ESP_LOGW(TAG, "Provisioning window closed; refusing settings");
          this->set_error_(improv::ERROR_NOT_AUTHORIZED);
          this->incoming_data_.clear();
          return;
        }
#endif
        if (wifi::global_wifi_component->is_disabled()) {
          // Wi-Fi is disabled, so we can't provision. Respond immediately
          // instead of letting the client wait out its provisioning timeout.
          ESP_LOGW(TAG, "Wi-Fi is disabled; cannot provision");
          this->set_error_(improv::ERROR_UNABLE_TO_CONNECT);
          this->incoming_data_.clear();
          return;
        }
        this->cancel_wifi_networks_();  // GAMEDAY: the settings answer must not be overwritten
        wifi::WiFiAP sta{};
        sta.set_ssid(command.ssid.c_str());
        sta.set_password(command.password.c_str());
        this->connecting_sta_ = sta;
        // GAMEDAY: begin
        // Only a real network counts: "Reset Wi-Fi" leaves a blank SSID, and
        // a retry after a failed handover already holds the old network.
        // get_sta() is blank while ESPHome rescans between reconnect attempts,
        // so fall back to the network the panel was last connected to.
        if (this->state_ != improv::STATE_PROVISIONING) {
          wifi::WiFiAP current = wifi::global_wifi_component->get_sta();
          if (current.get_ssid().empty())
            current = this->last_connected_sta_;
          this->restore_sta_ = current.get_ssid().empty() ? wifi::WiFiAP{} : current;
        }
        this->joined_since_handover_ = false;
#ifdef USE_GAMEDAY_SAVED_NETWORKS
        // Joins that fail from here are the app's network, not the saved one.
        this->lost_handover_ = true;
        this->lost_quiet_until_ = 0;
        this->lost_event_(wifi_list::LostEvent::START_OVER);
        // Before set_state_() below sends the provisioning advert, so it
        // doesn't carry the reason from before.
        this->check_lost_reason_();
#endif
        // GAMEDAY: end

        wifi::global_wifi_component->set_sta(sta);
        wifi::global_wifi_component->start_connecting(sta);
        this->set_state_(improv::STATE_PROVISIONING);
        // GAMEDAY: the web page streams this log to anyone on the network, and
        // LOG_SECRET only hides text in a terminal, so leave the password out.
        ESP_LOGD(TAG, "Received Improv Wi-Fi settings ssid=%s", command.ssid.c_str());

        this->set_timeout("wifi-connect-timeout", 30000, [this]() { this->on_wifi_connect_timeout_(); });
        this->incoming_data_.clear();
        break;
      }
      case improv::IDENTIFY:
        this->incoming_data_.clear();
        this->identify_start_ = millis();
        break;
      // GAMEDAY: begin
      case improv::GET_WIFI_NETWORKS:
        this->incoming_data_.clear();
        this->handle_get_wifi_networks_();
        break;
#ifdef USE_GAMEDAY_SAVED_NETWORKS
      case static_cast<improv::Command>(wifi_list::FIX_NAMES_COMMAND):
        this->incoming_data_.clear();
        this->handle_saved_names_();
        break;
#endif
      // GAMEDAY: end
      default:
        ESP_LOGW(TAG, "Unknown Improv payload");
        this->set_error_(improv::ERROR_UNKNOWN_RPC);
        this->incoming_data_.clear();
    }
  } else if (this->incoming_data_.size() - 2 > length) {
    ESP_LOGV(TAG, "Too much data received or data malformed; resetting buffer");
    this->incoming_data_.clear();
  } else {
    ESP_LOGV(TAG, "Waiting for split data packets");
  }
}

void ImprovBLEComponent::on_wifi_connect_timeout_() {
  // GAMEDAY: begin
#ifdef USE_GAMEDAY_SAVED_NETWORKS
  // Before anything below, which is for a panel still off Wi-Fi.
  std::array<char, wifi::SSID_BUFFER_SIZE> now{};
  wifi::global_wifi_component->wifi_ssid_to(now);
  if (wifi_list::on_another_network(this->joined_since_handover_, wifi::global_wifi_component->is_connected(),
                                    now.data(), this->connecting_sta_.get_ssid().c_str())) {
    ESP_LOGI(TAG, "On another network since the app sent one; staying on it");
    this->connecting_sta_ = {};
    this->restore_sta_ = {};
    // Bluetooth is off by now (gd_ble_off), unless a phone held its link.
    // Left in PROVISIONING, saved_networks goes on waiting for this setup.
    if (this->state_ == improv::STATE_PROVISIONING) {
      this->set_state_(improv::STATE_PROVISIONED);
      this->stop();
    }
    return;
  }
  // The failed joins were the app's network. Back to the saved ones, with
  // nothing known about them yet, and the app's last try kept out a moment.
  this->lost_quiet_until_ = std::max<uint32_t>(millis() + wifi_list::HANDOVER_QUIET_MS, 1);
  this->lost_handover_ = false;
  this->lost_event_(wifi_list::LostEvent::START_OVER);
  this->check_lost_reason_();
  this->fix_mark_ms_ = std::max<uint32_t>(millis(), 1);  // "didn't join" (fix_step.h)
  this->fix_mark_failed_ = true;
#endif
  this->failed_ssid_ = this->connecting_sta_.get_ssid().str();
  this->failed_ms_ = std::max<uint32_t>(millis(), 1);
  this->handover_failed_ = true;
  // Put the right network in memory before the state change below: improv's
  // on_start (pages/boot.yaml) redraws the screen from it at once, and a
  // failed network still there reads as a real one the panel has lost.
  if (this->setup_mode_) {
    // After "Reset Wi-Fi" the panel had a blank network, which is what keeps
    // it in setup (components/saved_networks). Put that back rather than
    // clearing the list: Bluetooth and the hotspot stay up, the app can send
    // the name and password again, and gd_setup_window takes the panel back
    // to its saved networks once the owner has gone. setup_network() is
    // blank too but matches no open network nearby (setup_network.h).
#ifdef USE_GAMEDAY_SAVED_NETWORKS
    wifi::global_wifi_component->set_sta(saved_networks::setup_network());
#else
    wifi::global_wifi_component->set_sta(wifi::WiFiAP{});
#endif
  } else if (!this->restore_sta_.get_ssid().empty()) {
    // Go back to the network the panel had, which is still the one saved in
    // flash. Upstream clears the list here, which left a panel with a wrong
    // password offline until a power cycle and kept the offline restart in
    // gameday-common.yaml from firing. The handover narrowed the live list
    // to the new network, so the other saved networks come back too.
    wifi::WiFiAP back = this->restore_sta_;
    // Keep in step with give_up() in the host stub
    // (tests/wifi_stubs/.../improv_ble_component.h), which test_saved_networks
    // runs this decision through.
    if (this->restore_networks_) {
#ifdef USE_GAMEDAY_SAVED_NETWORKS
      const bool unsaved = this->lost_unsaved_.load();
#endif
      // No list handed back (every saved network forgotten): the live list
      // is still the app's failed network, and ESPHome's retries after the
      // one below would try only that.
      if (!this->restore_networks_())
        wifi::global_wifi_component->set_sta(this->restore_sta_);
#ifdef USE_GAMEDAY_SAVED_NETWORKS
      // The handover began during the hotspot page's minute, so restore_sta_
      // is the network typed there. Handing the list back ended that try
      // (saved_networks apply_()), and joining it again now would count its
      // wrong password against the saved networks once the quiet is over.
      // The front saved network instead, as the hotspot minute's end does.
      if (unsaved && !this->lost_unsaved_.load()) {
        const wifi::WiFiAP front = wifi::global_wifi_component->get_sta();
        if (!front.get_ssid().empty())
          back = front;
      }
#endif
    } else {
      wifi::global_wifi_component->set_sta(this->restore_sta_);
    }
    wifi::global_wifi_component->start_connecting(back);
  } else {
    // A new panel, nothing to go back to: back to setup, with the setup
    // network in memory as after "Reset Wi-Fi". Upstream's clear_sta() leaves
    // no network, and ESPHome 2026.12.2 looks at a join only while it has one
    // (WiFiComponent::loop(), has_sta()). On Wi-Fi that takes over 30 seconds
    // to let the panel in, the radio then got on unnoticed: nothing was saved
    // and the panel stayed in setup, on every try.
    // Not over a network typed on the hotspot page during this try, which is
    // in memory and nowhere else until it joins: restore_networks_() is true
    // for that one. In step with give_up() in the host stub, as above.
#ifdef USE_GAMEDAY_SAVED_NETWORKS
    if (!this->restore_networks_ || !this->restore_networks_())
      wifi::global_wifi_component->set_sta(saved_networks::setup_network());
#else
    wifi::global_wifi_component->clear_sta();
#endif
  }
  // GAMEDAY: end
  this->set_error_(improv::ERROR_UNABLE_TO_CONNECT);
  this->set_state_(improv::STATE_AUTHORIZED);
#ifdef USE_BINARY_SENSOR
  if (this->authorizer_ != nullptr)
    this->authorized_start_ = millis();
#endif
  ESP_LOGW(TAG, "Timed out while connecting to Wi-Fi network");
  // GAMEDAY: begin
  if (this->setup_mode_)
    ESP_LOGI(TAG, "Staying in setup for another try");
  else if (!this->restore_sta_.get_ssid().empty())
    ESP_LOGI(TAG, "Going back to the saved network");
  // GAMEDAY: end
}

void ImprovBLEComponent::check_wifi_connection_() {
  if (!wifi::global_wifi_component->is_connected()) {
    return;
  }

  if (this->state_ == improv::STATE_PROVISIONING) {
    // GAMEDAY: begin
    // is_connected() stays true for a moment after the handover starts, on
    // the network the panel already had. Only a network joined since, with
    // the name sent, is a success to report and save.
    if (!this->joined_since_handover_)
      return;
    std::array<char, wifi::SSID_BUFFER_SIZE> now{};
    wifi::global_wifi_component->wifi_ssid_to(now);
    if (strncmp(now.data(), this->connecting_sta_.get_ssid().c_str(), now.size()) != 0)
      return;
    // A network list still going out would land after the result below and
    // replace it on the characteristic.
    this->cancel_wifi_networks_();
    // GAMEDAY: end
    wifi::global_wifi_component->save_wifi_sta(this->connecting_sta_.get_ssid(), this->connecting_sta_.get_password());
    this->connecting_sta_ = {};
    this->restore_sta_ = {};  // GAMEDAY
    this->cancel_timeout("wifi-connect-timeout");
    // GAMEDAY: begin
    if (this->on_saved_ != nullptr)
      this->on_saved_();
    // GAMEDAY: end

    // Build the URL list directly into a stack buffer with no heap allocation
    std::array<uint8_t, improv::RPC_RESPONSE_MAX_SIZE> buf;
    improv::RpcResponseBuilder builder(buf, improv::WIFI_SETTINGS);

#ifdef USE_IMPROV_NEXT_URL
    // Add next_url if configured (should be first per Improv BLE spec)
    this->add_next_url_(builder, MAX_NEXT_URL_LEN);
#endif

    // Add default URLs for backward compatibility; MAX_NEXT_URL_LEN reserves this
    // entry's space, so it always fits
    builder.add_string(ESPHOME_MY_LINK, sizeof(ESPHOME_MY_LINK) - 1);
#ifdef USE_WEBSERVER
    for (auto &ip : wifi::global_wifi_component->wifi_sta_ip_addresses()) {
      if (ip.is_ip4()) {
        char ip_buf[network::IP_ADDRESS_BUFFER_SIZE];
        ip.str_to(ip_buf);
        // "http://" (7) + IP (40) + ":" (1) + port (5) + null (1) = 54
        char webserver_url[7 + network::IP_ADDRESS_BUFFER_SIZE + 1 + 5 + 1];
        size_t len =
            buf_append_printf(webserver_url, sizeof(webserver_url), 0, "http://%s:%u", ip_buf, USE_WEBSERVER_PORT);
        if (!builder.add_string(webserver_url, len)) {
          ESP_LOGW(TAG, "Response full; URL dropped");
        }
        break;
      }
    }
#endif
    this->send_response_(builder.finish());
  } else if (this->is_active() && this->state_ != improv::STATE_PROVISIONED) {
    ESP_LOGD(TAG, "WiFi provisioned externally");
  }

  this->set_state_(improv::STATE_PROVISIONED);
  this->stop();
}

void ImprovBLEComponent::advertise_service_data_() {
  uint8_t service_data[IMPROV_SERVICE_DATA_SIZE] = {};
  service_data[0] = IMPROV_PROTOCOL_ID_1;  // PR
  service_data[1] = IMPROV_PROTOCOL_ID_2;  // IM
  service_data[2] = static_cast<uint8_t>(this->state_);

  uint8_t capabilities = 0x00;
#ifdef USE_OUTPUT
  if (this->status_indicator_ != nullptr)
    capabilities |= improv::CAPABILITY_IDENTIFY;
#endif

  service_data[3] = capabilities;
  // service_data[4-7] are already 0 (Reserved)
  // GAMEDAY: begin
#ifdef USE_GAMEDAY_SAVED_NETWORKS
  service_data[ADV_STEP_INDEX] = this->fix_sent_;
  service_data[ADV_FLAGS_INDEX] = wifi_list::advert_flags(this->has_saved_network_, this->advertised_lost_);
#else
  service_data[ADV_FLAGS_INDEX] = ADV_FLAGS_PRESENT | (this->has_saved_network_ ? ADV_FLAG_SAVED_NETWORK : 0);
#endif
  // GAMEDAY: end

  // Atomically set service data and disable name in advertising
  esp32_ble::global_ble->advertising_set_service_data_and_name(std::span<const uint8_t>(service_data), false);
}

// GAMEDAY: begin
uint16_t ImprovBLEComponent::open_links() {
  // Bluedroid's state only exists while it is up (CONFIG_BT_BLE_DYNAMIC_ENV_MEMORY).
  if (esp_bluedroid_get_status() != ESP_BLUEDROID_STATUS_ENABLED)
    return 0;
  return BTM_GetNumAclLinks();
}

bool ImprovBLEComponent::pause_advertising() {
  this->advertising_paused_ = true;
  const bool was_on = this->advertising_requested_;
  // Improv's request is the only one: ESPHome's BLE server asks for itself
  // only when the YAML gives it services or manufacturer data. With none
  // left, a dropped link or a new state in the advert doesn't start it again.
  this->release_advertising_();
  return was_on;
}

void ImprovBLEComponent::resume_advertising() {
  if (!this->advertising_paused_)
    return;
  this->advertising_paused_ = false;
  // Stopped, start() asks for it once the service runs again.
  if (this->state_ != improv::STATE_STOPPED)
    this->request_advertising_();
}

void ImprovBLEComponent::hang_up() {
  auto *server = esp32_ble_server::global_ble_server;
  if (server == nullptr)
    return;
  // Copied first: the server's list changes as the disconnects come back.
  const uint32_t n = server->get_connected_client_count();
  std::array<uint16_t, USE_ESP32_BLE_MAX_CONNECTIONS> ids{};
  std::copy_n(server->get_clients(), std::min<uint32_t>(n, ids.size()), ids.begin());
  for (uint32_t i = 0; i < n && i < ids.size(); i++)
    esp_ble_gatts_close(server->get_gatts_if(), ids[i]);
}

bool ImprovBLEComponent::needs_button() const {
#ifdef USE_BINARY_SENSOR
  return this->authorizer_ != nullptr && this->has_saved_network_ && !this->setup_mode_;
#else
  return false;
#endif
}

bool ImprovBLEComponent::press_open(uint32_t now) const {
  // A press counts before Bluetooth is on too (setup()'s authorizer
  // callback), and Improv keeps it while a phone is connected.
  const bool press_holds = this->authorized_start_ != 0 && now - this->authorized_start_ < this->authorized_duration_;
  return this->needs_button() && (this->state_ == improv::STATE_AUTHORIZED ||
                                  this->state_ == improv::STATE_PROVISIONING || press_holds);
}

void ImprovBLEComponent::set_has_saved_network(bool saved) {
  if (this->has_saved_network_ == saved)
    return;
  this->has_saved_network_ = saved;
  ESP_LOGD(TAG, "Advertising saved network: %s", YESNO(saved));
  // Already advertising: send the new flag now rather than at the next state change
  if (this->state_ != improv::STATE_STOPPED && this->state_ != improv::STATE_PROVISIONED &&
      !this->advertising_device_name_)
    this->advertise_service_data_();
}
// GAMEDAY: end

void ImprovBLEComponent::update_advertising_type_() {
  uint32_t now = App.get_loop_component_start_time();

  // If we're advertising the device name and it's been more than NAME_ADVERTISING_DURATION, switch back to service data
  if (this->advertising_device_name_) {
    if (now - this->last_name_adv_time_ >= NAME_ADVERTISING_DURATION) {
      ESP_LOGV(TAG, "Switching back to service data advertising");
      this->advertising_device_name_ = false;
      // Restore service data advertising
      this->advertise_service_data_();
    }
    return;
  }

  // Check if it's time to advertise the device name (every NAME_ADVERTISING_INTERVAL)
  if (now - this->last_name_adv_time_ >= NAME_ADVERTISING_INTERVAL) {
    ESP_LOGV(TAG, "Switching to device name advertising");
    this->advertising_device_name_ = true;
    this->last_name_adv_time_ = now;

    // Atomically clear service data and enable name in advertising data
    esp32_ble::global_ble->advertising_set_service_data_and_name(std::span<const uint8_t>{}, true);
  }
}

void ImprovBLEComponent::request_advertising_() {
  // GAMEDAY: not while pause_advertising() holds it off
  if (this->advertising_requested_ || this->advertising_paused_)
    return;
  this->advertising_requested_ = true;
  esp32_ble::global_ble->advertising_start();
}

void ImprovBLEComponent::release_advertising_() {
  if (!this->advertising_requested_)
    return;
  this->advertising_requested_ = false;
  esp32_ble::global_ble->advertising_stop();
}

improv::State ImprovBLEComponent::get_initial_state_() const {
#ifdef USE_BINARY_SENSOR
  // If we have an authorizer, start in awaiting authorization state
  // GAMEDAY: only when the panel asks for the button (needs_button()).
  return this->needs_button() ? improv::STATE_AWAITING_AUTHORIZATION : improv::STATE_AUTHORIZED;
#else
  // No binary_sensor support = no authorizer possible, start as authorized
  return improv::STATE_AUTHORIZED;
#endif
}

// GAMEDAY: begin (Get Wi-Fi Networks, RPC 0x04)
//
// Answered the way improv_serial answers it: one RPC result per network,
// [0x04][len][ssid][rssi][YES|NO][checksum], then a result with no strings to
// end the list. Networks are deduplicated by SSID (strongest access point
// wins), sorted strongest first and capped at NETWORKS_MAX.
void ImprovBLEComponent::handle_get_wifi_networks_() {
  if (this->networks_pending_ || this->networks_wait_scan_) {
    ESP_LOGD(TAG, "Wi-Fi network list already on its way");
    return;
  }
  auto *wifi = wifi::global_wifi_component;
  // Answer with the networks the Wi-Fi component already found. In setup mode
  // it has scanned since boot, and a fresh scan with Bluetooth connected takes
  // about 9 s. A refresh (a second ask on this connection) scans again when
  // those results are old. Never scan in the middle of joining a network, or
  // with Wi-Fi off.
  bool refresh = this->networks_answered_;
  this->networks_answered_ = true;
  // millis() here as where networks_results_at_ is set: the loop's start
  // time can be older than a result stamped earlier in the same loop.
  bool stale = !this->networks_results_seen_ || millis() - this->networks_results_at_ > NETWORKS_REFRESH_AGE_MS;
  bool have_results = !wifi->get_scan_result().empty() && !(refresh && stale);
  if (have_results || this->state_ == improv::STATE_PROVISIONING || wifi->is_disabled()) {
    this->queue_wifi_networks_();
    return;
  }
  // Start the scan in the driver directly rather than with start_scanning():
  // that would take over the Wi-Fi component's state machine, which may be in
  // the middle of a connection attempt. The component stores the results of
  // any scan (Improv keeps it storing all of them) and calls
  // on_wifi_scan_results() when it is done. Same settings as its own scans.
  // It skips its listeners when a scan finds nothing, which would leave the
  // app waiting out NETWORKS_SCAN_TIMEOUT_MS for an empty list, so watch the
  // driver's event for that too. Armed before the scan starts.
  if (!this->networks_scan_handler_) {
    this->networks_scan_handler_ = esp_event_handler_instance_register(WIFI_EVENT, WIFI_EVENT_SCAN_DONE, on_scan_done,
                                                                       &this->networks_scan_empty_, nullptr) == ESP_OK;
  }
  this->networks_scan_empty_ = false;
  wifi_scan_config_t config{};
  // Networks that hide their name too, as in the Wi-Fi component's own
  // scans: off Wi-Fi this scan also tells the advert whether a saved network
  // is in range (components/saved_networks), and a hidden saved one missing
  // from it read as out of range. The list sent leaves them out.
  config.show_hidden = true;
  config.scan_type = WIFI_SCAN_TYPE_ACTIVE;
  config.scan_time.active.min = 100;
  config.scan_time.active.max = 300;
  esp_err_t err = esp_wifi_scan_start(&config, false);
  if (err != ESP_OK) {
    // Usually the Wi-Fi component's own scan is running. Wait for its results,
    // which on_wifi_scan_results() receives too, instead of answering empty.
    ESP_LOGD(TAG, "Wi-Fi scan not started (%s); waiting for the running one", esp_err_to_name(err));
  } else {
    ESP_LOGD(TAG, "Scanning for Wi-Fi networks%s", refresh ? " (refresh)" : "");
  }
  this->networks_wait_scan_ = true;
  this->networks_scan_start_ = App.get_loop_component_start_time();
}

void ImprovBLEComponent::on_wifi_connect_state(StringRef ssid, std::span<const uint8_t, 6> bssid) {
  if (!ssid.empty()) {
    // GAMEDAY: begin
#ifdef USE_GAMEDAY_SAVED_NETWORKS
    // "Back on" when the step just before this join was a fix's, worked out
    // as if still off Wi-Fi. Before the resets below, which change the facts.
    const uint32_t now = millis();
    wifi_list::FixFacts before = this->fix_facts_(now);
    before.on_wifi = false;
    this->fix_mark_ms_ =
        wifi_list::fix_back_on(wifi_list::fix_step(before), this->fix_was_on_, this->state_ != improv::STATE_STOPPED)
            ? std::max<uint32_t>(now, 1)
            : 0;
    this->fix_mark_failed_ = false;
    this->fix_was_on_ = true;
#endif
    // GAMEDAY: end
    this->joined_since_handover_ = true;
    // GAMEDAY: back on Wi-Fi, a press from the last outage opens nothing in
    // the next one. A press held too long for a click never took its flag,
    // which would swallow the next click.
    this->authorized_start_ = 0;
    this->authorizing_press_ = false;
#ifdef USE_GAMEDAY_SAVED_NETWORKS
    this->lost_handover_ = false;
    // Not lost_unsaved_: components/saved_networks ends that try once the
    // network not saved yet is out of the live list or saved, and a join of
    // a saved network can leave it first in the list for its minute.
    this->lost_quiet_until_ = 0;
    this->lost_event_(wifi_list::LostEvent::START_OVER);
    this->check_lost_reason_();
#endif
  }
}

#ifdef USE_GAMEDAY_SAVED_NETWORKS
// ESP-IDF's numbers, which lost_reason.h copies so the host tests build.
static_assert(wifi_list::REASON_AUTH_EXPIRE == WIFI_REASON_AUTH_EXPIRE);
static_assert(wifi_list::REASON_MIC_FAILURE == WIFI_REASON_MIC_FAILURE);
static_assert(wifi_list::REASON_4WAY_HANDSHAKE_TIMEOUT == WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT);
static_assert(wifi_list::REASON_802_1X_AUTH_FAILED == WIFI_REASON_802_1X_AUTH_FAILED);
static_assert(wifi_list::REASON_AUTH_FAIL == WIFI_REASON_AUTH_FAIL);
static_assert(wifi_list::REASON_ASSOC_FAIL == WIFI_REASON_ASSOC_FAIL);
static_assert(wifi_list::REASON_HANDSHAKE_TIMEOUT == WIFI_REASON_HANDSHAKE_TIMEOUT);
static_assert(wifi_list::REASON_CONNECTION_FAIL == WIFI_REASON_CONNECTION_FAIL);
static_assert(wifi_list::REASON_NO_AP_W_COMPATIBLE_SECURITY == WIFI_REASON_NO_AP_FOUND_W_COMPATIBLE_SECURITY);
static_assert(wifi_list::REASON_NO_AP_IN_AUTHMODE_THRESHOLD == WIFI_REASON_NO_AP_FOUND_IN_AUTHMODE_THRESHOLD);

void ImprovBLEComponent::lost_event_(wifi_list::LostEvent e) {
  uint8_t s = this->lost_state_.load();
  while (!this->lost_state_.compare_exchange_weak(s, wifi_list::lost_step(s, e))) {
  }
}

bool ImprovBLEComponent::lost_note_(wifi_list::LostEvent e) {
  // Read in this order: the tries' flags, then the quiet, then the time. A
  // try's end sets the quiet before it clears its flag (on_wifi_connect_timeout_(),
  // set_trying_unsaved()), so a failed join that races it sees one or the
  // other, and a quiet set a moment ago is never read against an older time.
  wifi_list::LostGate g;
  g.handover = this->lost_handover_.load();
  g.unsaved = this->lost_unsaved_.load();
  g.link_up = this->lost_link_up_.load();
  uint32_t quiet = this->lost_quiet_until_.load();
  uint32_t now = millis();
  // A quiet that is over is cleared, so a turn of millis() later it can't
  // read as ahead again (wifi_list::quiet_over()). Only the value read here:
  // a new one set meanwhile stays, and is read against the time now.
  if (quiet != 0 && wifi_list::quiet_over(quiet, now)) {
    if (this->lost_quiet_until_.compare_exchange_strong(quiet, 0))
      quiet = 0;
    else
      now = millis();
  }
  g.quiet_until_ms = quiet;
  if (!wifi_list::lost_counts(g, e, now))
    return false;
  this->lost_event_(e);
  return true;
}

void ImprovBLEComponent::set_trying_unsaved(bool trying) {
  // Nothing to end: a join ended it already, or nothing was tried.
  if (!trying && !this->lost_unsaved_.load())
    return;
  // The failure of the last join can still be on its way.
  if (!trying)
    this->lost_quiet_until_ = std::max<uint32_t>(millis() + wifi_list::HANDOVER_QUIET_MS, 1);
  // Over with the panel still off Wi-Fi: the network typed didn't join.
  if (!trying && wifi::global_wifi_component != nullptr && !wifi::global_wifi_component->is_connected()) {
    this->fix_mark_ms_ = std::max<uint32_t>(millis(), 1);
    this->fix_mark_failed_ = true;
  }
  this->lost_unsaved_ = trying;
  this->lost_event_(wifi_list::LostEvent::START_OVER);
  this->check_lost_reason_();
}

void ImprovBLEComponent::on_wifi_event_(void *arg, esp_event_base_t base, int32_t id, void *data) {
  auto *self = static_cast<ImprovBLEComponent *>(arg);
  if (id == WIFI_EVENT_STA_CONNECTED) {
    self->lost_link_up_ = true;
  } else if (id == WIFI_EVENT_STA_DISCONNECTED) {
    self->lost_link_up_ = false;
    const auto *d = static_cast<const wifi_event_sta_disconnected_t *>(data);
    if (d != nullptr && wifi_list::join_failure(d->reason) && self->lost_note_(wifi_list::LostEvent::JOIN_FAILED) &&
        saved_networks::global_saved_networks != nullptr)
      saved_networks::global_saved_networks->note_join_failed(d->ssid, d->ssid_len);
    if (d != nullptr && wifi_list::password_failure(d->reason) && saved_networks::global_saved_networks != nullptr)
      saved_networks::global_saved_networks->note_password_refused();
  } else if (id == WIFI_EVENT_SCAN_DONE) {
    // A scan with results reaches components/saved_networks, which knows the
    // saved names; one that found nothing reaches no listener.
    const auto *done = static_cast<const wifi_event_sta_scan_done_t *>(data);
    if (done != nullptr && done->status == 0 && done->number == 0)
      self->lost_note_(wifi_list::LostEvent::SCAN_NOT_SEEN);
  }
}

// The later of two times, by how long ago each was; 0 counts as none.
static uint32_t later_ms(uint32_t a, uint32_t b, uint32_t now) {
  if (a == 0)
    return b;
  if (b == 0)
    return a;
  return now - a <= now - b ? a : b;
}

wifi_list::FixFacts ImprovBLEComponent::fix_facts_(uint32_t now) {
  // A time that is over is cleared, so a turn of millis() can't bring it
  // back.
  const uint32_t span = this->fix_mark_failed_ ? wifi_list::FIX_DIDNT_JOIN_MS : wifi_list::FIX_BACK_ON_MS;
  if (this->fix_mark_ms_ != 0 && now - this->fix_mark_ms_ >= span)
    this->fix_mark_ms_ = 0;
  auto *w = wifi::global_wifi_component;
  auto *nets = saved_networks::global_saved_networks;
  wifi_list::FixFacts f;
  f.saved = this->has_saved_network_ && !this->setup_mode_;
  f.on_wifi = w != nullptr && w->is_connected();
  f.joining = this->state_ == improv::STATE_PROVISIONING || this->lost_unsaved_.load() ||
              (nets != nullptr && nets->switching());
  f.pressed = this->press_open(now);
  f.ble_link = open_links() > 0;
  wifi_sta_list_t hotspot{};
  f.hotspot_client = esp_wifi_ap_get_sta_list(&hotspot) == ESP_OK && hotspot.num > 0;
  f.reason = wifi_list::lost_reason(this->lost_state_.load());
  f.now_ms = now;
  f.back_on_ms = this->fix_mark_failed_ ? 0 : this->fix_mark_ms_;
  f.failed_ms =
      later_ms(this->fix_mark_failed_ ? this->fix_mark_ms_ : 0, nets != nullptr ? nets->switch_failed_ms() : 0, now);
  return f;
}

void ImprovBLEComponent::update_fix_step_(bool advertise) {
  const uint8_t b = wifi_list::fix_step_byte(wifi_list::fix_step(this->fix_facts_(millis())));
  if (b == this->fix_sent_)
    return;
  this->fix_sent_ = b;
  ESP_LOGI(TAG, "Wi-Fi fix step: %u", (unsigned) (b & 0x7F));
  BLECharacteristic *step =
      this->service_ != nullptr ? this->service_->get_characteristic(ESPBTUUID::from_raw(FIX_STEP_UUID)) : nullptr;
  if (step != nullptr) {
    step->set_value(ByteBuffer::wrap(b));
    if (this->state_ != improv::STATE_STOPPED)
      step->notify();
  }
  // Already advertising: send it now rather than at the next state change
  if (advertise && this->state_ != improv::STATE_STOPPED && this->state_ != improv::STATE_PROVISIONED &&
      !this->advertising_device_name_)
    this->advertise_service_data_();
}

// Five names of the longest length fit one answer, so none is ever left out.
static_assert(improv::RPC_RESPONSE_MAX_SIZE >= 3 + wifi_list::MAX_NETWORKS * wifi_list::SSID_SIZE,
              "the saved names answer must hold every saved name");

void ImprovBLEComponent::handle_saved_names_() {
  // A network list is going out on the same characteristic: answer after its
  // end marker, or a list result replaces the names (send_next_wifi_network_).
  if (this->networks_pending_ || this->networks_wait_scan_) {
    this->names_after_list_ = true;
    return;
  }
  // Copied out: each_saved() holds the list's lock only while it runs.
  char copy[wifi_list::MAX_NETWORKS][wifi_list::SSID_SIZE];
  const char *names[wifi_list::MAX_NETWORKS];
  size_t n = 0;
  auto *nets = saved_networks::global_saved_networks;
  const bool readable = wifi_list::fix_names_readable(this->needs_button(), this->state_ == improv::STATE_AUTHORIZED);
  if (readable && nets != nullptr) {
    nets->each_saved([&](const char *ssid) {
      if (n >= wifi_list::MAX_NETWORKS)
        return;
      strncpy(copy[n], ssid, wifi_list::SSID_SIZE - 1);
      copy[n][wifi_list::SSID_SIZE - 1] = '\0';
      names[n] = copy[n];
      n++;
    });
  }
  std::array<uint8_t, improv::RPC_RESPONSE_MAX_SIZE> buf;
  const size_t len = wifi_list::fix_names_answer(buf.data(), buf.size(), names, n);
  // The count only: the web page streams this log to anyone on the network.
  if (readable)
    ESP_LOGD(TAG, "Sending the %u saved network names", (unsigned) n);
  else
    ESP_LOGD(TAG, "Saved network names asked for before the button press; none sent");
  this->send_response_(std::span<const uint8_t>(buf.data(), len));
}

void ImprovBLEComponent::check_lost_reason_() {
  const wifi_list::LostReason reason = wifi_list::lost_reason(this->lost_state_.load());
  if (reason == this->advertised_lost_)
    return;
  this->advertised_lost_ = reason;
  static const char *const NAMES[] = {"not known yet", "saved network not in range", "saved network in range, join fails"};
  ESP_LOGI(TAG, "Why Wi-Fi is lost: %s", NAMES[(uint8_t) reason < 3 ? (uint8_t) reason : 0]);
  // Already advertising: send it now rather than at the next state change
  if (this->state_ != improv::STATE_STOPPED && this->state_ != improv::STATE_PROVISIONED &&
      !this->advertising_device_name_)
    this->advertise_service_data_();
}
#endif

void ImprovBLEComponent::on_wifi_scan_results(const wifi::wifi_scan_vector_t<wifi::WiFiScanResult> &results) {
  this->networks_results_at_ = millis();
  this->networks_results_seen_ = true;
  if (this->networks_wait_scan_)
    this->queue_wifi_networks_();
}

void ImprovBLEComponent::queue_wifi_networks_() {
  this->networks_wait_scan_ = false;
  this->networks_to_send_.clear();
  this->networks_sent_ = 0;

  const auto &results = wifi::global_wifi_component->get_scan_result();
  std::vector<const wifi::WiFiScanResult *> best;
  best.reserve(std::min<size_t>(results.size(), 32));
  for (const auto &res : results) {
    if (res.get_is_hidden() || res.get_ssid().empty())
      continue;
    bool seen = false;
    for (auto &kept : best) {
      if (strcmp(kept->get_ssid().c_str(), res.get_ssid().c_str()) == 0) {
        if (res.get_rssi() > kept->get_rssi())
          kept = &res;
        seen = true;
        break;
      }
    }
    if (!seen)
      best.push_back(&res);
  }
  std::sort(best.begin(), best.end(),
            [](const wifi::WiFiScanResult *a, const wifi::WiFiScanResult *b) { return a->get_rssi() > b->get_rssi(); });
  if (best.size() > NETWORKS_MAX)
    best.resize(NETWORKS_MAX);

  this->networks_to_send_.reserve(best.size());
  for (const auto *res : best) {
    char rssi_buf[5];  // int8_t: -128 to 127, max 4 chars + null
    *int8_to_str(rssi_buf, res->get_rssi()) = '\0';
    this->networks_to_send_.push_back(improv::build_rpc_response(
        improv::GET_WIFI_NETWORKS, {std::string(res->get_ssid().c_str()), rssi_buf, YESNO(res->get_with_auth())}));
  }
  ESP_LOGD(TAG, "Sending %u Wi-Fi networks (%u scan results)", (unsigned) this->networks_to_send_.size(),
           (unsigned) results.size());
  this->networks_pending_ = true;
}

void ImprovBLEComponent::send_next_wifi_network_(uint32_t now) {
  if (now - this->networks_last_sent_ < NETWORKS_SEND_INTERVAL_MS)
    return;
  this->networks_last_sent_ = now;
  if (this->networks_sent_ < this->networks_to_send_.size()) {
    this->send_response_(this->networks_to_send_[this->networks_sent_++]);
    return;
  }
  // A result with no strings marks the end of the list.
  this->send_response_(improv::build_rpc_response(improv::GET_WIFI_NETWORKS, std::vector<std::string>{}));
  const bool names = this->names_after_list_;
  this->cancel_wifi_networks_();
#ifdef USE_GAMEDAY_SAVED_NETWORKS
  if (names)
    this->handle_saved_names_();
#endif
}

void ImprovBLEComponent::cancel_wifi_networks_() {
  this->networks_pending_ = false;
  this->networks_wait_scan_ = false;
  this->networks_sent_ = 0;
  // A names answer waiting on the list goes too: a settings answer or a
  // closed link ended the list.
  this->names_after_list_ = false;
  std::vector<std::vector<uint8_t>>().swap(this->networks_to_send_);  // give the memory back
}
// GAMEDAY: end

ImprovBLEComponent *global_improv_component = nullptr;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables)

}  // namespace esphome::improv_ble

#endif
