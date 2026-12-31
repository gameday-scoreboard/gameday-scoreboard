// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#pragma once

// Keeps more than one Wi-Fi network for the panel. ESPHome itself remembers
// one: the hotspot page and the app's Bluetooth setup each write one slot
// (SavedWifiSettings), and at boot WiFiComponent::start() hands that slot to
// set_sta(), which replaces the whole list. So a panel set up on a phone
// hotspot at a bar forgot its home network.
//
// This component keeps its own list in flash, up to MAX_NETWORKS name and
// password pairs with the one that connected most recently first, and hands
// the whole list to the Wi-Fi component right after it starts, before its
// first scan finishes. ESPHome then tries them like a networks: list from the
// YAML: the first one gets priority 2 and the rest 1, so the last network
// that worked is tried first and signal strength decides among the others.
//
// ESPHome's own slot is still what setup writes. It is read once at boot,
// and the list keeps a hash of what it last took from it: a slot that
// changed since goes to the front (a panel updating from firmware that kept
// one network, or a setup that restarted before it connected), and a blank
// slot, which "Reset Wi-Fi" wrote in older firmware, empties the list too.
// Forgetting a network rewrites the slot to the new front one, so nothing
// forgotten comes back from it and firmware rolled back to one network still
// has one. Forgetting the last one leaves it in the slot, so the panel stays on
// it and saves it again at the next start (wifi_list::forget()).
//
// "Reset Wi-Fi" keeps the list and the slot. It saves a flag instead, and the
// next boot reads and clears it and starts in setup mode with a blank network
// in memory, the state the rest of the firmware already reads as "reset". So
// that one boot is in setup and any later one, after an unplug or after the
// 15 minutes in gameday-common.yaml run out, is back on the saved networks.
// Joining a network ends setup mode without a restart (note_connected()).
//
// A new network or a new password for a saved one, from a setup that
// restarted before it connected, is tried first that boot but not saved
// until it connects: after PENDING_MS with no connection the panel goes back
// to the saved networks (wifi_list::merge_slot()). A panel with none saved
// takes the slot's network as its list, as before.
//
// A setup from the app narrows the live list to the new network the way
// ESPHome always did, and so does the hotspot page's Save. A failed one hands
// the whole list back (reapply()), and so does one that joins, with its
// network now first. A setup over USB (improv_serial) does the same without a
// word to this component: the join sees the list isn't apply_()'s, and a
// failed one leaves no network, which setup()'s interval looks for.
//
// Forgetting a network takes it out of flash and out of the live list at
// once. Forgetting the one the panel is on, with another saved network left,
// also takes it off that one a second later (time for the HTTP reply to go
// out), and ESPHome scans and joins the rest the way it does after any drop.
// ESP-IDF reports that as ASSOC_LEAVE, which the Wi-Fi health doesn't count
// as a drop (wifi_history.h).
//
// The device page and the app can also add a network by name and password
// without joining it (add()). It goes second in the list and is tried the
// next time the panel looks for a network. When a scan shows it in range,
// switch_to() joins it now: the live list narrows to it the way a setup from
// the app does, and if it has not connected after SWITCH_MS the panel
// rejoins the network it was on. The page asks for a
// scan when its Add network form opens and lists what it finds (nearby()),
// so a name can be picked rather than typed.
//
// A switch that fails goes back to the network the panel was on, alone, and
// the whole list comes back once it has rejoined it or after FALLBACK_MS
// (switch_timeout_() says why not the whole list at once), unless a setup
// from the app has the live list by then (fallback_timeout_()).

#include <array>
#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

#include "esphome/components/wifi/wifi_component.h"
#include "esphome/core/component.h"
#include "esphome/core/hal.h"
#include "esphome/core/preferences.h"

#include <esp_wifi.h>

#include "hotspot_key.h"
#include "hotspot_try.h"
#include "hotspot_use.h"
#include "lost_reason.h"
#include "network_list.h"
#include "setup_network.h"
#include "setup_window.h"

namespace wifi_list {
enum class HandedBack : uint8_t;  // components/improv_ble/app_handover.h
}  // namespace wifi_list

namespace esphome {
namespace saved_networks {

using wifi_list::MAX_NETWORKS;
using wifi_list::NetworkList;
using wifi_list::SetupWindow;

// One row of the list as the API and the device page see it: never a password.
struct Entry {
  std::string ssid;
  bool connected;  // the network the panel is on right now
  bool seen;       // in a scan from the last SEEN_MS
};

// One network the last scan found, for the device page's list to pick from.
struct Nearby {
  char ssid[wifi_list::SSID_SIZE];
  int8_t rssi;  // the strongest access point with that name
  bool open;    // no password
};

// Networks kept beside the saved list while one of them is tried. ssid[0] is
// 0 when there is none.
struct Spares {
  // A new password for a saved network, tried first this boot and stored
  // only once it connects. Main loop only.
  wifi_list::Network pending{};
  // The network being switched to, the one the panel left for it, the one
  // that would not join, and the one a failed switch is going back to; all
  // four under SavedNetworks::mutex_.
  wifi_list::Network switch_to{};
  wifi_list::Network switch_from{};
  wifi_list::Network switch_failed{};
  wifi_list::Network fallback_to{};
};

// What forget() did.
enum class Forgot : uint8_t {
  NOT_SAVED,  // the network was not in the list; nothing changed
  STAYS,      // taken off the list; the panel stays where it is
  LEAVES,     // taken off the list, and the panel leaves it for the rest
};

// Who is at the panel to put it on a network. Setup after "Reset Wi-Fi" is
// in_setup()'s.
struct AtSetup {
  bool app;      // the app is connected over Bluetooth or handing over a network
  bool pressed;  // a press of the top button has setup open
  bool hotspot;  // a phone is on the panel's hotspot
  bool any() const { return this->app || this->pressed || this->hotspot; }
};
AtSetup at_setup();  // main loop only

// What add() did.
enum class AddResult {
  ADDED,    // a new network, second in the list
  UPDATED,  // a saved network, with the password given
  ON_IT,    // the panel is on that network now; nothing changed
  BAD,      // blank or too long
};

class SavedNetworks : public Component, public wifi::WiFiScanResultsListener {
 public:
  SavedNetworks();
  void setup() override;
  void dump_config() override;
  // Right after the Wi-Fi component (setup_priority::WIFI), which loads
  // ESPHome's one slot and starts its first scan in start(). Replacing the
  // list here, before that scan finishes, is what makes every saved network
  // a candidate on the first scan.
  float get_setup_priority() const override { return setup_priority::WIFI - 1.0f; }

  // Called from wifi: on_connect with the network selected in memory. The
  // network the radio joined, read from the driver, moves to the front and
  // the list is saved when anything changed.
  void note_connected(const wifi::WiFiAP &ap);
  // Takes one network out of the saved list, and the panel off it when it
  // is on it and another is left (wifi_list::leaves_now()). Safe from the
  // HTTP task; the flash write and the leaving run on the main loop.
  Forgot forget(const std::string &ssid);
  // Saves a network without joining it, and scans for it so the page can
  // offer to switch. Safe from the HTTP task.
  AddResult add(const std::string &ssid, const std::string &password);
  // Starts a scan for the networks in range, unless one is running or the
  // panel is not on Wi-Fi. Safe from the HTTP task.
  void scan();
  bool scanning() const { return this->scanning_; }
  // Joins a saved network now, going back to the others if it does not
  // connect within SWITCH_MS. False when it is not saved, the panel is not on
  // Wi-Fi, already on it, mid-switch or in a setup from the app. Safe from
  // the HTTP task.
  bool switch_to(const std::string &ssid);
  // Mid-switch: the panel has left its network for the one switch_to() was
  // given, named by switching_ssid() (blank when not switching).
  bool switching() const { return this->switching_; }
  std::string switching_ssid();
  // The network the last switch_to() could not join, blank once FAILED_MS
  // have passed or after another switch, and millis() when it gave up (0 for
  // none). Safe from the HTTP task.
  std::string switch_failed();
  uint32_t switch_failed_ms() const { return this->switch_failed_ms_; }
  void on_wifi_scan_results(const wifi::wifi_scan_vector_t<wifi::WiFiScanResult> &results) override;
  // "Reset Wi-Fi": the next boot starts in setup mode. Call it right before
  // restarting; the flag is in flash when this returns.
  void start_setup();
  // This boot started in setup mode after "Reset Wi-Fi", with networks to go
  // back to, and has not joined one yet.
  bool in_setup() const { return this->in_setup_; }
  // The saved networks in the order they are tried. Safe from the HTTP task.
  std::vector<Entry> list();
  // Calls f(Nearby &) for each network a scan from the last SEEN_MS found,
  // strongest first; none when there is no scan that recent. f gets a copy,
  // so it may keep pointers into it only for as long as it runs. Holds the
  // lock while it runs, so f must not call back in here. Safe from the HTTP
  // task.
  template<typename F> void each_nearby(F f) {
    std::lock_guard<std::mutex> lock(this->mutex_);
    if (this->scanned_ms_ == 0 || esphome::millis() - this->scanned_ms_ >= SEEN_MS)
      return;
    for (size_t i = 0; i < this->scanned_n_; i++) {
      Nearby n = this->scanned_[i];
      f(n);
    }
  }
  // Calls f(const char *ssid) for each saved network, without copying the
  // list. Holds the lock while it runs, so f must not call back in here.
  // Safe from the HTTP task.
  template<typename F> void each_saved(F f) {
    std::lock_guard<std::mutex> lock(this->mutex_);
    for (size_t i = 0; i < this->list_.count; i++)
      f(static_cast<const char *>(this->list_.nets[i].ssid));
  }
  size_t count();
  static constexpr size_t max() { return MAX_NETWORKS; }
  // Hands the whole saved list to the Wi-Fi component again, after something
  // narrowed it to one network. False when it left the live list as it was:
  // in setup, during a failed switch's fallback, or with nothing saved.
  // Main loop only.
  bool reapply();
  // The hotspot page's Save: into ESPHome's slot and the live list, as
  // ESPHome's own page does, and if the panel is not on Wi-Fi PENDING_MS
  // later the saved networks go back in memory. On a panel that has never
  // been set up the slot waits for the join. False, saving nothing, for a
  // blank name or a name or password too long to keep. Safe from the HTTP
  // task; the save runs on the main loop.
  bool hotspot_save(const std::string &ssid, const std::string &password);
  // What the hotspot page shows on a panel with a saved network to get back
  // on (components/gameday/hotspot_page.h).
  struct HotspotFix {
    bool active;  // false on a new panel and in setup after "Reset Wi-Fi"
    wifi_list::TryState state;
    // Why the panel can't get back on. JOIN_FAILS is about ssid.
    wifi_list::LostReason reason;
    // The network tried or joined, else the one lost_network() names.
    char ssid[wifi_list::SSID_SIZE];
  };
  // from_page: the page that waits for the join is asking. Safe from the HTTP
  // task.
  HotspotFix hotspot_fix(bool from_page);
  // The saved network the panel is off, for its screen and the app: the one
  // whose joins fail, else the first saved one. With the reason unknown (a
  // try starts it over) the one named before stays until the next join, as in
  // fix_wants_password(). With nothing saved, the network it still tries.
  // Returns the name's fnv1_hash(), so a caller can tell a change, or 0 with
  // ssid blank: nothing saved and ESPHome between two tries, so ask again.
  // Main loop only.
  uint32_t lost_network(char (&ssid)[wifi_list::SSID_SIZE]);
  // A join was refused over its password. For the network typed on the hotspot
  // page, the first one has it tried again at once and the second ends its
  // minute early. Called on the event task.
  void note_password_refused();
  // A join of a saved network failed and counts towards JOIN_FAILS
  // (lost_reason.h). ssid as the driver's event has it, not terminated.
  // Called on the event task.
  void note_join_failed(const uint8_t *ssid, size_t len);
  // ESPHome takes the hotspot down as the panel joins. True when it stays up
  // a little longer, for the page to say so; end_hotspot_hold_() takes it down
  // then. Main loop only (hotspot_hold.cpp).
  bool hold_hotspot();
  bool hotspot_held() const { return this->hotspot_held_; }
  // Phones on the hotspot. Called on the event task (hotspot_hold.cpp).
  void note_hotspot_phones(uint8_t phones);
  // The hotspot page was opened. Safe from the HTTP task.
  void note_hotspot_page();
  // The hotspot's list of networks was opened. Loading the same list again
  // doesn't count, or it would put off the scan that brings a newer one. Safe
  // from the HTTP task.
  void note_hotspot_list();
  // The button press that puts the hotspot's password on the screen. Main
  // loop only.
  void note_hotspot_press();
  // The hotspot started. Called on the event task (hotspot_hold.cpp).
  void note_hotspot_up();
  // True while the panel's own tries wait for a phone on the hotspot. A
  // network typed there or sent by the app is tried at once. Main loop only
  // (hotspot_hold.cpp).
  bool tries_held();
  // Holds a join of the network typed on the hotspot page to one access
  // point, on the hotspot's channel where the network has one there. Main
  // loop only (hotspot_hold.cpp).
  void pin_hotspot_try(wifi_sta_config_t *sta);
  // A join ended without a connection. Called on the event task.
  void note_join_failed();
  // The setup hotspot's password (hotspot_key.h) for this outage, or for the
  // next one while the panel is on Wi-Fi. Blank on a new panel and one in
  // setup after "Reset Wi-Fi", whose hotspot is open. The Lost Wi-Fi screen
  // shows it (pages/boot.yaml). Main loop only.
  const char *hotspot_password() const { return this->hotspot_key_; }

  // How long a network or password from the slot that has not connected
  // gets before the panel goes back to the saved networks.
  static constexpr uint32_t PENDING_MS = 60000;
  // How long switch_to() gives the new network, as long as the app gets.
  static constexpr uint32_t SWITCH_MS = 30000;
  // Once more, when the panel is on the new network but has no address yet
  // at SWITCH_MS.
  static constexpr uint32_t SWITCH_GRACE_MS = 15000;
  // How long a scan counts as showing what is in range now.
  static constexpr uint32_t SEEN_MS = 120000;
  // How many names a scan keeps, the strongest when there are more. An
  // apartment building can show dozens.
  static constexpr size_t MAX_SCANNED = 24;
  // How long switch_failed() names a network that would not join.
  static constexpr uint32_t FAILED_MS = 120000;
  // How long a failed switch gives the network the panel was on, alone,
  // before the whole list goes back. Rejoining a network in range takes a
  // few seconds; the offline restart in gameday-common.yaml runs 90 seconds
  // after the switch gave up.
  static constexpr uint32_t FALLBACK_MS = 20000;
  // How often the live list is looked at for a failed setup over USB, which
  // leaves it empty.
  static constexpr uint32_t NONE_LEFT_MS = 5000;
  // The longest a rejoin that only changed the order waits to be saved.
  static constexpr uint32_t ORDER_SAVE_MS = 60 * 60 * 1000;

 protected:
  bool apply_();  // hands the list to the Wi-Fi component (false: nothing saved); main loop only
  wifi_list::HandedBack app_gave_up_();  // improv_ble's hand-back after a failed setup; main loop only
  void app_joined_();  // a setup from the app joined, and its save narrowed the live list; main loop only
  void save_();   // main loop only
  // note_connected() once it knows the network the driver joined. narrowed:
  // the live list held only the network a save or a setup put there.
  void note_joined_(const std::string &ssid, const std::string &password, bool narrowed);
  void pending_timeout_();
  void drop_pending_();  // and its minute; main loop only
  void leave_(const std::string &ssid);  // main loop only
  void end_scan_();  // a scan of scan()'s is over; main loop only
  void forget_scan_later_();  // drop_scan_() SEEN_MS from now; main loop only
  // Whether a scan's networks are kept for the Add network form and the app:
  // one scan() asked for, or any while the panel is off Wi-Fi, which is when
  // someone may be setting it up from its hotspot. Main loop only.
  bool keeps_scan_() const;
  void drop_scan_();  // frees scanned_; main loop only, under mutex_
  // Puts a scan's networks in scanned_; under mutex_.
  void fill_scanned_(const wifi::wifi_scan_vector_t<wifi::WiFiScanResult> &results);
  // The network the panel is on, read from the driver; blank when on none.
  // Safe from the HTTP task.
  std::array<char, wifi::SSID_BUFFER_SIZE> connected_ssid_() const;
  void switch_timeout_();
  void fallback_timeout_();
  wifi::WiFiAP fallback_ap_();  // spare_.fallback_to for set_sta(); main loop only
  // The saved name with this fnv1_hash(), nullptr for none. Under mutex_.
  const char *saved_ssid_(uint32_t hash) const;
  // The saved network the screen, the app and the hotspot page name for this
  // reason; blank with nothing saved. A network forgotten since its joins
  // failed says nothing about the rest: UNKNOWN. Under mutex_.
  const char *lost_name_(wifi_list::LostReason &reason) const;
  void hotspot_timeout_();
  void hotspot_ends_in_(uint32_t ms);  // hotspot_timeout_() then; main loop only
  void hotspot_try_again_();
  void end_hotspot_hold_();  // main loop only
  void stop_own_try_();      // main loop only
  void watch_hotspot_();     // hotspot_hold.cpp: note_hotspot_phones() from the driver's events

  NetworkList list_{};
  std::mutex mutex_;
  ESPPreferenceObject pref_;
  ESPPreferenceObject setup_pref_;
  // Never saved: it is gone at the next join or restart. Main loop only.
  wifi_list::HotspotKey hotspot_key_{};
  void new_hotspot_key_();  // makes one and hands it to the Wi-Fi component's hotspot
  // Set and cleared on the main loop; switch_to() reads it on the HTTP task.
  std::atomic<bool> in_setup_{false};
  // The hotspot page saved a network while a setup from the app ran, and
  // nothing has joined since (app_gave_up_()). Main loop only.
  bool hotspot_during_app_{false};
  // ESPHome's slot on a panel that has never been set up: nothing was ever
  // written to it. Main loop only.
  enum class Slot : uint8_t {
    WRITTEN,   // it holds a network, or did: every panel that has been on one
    NEVER,     // never written, and nothing saved
    ON_JOIN,   // the same, and the hotspot page's network goes in at the first join
  };
  Slot slot_{Slot::WRITTEN};
  // Under mutex_: the HTTP task starts a try and reads it, the event task
  // counts refusals and the main loop ends it. In PSRAM, made once.
  wifi_list::HotspotTry &try_;
  // fnv1_hash() of the name note_join_failed() was last given, 0 for none.
  // Written on the event task, read on the HTTP task.
  std::atomic<uint32_t> join_failed_{0};
  // fnv1_hash() of the name lost_network() last gave, 0 since the last join.
  // Written on the main loop, read on the HTTP task.
  std::atomic<uint32_t> lost_named_{0};
  // The hotspot is up past its join. Written on the main loop, read on the
  // HTTP task.
  std::atomic<bool> hotspot_held_{false};
  wifi_list::HotspotUse hotspot_use_{};
  // The list from the last scan has been opened. Set on the HTTP task,
  // cleared on the main loop by a scan.
  std::atomic<bool> list_opened_{false};
  // The join under way is pinned. Set on the main loop, cleared on the event
  // task.
  std::atomic<bool> pinned_{false};
  // list_'s order differs from flash and a save is due within
  // ORDER_SAVE_MS. Main loop only.
  bool order_unsaved_{false};
  // What the last scan found, one entry per name, strongest first, and
  // millis() when it finished. Made for a scan that keeps_scan_(), in PSRAM,
  // and freed SEEN_MS after the last one; null in between. The main loop
  // makes, fills and frees it and the HTTP task reads it, all under mutex_,
  // so a list being read is never freed.
  Nearby *scanned_{nullptr};  // MAX_SCANNED of them
  size_t scanned_n_{0};
  uint32_t scanned_ms_{0};
  std::atomic<bool> scanning_{false};
  std::atomic<bool> switching_{false};
  std::atomic<bool> switch_grace_{false};  // switch_timeout_() gave the extra time
  // A failed switch has narrowed the live list to spare_.fallback_to until
  // the panel rejoins it or FALLBACK_MS pass. Set and cleared on the main
  // loop; add() reads it on the HTTP task.
  std::atomic<bool> falling_back_{false};
  // In PSRAM, made once.
  Spares &spare_;
  std::atomic<uint32_t> switch_failed_ms_{0};
};

// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables)
extern SavedNetworks *global_saved_networks;

}  // namespace saved_networks
}  // namespace esphome
