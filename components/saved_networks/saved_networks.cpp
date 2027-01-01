// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#include "saved_networks.h"

#include "esphome/core/application.h"
#include "esphome/core/hal.h"
#include "esphome/core/helpers.h"
#include "esphome/core/log.h"

#ifdef USE_IMPROV_BLE
#include "esphome/components/improv_ble/improv_ble_component.h"
#endif
#ifdef USE_ESP32
#include <esp_random.h>
#include <esp_wifi.h>
#endif

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <new>
#include <span>

namespace esphome {
namespace saved_networks {

static const char *const TAG = "saved_networks";
// What start_setup() saves. Any other value, or none, is a normal boot.
static constexpr uint32_t SETUP_PENDING = 0x53455455;

AtSetup at_setup() {
  AtSetup at{};
#ifdef USE_IMPROV_BLE
  auto *imp = improv_ble::global_improv_component;
  auto *ble = esp32_ble_server::global_ble_server;
  at.app = (imp != nullptr && imp->get_improv_state() == improv::STATE_PROVISIONING) ||
           (ble != nullptr && ble->get_connected_client_count() > 0);
  at.pressed = imp != nullptr && imp->press_open(millis());
#endif
#ifdef USE_ESP32
  wifi_sta_list_t phones{};
  at.hotspot = esp_wifi_ap_get_sta_list(&phones) == ESP_OK && phones.num > 0;
#endif
  return at;
}

SavedNetworks *global_saved_networks = nullptr;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables)

// The names only, for the log and dump_config. The device page streams the
// log to anyone on the network, so passwords never go through here.
// Five 32-character names, four ", " between them and the terminator.
static constexpr size_t NAMES_SIZE = MAX_NETWORKS * (wifi_list::SSID_SIZE + 1);
// The networks apply_() hands ESPHome: every saved one, and one set up since
// the last boot that the list does not have yet.
static constexpr size_t ORDER_SIZE = MAX_NETWORKS + 1;
// The priorities apply_() gives them. ESPHome only compares them, and a
// network it is handed any other way has 0: that is how narrowed() knows a
// save or a setup has left the live list with its own network alone.
static constexpr int8_t FIRST_PRIORITY = 2;
static constexpr int8_t REST_PRIORITY = 1;
static bool narrowed(const wifi::WiFiAP &selected) { return selected.get_priority() == 0; }
static void names_to(const NetworkList &list, char *buf, size_t size) {
  size_t n = 0;
  buf[0] = '\0';
  for (size_t i = 0; i < list.count && n < size; i++)
    n += snprintf(buf + n, size - n, "%s%s", i == 0 ? "" : ", ", list.nets[i].ssid);
}

// A network that isn't saved yet is being tried, or that try is over: its
// failed joins stay out of the Bluetooth advert's reason, which is about the
// saved networks (lost_reason.h). A join ends it too, in improv_ble.
static void trying_unsaved(bool trying, const char *ssid = nullptr, bool again = false) {
#ifdef USE_IMPROV_BLE
  if (improv_ble::global_improv_component != nullptr)
    improv_ble::global_improv_component->set_trying_unsaved(trying, ssid, again);
#endif
}

// ESPHome's allocator, because psram.h belongs to the gameday component and
// this one builds without it.
template<typename T> static T &make_in_psram() {
  T *p = RAMAllocator<T>().allocate(1);
  if (p == nullptr)
    abort();
  return *new (p) T();
}

SavedNetworks::SavedNetworks()
    : try_(make_in_psram<wifi_list::HotspotTry>()), spare_(make_in_psram<Spares>()) {}

void SavedNetworks::setup() {
  global_saved_networks = this;
  // v2 added slot_hash. v1 only ever ran on bench panels before release; a
  // panel coming from it starts over from ESPHome's slot like one from 1.5.5.
  this->pref_ = global_preferences->make_preference<NetworkList>(fnv1_hash("gameday_wifi_list_v2"), true);
  if (!this->pref_.load(&this->list_) || !wifi_list::valid(this->list_))
    wifi_list::clear(this->list_);
  // Set by "Reset Wi-Fi" (start_setup()) and cleared here, so only the first
  // boot after the reset is in setup mode.
  this->setup_pref_ = global_preferences->make_preference<uint32_t>(fnv1_hash("gameday_wifi_setup_v1"), true);
  uint32_t setup = 0;
  const bool reset = this->setup_pref_.load(&setup) && setup == SETUP_PENDING;
  if (reset) {
    setup = 0;
    this->setup_pref_.save(&setup);
    global_preferences->sync();
  }

  auto *w = wifi::global_wifi_component;
  if (w == nullptr)
    return;
  // Every scan, the Wi-Fi component's own and scan()'s, says which saved
  // networks are in range.
  w->add_scan_results_listener(this);
  this->watch_hotspot_();
#ifdef USE_IMPROV_BLE
  // A failed setup from the app hands the whole list back, not just the
  // network it was on.
  if (improv_ble::global_improv_component != nullptr) {
    improv_ble::global_improv_component->set_restore_networks([this]() { return this->app_gave_up_(); });
    improv_ble::global_improv_component->set_on_saved([]() { global_saved_networks->app_joined_(); });
  }
#endif
  if (this->list_.count == 0 && !w->has_sta())
    this->slot_ = Slot::NEVER;
  if (w->has_sta()) {
    // ESPHome's own slot, loaded by WiFiComponent::start() a moment ago with
    // set_sta(), which leaves it selected. On a panel updating from firmware
    // that kept one network this is where its home network comes from.
    const wifi::WiFiAP slot = w->get_sta();
    const std::string ssid = slot.get_ssid().str();
    if (wifi_list::merge_slot(this->list_, ssid.c_str(), slot.get_password().c_str(), &this->spare_.pending)) {
      if (this->spare_.pending.ssid[0] != '\0' && wifi_list::find(this->list_, ssid.c_str()) >= 0) {
        ESP_LOGI(TAG, "New password for %s since the last boot: trying it first, the saved one stays until it connects",
                 ssid.c_str());
      } else if (this->spare_.pending.ssid[0] != '\0') {
        ESP_LOGI(TAG, "New network %s since the last boot: trying it first, saved once it connects", ssid.c_str());
      } else {
        ESP_LOGI(TAG, "Network set up since the last boot: %s", ssid.c_str());
      }
      this->save_();
    } else if (ssid.empty() && this->list_.count > 0) {
      ESP_LOGI(TAG, "ESPHome's network slot is blank; keeping %u saved network(s)", this->list_.count);
    }
  }
  // A setup over USB from the installer page that fails (ESPHome 2026.12.2's
  // improv_serial, on_wifi_connect_failed_()) clears the live list, and with
  // no network ESPHome neither joins one nor reports a drop: the panel stayed
  // off Wi-Fi until it was unplugged.
  this->set_interval("none-left", NONE_LEFT_MS, [this]() {
    auto *w = wifi::global_wifi_component;
    if (w->has_sta() || this->count() == 0)
      return;
    ESP_LOGI(TAG, "A setup left no network to try");
    if (this->in_setup_)
      w->set_sta(setup_network());
    else
      this->reapply();
  });
  // A blank network that still counts as has_sta() is what the on_boot
  // checks in gameday-common.yaml and the setup screen read as "reset": the
  // hotspot and Bluetooth setup come up at once and nothing is joined. The
  // saved networks stay in flash for the next boot. A panel with none to go
  // back to is just a panel in setup, as before.
  if (reset && (this->list_.count > 0 || !w->get_sta().get_ssid().empty())) {
    this->in_setup_ = true;
    this->spare_.pending = {};
    w->set_sta(setup_network());
#ifdef USE_IMPROV_BLE
    // A wrong name or password from the app keeps the panel in setup for
    // another try, and the advert says it has networks, so the app lists it
    // as a panel that lost its Wi-Fi rather than a new one.
    if (improv_ble::global_improv_component != nullptr) {
      improv_ble::global_improv_component->set_setup_mode(true);
      improv_ble::global_improv_component->set_has_saved_network(true);
    }
#endif
    ESP_LOGI(TAG, "Wi-Fi was reset: in setup mode, %u saved network(s) kept for the next boot", this->list_.count);
    return;
  }
  // A blank slot from older firmware's "Reset Wi-Fi" with nothing saved:
  // that panel is in setup too, so it gets the setup network, which joins
  // nothing by itself (setup_network.h).
  if (this->list_.count == 0 && w->has_sta() && w->get_sta().get_ssid().empty())
    w->set_sta(setup_network());
  // A panel with a network to join: its hotspot, up once it can't, asks for
  // a password. The same panels wait for the button before setup over
  // Bluetooth (on_boot in gameday-common.yaml). The hotspot starts at the
  // earliest a second into the loop, so it comes up with it. Open, it let
  // anyone in range onto the device page and firmware installs whenever the
  // panel's Wi-Fi was down.
  if (this->list_.count > 0 || (w->has_sta() && !w->get_sta().get_ssid().empty()))
    this->new_hotspot_key_();
  this->apply_();
  if (this->spare_.pending.ssid[0] != '\0') {
    trying_unsaved(true, this->spare_.pending.ssid);
    this->set_timeout("pending", PENDING_MS, [this]() { this->pending_timeout_(); });
  }
}

bool SavedNetworks::reapply() {
  // In setup mode the blank network is what keeps the panel in setup. After
  // a failed switch the network the panel was on is tried alone until it
  // joins or FALLBACK_MS pass, and both of those hand the list back
  // (switch_timeout_()).
  if (this->in_setup_ || this->falling_back_)
    return false;
  return this->apply_();
}

#ifdef USE_IMPROV_BLE
// A failed setup from the app narrowed the live list to its network. During
// a failed switch's fallback that goes back to the fallback's network, which
// the setup may have begun before (improv's restore_sta_ is then the switch's
// target), until fallback_timeout_() hands the whole list over. NOTHING in
// setup and with nothing saved: improv puts back the network the setup began
// on, or the setup network.
//
// A network saved on the hotspot page while the app's try ran is the live list
// already and newer than any of those, so it keeps its minute, whose end puts
// the saved networks back (hotspot_timeout_()). Not when that try is over, or
// the router has refused its password twice: hotspot_timeout_() only waits for
// the app then.
wifi_list::HandedBack SavedNetworks::app_gave_up_() {
  auto *w = wifi::global_wifi_component;
  const bool hotspot = this->hotspot_during_app_;
  this->hotspot_during_app_ = false;
  if (this->falling_back_ && !this->in_setup_ && w != nullptr) {
    w->set_sta(this->fallback_ap_());
    return wifi_list::HandedBack::NETWORKS;
  }
  if (hotspot) {
    std::lock_guard<std::mutex> lock(this->mutex_);
    if (this->try_.state == wifi_list::TryState::JOINING && this->try_.refused < wifi_list::JOIN_FAILS_NEEDED)
      return wifi_list::HandedBack::TYPED;
  }
  if (this->reapply())
    return wifi_list::HandedBack::NETWORKS;
  // A new panel, and a network typed on the hotspot page just before the app
  // sent its own, while ESPHome had no network selected between two scans: the
  // app then has nothing to go back to. The page still says it is joining.
  if (this->slot_ != Slot::ON_JOIN || w == nullptr)
    return wifi_list::HandedBack::NOTHING;
  wifi::WiFiAP typed{};
  {
    std::lock_guard<std::mutex> lock(this->mutex_);
    if (this->try_.state != wifi_list::TryState::JOINING)
      return wifi_list::HandedBack::NOTHING;
    typed.set_ssid(this->try_.net.ssid);
    typed.set_password(this->try_.net.password);
  }
  w->set_sta(typed);
  return wifi_list::HandedBack::NETWORKS;
}
#endif

// ESPHome 2026.12.2 is connected a pass of the loop before on_connect runs, so
// the save comes first as a rule and note_joined_() has the hand-back to do.
// The list handed back before that has the old password of a network whose
// password changed, which is then all the next drop tries.
void SavedNetworks::app_joined_() {
  bool noted;
  {
    std::lock_guard<std::mutex> lock(this->mutex_);
    const wifi::WiFiAP saved = wifi::global_wifi_component->get_sta();
    noted = this->list_.count > 0 && saved.get_ssid().str() == this->list_.nets[0].ssid &&
            saved.get_password().str() == this->list_.nets[0].password;
  }
  if (noted)
    this->reapply();
}

// The network or password from the slot has had its minute and the panel
// is not on it: back to the saved networks. Not in the middle of a setup from the app, which owns
// the live list until it ends.
void SavedNetworks::pending_timeout_() {
  if (this->spare_.pending.ssid[0] == '\0')
    return;
#ifdef USE_IMPROV_BLE
  if (improv_ble::global_improv_component != nullptr &&
      improv_ble::global_improv_component->get_improv_state() == improv::STATE_PROVISIONING) {
    this->set_timeout("pending", 10000, [this]() { this->pending_timeout_(); });
    return;
  }
#endif
  // The network's name in an info line only: warnings go into the problem
  // report (gameday/report.h), and a network forgotten since isn't scrubbed.
  ESP_LOGW(TAG, "A network set up since the last boot did not connect; back to the saved ones");
  ESP_LOGI(TAG, "The network set up was %s", this->spare_.pending.ssid);
  this->drop_pending_();
  trying_unsaved(false);
  this->reapply();
}

void SavedNetworks::drop_pending_() {
  this->spare_.pending = {};
  this->cancel_timeout("pending");
}

bool SavedNetworks::apply_() {
  auto *w = wifi::global_wifi_component;
  // Copied out under the lock: the HTTP task may change the list meanwhile.
  NetworkList list{};
  {
    std::lock_guard<std::mutex> lock(this->mutex_);
    list = this->list_;
  }
  // Nothing saved: leave ESPHome's state alone, so a fresh panel and one
  // after "Reset Wi-Fi" (a blank network that still counts as has_sta())
  // enter setup mode exactly as before.
  if (w == nullptr || list.count == 0)
    return false;
  // The order they are tried in: a pending network first, in place of the
  // saved entry for a network with a new password (ESPHome joins a scanned
  // network with the first entry that matches it, so two entries for one
  // name would never reach the second), then the rest, all of them: a
  // pending network the list does not have yet makes one more.
  std::array<wifi_list::Network, ORDER_SIZE> order{};
  size_t n = 0;
  const bool pending = this->spare_.pending.ssid[0] != '\0';
  if (pending)
    order[n++] = this->spare_.pending;
  for (size_t i = 0; i < list.count && n < order.size(); i++) {
    if (!pending || strncmp(list.nets[i].ssid, this->spare_.pending.ssid, wifi_list::SSID_SIZE) != 0)
      order[n++] = list.nets[i];
  }
  auto ap_at = [&order](size_t i) {
    wifi::WiFiAP ap{};
    ap.set_ssid(order[i].ssid);
    ap.set_password(order[i].password);
    // The last network that worked outranks the rest; among those the scan
    // sort falls through to signal strength. ESPHome lowers a priority by
    // one per failed attempt, so a front network that is not answering
    // gives way after one try.
    ap.set_priority(i == 0 ? FIRST_PRIORITY : REST_PRIORITY);
    return ap;
  };
  // set_sta() first, for the selected index: it leaves the front network
  // selected, as start() left the slot's. clear_sta() alone leaves none,
  // and get_sta() would read blank until the first scan finishes, which the
  // on_boot checks in gameday-common.yaml take for a panel after Reset
  // Wi-Fi.
  w->set_sta(ap_at(0));
#ifdef WIFI_NETWORK_COUNT
  // ESPHome 2026.12 (esphome/esphome#22340) sizes the list at build time
  // and has no init_sta(); add_sta() past that size drops the network.
  // __init__.py requests the room through request_wifi_network_slots(): all
  // of order, the saved networks and one pending.
  static_assert(WIFI_NETWORK_COUNT >= ORDER_SIZE,
                "ESPHome's station list is too short for the saved networks and a pending one");
  for (size_t i = 1; i < n; i++)
    w->add_sta(ap_at(i));
#else
  // ESPHome 2026.11 and older: init_sta() makes room for the whole list and
  // keeps the index, and the front network goes back in at 0.
  w->init_sta(n);
  for (size_t i = 0; i < n; i++)
    w->add_sta(ap_at(i));
#endif
  char names[NAMES_SIZE];
  names_to(list, names, sizeof(names));
  ESP_LOGI(TAG, "Saved networks (%u), in order: %s", list.count, names);
  // Only the saved networks are tried now, so a try of one that isn't saved
  // yet is over: the hotspot page's (whatever handed the list back before
  // its minute was up) or the restart's minute on it.
  if (!pending) {
    this->cancel_timeout("hotspot");
    trying_unsaved(false);
    std::lock_guard<std::mutex> lock(this->mutex_);
    this->try_.fail(millis());
  }
#ifdef USE_IMPROV_BLE
  // The network a failed setup from the app goes back to, until the panel
  // connects to something this boot. Without it a wrong password typed
  // somewhere the front network is not would leave the panel with none.
  if (improv_ble::global_improv_component != nullptr) {
    wifi::WiFiAP front{};
    front.set_ssid(list.nets[0].ssid);
    front.set_password(list.nets[0].password);
    improv_ble::global_improv_component->remember_sta(front);
  }
#endif
  return true;
}

// The network and password the driver last joined, or is joining; false
// when it has none. Safe from the HTTP task.
static bool driver_network(wifi_list::Network *out) {
  *out = {};
#ifdef USE_ESP32
  wifi_config_t conf{};
  if (esp_wifi_get_config(WIFI_IF_STA, &conf) != ESP_OK || conf.sta.ssid[0] == 0)
    return false;
  // Neither field has a terminator when it is full.
  memcpy(out->ssid, conf.sta.ssid, std::min(sizeof(conf.sta.ssid), wifi_list::SSID_SIZE - 1));
  memcpy(out->password, conf.sta.password, std::min(sizeof(conf.sta.password), wifi_list::PASSWORD_SIZE - 1));
  return true;
#else
  return false;
#endif
}

void SavedNetworks::note_connected(const wifi::WiFiAP &ap) {
  this->hotspot_during_app_ = false;
  this->lost_named_ = 0;
  std::string ssid = ap.get_ssid().str();
  std::string password = ap.get_password().str();
  // The network the join used, from the driver. ap is what is selected in
  // memory now, and that can be another one by the time the join lands: a
  // setup from the app after "Reset Wi-Fi" gives up at 30 seconds and puts
  // the blank setup network back, while ESPHome 2026.11.2 goes on waiting up
  // to 46 seconds for the join it started. On slow Wi-Fi the panel then
  // joined the network the owner sent and saved nothing.
  wifi_list::Network joined{};
  if (driver_network(&joined)) {
    ssid = joined.ssid;
    password = joined.password;
  }
  if (ssid.empty())
    return;
  // The same on a new panel: with nothing saved, only a setup from the app
  // that gave up leaves the setup network in memory at a join.
  const bool first_late = ap.get_ssid().empty() && !this->in_setup_ && this->count() == 0;
  // A first network typed on the hotspot page has waited for this to go into
  // ESPHome's slot (hotspot_save()).
  const bool slot_due = this->slot_ == Slot::ON_JOIN;
  this->slot_ = Slot::WRITTEN;
  if (first_late || slot_due) {
    // As if the list had seen this one in the slot: with nothing seen,
    // merge_slot() saves whatever the slot holds at the next start, a typo
    // too. note_joined_() saves the list.
    std::lock_guard<std::mutex> lock(this->mutex_);
    this->list_.slot_hash = wifi_list::slot_hash(ssid.c_str(), password.c_str());
  }
  this->note_joined_(ssid, password, narrowed(ap));
  // ESPHome's slot too, which improv_ble saves only for a join in time:
  // WiFiComponent::start() reads the slot, and with a blank one it starts as
  // on a new panel until the join. Then the network goes into memory, for the
  // next drop.
  if (first_late || slot_due) {
    // set_sta() doesn't stop a join under way (ESPHome 2026.12.2), so the one
    // that landed can be a network typed or sent before the last one typed.
    // The last one goes into the slot: the next start tries it first for a
    // minute, with the one that joined behind it (merge_slot()).
    const std::string typed = ap.get_ssid().str();
    if (typed.empty() || typed == ssid) {
      wifi::global_wifi_component->save_wifi_sta(ssid.c_str(), password.c_str());
    } else {
      ESP_LOGI(TAG, "Joined %s before the network typed last", ssid.c_str());
      wifi::global_wifi_component->save_wifi_sta(typed.c_str(), ap.get_password().c_str());
    }
    this->apply_();
  }
}

void SavedNetworks::note_joined_(const std::string &ssid, const std::string &password, bool narrowed) {
  // Joining a network finishes setup after "Reset Wi-Fi". This must be
  // cleared here because nothing restarts the panel afterward, and Switch,
  // Forget and Add network are held off while it is set. The live list may
  // still be the blank setup network, so the saved ones go back below.
  const bool was_setup = this->in_setup_.exchange(false);
  this->hotspot_use_.online();
  // This outage is over, and so is its hotspot password. The next one's is
  // made now rather than at the drop, so the hotspot never comes up open or
  // with the old one. A hotspot held for the phone's page keeps the old one:
  // the driver reads it only as the hotspot starts.
  this->new_hotspot_key_();
  // switch_to() worked. It narrowed the live list to this network, so the
  // whole list goes back below, with this one now at the front.
  bool switched = false;
  if (this->switching_) {
    std::lock_guard<std::mutex> lock(this->mutex_);
    switched = ssid == this->spare_.switch_to.ssid;
    if (switched)
      this->spare_.switch_to = {};
  }
  if (switched) {
    this->switching_ = false;
    this->cancel_timeout("switch");
    ESP_LOGI(TAG, "Switched to %s", ssid.c_str());
  }
  // Back on a network after a failed switch narrowed the live list to the
  // one it left: the whole list goes back below.
  const bool fell_back = this->falling_back_.exchange(false);
  if (fell_back)
    this->cancel_timeout("fallback");
  // A join that landed just after the fallback gave up on it did work.
  if (this->switch_failed_ms_ != 0) {
    std::lock_guard<std::mutex> lock(this->mutex_);
    if (ssid == this->spare_.switch_failed.ssid) {
      this->spare_.switch_failed = {};
      this->switch_failed_ms_ = 0;
    }
  }
  // The pending network or password worked, so put_front() below stores it.
  // Or a setup from the app has sent the right password since, and the
  // pending one mustn't go ahead of it in the live list: the whole list goes
  // back below, also when that password was the one saved all along.
  const bool was_pending = ssid == this->spare_.pending.ssid;
  if (was_pending)
    this->drop_pending_();
  // Joined, and no network that isn't saved is tried first any more: a
  // hotspot page network that joined is saved below. A pending one still
  // first in the live list (the panel joined a saved network in its
  // minute) keeps its try until pending_timeout_().
  if (this->spare_.pending.ssid[0] == '\0')
    trying_unsaved(false);
  bool changed;
  wifi_list::Front kind;
  {
    std::lock_guard<std::mutex> lock(this->mutex_);
    this->try_.joined(ssid.c_str(), millis());
    kind = wifi_list::front_change(this->list_, ssid.c_str(), password.c_str());
    changed = wifi_list::put_front(this->list_, ssid.c_str(), password.c_str());
  }
  if (changed) {
    ESP_LOGI(TAG, "%s is now the first network to try", ssid.c_str());
    // Save a new network or password, or the owner's pick (a switch, a
    // setup), now. Save a rejoin that only reorders the list within
    // ORDER_SAVE_MS, so a flaky network with two saved in range costs one
    // flash write an hour. A restart before then loses the new order, and
    // the next boot tries the old front network once first (apply_()).
    // There is no save at shutdown because ESPHome's saves fail after
    // Factory Reset until the restart.
    if (kind == wifi_list::Front::ORDER && !switched && !was_setup && !fell_back) {
      if (!this->order_unsaved_) {
        this->order_unsaved_ = true;
        this->set_timeout("save-order", ORDER_SAVE_MS, [this]() { this->save_(); });
      }
    } else {
      this->save_();
    }
  }
  // A save from the hotspot page, the app or a setup over USB narrowed the
  // live list to its network. Left that way, a panel that lost this network
  // later never looked for the rest. And a network or password just saved that
  // joined after its try was over is missing from the list handed back then.
  if (switched || was_setup || fell_back || narrowed || was_pending || (changed && kind == wifi_list::Front::CONTENT))
    this->apply_();
}

static bool app_provisioning() {
#ifdef USE_IMPROV_BLE
  return improv_ble::global_improv_component != nullptr &&
         improv_ble::global_improv_component->get_improv_state() == improv::STATE_PROVISIONING;
#else
  return false;
#endif
}

// save_wifi_sta() narrows the live list to the network saved. During an
// outage that was the only one tried until a restart, so a typo there kept
// the panel off the network that works once the router came back: the
// offline restart only runs on a panel that has connected this boot. The
// slot keeps the new network, which the next boot tries first again for a
// minute, and the list stores it only once it connects (merge_slot()).
// ESPHome's form requires neither field, and a blank name with no BSSID
// matches any open network in range (WiFiScanResult::matches()), so Save
// with no network picked could put a new panel on a stranger's Wi-Fi.
bool SavedNetworks::hotspot_save(const std::string &ssid, const std::string &password) {
  if (!wifi_list::storable(ssid.c_str(), password.c_str()))
    return false;
  // The Joining page is the answer to a GET, so a reload of it saves again.
  bool again;
  {
    std::lock_guard<std::mutex> lock(this->mutex_);
    again = this->try_.begin(ssid.c_str(), password.c_str());
  }
  this->hotspot_use_.saved(millis());
  this->defer([this, ssid, password, again]() {
    auto *w = wifi::global_wifi_component;
    if (w == nullptr)
      return;
    {
      // The end of an earlier try, queued before this, ends this one too. So
      // does a join, and that one stays ended.
      std::lock_guard<std::mutex> lock(this->mutex_);
      if (this->try_.state != wifi_list::TryState::JOINING && !w->is_connected())
        this->try_.begin(ssid.c_str(), password.c_str());
    }
    // It replaces the network a restart is trying first, whose minute would
    // end this try too.
    this->drop_pending_();
    trying_unsaved(true, ssid.c_str(), again);
    this->hotspot_during_app_ = app_provisioning();  // see app_gave_up_()
    if (this->slot_ != Slot::WRITTEN && this->count() == 0) {
      // The first network of a panel that has never been set up. In the slot
      // before it joins, a typo was taken for the panel's network at the next
      // start (merge_slot()), which then waited for a router in place of
      // offering setup again. The live list alone starts the same join:
      // save_wifi_sta() is the write and this set_sta(). A setup from the app
      // that gives up leaves it there (app_gave_up_()).
      wifi::WiFiAP first{};
      first.set_ssid(ssid.c_str());
      first.set_password(password.c_str());
      w->set_sta(first);
      this->slot_ = Slot::ON_JOIN;
    } else {
      w->save_wifi_sta(ssid.c_str(), password.c_str());
      this->slot_ = Slot::WRITTEN;
    }
    this->hotspot_ends_in_(PENDING_MS);
  });
  return true;
}

void SavedNetworks::hotspot_ends_in_(uint32_t ms) {
  this->set_timeout("hotspot", ms, [this]() { this->hotspot_timeout_(); });
}

// In setup after "Reset Wi-Fi" reapply() does nothing: the setup window
// decides when the panel goes back to its saved networks, by restarting, and
// until then only the network typed is tried.
void SavedNetworks::hotspot_timeout_() {
  auto *w = wifi::global_wifi_component;
  // On a network, or a switch has the live list now.
  const bool moved_on = w == nullptr || w->is_connected() || this->switching_;
  if (!moved_on && app_provisioning()) {
    this->hotspot_ends_in_(10000);
    return;
  }
  {
    std::lock_guard<std::mutex> lock(this->mutex_);
    this->try_.fail(millis());
  }
  // With every saved network forgotten reapply() does nothing either, and
  // the network typed stays the only one tried. Its try is over all the same:
  // the panel says Didn't join, and a press opens the hotspot's step again.
  if (moved_on || !this->in_setup_)
    trying_unsaved(false);
  if (moved_on) {
    // Saved as the panel got back on: the network typed is still the only
    // one in use, a typo as it may be.
    if (w != nullptr && narrowed(w->get_sta()) && !this->switching_ && !app_provisioning())
      this->reapply();
    return;
  }
  ESP_LOGW(TAG, "The network saved on the hotspot page did not connect; back to the saved networks");
  this->reapply();
  this->stop_own_try_();
}

SavedNetworks::HotspotFix SavedNetworks::hotspot_fix(bool from_page) {
  HotspotFix out{};
#ifdef USE_IMPROV_BLE
  // Read before join_failed_, which has a name by the time this says
  // JOIN_FAILS.
  if (improv_ble::global_improv_component != nullptr)
    out.reason = improv_ble::global_improv_component->lost_reason();
#endif
  bool tell = false;
  {
    std::lock_guard<std::mutex> lock(this->mutex_);
    const uint32_t now = millis();
    this->try_.expire(now);
    if (from_page) {
      this->try_.page_ms = now == 0 ? 1 : now;
      tell = this->try_.state == wifi_list::TryState::BACK && !this->try_.told;
      this->try_.told |= tell;
    }
    out.active = !this->in_setup_ && this->list_.count > 0;
    out.state = this->try_.state;
    if (from_page && out.state == wifi_list::TryState::JOINING)
      this->hotspot_use_.page(now);
    const char *ssid = out.state == wifi_list::TryState::NONE ? this->lost_name_(out.reason) : this->try_.net.ssid;
    strncpy(out.ssid, ssid, sizeof(out.ssid) - 1);
  }
  if (tell)
    this->set_timeout("hotspot-hold", wifi_list::HOTSPOT_READ_MS, [this]() { this->end_hotspot_hold_(); });
  return out;
}

const char *SavedNetworks::saved_ssid_(uint32_t hash) const {
  for (size_t i = 0; i < this->list_.count; i++) {
    if (fnv1_hash(this->list_.nets[i].ssid) == hash)
      return this->list_.nets[i].ssid;
  }
  return nullptr;
}

const char *SavedNetworks::lost_name_(wifi_list::LostReason &reason) const {
  const char *name = nullptr;
  if (reason == wifi_list::LostReason::JOIN_FAILS) {
    // Any saved network's joins can be the ones failing.
    name = this->saved_ssid_(this->join_failed_);
    if (name == nullptr)
      reason = wifi_list::LostReason::UNKNOWN;
  }
  if (reason == wifi_list::LostReason::UNKNOWN)
    name = this->saved_ssid_(this->lost_named_);
  if (name != nullptr)
    return name;
  return this->list_.count > 0 ? this->list_.nets[0].ssid : "";
}

uint32_t SavedNetworks::lost_network(char (&ssid)[wifi_list::SSID_SIZE]) {
  auto reason = wifi_list::LostReason::UNKNOWN;
#ifdef USE_IMPROV_BLE
  // Before join_failed_, as in hotspot_fix().
  if (improv_ble::global_improv_component != nullptr)
    reason = improv_ble::global_improv_component->lost_reason();
#endif
  std::lock_guard<std::mutex> lock(this->mutex_);
  strncpy(ssid, this->lost_name_(reason), sizeof(ssid) - 1);
  ssid[sizeof(ssid) - 1] = '\0';
  if (ssid[0] == '\0' && wifi::global_wifi_component != nullptr) {
    const wifi::WiFiAP tried = wifi::global_wifi_component->get_sta();
    strncpy(ssid, tried.get_ssid().c_str(), sizeof(ssid) - 1);
  }
  const uint32_t named = ssid[0] == '\0' ? 0 : fnv1_hash(ssid);
  this->lost_named_ = named;
  return named;
}

void SavedNetworks::note_join_failed(const uint8_t *ssid, size_t len) {
  char name[wifi_list::SSID_SIZE]{};
  memcpy(name, ssid, std::min(len, sizeof(name) - 1));
  this->join_failed_ = fnv1_hash(name);
}

void SavedNetworks::note_password_refused() {
  // The network the driver tried: the saved one's last join can still fail
  // after a new password for it was typed.
  wifi_list::Network tried{};
  if (!driver_network(&tried))
    return;
  uint8_t refused;
  {
    std::lock_guard<std::mutex> lock(this->mutex_);
    if (this->try_.state != wifi_list::TryState::JOINING || this->in_setup_ || this->list_.count == 0 ||
        strcmp(tried.ssid, this->try_.net.ssid) != 0 || strcmp(tried.password, this->try_.net.password) != 0)
      return;
    refused = ++this->try_.refused;
  }
  if (refused < wifi_list::JOIN_FAILS_NEEDED) {
    this->defer([this]() { this->hotspot_try_again_(); });
  } else if (refused == wifi_list::JOIN_FAILS_NEEDED) {
    this->defer([this]() {
      {
        // Another Save can have begun a new try since.
        std::lock_guard<std::mutex> lock(this->mutex_);
        if (this->try_.refused < wifi_list::JOIN_FAILS_NEEDED)
          return;
      }
      this->cancel_timeout("hotspot");
      this->hotspot_timeout_();
    });
  }
}

// ESPHome 2026.12.2 waits 30 seconds between joins while the hotspot is up
// (WIFI_COOLDOWN_WITH_AP_ACTIVE_MS), and set_sta() ends that wait.
//
// Not while a setup from the app runs on its own network, because set_sta()
// would put the typed one in its place. A network saved during that setup is
// the live list already (hotspot_during_app_). Its next join must not wait
// for the app's 30 seconds: nothing asks again when they end.
void SavedNetworks::hotspot_try_again_() {
  auto *w = wifi::global_wifi_component;
  if (w == nullptr || w->is_connected() || this->switching_ || (app_provisioning() && !this->hotspot_during_app_))
    return;
  wifi::WiFiAP ap;
  {
    std::lock_guard<std::mutex> lock(this->mutex_);
    // Two refusals are the password. A join held to one access point asks
    // here after each (note_join_failed()), and during the app's setup the
    // try is still JOINING then (hotspot_timeout_()).
    if (this->try_.state != wifi_list::TryState::JOINING || this->try_.refused >= wifi_list::JOIN_FAILS_NEEDED)
      return;
    ap.set_ssid(this->try_.net.ssid);
    ap.set_password(this->try_.net.password);
  }
  w->set_sta(ap);
}

bool SavedNetworks::hold_hotspot() {
  {
    std::lock_guard<std::mutex> lock(this->mutex_);
    if (this->hotspot_held_ || !this->try_.page_waiting(millis()))
      return this->hotspot_held_;
  }
  ESP_LOGI(TAG, "Joined; keeping the hotspot up a few seconds for the phone's page");
  this->hotspot_held_ = true;
  this->set_timeout("hotspot-hold", wifi_list::HOTSPOT_HOLD_MS, [this]() { this->end_hotspot_hold_(); });
  return true;
}

void SavedNetworks::note_hotspot_phones(uint8_t phones) {
  const bool joined = phones > this->hotspot_use_.phones;
  this->hotspot_use_.set_phones(phones, millis());
  if (joined)
    this->defer([this]() { this->stop_own_try_(); });
}

void SavedNetworks::note_hotspot_press() {
  this->hotspot_use_.press(millis());
  // on_connect in gameday-common.yaml puts the 90 s back.
  if (wifi::global_wifi_component != nullptr)
    wifi::global_wifi_component->set_ap_timeout(wifi_list::USE_HOTSPOT_MS);
  this->defer([this]() { this->stop_own_try_(); });
}

void SavedNetworks::note_hotspot_up() {
  this->hotspot_use_.hotspot_up(millis());
  this->defer([this]() { this->stop_own_try_(); });
}

void SavedNetworks::note_hotspot_page() { this->hotspot_use_.page(millis()); }

void SavedNetworks::note_hotspot_list() {
  if (!this->list_opened_.exchange(true))
    this->note_hotspot_page();
}

bool SavedNetworks::tries_held() {
  if (!this->hotspot_use_.active(millis()) || this->in_setup_ || app_provisioning())
    return false;
  std::lock_guard<std::mutex> lock(this->mutex_);
  return this->list_.count > 0 && this->try_.state != wifi_list::TryState::JOINING;
}

// The hold stops the next try. One already under way would still scan and
// move the hotspot for about ten seconds. During the hold retry_connect()
// (ESPHome 2026.12.2) only puts the Wi-Fi component in its cooldown, where a
// Save is tried at once. After esp_wifi_disconnect() alone it can take the
// end of this try for the leave it expects from the one before, and a Save
// waits out its 46 second connect timeout.
void SavedNetworks::stop_own_try_() {
  auto *w = wifi::global_wifi_component;
  wifi_ap_record_t ap;
  wifi_mode_t mode;
  // Without the hotspot there is no hold, and retry_connect() would try.
  if (w == nullptr || w->is_connected() || this->hotspot_held_ || !this->tries_held() ||
      esp_wifi_get_mode(&mode) != ESP_OK || mode != WIFI_MODE_APSTA || esp_wifi_sta_get_ap_info(&ap) == ESP_OK)
    return;
  w->retry_connect();
  esp_wifi_disconnect();
}

// The weakest signal an access point on the hotspot's channel is picked at
// over a stronger one elsewhere.
static constexpr int8_t PIN_RSSI = -75;

void SavedNetworks::pin_hotspot_try(wifi_sta_config_t *sta) {
  this->pinned_ = false;
  auto *w = wifi::global_wifi_component;
  if (w == nullptr || this->hotspot_use_.phones == 0 || this->in_setup_)
    return;
  char ssid[wifi_list::SSID_SIZE];
  {
    std::lock_guard<std::mutex> lock(this->mutex_);
    // Again only after the router refused the password there. Any other end
    // means that access point isn't answering, and the next try is for any.
    if (this->list_.count == 0 || this->try_.state != wifi_list::TryState::JOINING ||
        this->try_.pinned > this->try_.refused ||
        strncmp(reinterpret_cast<const char *>(sta->ssid), this->try_.net.ssid, sizeof(sta->ssid)) != 0)
      return;
    memcpy(ssid, this->try_.net.ssid, sizeof(ssid));
  }
  uint8_t channel = 0;
  wifi_second_chan_t second;
  esp_wifi_get_channel(&channel, &second);
  {
    wifi::ScanResultsLock lock(w);
    const wifi::WiFiScanResult *best = nullptr;
    bool best_here = false;
    for (const auto &r : w->get_scan_result()) {
      if (strcmp(r.get_ssid().c_str(), ssid) != 0)
        continue;
      const bool here = r.get_channel() == channel && r.get_rssi() >= PIN_RSSI;
      if (best == nullptr || (here && !best_here) || (here == best_here && r.get_rssi() > best->get_rssi())) {
        best = &r;
        best_here = here;
      }
    }
    if (best == nullptr)
      return;
    sta->bssid_set = true;
    memcpy(sta->bssid, best->get_bssid().data(), sizeof(sta->bssid));
    sta->channel = best->get_channel();
    sta->scan_method = WIFI_FAST_SCAN;
  }
  {
    std::lock_guard<std::mutex> lock(this->mutex_);
    this->try_.pinned++;
  }
  this->pinned_ = true;
  ESP_LOGD(TAG, "Trying it on channel %u, the hotspot is on %u", sta->channel, channel);
}

void SavedNetworks::note_join_failed() {
  if (this->pinned_.exchange(false))
    this->defer([this]() { this->hotspot_try_again_(); });
}

void SavedNetworks::end_hotspot_hold_() {
  {
    std::lock_guard<std::mutex> lock(this->mutex_);
    if (this->try_.state == wifi_list::TryState::BACK)
      this->try_ = {};
  }
  if (!this->hotspot_held_.exchange(false))
    return;
#ifdef USE_ESP32
  // ESPHome was told the hotspot is off as the panel joined, so nothing else
  // takes it down.
  wifi_mode_t mode;
  esp_err_t err = esp_wifi_get_mode(&mode);
  if (err == ESP_OK && mode == WIFI_MODE_APSTA)
    err = esp_wifi_set_mode(WIFI_MODE_STA);
  if (err != ESP_OK) {
    ESP_LOGW(TAG, "The hotspot didn't go off (%s); trying again", esp_err_to_name(err));
    this->hotspot_held_ = true;
    this->set_timeout("hotspot-hold", 5000, [this]() { this->end_hotspot_hold_(); });
    return;
  }
#endif
  ESP_LOGI(TAG, "Hotspot off");
}

AddResult SavedNetworks::add(const std::string &ssid, const std::string &password) {
  const auto now = this->connected_ssid_();
  // Its password is the one that works.
  if (ssid == now.data())
    return AddResult::ON_IT;
  // After its only network was forgotten the panel stays on it. A network
  // added now must not become the whole list, in flash and in memory: the
  // one the panel is on goes back ahead of it.
  wifi_list::Network on{};
  const bool have_on =
      now[0] != '\0' && driver_network(&on) && strncmp(on.ssid, now.data(), wifi_list::SSID_SIZE) == 0;
  wifi_list::Added added;
  {
    std::lock_guard<std::mutex> lock(this->mutex_);
    const bool was_empty = this->list_.count == 0;
    added = wifi_list::add_second(this->list_, ssid.c_str(), password.c_str());
    if (added == wifi_list::Added::NEW && was_empty && have_on)
      wifi_list::put_front(this->list_, on.ssid, on.password);
  }
  if (added == wifi_list::Added::NONE)
    return AddResult::BAD;
  ESP_LOGI(TAG, "%s %s", added == wifi_list::Added::NEW ? "Added" : "New password for", ssid.c_str());
  this->defer([this, ssid]() {
    // The password typed in now replaces one from a setup that has not
    // connected yet.
    if (ssid == this->spare_.pending.ssid) {
      this->drop_pending_();
      trying_unsaved(false);
    }
    this->save_();
    // Into the live list, so a drop from this network can land on it. Not
    // while a switch, its fallback or a setup from the app has the live list
    // narrowed.
    if (!this->switching_ && !this->falling_back_ && !app_provisioning())
      this->reapply();
  });
  this->scan();
  return added == wifi_list::Added::NEW ? AddResult::ADDED : AddResult::UPDATED;
}

void SavedNetworks::scan() {
  this->defer([this]() {
    auto *w = wifi::global_wifi_component;
    if (w == nullptr || !w->is_connected() || this->switching_ || this->scanning_)
      return;
    // In the driver, as improv_ble does, rather than with the Wi-Fi
    // component's start_scanning(), which would take the panel off its
    // network. The component stores the results and hands them to
    // on_wifi_scan_results(). Same settings as its own scans.
    // Once the panel is connected, ESPHome keeps only the saved networks
    // from a scan unless asked for all of them. Asked for this scan only,
    // so its own scans go on dropping (and freeing) the rest.
    w->set_keep_scan_results(true);
#ifdef USE_ESP32
    wifi_scan_config_t config{};
    // As the component's own scans: networks that hide their name too. Its
    // results reach the advert's reason (on_wifi_scan_results()) when the
    // panel drops off Wi-Fi before they land, where a hidden saved network
    // missing from them read as out of range.
    config.show_hidden = true;
    config.scan_type = WIFI_SCAN_TYPE_ACTIVE;
    config.scan_time.active.min = 100;
    config.scan_time.active.max = 300;
    const esp_err_t err = esp_wifi_scan_start(&config, false);
    // Usually a scan of the Wi-Fi component's own is running; its results
    // come here too.
    if (err != ESP_OK)
      ESP_LOGD(TAG, "Scan not started (%s); waiting for the running one", esp_err_to_name(err));
#endif
    this->scanning_ = true;
    // The component tells no listener about a scan that found nothing.
    this->set_timeout("scan", 10000, [this]() {
      {
        std::lock_guard<std::mutex> lock(this->mutex_);
        this->drop_scan_();
        this->scanned_ms_ = std::max<uint32_t>(millis(), 1);
      }
      this->forget_scan_later_();
      this->end_scan_();
    });
  });
}

void SavedNetworks::on_wifi_scan_results(const wifi::wifi_scan_vector_t<wifi::WiFiScanResult> &results) {
  // ESPHome also scans by itself while connected, for a stronger access
  // point, and passes on only the saved networks then: not a list to pick
  // from, and nobody is adding a network.
  if (this->keeps_scan_()) {
    {
      std::lock_guard<std::mutex> lock(this->mutex_);
      this->fill_scanned_(results);
    }
    this->forget_scan_later_();
  }
  this->list_opened_ = false;
#ifdef USE_IMPROV_BLE
  // Off Wi-Fi, whether a saved network was in range is half of what the
  // Bluetooth advert says about why the panel can't get back on
  // (saved_networks/lost_reason.h), with whether a network that hides its
  // name was in it, which could be a saved one.
  auto *w = wifi::global_wifi_component;
  if (improv_ble::global_improv_component != nullptr && w != nullptr && !w->is_connected()) {
    bool seen = false;
    bool hidden = false;
    {
      std::lock_guard<std::mutex> lock(this->mutex_);
      for (const auto &r : results) {
        if (r.get_is_hidden() || r.get_ssid().empty()) {
          hidden = true;
        } else if (wifi_list::find(this->list_, r.get_ssid().c_str()) >= 0) {
          seen = true;
          break;
        }
      }
    }
    improv_ble::global_improv_component->note_lost_scan(seen, hidden);
  }
#endif
  if (this->scanning_) {
    this->cancel_timeout("scan");
    this->end_scan_();
  }
}

bool SavedNetworks::keeps_scan_() const {
  auto *w = wifi::global_wifi_component;
  return this->scanning_ || w == nullptr || !w->is_connected();
}

void SavedNetworks::drop_scan_() {
  if (this->scanned_ != nullptr)
    RAMAllocator<Nearby>().deallocate(this->scanned_, MAX_SCANNED);
  this->scanned_ = nullptr;
  this->scanned_n_ = 0;
}

// One entry per name: a mesh or a building with several access points lists
// the same network once per access point. Once the list is full a stronger
// name takes the weakest one's place. A list still there from the last scan
// is filled again: off Wi-Fi ESPHome scans every few seconds.
void SavedNetworks::fill_scanned_(const wifi::wifi_scan_vector_t<wifi::WiFiScanResult> &results) {
  this->scanned_ms_ = std::max<uint32_t>(millis(), 1);
  if (this->scanned_ == nullptr)
    this->scanned_ = RAMAllocator<Nearby>().allocate(MAX_SCANNED);
  if (this->scanned_ == nullptr) {
    this->scanned_n_ = 0;
    ESP_LOGW(TAG, "No memory for the list of networks nearby");
    return;
  }
  size_t n = 0;
  for (const auto &r : results) {
    if (r.get_is_hidden() || r.get_ssid().empty())
      continue;
    char name[wifi_list::SSID_SIZE];
    const auto ssid = r.get_ssid();
    const size_t len = std::min(ssid.size(), wifi_list::SSID_SIZE - 1);
    memcpy(name, ssid.c_str(), len);
    name[len] = '\0';
    const int8_t rssi = r.get_rssi();
    Nearby *same = nullptr;
    for (size_t i = 0; i < n && same == nullptr; i++)
      if (strncmp(this->scanned_[i].ssid, name, wifi_list::SSID_SIZE) == 0)
        same = &this->scanned_[i];
    if (same != nullptr) {
      same->rssi = std::max(same->rssi, rssi);
      continue;
    }
    Nearby *slot = nullptr;
    if (n < MAX_SCANNED) {
      slot = &this->scanned_[n++];
    } else {
      Nearby *weakest = &this->scanned_[0];
      for (size_t i = 1; i < n; i++)
        if (this->scanned_[i].rssi < weakest->rssi)
          weakest = &this->scanned_[i];
      if (rssi <= weakest->rssi)
        continue;
      slot = weakest;
    }
    memcpy(slot->ssid, name, len + 1);
    slot->rssi = rssi;
    slot->open = !r.get_with_auth();
  }
  // Strongest first; an insertion sort keeps equal signals in scan order.
  for (size_t i = 1; i < n; i++) {
    const Nearby cur = this->scanned_[i];
    size_t j = i;
    for (; j > 0 && this->scanned_[j - 1].rssi < cur.rssi; j--)
      this->scanned_[j] = this->scanned_[j - 1];
    this->scanned_[j] = cur;
  }
  this->scanned_n_ = n;
}

// The scan and the failed switch are judged by their age in millis(), which
// comes round every 49.7 days: a scan seven weeks old would read as new for
// SEEN_MS. So each is forgotten once its time is up, on ESPHome's timers,
// which don't come round.
void SavedNetworks::forget_scan_later_() {
  this->set_timeout("seen", SEEN_MS, [this]() {
    std::lock_guard<std::mutex> lock(this->mutex_);
    this->drop_scan_();
    this->scanned_ms_ = 0;
  });
}

void SavedNetworks::end_scan_() {
  if (wifi::global_wifi_component != nullptr)
    wifi::global_wifi_component->set_keep_scan_results(false);
  this->scanning_ = false;
}

bool SavedNetworks::switch_to(const std::string &ssid) {
  auto *w = wifi::global_wifi_component;
  const auto now = this->connected_ssid_();
  if (w == nullptr || !w->is_connected() || this->in_setup_ || this->switching_ || ssid == now.data() ||
      app_provisioning())
    return false;
  // The network it is on, with the password that joined it, for a fallback.
  wifi_list::Network from{};
  if (!driver_network(&from) || strncmp(from.ssid, now.data(), wifi_list::SSID_SIZE) != 0)
    from = {};
  wifi_list::Network target{};
  {
    std::lock_guard<std::mutex> lock(this->mutex_);
    const int at = wifi_list::find(this->list_, ssid.c_str());
    if (at < 0)
      return false;
    target = this->list_.nets[at];
    this->spare_.switch_to = target;
    this->spare_.switch_from = from;
    this->spare_.switch_failed = {};
  }
  this->switch_failed_ms_ = 0;
  this->switch_grace_ = false;
  this->switching_ = true;
  // A moment first, so the answer to the request that asked for this is out
  // before the panel leaves the network it came in on.
  this->set_timeout("switch-start", 500, [this, target]() {
    if (!this->switching_)
      return;
    ESP_LOGI(TAG, "Switching to %s; back to the saved networks if it has not connected in %u s", target.ssid,
             (unsigned) (SWITCH_MS / 1000));
    wifi::WiFiAP ap{};
    ap.set_ssid(target.ssid);
    ap.set_password(target.password);
    // The live list narrows to this network, as a setup from the app does,
    // so ESPHome tries nothing else meanwhile. Then leave the network the
    // panel is on, and ESPHome's own reconnect joins this one. Not
    // start_connecting() while still connected: it leaves the old network
    // itself, and that disconnect arrives after it has cleared its error
    // flag, so ESPHome takes the new attempt for a failed one and tears it
    // down (seen on the bench: on the new network with an address, never
    // counted as connected).
    wifi::global_wifi_component->set_sta(ap);
#ifdef USE_ESP32
    esp_wifi_disconnect();
#endif
    this->set_timeout("switch", SWITCH_MS, [this]() { this->switch_timeout_(); });
  });
  return true;
}

// The network switch_to() was given has not connected: back to the network
// the panel was on, alone, and the whole list once it has rejoined it
// (note_connected()) or after FALLBACK_MS (fallback_timeout_()).
//
// While it switches, ESPHome scans, finds no such network, tries it as a
// hidden one and starts over, about every 6 seconds, and from 30 seconds
// after the drop, when Bluetooth is back on (gd_ble_grace), it waits 30
// seconds between rounds. Two things kept a panel whose deadline landed in
// that hidden try off Wi-Fi for over a minute, so the offline restart ran
// (ESPHome 2026.11.3, bench 2026-12-16, five networks saved, four out of
// range):
// - esp_wifi_disconnect() there ends the try, but ESPHome takes that for
//   the leave it expects from its own earlier attempt and waits out its
//   46 second connect timeout. With no link to drop, the try is left to
//   fail by itself, in 2 to 5 seconds.
// - ESPHome's retry phase carries on through set_sta(). With the whole list
//   back it went on to the next saved network its scan had not shown, as a
//   hidden one, and the next, before it scanned again. With one network
//   there is nothing to walk: the next attempt, or the scan after it, is
//   the network the panel came from.
//
// A link that is up (a join that finished at the deadline, after the grace)
// is dropped, as switch_to() leaves, and ESPHome's reconnect picks the
// front network. Not start_connecting(): that call while a link is up reset
// DHCP on it and left the panel associated but unreachable, with ESPHome
// never noticing the drop (bench, 2026-11-15).
void SavedNetworks::switch_timeout_() {
  if (!this->switching_)
    return;
  wifi_list::Network target{};
  {
    std::lock_guard<std::mutex> lock(this->mutex_);
    target = this->spare_.switch_to;
  }
#ifdef USE_ESP32
  // Already associated with it, still getting an address: once, a little
  // longer, rather than pulling it off a network that is working.
  wifi_ap_record_t ap{};
  const bool associated = esp_wifi_sta_get_ap_info(&ap) == ESP_OK;
  if (!this->switch_grace_ && associated &&
      strncmp(reinterpret_cast<const char *>(ap.ssid), target.ssid, wifi_list::SSID_SIZE) == 0) {
    this->switch_grace_ = true;
    ESP_LOGI(TAG, "On %s but not connected yet; %u s more", target.ssid, (unsigned) (SWITCH_GRACE_MS / 1000));
    this->set_timeout("switch", SWITCH_GRACE_MS, [this]() { this->switch_timeout_(); });
    return;
  }
#endif
  wifi_list::Network from{};
  {
    std::lock_guard<std::mutex> lock(this->mutex_);
    this->spare_.switch_failed = target;
    this->spare_.switch_to = {};
    from = this->spare_.switch_from;
    this->spare_.switch_from = {};
  }
  this->switch_failed_ms_ = std::max<uint32_t>(millis(), 1);
  this->set_timeout("failed", FAILED_MS, [this]() { this->switch_failed_ms_ = 0; });  // as forget_scan_later_()
  this->switching_ = false;
  // The names in info lines only, as in pending_timeout_().
  if (from.ssid[0] != '\0') {
    ESP_LOGW(TAG, "The network it switched to did not connect; back to the one it was on");
    ESP_LOGI(TAG, "The network that did not connect: %s", target.ssid);
    ESP_LOGI(TAG, "Back to %s; the other saved networks once it has joined, or in %u s", from.ssid,
             (unsigned) (FALLBACK_MS / 1000));
    {
      std::lock_guard<std::mutex> lock(this->mutex_);
      this->spare_.fallback_to = from;
    }
    this->falling_back_ = true;
    wifi::global_wifi_component->set_sta(this->fallback_ap_());
    this->set_timeout("fallback", FALLBACK_MS, [this]() { this->fallback_timeout_(); });
  } else {
    // switch_to() could not read the network the panel was on from the
    // driver, so every saved network is tried, as before this fallback.
    ESP_LOGW(TAG, "The network it switched to did not connect; the one it was on is unknown, trying every saved network");
    ESP_LOGI(TAG, "The network that did not connect: %s", target.ssid);
    this->apply_();
  }
#ifdef USE_ESP32
  if (associated)
    esp_wifi_disconnect();
#endif
}

// The network a failed switch goes back to, as ESPHome takes it.
wifi::WiFiAP SavedNetworks::fallback_ap_() {
  wifi::WiFiAP ap{};
  std::lock_guard<std::mutex> lock(this->mutex_);
  ap.set_ssid(this->spare_.fallback_to.ssid);
  ap.set_password(this->spare_.fallback_to.password);
  return ap;
}

// The network the panel was on has not rejoined since the switch failed:
// the router may have gone at the same moment. The whole list goes back, so
// any saved network in range can be joined.
//
// Not over a setup from the app, which owns the live list until it ends, as
// in pending_timeout_(): with the router down Bluetooth comes on 30 s after
// the drop (gd_ble_grace), so the owner can send a network inside this
// window. The saved list doesn't have that network yet, so handing it over
// here left ESPHome's retries without it. The fallback just ends: if the
// app's network fails, improv_ble's timeout hands the whole list back
// through reapply().
void SavedNetworks::fallback_timeout_() {
  if (!this->falling_back_.exchange(false))
    return;
  if (app_provisioning()) {
    ESP_LOGI(TAG, "Not back on its network after a failed switch; a setup from the app has the Wi-Fi, which tries "
                  "every saved network if it fails");
    return;
  }
  ESP_LOGW(TAG, "Not back on its network after a failed switch; trying every saved network");
  this->apply_();
}

std::string SavedNetworks::switching_ssid() {
  std::lock_guard<std::mutex> lock(this->mutex_);
  return this->switching_ ? std::string(this->spare_.switch_to.ssid) : std::string();
}

std::string SavedNetworks::switch_failed() {
  const uint32_t at = this->switch_failed_ms_;
  if (at == 0 || millis() - at >= FAILED_MS)
    return {};
  std::lock_guard<std::mutex> lock(this->mutex_);
  return this->spare_.switch_failed.ssid;
}

Forgot SavedNetworks::forget(const std::string &ssid) {
  const auto now = this->connected_ssid_();
  bool removed;
  bool rewrite_slot;
  bool leaves;
  wifi_list::Network last{};  // the only one saved, and the panel is on it
  {
    std::lock_guard<std::mutex> lock(this->mutex_);
    if (this->list_.count == 1 && ssid == now.data())
      last = this->list_.nets[0];
    rewrite_slot = wifi_list::forget(this->list_, ssid.c_str(), &removed) != nullptr;
    leaves = removed && wifi_list::leaves_now(this->list_, ssid.c_str(), now.data());
  }
  if (!removed)
    return Forgot::NOT_SAVED;
  ESP_LOGI(TAG, "Forgot %s%s", ssid.c_str(), leaves ? "; leaving it for the next saved network" : "");
  this->defer([this, rewrite_slot, leaves, ssid, last]() {
    // The network a restart is trying first for a minute: that try ends, and
    // the networks left are tried at once. With none left it is still tried,
    // and gets a hotspot save's minute.
    if (ssid == this->spare_.pending.ssid) {
      this->drop_pending_();
      if (this->count() == 0)
        this->hotspot_ends_in_(PENDING_MS);
    }
    // Forgetting the network a failed switch is going back to ends that:
    // every network left is tried, and joining that one would save it again.
    bool ends_fallback = false;
    if (this->falling_back_) {
      std::lock_guard<std::mutex> lock(this->mutex_);
      ends_fallback = ssid == this->spare_.fallback_to.ssid;
    }
    if (ends_fallback) {
      this->falling_back_ = false;
      this->cancel_timeout("fallback");
    }
    if (rewrite_slot) {
      // ESPHome's slot becomes the front network, so the one just forgotten
      // is not read back from it at the next boot. Copied out under the lock
      // because the HTTP task may change the list meanwhile.
      wifi_list::Network front{};
      {
        std::lock_guard<std::mutex> lock(this->mutex_);
        if (this->list_.count > 0) {
          front = this->list_.nets[0];
          this->list_.slot_hash = wifi_list::slot_hash(front.ssid, front.password);
        }
      }
      auto *w = wifi::global_wifi_component;
      if (front.ssid[0] != '\0' && w != nullptr) {
        // save_wifi_sta() also narrows the live list to that one network.
        // Hand the rest back, or keep setup mode's blank network.
        w->save_wifi_sta(front.ssid, front.password);
        if (this->in_setup_)
          w->set_sta(setup_network());
        else if (this->falling_back_)
          w->set_sta(this->fallback_ap_());
        else
          this->apply_();
      }
    } else if (last.ssid[0] != '\0' && !this->in_setup_ && this->count() == 0 &&
               wifi::global_wifi_component != nullptr) {
      // The panel stays on it, and saves it again at the next start from the
      // slot (merge_slot()). The slot can hold another by now, typed on the
      // hotspot page and never joined.
      wifi::global_wifi_component->save_wifi_sta(last.ssid, last.password);
    } else if (ends_fallback) {
      this->apply_();
    }
    this->save_();
    // A second for the HTTP reply to reach the page or the app first.
    if (leaves)
      this->set_timeout("leave", 1000, [this, ssid]() { this->leave_(ssid); });
  });
  return leaves ? Forgot::LEAVES : Forgot::STAYS;
}

// The live list no longer has the forgotten network, so once the panel is
// off it ESPHome's reconnect scans and joins one that is left: the front
// one if it can see it (FIRST_PRIORITY in apply_()), else the strongest. Checked
// again here: the panel may have moved on its own in the second since.
void SavedNetworks::leave_(const std::string &ssid) {
  if (wifi::global_wifi_component == nullptr || this->in_setup_ || this->count() == 0)
    return;
  const auto now = this->connected_ssid_();
  if (ssid != now.data())
    return;
  ESP_LOGI(TAG, "Leaving %s for the next saved network", ssid.c_str());
#ifdef USE_ESP32
  esp_wifi_disconnect();
#endif
}

std::array<char, wifi::SSID_BUFFER_SIZE> SavedNetworks::connected_ssid_() const {
  std::array<char, wifi::SSID_BUFFER_SIZE> now{};
  auto *w = wifi::global_wifi_component;
  // Read from the driver, not from get_sta(): that one is blank while
  // ESPHome rescans, and this runs on the HTTP task too.
  if (w != nullptr && w->is_connected())
    w->wifi_ssid_to(now);
  return now;
}

void SavedNetworks::start_setup() {
  uint32_t setup = SETUP_PENDING;
  this->setup_pref_.save(&setup);
  global_preferences->sync();
  ESP_LOGI(TAG, "Wi-Fi reset: the next boot starts in setup mode");
}

std::vector<Entry> SavedNetworks::list() {
  const auto now = this->connected_ssid_();
  std::vector<Entry> out;
  std::lock_guard<std::mutex> lock(this->mutex_);
  const bool fresh = this->scanned_ms_ != 0 && millis() - this->scanned_ms_ < SEEN_MS;
  out.reserve(this->list_.count);
  for (size_t i = 0; i < this->list_.count; i++) {
    const char *ssid = this->list_.nets[i].ssid;
    const bool seen = fresh && std::any_of(this->scanned_, this->scanned_ + this->scanned_n_,
                                           [&](const Nearby &n) {
                                             return strncmp(n.ssid, ssid, wifi_list::SSID_SIZE) == 0;
                                           });
    out.push_back(Entry{ssid, now[0] != '\0' && strncmp(ssid, now.data(), now.size()) == 0, seen});
  }
  return out;
}


size_t SavedNetworks::count() {
  std::lock_guard<std::mutex> lock(this->mutex_);
  return this->list_.count;
}

void SavedNetworks::save_() {
  // The whole list goes, so a reorder waiting for its hour goes with it.
  if (this->order_unsaved_) {
    this->order_unsaved_ = false;
    this->cancel_timeout("save-order");
  }
  std::lock_guard<std::mutex> lock(this->mutex_);
  this->pref_.save(&this->list_);
  global_preferences->sync();
}

// Not logged here: the device page streams the log to the network. ESPHome
// prints it when the hotspot starts, at CONFIG, below the panel's INFO.
void SavedNetworks::new_hotspot_key_() {
  wifi_list::hotspot_key_make(this->hotspot_key_, []() { return (uint32_t) esp_random(); });
  auto *w = wifi::global_wifi_component;
  if (w == nullptr)
    return;
  wifi::WiFiAP ap = w->get_ap();
  ap.set_password(this->hotspot_key_);
  w->set_ap(ap);
}

void SavedNetworks::dump_config() {
  std::lock_guard<std::mutex> lock(this->mutex_);
  char names[NAMES_SIZE];
  names_to(this->list_, names, sizeof(names));
  ESP_LOGCONFIG(TAG, "Saved networks: %u of %u: %s", this->list_.count, (unsigned) MAX_NETWORKS, names);
}

}  // namespace saved_networks
}  // namespace esphome
