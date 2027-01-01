// Host tests for components/saved_networks/saved_networks.cpp: what the live
// list, the saved slot and the radio do across "Reset Wi-Fi", the setup after
// it, and Switch, Forget and Add network. ESPHome's Wi-Fi component and the
// ESP-IDF calls are the stand-ins in wifi_stubs/.
// Build with `make` in tests/.
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <thread>

#include "esp_wifi.h"
#include "esphome/components/improv_ble/improv_ble_component.h"
#include "esphome/core/helpers.h"
#include "saved_networks.h"

using namespace esphome;
using saved_networks::AddResult;
using saved_networks::Forgot;
using saved_networks::SavedNetworks;

static int failures = 0;
static int checks = 0;

#define CHECK(cond)                                                            \
  do {                                                                         \
    checks++;                                                                  \
    if (!(cond)) {                                                             \
      failures++;                                                              \
      printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                   \
    }                                                                          \
  } while (0)

// hotspot_hold.cpp registers for the driver's events; the tests call
// note_hotspot_phones() themselves.
void SavedNetworks::watch_hotspot_() {}

// A panel: the Wi-Fi component and the saved list over it, and Bluetooth
// setup from the app. Flash and the saved slot outlive a restart.
struct Panel {
  wifi::WiFiComponent wifi;
  improv_ble::ImprovBLEComponent app;
  std::unique_ptr<SavedNetworks> nets;
  bool slot_blanked{false};  // "Reset Wi-Fi" in older firmware saved a blank name over the slot

  Panel() {
    fake_flash::blobs.clear();
    improv_ble::global_improv_component = &this->app;
  }
  ~Panel() {
    wifi::global_wifi_component = nullptr;
    improv_ble::global_improv_component = nullptr;
  }

  void boot() {
    fake_clock::now_ms = 1000;
    const wifi::WiFiAP slot = this->wifi.slot;
    this->wifi = {};
    this->wifi.slot = slot;
    // WiFiComponent::start() hands its slot to set_sta().
    if (!slot.get_ssid().empty() || this->slot_blanked)
      this->wifi.set_sta(slot);
    wifi::global_wifi_component = &this->wifi;
    this->app.restart();
    this->nets = std::make_unique<SavedNetworks>();
    this->nets->setup();
  }
  void run(uint32_t ms) { this->nets->run_until(fake_clock::now_ms + ms); }
  // ESPHome joins the network it has selected, and on_connect in
  // gameday-common.yaml reports it.
  void join() {
    this->wifi.radio = this->wifi.get_sta();
    this->land();
  }
  // The join the radio was given lands, whatever is selected in memory by
  // then. ESPHome tells improv_ble at once.
  void online() {
    this->wifi.on_air = this->wifi.radio.get_ssid().str();
    this->wifi.rescanning = false;
    this->app.joined();
  }
  // And a pass of the loop later on_connect reports get_sta() as always.
  void land() {
    this->online();
    this->app.set_setup_mode(false);
    this->app.remember_sta(this->wifi.get_sta());
    this->nets->note_connected(this->wifi.get_sta());
  }
  // The hotspot page's Save, as components/gameday/hotspot_save.cpp does it.
  bool hotspot_save(const char *ssid, const char *password) {
    const bool saved = this->nets->hotspot_save(ssid, password);
    this->run(0);
    return saved;
  }
  // A setup over USB from the installer page (ESPHome 2026.12.2's
  // improv_serial): the name and password arriving, its loop() on the pass
  // the Wi-Fi component is connected, which is before on_connect, and
  // on_wifi_connect_failed_().
  void usb_send(const char *ssid, const char *password) {
    wifi::WiFiAP sent{};
    sent.set_ssid(ssid);
    sent.set_password(password);
    this->wifi.on_air.clear();
    this->wifi.set_sta(sent);
    this->wifi.radio = sent;
  }
  void usb_joins() {
    this->wifi.on_air = this->wifi.radio.get_ssid().str();
    this->wifi.save_wifi_sta(this->wifi.radio.get_ssid().c_str(), this->wifi.radio.get_password().c_str());
    this->land();
  }
  void usb_fails() { this->wifi.clear_sta(); }
  // The names and passwords ESPHome tries, in order, "a:pa,b:pb".
  std::string live_pw() const {
    std::string out;
    for (size_t i = 0; i < this->wifi.live.size(); i++)
      out += (i ? "," : "") + this->wifi.live[i].get_ssid().str() + ":" + this->wifi.live[i].get_password().str();
    return out;
  }
  // The names ESPHome tries, in order, "a,b,c".
  std::string live() const {
    std::string out;
    for (size_t i = 0; i < this->wifi.live.size(); i++)
      out += (i ? "," : "") + this->wifi.live[i].get_ssid().str();
    return out;
  }
  std::string saved() {
    std::string out;
    this->nets->each_saved([&out](const char *ssid) { out += (out.empty() ? "" : ",") + std::string(ssid); });
    return out;
  }

  // Set up on Home, then "Reset Wi-Fi" and the restart after it.
  void reset_from_home() {
    this->wifi.save_wifi_sta("Home", "pw-home");
    this->boot();
    this->join();
    this->nets->start_setup();
    this->boot();
  }
  // The same, and setup finished on IoT from the hotspot page, no restart.
  void set_up_on_iot() {
    this->reset_from_home();
    this->wifi.save_wifi_sta("IoT", "pw-iot");
    this->join();
  }
};

static void test_reset_stays_in_setup() {
  Panel p;
  p.reset_from_home();
  CHECK(p.nets->in_setup());
  CHECK(p.saved() == "Home");
  // The setup network: one, with no name.
  CHECK(p.wifi.live.size() == 1 && p.live().empty());
  // A failed setup from the app, or a join reported with no name, leaves it there.
  p.nets->reapply();
  p.nets->note_connected(saved_networks::setup_network());
  CHECK(p.nets->in_setup());
  CHECK(p.wifi.live.size() == 1 && p.live().empty());
  // Unplugged instead: back on the saved network.
  p.boot();
  CHECK(!p.nets->in_setup());
  CHECK(p.live() == "Home");
}

static void test_joining_ends_setup() {
  Panel p;
  p.set_up_on_iot();
  CHECK(!p.nets->in_setup());
  CHECK(p.saved() == "IoT,Home");
}

static void test_switch_after_setup() {
  Panel p;
  p.set_up_on_iot();
  CHECK(p.nets->switch_to("Home"));
  p.run(1000);
  CHECK(p.wifi.disconnects == 1);
  CHECK(p.live() == "Home");
  p.join();
  CHECK(!p.nets->switching());
  CHECK(p.live() == "Home,IoT");
}

static void test_forget_after_setup() {
  Panel p;
  p.set_up_on_iot();
  // The answer the page shows as "Moving to Home now".
  CHECK(p.nets->forget("IoT") == Forgot::LEAVES);
  p.run(2000);
  CHECK(p.wifi.disconnects == 1);
  CHECK(p.live() == "Home");
  CHECK(p.wifi.slot.get_ssid().str() == "Home");
}

static void test_forget_another_after_setup() {
  Panel p;
  p.set_up_on_iot();
  CHECK(p.nets->forget("Home") == Forgot::STAYS);
  p.run(2000);
  CHECK(p.wifi.disconnects == 0);
  // A drop can rejoin the network the panel is on.
  CHECK(p.live() == "IoT");
}

static void test_add_after_setup() {
  Panel p;
  p.set_up_on_iot();
  CHECK(p.nets->add("Cabin", "pw-cabin") == AddResult::ADDED);
  p.run(100);
  CHECK(p.saved() == "IoT,Cabin,Home");
  CHECK(p.live() == "IoT,Cabin,Home");
}

// Setup from the app after "Reset Wi-Fi", on Wi-Fi slow to hand out an
// address. improv_ble gives up at 30 seconds and puts the setup network back
// in memory, but ESPHome keeps waiting on the join it started, and the
// address comes at 34 seconds. The panel is on IoT: it is saved, and it is
// what the panel tries after a drop or a restart.
static void test_join_after_app_gave_up() {
  Panel p;
  p.reset_from_home();
  // improv_ble: set_sta() and start_connecting() with what the app sent.
  wifi::WiFiAP iot{};
  iot.set_ssid("IoT");
  iot.set_password("pw-iot");
  p.wifi.set_sta(iot);
  p.wifi.radio = iot;
  // on_wifi_connect_timeout_() in setup mode.
  p.wifi.set_sta(saved_networks::setup_network());
  p.land();
  CHECK(!p.nets->in_setup());
  CHECK(p.saved() == "IoT,Home");
  CHECK(p.live() == "IoT,Home");
  p.boot();
  CHECK(p.live() == "IoT,Home");
}

// The same on a new panel, with nothing saved to go back to: a network that
// lets it in 38 seconds after the app sends it. The app gives up at 30, the
// panel stays in setup with its hotspot open, and then it is on Home. It is
// set up like any other: Home is in flash, in ESPHome's slot too, and in
// memory for the next drop, and the hotspot asks for a password from then on,
// also after a restart with the router down.
static void test_new_panel_joins_after_app_gave_up() {
  Panel p;
  p.boot();
  p.app.send("Home", "pw-home");
  p.run(30000);
  p.app.give_up();
  // The setup network: one, with no name.
  CHECK(p.wifi.live.size() == 1 && p.live().empty());
  CHECK(p.saved().empty());
  CHECK(p.wifi.ap.get_password().empty());
  p.run(8000);
  p.land();
  CHECK(p.wifi.on_air == "Home");
  CHECK(p.saved() == "Home");
  CHECK(p.live_pw() == "Home:pw-home");
  CHECK(p.wifi.slot.get_ssid().str() == "Home");
  CHECK(p.wifi.slot.get_password().str() == "pw-home");
  CHECK(p.wifi.ap.get_password().size() == 8);
  p.boot();
  CHECK(!p.nets->in_setup());
  CHECK(p.saved() == "Home");
  CHECK(p.live_pw() == "Home:pw-home");
  CHECK(p.wifi.ap.get_password().size() == 8);
  // Set up once: the next join finds nothing left to do.
  p.join();
  CHECK(p.saved() == "Home");
  CHECK(p.live_pw() == "Home:pw-home");

  // A wrong password never joins: nothing is saved, and the panel is new
  // again after a restart, with its hotspot open.
  Panel w;
  w.boot();
  w.app.send("Home", "typo");
  w.run(30000);
  w.app.give_up();
  w.run(10 * 60000);
  CHECK(w.wifi.live.size() == 1 && w.live().empty());
  CHECK(w.saved().empty());
  CHECK(w.wifi.slot.get_ssid().empty());
  CHECK(w.wifi.ap.get_password().empty());
  // The app's next try starts over, and joins in time.
  w.app.send("Home", "pw-home");
  w.land();
  w.app.check_connection();
  CHECK(w.saved() == "Home");
  CHECK(w.live_pw() == "Home:pw-home");
  CHECK(w.wifi.slot.get_password().str() == "pw-home");
}

// Forget the only network: the panel stays on it. Add another and the one it
// is on goes back on the list ahead of it, in flash and in memory, so a drop
// or a restart still finds it.
static void test_forget_the_only_one_then_add() {
  Panel p;
  p.wifi.save_wifi_sta("Home", "pw-home");
  p.boot();
  p.join();
  CHECK(p.nets->forget("Home") == Forgot::STAYS);
  p.run(2000);
  CHECK(p.saved().empty());
  CHECK(p.live() == "Home");
  CHECK(p.nets->add("iPhone", "pw-phone") == AddResult::ADDED);
  p.run(100);
  CHECK(p.saved() == "Home,iPhone");
  CHECK(p.live() == "Home,iPhone");
  p.boot();
  CHECK(p.live() == "Home,iPhone");
}

// The router is down, and the panel's offline restart has run, so it hasn't
// been on Wi-Fi this boot. On the hotspot page the owner saves Home with a
// typo in the password. A minute later the saved password is back in
// memory, so the panel rejoins once the router is back.
static void test_hotspot_typo_in_an_outage() {
  Panel p;
  p.wifi.save_wifi_sta("Home", "pw-home");
  p.boot();
  p.join();
  p.boot();
  p.hotspot_save("Home", "typo");
  CHECK(p.live_pw() == "Home:typo");
  p.run(SavedNetworks::PENDING_MS);
  CHECK(p.live_pw() == "Home:pw-home");
  p.join();
  CHECK(p.saved() == "Home");
  CHECK(p.wifi.radio.get_password().str() == "pw-home");
}

// Five networks saved, each from a setup that joined after a restart. The
// router is down and the owner types the network's name wrong on the
// hotspot page, then the panel restarts before it joins anything (unplugged,
// or the setup window after Reset Wi-Fi). The typo is tried first for a
// minute that boot and never saved: the device page never lists it, the
// bottom network stays, and later boots leave it out.
static void five_saved(Panel &p) {
  for (const char *n : {"Cabin", "Friend", "Library", "iPhone", "Home"}) {
    p.wifi.save_wifi_sta(n, (std::string("pw-") + n).c_str());
    p.boot();
    p.join();
  }
}

static void test_hotspot_typo_then_restart() {
  Panel p;
  five_saved(p);
  CHECK(p.saved() == "Home,iPhone,Library,Friend,Cabin");
  p.boot();  // the router is down: nothing joins
  p.hotspot_save("Hoem", "pw-Home");
  CHECK(p.live() == "Hoem");
  p.boot();
  CHECK(p.saved() == "Home,iPhone,Library,Friend,Cabin");
  // Tried first, with all five behind it.
  CHECK(p.live() == "Hoem,Home,iPhone,Library,Friend,Cabin");
  p.run(SavedNetworks::PENDING_MS);
  CHECK(p.live() == "Home,iPhone,Library,Friend,Cabin");
  CHECK(p.saved() == "Home,iPhone,Library,Friend,Cabin");
  // The next restart has nothing new to try.
  p.boot();
  CHECK(p.live() == "Home,iPhone,Library,Friend,Cabin");
  CHECK(p.live_pw().find("Cabin:pw-Cabin") != std::string::npos);
  p.join();
  CHECK(p.wifi.on_air == "Home");
  CHECK(p.saved() == "Home,iPhone,Library,Friend,Cabin");

  // In setup after Reset Wi-Fi: the typo is the only one tried while in
  // setup, and the restart the setup window makes gives it one minute.
  Panel q;
  five_saved(q);
  q.nets->start_setup();
  q.boot();
  CHECK(q.nets->in_setup());
  q.hotspot_save("Hoem", "pw-Home");
  q.boot();
  CHECK(!q.nets->in_setup());
  CHECK(q.saved() == "Home,iPhone,Library,Friend,Cabin");
  CHECK(q.live() == "Hoem,Home,iPhone,Library,Friend,Cabin");
  q.run(SavedNetworks::PENDING_MS);
  CHECK(q.live() == "Home,iPhone,Library,Friend,Cabin");

  // A right name that joins after the restart is saved at the front, and
  // the bottom one drops, as for any network that worked.
  Panel r;
  five_saved(r);
  r.boot();
  r.hotspot_save("Hotel", "pw-hotel");
  r.boot();
  CHECK(r.saved() == "Home,iPhone,Library,Friend,Cabin");
  r.join();
  CHECK(r.wifi.on_air == "Hotel");
  CHECK(r.saved() == "Hotel,Home,iPhone,Library,Friend");
  r.run(SavedNetworks::PENDING_MS);
  CHECK(r.saved() == "Hotel,Home,iPhone,Library,Friend");
  r.boot();
  CHECK(r.live() == "Hotel,Home,iPhone,Library,Friend");
}

// Home's router is out and the panel is put on another network from the
// hotspot page, or from the app. When that one goes away later, every saved
// network is tried, the one that worked last first.
static void test_fix_in_an_outage_keeps_every_network() {
  Panel p;
  p.wifi.save_wifi_sta("Home", "pw-home");
  p.boot();
  p.join();
  p.wifi.on_air.clear();
  p.hotspot_save("iPhone", "pw-phone");
  CHECK(p.live() == "iPhone");  // the only one tried until it joins
  p.join();
  CHECK(p.live_pw() == "iPhone:pw-phone,Home:pw-home");
  CHECK(p.saved() == "iPhone,Home");
  p.run(SavedNetworks::PENDING_MS);
  CHECK(p.live() == "iPhone,Home");
  CHECK(p.wifi.disconnects == 0);

  // From the app, whose save comes before on_connect, or after it.
  for (const bool save_first : {false, true}) {
    Panel q;
    q.wifi.save_wifi_sta("Home", "pw-home");
    q.boot();
    q.join();
    q.wifi.on_air.clear();
    q.app.send("iPhone", "pw-phone");
    CHECK(q.live() == "iPhone");
    if (save_first) {
      q.online();
      q.app.check_connection();
      CHECK(q.live() == "iPhone");  // not Home first, which it isn't on
      q.land();
    } else {
      q.land();
      q.app.check_connection();
    }
    CHECK(q.live_pw() == "iPhone:pw-phone,Home:pw-home");
    CHECK(q.wifi.slot.get_ssid().str() == "iPhone");
    CHECK(q.wifi.disconnects == 0);

    // Then the router's password changes, and the app sends the new one: it's
    // the one tried from then on, not only the one in flash.
    q.wifi.on_air.clear();
    q.app.send("iPhone", "pw-new");
    if (save_first) {
      q.online();
      q.app.check_connection();
      q.land();
    } else {
      q.land();
      q.app.check_connection();
    }
    CHECK(q.live_pw() == "iPhone:pw-new,Home:pw-home");
  }
}

// Home's router is out, and the network saved on the hotspot page is slow to
// hand out an address: the panel is on it only after its minute, when the old
// list is back in use. The next drop tries it and Home all the same.
static void test_hotspot_join_lands_after_its_minute() {
  Panel p;
  p.wifi.save_wifi_sta("Home", "pw-home");
  p.boot();
  p.join();
  p.wifi.on_air.clear();
  p.hotspot_save("iPhone", "pw-phone");
  p.wifi.radio = p.wifi.get_sta();
  p.run(SavedNetworks::PENDING_MS);
  CHECK(p.live_pw() == "Home:pw-home");
  p.land();
  CHECK(p.saved() == "iPhone,Home");
  CHECK(p.live_pw() == "iPhone:pw-phone,Home:pw-home");
  CHECK(p.wifi.disconnects == 0);

  // The same with a new password for the network at the front.
  p.wifi.on_air.clear();
  p.hotspot_save("iPhone", "pw-new");
  p.wifi.radio = p.wifi.get_sta();
  p.run(SavedNetworks::PENDING_MS);
  CHECK(p.live_pw() == "iPhone:pw-phone,Home:pw-home");
  p.land();
  CHECK(p.saved() == "iPhone,Home");
  CHECK(p.live_pw() == "iPhone:pw-new,Home:pw-home");
}

// Set up over USB from the installer page, on a panel with two networks
// saved: a new network, a new password, and each saved network sent again as
// it is. Every saved network is in use from the join on.
static void test_usb_setup_keeps_every_network() {
  struct {
    const char *ssid, *password, *live;
  } const cases[] = {
      {"Cabin", "pw-cabin", "Cabin:pw-cabin,Home:pw-home,iPhone:pw-phone"},
      {"Home", "pw-new", "Home:pw-new,iPhone:pw-phone"},
      {"Home", "pw-home", "Home:pw-home,iPhone:pw-phone"},
      {"iPhone", "pw-phone", "iPhone:pw-phone,Home:pw-home"},
  };
  for (const auto &c : cases) {
    Panel p;
    for (const char *n : {"iPhone", "Home"}) {
      p.wifi.save_wifi_sta(n, n[0] == 'H' ? "pw-home" : "pw-phone");
      p.boot();
      p.join();
    }
    CHECK(p.live() == "Home,iPhone");
    p.usb_send(c.ssid, c.password);
    p.run(8000);
    CHECK(p.live() == c.ssid);  // its try is left alone
    p.usb_joins();
    CHECK(p.live_pw() == c.live);
    CHECK(p.wifi.disconnects == 0);
  }
}

// The same with a typo: ESPHome is left with no network at all, and with none
// it never looks for one again. The saved ones are back within seconds.
static void test_usb_setup_that_fails() {
  Panel p;
  p.wifi.save_wifi_sta("Home", "pw-home");
  p.boot();
  p.join();
  p.usb_send("Home", "typo");
  p.run(30000);
  p.usb_fails();
  p.wifi.no_wait = false;
  p.run(SavedNetworks::NONE_LEFT_MS);
  CHECK(p.live_pw() == "Home:pw-home");
  CHECK(p.wifi.no_wait);
  CHECK(p.saved() == "Home");

  // In setup after "Reset Wi-Fi" it stays in setup, on the setup network.
  Panel q;
  q.reset_from_home();
  q.usb_send("IoT", "typo");
  q.run(30000);
  q.usb_fails();
  q.run(SavedNetworks::NONE_LEFT_MS);
  CHECK(q.nets->in_setup());
  CHECK(q.wifi.live.size() == 1 && q.live().empty());

  // A new panel has none to go back to.
  Panel n;
  n.boot();
  n.usb_send("Home", "typo");
  n.run(30000);
  n.usb_fails();
  n.run(SavedNetworks::NONE_LEFT_MS);
  CHECK(!n.wifi.has_sta());
}

// A plain rejoin, of the first network or another, leaves the live list
// alone: set_sta() would start ESPHome's count of roaming tries afresh.
static void test_rejoin_leaves_the_list() {
  Panel p;
  for (const char *n : {"iPhone", "Home"}) {
    p.wifi.save_wifi_sta(n, "pw");
    p.boot();
    p.join();
  }
  p.wifi.no_wait = false;
  const auto live = p.wifi.live;
  for (const auto &ap : live) {
    p.wifi.radio = ap;
    p.wifi.on_air = ap.get_ssid().str();
    p.nets->note_connected(ap);
    p.run(SavedNetworks::NONE_LEFT_MS);
    CHECK(!p.wifi.no_wait);
    CHECK(p.live() == "Home,iPhone");
  }
}

// Home comes back just as a typo in its password is saved on the hotspot
// page: the panel is on Home, and the typo is what it would try after the
// next drop. The saved password is back in use a minute later.
static void test_hotspot_typo_as_home_comes_back() {
  Panel p;
  p.wifi.save_wifi_sta("Home", "pw-home");
  p.boot();
  p.join();
  p.wifi.on_air.clear();
  p.nets->hotspot_save("Home", "typo");
  p.join();  // before the save runs
  p.run(0);
  CHECK(p.live_pw() == "Home:typo");
  p.run(SavedNetworks::PENDING_MS);
  CHECK(p.live_pw() == "Home:pw-home");
  CHECK(p.saved() == "Home");

  // And with the join after the save, on the password the radio had.
  p.wifi.on_air.clear();
  const wifi::WiFiAP right = p.wifi.radio;
  p.hotspot_save("Home", "typo");
  p.wifi.radio = right;
  p.land();
  CHECK(p.live_pw() == "Home:pw-home");
}

// A network saved on the hotspot page that joins stays joined, and one
// saved in setup after "Reset Wi-Fi" stays the only one tried: the setup
// window, not this minute, decides when the panel gives up on it.
static void test_hotspot_save_that_joins() {
  Panel p;
  p.wifi.save_wifi_sta("Home", "pw-home");
  p.boot();
  p.hotspot_save("Cabin", "pw-cabin");
  p.join();
  p.run(SavedNetworks::PENDING_MS);
  CHECK(p.wifi.on_air == "Cabin");
  CHECK(p.wifi.disconnects == 0);
  CHECK(p.saved() == "Cabin,Home");

  Panel q;
  q.reset_from_home();
  q.hotspot_save("IoT", "typo");
  q.run(SavedNetworks::PENDING_MS);
  CHECK(q.nets->in_setup());
  CHECK(q.live_pw() == "IoT:typo");
}

// A network saved on the hotspot page isn't a saved network until it joins.
// While only it is tried its failed joins stay out of the Bluetooth advert's
// reason (lost_reason.h): two on a typo in Home's password read as Home's
// password changed. The try ends when the minute hands the saved networks
// back, when the panel joins, or at a restart; the restart's minute on the
// typo is a try of its own.
static void test_hotspot_try_kept_out_of_the_advert() {
  Panel p;
  p.wifi.save_wifi_sta("Home", "pw-home");
  p.boot();
  p.join();
  p.boot();  // the router is down: nothing joins
  CHECK(!p.app.unsaved);
  CHECK(p.app.unsaved_tries == 0);
  p.hotspot_save("Home", "typo");
  CHECK(p.app.unsaved);
  CHECK(p.app.unsaved_tries == 1);
  CHECK(p.app.tried == "Home");
  // 59.999 s on, only the typo is still tried.
  p.run(SavedNetworks::PENDING_MS - 1);
  CHECK(p.app.unsaved);
  CHECK(p.live_pw() == "Home:typo");
  // At 60 s the saved password is back, and its failed joins count.
  p.run(1);
  CHECK(!p.app.unsaved);
  CHECK(p.live_pw() == "Home:pw-home");
  CHECK(p.app.unsaved_tries == 1);

  // The app's setup is running at the minute: the typo's try goes on with
  // it, and ends at the next look 10 s later.
  p.hotspot_save("Home", "typo");
  CHECK(p.app.unsaved_tries == 2);
  p.run(15000);
  p.app.send("Hotel", "pw-wrong");
  p.run(SavedNetworks::PENDING_MS - 15000);
  CHECK(p.app.unsaved);
  p.app.give_up();
  p.run(10000);
  CHECK(!p.app.unsaved);

  // One that joins ends its try at the join; the minute's look finds it on
  // Wi-Fi and leaves it there.
  Panel j;
  j.wifi.save_wifi_sta("Home", "pw-home");
  j.boot();
  j.hotspot_save("Cabin", "pw-cabin");
  CHECK(j.app.unsaved);
  CHECK(j.app.tried == "Cabin");
  j.join();
  CHECK(!j.app.unsaved);
  j.run(SavedNetworks::PENDING_MS);
  CHECK(!j.app.unsaved);
  CHECK(j.app.unsaved_tries == 1);
  CHECK(j.wifi.on_air == "Cabin");

  // A restart before the minute is up: the typo is tried first for a minute
  // that boot, a try of its own, and the minute's end gives the advert the
  // saved networks back.
  Panel r;
  five_saved(r);  // each of these boots tried its new network first too
  r.boot();
  CHECK(!r.app.unsaved);
  const int tries = r.app.unsaved_tries;
  r.hotspot_save("Hoem", "pw-Home");
  CHECK(r.app.unsaved_tries == tries + 1);
  r.app.tried.clear();
  r.boot();
  CHECK(r.app.unsaved);
  CHECK(r.app.unsaved_tries == tries + 2);
  // The restart's try is named from the slot, not from the live list,
  // where five saved networks follow it.
  CHECK(r.app.tried == "Hoem");
  CHECK(r.live() == "Hoem,Home,iPhone,Library,Friend,Cabin");
  r.run(SavedNetworks::PENDING_MS - 1);
  CHECK(r.app.unsaved);
  r.run(1);
  CHECK(!r.app.unsaved);
  CHECK(r.live() == "Home,iPhone,Library,Friend,Cabin");
  // The next boot has nothing new to try.
  r.boot();
  CHECK(!r.app.unsaved);
  CHECK(r.app.unsaved_tries == tries + 2);

  // Home's new password typed on the device page, over the hotspot, while
  // the typo from before the restart is still tried: that try ends, and the
  // saved networks are tried with the new password.
  Panel a;
  a.wifi.save_wifi_sta("Home", "pw-home");
  a.boot();
  a.join();
  a.boot();
  a.hotspot_save("Home", "typo");
  a.boot();
  CHECK(a.app.unsaved);
  CHECK(a.live_pw() == "Home:typo");
  CHECK(a.nets->add("Home", "pw-home2") == AddResult::UPDATED);
  a.run(100);
  CHECK(!a.app.unsaved);
  CHECK(a.live_pw() == "Home:pw-home2");

  // Home forgotten on the device page, over the hotspot, while the typo from
  // before the restart is still tried first: that try ends at once, and the
  // network left is tried.
  Panel f;
  f.wifi.save_wifi_sta("Cabin", "pw-cabin");
  f.boot();
  f.join();
  f.wifi.save_wifi_sta("Home", "pw-home");
  f.boot();
  f.join();
  f.boot();  // the router is down: nothing joins
  CHECK(f.saved() == "Home,Cabin");
  f.hotspot_save("Home", "typo");
  f.boot();
  CHECK(f.app.unsaved);
  CHECK(f.live_pw() == "Home:typo,Cabin:pw-cabin");
  CHECK(f.nets->forget("Home") == Forgot::STAYS);
  f.run(0);
  CHECK(!f.app.unsaved);
  CHECK(f.live_pw() == "Cabin:pw-cabin");
  f.run(SavedNetworks::PENDING_MS);
  CHECK(!f.app.unsaved);
  CHECK(f.live_pw() == "Cabin:pw-cabin");

  // Another network saved on the hotspot page 30 s into the minute a restart
  // gives a typo: the new try gets its own whole minute, with the typo's
  // saved network forgotten in between and with it still saved.
  for (const bool forgotten : {true, false}) {
    Panel n;
    n.wifi.save_wifi_sta("Home", "pw-home");
    n.boot();
    n.join();
    n.boot();
    n.hotspot_save("Home", "typo");
    n.boot();
    CHECK(n.app.unsaved);
    if (forgotten)
      n.nets->forget("Home");
    n.run(30000);
    n.hotspot_save("Barn", "pw-barn");
    n.run(SavedNetworks::PENDING_MS - 1);
    CHECK(n.app.unsaved);
    CHECK(n.live_pw() == "Barn:pw-barn");
    CHECK(n.nets->hotspot_fix(false).state == wifi_list::TryState::JOINING);
    n.run(1);
    CHECK(!n.app.unsaved);
    CHECK(n.live_pw() == (forgotten ? "Barn:pw-barn" : "Home:pw-home"));
    CHECK(n.nets->hotspot_fix(false).state == wifi_list::TryState::FAILED);
  }

  // A setup from the app that joins in the minute a restart gives a typo of
  // Home: the typo isn't tried again, whether Home was forgotten first or its
  // new password, or the one saved all along, came from the app.
  struct AppSetup {
    bool forgotten;
    const char *ssid, *password, *live;
  };
  for (const AppSetup &setup : {AppSetup{true, "Home", "pw-home2", "Home:pw-home2"},
                                AppSetup{true, "Cabin", "pw-cabin", "Cabin:pw-cabin"},
                                AppSetup{false, "Home", "pw-home2", "Home:pw-home2"},
                                AppSetup{false, "Home", "pw-home", "Home:pw-home"}}) {
    Panel n;
    n.wifi.save_wifi_sta("Home", "pw-home");
    n.boot();
    n.join();
    n.boot();
    n.hotspot_save("Home", "typo");
    n.boot();
    if (setup.forgotten)
      n.nets->forget("Home");
    n.run(10000);
    n.app.send(setup.ssid, setup.password);
    n.online();
    n.app.check_connection();
    n.land();
    n.run(100);
    CHECK(!n.app.unsaved);
    CHECK(n.saved() == setup.ssid);
    CHECK(n.live_pw() == setup.live);
    n.run(SavedNetworks::PENDING_MS);
    CHECK(n.live_pw() == setup.live);
  }

  // Home is the only saved network and is forgotten while its typo is still
  // tried first: no saved network is left to hand back, so the typo stays
  // the one tried, and its try is over a minute later. It can still join.
  Panel o;
  o.wifi.save_wifi_sta("Home", "pw-home");
  o.boot();
  o.join();
  o.boot();
  o.hotspot_save("Home", "typo");
  o.boot();
  CHECK(o.app.unsaved);
  o.nets->forget("Home");
  o.run(SavedNetworks::PENDING_MS - 1);
  CHECK(o.app.unsaved);
  o.run(1);
  CHECK(o.saved().empty());
  CHECK(o.live_pw() == "Home:typo");
  CHECK(!o.app.unsaved);
  o.join();
  CHECK(!o.app.unsaved);
  CHECK(o.saved() == "Home");

  // In the minute a restart tries the typo first, the panel joins a saved
  // network instead. The typo is still first in the live list, so a drop
  // tries it first again: its try lasts the minute.
  Panel s;
  s.wifi.save_wifi_sta("Cabin", "pw-cabin");
  s.boot();
  s.join();
  s.wifi.save_wifi_sta("Home", "pw-home");
  s.boot();
  s.join();
  s.boot();
  s.hotspot_save("Hoem", "pw-home");
  s.boot();
  CHECK(s.live() == "Hoem,Home,Cabin");
  CHECK(s.app.unsaved);
  s.wifi.radio = s.wifi.live[2];  // Cabin answers first
  s.land();
  CHECK(s.wifi.on_air == "Cabin");
  CHECK(s.app.unsaved);
  CHECK(s.live() == "Hoem,Home,Cabin");
  s.run(SavedNetworks::PENDING_MS);
  CHECK(!s.app.unsaved);
  CHECK(s.live() == "Cabin,Home");  // the join put Cabin first

  // A network added on the device page during the hotspot page's minute
  // hands the saved networks back, so the typo's try ends there, not at the
  // minute.
  Panel n;
  n.wifi.save_wifi_sta("Home", "pw-home");
  n.boot();
  n.join();
  n.boot();
  n.hotspot_save("Home", "typo");
  n.run(1000);
  CHECK(n.app.unsaved);
  CHECK(n.nets->add("Cabin", "pw-cabin") == AddResult::ADDED);
  n.run(100);
  CHECK(!n.app.unsaved);
  CHECK(n.live_pw() == "Home:pw-home,Cabin:pw-cabin");
  n.run(SavedNetworks::PENDING_MS);
  CHECK(!n.app.unsaved);
  CHECK(n.live_pw() == "Home:pw-home,Cabin:pw-cabin");

  // In setup after Reset Wi-Fi only the typo is tried after the minute too
  // (the setup window restarts the panel), so its try goes on.
  Panel q;
  q.reset_from_home();
  q.hotspot_save("IoT", "typo");
  q.run(SavedNetworks::PENDING_MS);
  CHECK(q.nets->in_setup());
  CHECK(q.live_pw() == "IoT:typo");
  CHECK(q.app.unsaved);
  q.boot();  // the setup window's restart
  CHECK(!q.nets->in_setup());
  CHECK(q.app.unsaved);  // the typo's minute first, as above
  q.run(SavedNetworks::PENDING_MS);
  CHECK(!q.app.unsaved);
  CHECK(q.live() == "Home");
}

// Two ways the typo from the hotspot page was still tried after its try
// ended, so its wrong password counted against the saved networks.
static void test_hotspot_typo_not_tried_after_its_try() {
  // The app's setup fails 15 s into the hotspot page's minute. It began with
  // the typo live, but handing the list back ends the typo's try, so the
  // panel goes back to Home with the password saved, not to the typo.
  Panel p;
  p.wifi.save_wifi_sta("Home", "pw-home");
  p.boot();
  p.join();
  p.boot();  // the router is down: nothing joins
  p.hotspot_save("Home", "typo");
  p.run(15000);
  CHECK(p.app.unsaved);
  CHECK(p.live_pw() == "Home:typo");
  p.app.send("Hotel", "pw-wrong");
  CHECK(p.wifi.radio.get_ssid().str() == "Hotel");
  p.app.give_up();
  CHECK(!p.app.unsaved);
  CHECK(p.app.failed_ssid() == "Hotel");  // the panel says Didn't join Hotel
  CHECK(p.live_pw() == "Home:pw-home");
  CHECK(p.wifi.radio.get_ssid().str() == "Home");
  CHECK(p.wifi.radio.get_password().str() == "pw-home");
  // The minute's end has nothing left to do.
  p.run(SavedNetworks::PENDING_MS);
  CHECK(!p.app.unsaved);
  CHECK(p.live_pw() == "Home:pw-home");

  // The same after a restart in the typo's minute: the hand-back keeps the
  // typo first for the rest of that minute, so its try goes on, and the
  // panel goes back to it under the gate.
  Panel r;
  r.wifi.save_wifi_sta("Home", "pw-home");
  r.boot();
  r.join();
  r.boot();
  r.hotspot_save("Home", "typo");
  r.boot();
  r.run(15000);
  CHECK(r.app.unsaved);
  r.app.send("Hotel", "pw-wrong");
  r.app.give_up();
  CHECK(r.app.unsaved);
  CHECK(r.app.failed_ssid() == "Hotel");
  CHECK(r.live_pw() == "Home:typo");
  CHECK(r.wifi.radio.get_password().str() == "typo");
  r.run(SavedNetworks::PENDING_MS - 15000);
  CHECK(!r.app.unsaved);
  CHECK(r.app.failed_ssid() == "Home");  // the typo's own end
  CHECK(r.live_pw() == "Home:pw-home");

  // No hotspot page: a failed setup goes back to the network it began on.
  Panel h;
  h.wifi.save_wifi_sta("Home", "pw-home");
  h.boot();
  h.join();
  h.wifi.on_air.clear();
  h.app.send("Hotel", "pw-wrong");
  h.app.give_up();
  CHECK(!h.app.unsaved);
  CHECK(h.wifi.radio.get_ssid().str() == "Home");
  CHECK(h.wifi.radio.get_password().str() == "pw-home");

  // The only saved network was forgotten, then a typo saved on the hotspot
  // page. At the minute no saved network is left to go back to, so the typo
  // stays the one tried. Its try is over all the same, or the panel said
  // Joining for good. It can still join.
  Panel o;
  o.wifi.save_wifi_sta("Home", "pw-home");
  o.boot();
  o.join();
  o.nets->forget("Home");
  o.run(0);
  CHECK(o.saved().empty());
  o.wifi.on_air.clear();  // the router goes down
  o.hotspot_save("Home", "typo");
  CHECK(o.app.unsaved);
  o.run(SavedNetworks::PENDING_MS - 1);
  CHECK(o.app.unsaved);
  o.run(1);
  CHECK(o.saved().empty());
  CHECK(o.live_pw() == "Home:typo");
  CHECK(!o.app.unsaved);
  o.join();
  CHECK(!o.app.unsaved);
  CHECK(o.saved() == "Home");
}

// A failed setup from the app hands the saved list back, and with every
// saved network forgotten there is no list to hand back. The live list goes
// back to the network the panel was on, not the app's failed one: ESPHome
// retries only what the live list holds, so the panel stayed off Wi-Fi after
// its next drop until a restart.
static void test_app_setup_fails_with_nothing_saved() {
  // The only saved network was forgotten on the device page; the panel stays
  // on it.
  Panel p;
  p.wifi.save_wifi_sta("Home", "pw-home");
  p.boot();
  p.join();
  p.nets->forget("Home");
  p.run(0);
  CHECK(p.saved().empty());
  CHECK(p.live_pw() == "Home:pw-home");
  p.app.send("Hotel", "pw-wrong");
  CHECK(p.live_pw() == "Hotel:pw-wrong");
  p.app.give_up();
  CHECK(p.live_pw() == "Home:pw-home");
  CHECK(p.wifi.radio.get_ssid().str() == "Home");
  CHECK(p.wifi.radio.get_password().str() == "pw-home");
  CHECK(p.saved().empty());

  // The same with a typo saved on the hotspot page since, still in its
  // minute: the live list goes back to the typo, under the gate.
  Panel o;
  o.wifi.save_wifi_sta("Home", "pw-home");
  o.boot();
  o.join();
  o.nets->forget("Home");
  o.run(0);
  o.wifi.on_air.clear();  // the router goes down
  o.hotspot_save("Home", "typo");
  o.run(15000);
  CHECK(o.app.unsaved);
  CHECK(o.live_pw() == "Home:typo");
  o.app.send("Hotel", "pw-wrong");
  o.app.give_up();
  CHECK(o.live_pw() == "Home:typo");
  CHECK(o.wifi.radio.get_password().str() == "typo");
  CHECK(o.app.unsaved);
  CHECK(o.saved().empty());

  // With nothing saved, the hotspot page saves a network while the app's
  // setup runs. It is the live list from then on, newer than the network the
  // setup began on, so the app giving up leaves it there, also once the
  // hotspot minute has ended its try.
  Panel c;
  c.wifi.save_wifi_sta("Home", "pw-home");
  c.boot();
  c.join();
  c.nets->forget("Home");
  c.run(0);
  c.wifi.on_air.clear();
  c.app.send("Hotel", "pw-wrong");
  c.hotspot_save("Cabin", "pw-cabin");
  CHECK(c.live_pw() == "Cabin:pw-cabin");
  c.app.give_up();
  CHECK(c.live_pw() == "Cabin:pw-cabin");
  CHECK(c.wifi.radio.get_ssid().str() != "Home");  // no join of Home in its place
  CHECK(c.app.unsaved);
  c.run(SavedNetworks::PENDING_MS);
  CHECK(c.live_pw() == "Cabin:pw-cabin");
  CHECK(!c.app.unsaved);
  CHECK(c.saved().empty());

  // A hotspot Save before the setup began doesn't count: the setup began on
  // it, and goes back to it as the network it began on.
  Panel b;
  b.wifi.save_wifi_sta("Home", "pw-home");
  b.boot();
  b.join();
  b.nets->forget("Home");
  b.run(0);
  b.wifi.on_air.clear();
  b.hotspot_save("Cabin", "pw-cabin");
  b.app.send("Hotel", "pw-wrong");
  b.app.give_up();
  CHECK(b.live_pw() == "Cabin:pw-cabin");
  CHECK(b.wifi.radio.get_ssid().str() == "Cabin");
}

// The app sends a wrong password while ESPHome scans between two tries of the
// network the panel lost, with none selected: get_sta() is blank, as on a new
// panel. The panel still goes back to the network it was last on.
static void test_app_setup_sent_during_a_rescan() {
  Panel p;
  p.wifi.save_wifi_sta("Home", "pw-home");
  p.boot();
  p.join();
  p.wifi.on_air.clear();  // the router goes down
  p.wifi.rescanning = true;
  CHECK(p.wifi.has_sta() && p.wifi.get_sta().get_ssid().empty());
  p.app.send("Hotel", "pw-wrong");
  p.run(30000);
  p.app.give_up();
  CHECK(p.live_pw() == "Home:pw-home");
  CHECK(p.wifi.radio.get_ssid().str() == "Home");
  CHECK(p.wifi.radio.get_password().str() == "pw-home");
  CHECK(p.app.get_improv_state() == improv::STATE_AUTHORIZED);

  // The network it was on was forgotten, so there is no saved list to hand
  // back and that network is the only one it has.
  Panel o;
  o.wifi.save_wifi_sta("Home", "pw-home");
  o.boot();
  o.join();
  o.nets->forget("Home");
  o.run(0);
  o.wifi.on_air.clear();
  o.wifi.rescanning = true;
  o.app.send("Hotel", "pw-wrong");
  o.run(30000);
  o.app.give_up();
  CHECK(o.saved().empty());
  CHECK(o.live_pw() == "Home:pw-home");
  CHECK(o.wifi.radio.get_ssid().str() == "Home");

  // Not on any network since a restart with the router down: the front saved
  // network.
  Panel r;
  r.wifi.save_wifi_sta("Home", "pw-home");
  r.boot();
  r.join();
  r.boot();
  r.wifi.rescanning = true;
  r.app.send("Hotel", "pw-wrong");
  r.app.give_up();
  CHECK(r.live_pw() == "Home:pw-home");
  CHECK(r.wifi.radio.get_ssid().str() == "Home");
}

// A setup from the app that fails after "Reset Wi-Fi" leaves the panel in
// setup with the setup network in memory, and joins nothing: a join, of a
// saved network or of one typed on the hotspot page before, turns Bluetooth
// off before the owner can try again.
static void test_app_setup_fails_after_reset() {
  Panel p;
  p.reset_from_home();
  p.app.send("Hotel", "pw-wrong");
  p.run(30000);
  p.app.give_up();
  CHECK(p.nets->in_setup());
  CHECK(p.wifi.live.size() == 1 && p.live().empty());
  CHECK(p.wifi.radio.get_ssid().str() == "Hotel");  // told nothing since
  CHECK(p.app.get_improv_state() == improv::STATE_AUTHORIZED);

  // A typo on the hotspot page first, then the app.
  Panel t;
  t.reset_from_home();
  t.hotspot_save("IoT", "typo");
  t.run(15000);
  t.app.send("Hotel", "pw-wrong");
  t.run(30000);
  t.app.give_up();
  CHECK(t.nets->in_setup());
  CHECK(t.wifi.live.size() == 1 && t.live().empty());
  CHECK(t.wifi.radio.get_ssid().str() == "Hotel");
  // The next try from the app joins, which ends setup.
  t.app.send("IoT", "pw-iot");
  t.land();
  t.app.check_connection();
  CHECK(!t.nets->in_setup());
  CHECK(t.live_pw() == "IoT:pw-iot,Home:pw-home");

  // Out of setup by a join, a later failed setup goes back to that network.
  t.wifi.on_air.clear();
  t.app.send("Hotel", "pw-wrong");
  t.app.give_up();
  CHECK(t.live() == "IoT,Home");
  CHECK(t.wifi.radio.get_ssid().str() == "IoT");

  // A network typed on the hotspot page while the app's try runs is newer
  // than the app's, so that one stays: still in setup, with it to join.
  Panel d;
  d.reset_from_home();
  d.app.send("Hotel", "pw-wrong");
  d.run(20000);
  d.hotspot_save("Cabin", "pw-cabin");
  d.run(10000);
  d.app.give_up();
  CHECK(d.nets->in_setup());
  CHECK(d.live_pw() == "Cabin:pw-cabin");
  CHECK(d.wifi.radio.get_ssid().str() == "Hotel");  // told nothing since
  CHECK(d.app.get_improv_state() == improv::STATE_AUTHORIZED);
  d.join();
  CHECK(!d.nets->in_setup());
  CHECK(d.live_pw() == "Cabin:pw-cabin,Home:pw-home");

  // It never joins, and the app sends another that fails too: the one typed
  // is then from before that send, and gives way.
  Panel e;
  e.reset_from_home();
  e.app.send("Hotel", "pw-wrong");
  e.run(20000);
  e.hotspot_save("Cabin", "typo");
  e.run(10000);
  e.app.give_up();
  CHECK(e.live_pw() == "Cabin:typo");
  e.app.send("Hotel", "pw-wrong");
  e.run(30000);
  e.app.give_up();
  CHECK(e.nets->in_setup());
  CHECK(e.wifi.live.size() == 1 && e.live().empty());
}

// A failed setup from the app on a new panel: the setup network, which counts
// as a network for ESPHome (has_sta()) and matches none nearby, and no join
// in place of the one under way.
static void test_app_setup_fails_on_a_new_panel() {
  Panel p;
  p.boot();
  p.app.send("Hotel", "pw-wrong");
  p.run(30000);
  p.app.give_up();
  CHECK(p.wifi.has_sta());
  CHECK(p.wifi.live.size() == 1 && p.live().empty());
  CHECK(p.wifi.radio.get_ssid().str() == "Hotel");
  CHECK(p.saved().empty());
  CHECK(p.app.get_improv_state() == improv::STATE_AUTHORIZED);
}

// is_connected() stays true for a moment after the app sends a network, on
// the one the panel had. Nothing is saved until a join of the app's network.
static void test_old_link_is_not_the_app_network() {
  Panel p;
  p.wifi.save_wifi_sta("Home", "pw-home");
  p.boot();
  p.join();
  p.app.send("Hotel", "pw-wrong");
  CHECK(p.wifi.is_connected());
  p.app.check_connection();
  CHECK(p.app.get_improv_state() == improv::STATE_PROVISIONING);
  CHECK(p.wifi.slot.get_ssid().str() == "Home");
  CHECK(p.wifi.slot.get_password().str() == "pw-home");

  // A new password for the network it is on, so the name matches: a typo
  // must not replace the password that works.
  Panel s;
  s.wifi.save_wifi_sta("Home", "pw-home");
  s.boot();
  s.join();
  s.app.send("Home", "typo");
  s.app.check_connection();
  CHECK(s.app.get_improv_state() == improv::STATE_PROVISIONING);
  CHECK(s.wifi.slot.get_password().str() == "pw-home");
  s.wifi.on_air.clear();
  s.run(30000);
  s.app.give_up();
  CHECK(s.live_pw() == "Home:pw-home");
  CHECK(s.wifi.radio.get_password().str() == "pw-home");
  CHECK(s.wifi.slot.get_password().str() == "pw-home");
  // The right one, once it has joined.
  s.app.send("Home", "pw-new");
  s.online();
  s.app.check_connection();
  CHECK(s.app.get_improv_state() == improv::STATE_PROVISIONED);
  CHECK(s.wifi.slot.get_password().str() == "pw-new");

  // Joined since, but another network: one from the hotspot page.
  Panel h;
  h.wifi.save_wifi_sta("Home", "pw-home");
  h.boot();
  h.app.send("Hotel", "pw-wrong");
  h.hotspot_save("Cabin", "pw-cabin");
  h.join();
  h.app.check_connection();
  CHECK(h.app.get_improv_state() == improv::STATE_PROVISIONING);
  CHECK(h.wifi.slot.get_ssid().str() == "Cabin");
  CHECK(h.saved() == "Cabin,Home");
}

// The app sends Home with a typo in the password, and the right one is saved
// on the hotspot page before the app's 30 seconds are up. The panel is on
// Home, so the app's setup is over, but its password is not the one that
// joined and is saved nowhere.
static void test_app_typo_then_hotspot_password() {
  // on_connect comes a pass of the loop after improv_ble's look as a rule; the
  // other order ends the same.
  for (const bool look_first : {true, false}) {
    Panel p;
    p.wifi.save_wifi_sta("Home", "pw-old");
    p.boot();
    p.join();
    p.nets->add("Cabin", "pw-cabin");
    p.run(100);
    p.wifi.on_air.clear();  // the router's password changes
    p.app.send("Home", "typo");
    p.run(10000);
    p.hotspot_save("Home", "pw-new");
    p.wifi.radio = p.wifi.get_sta();
    CHECK(p.wifi.radio.get_password().str() == "pw-new");
    if (look_first) {
      p.online();
      p.app.check_connection();
    }
    p.land();
    p.app.check_connection();
    CHECK(p.app.get_improv_state() == improv::STATE_PROVISIONED);
    CHECK(p.wifi.slot.get_ssid().str() == "Home");
    CHECK(p.wifi.slot.get_password().str() == "pw-new");
    CHECK(p.live_pw() == "Home:pw-new,Cabin:pw-cabin");
    // The next start tries the right one first too.
    p.boot();
    CHECK(p.live_pw() == "Home:pw-new,Cabin:pw-cabin");
  }

  // The same on a new panel, where the hotspot page's network goes into the
  // slot at the join.
  Panel n;
  n.boot();
  n.app.send("Home", "typo");
  n.run(10000);
  n.hotspot_save("Home", "pw-home");
  n.wifi.radio = n.wifi.get_sta();
  n.online();
  n.app.check_connection();
  n.land();
  CHECK(n.app.get_improv_state() == improv::STATE_PROVISIONED);
  CHECK(n.wifi.slot.get_password().str() == "pw-home");
  CHECK(n.live_pw() == "Home:pw-home");
  n.boot();
  CHECK(n.saved() == "Home");
  CHECK(n.live_pw() == "Home:pw-home");

  // The other way around: the app's is right, and its join lands after a typo
  // is saved on the hotspot page. The app's is saved.
  Panel a;
  a.wifi.save_wifi_sta("Home", "pw-old");
  a.boot();
  a.join();
  a.wifi.on_air.clear();
  a.app.send("Home", "pw-new");
  a.hotspot_save("Home", "typo");
  CHECK(a.wifi.radio.get_password().str() == "pw-new");
  a.online();
  a.app.check_connection();
  a.land();
  CHECK(a.wifi.slot.get_password().str() == "pw-new");
  CHECK(a.live_pw() == "Home:pw-new");

  // The longest password, 64 characters, leaves the driver's copy with no
  // terminator. It is the app's, and one that differs in its last character
  // is not.
  const std::string key(63, 'a');
  for (const char last : {'a', 'b'}) {
    Panel k;
    k.boot();
    k.app.send("Home", (key + 'a').c_str());
    k.wifi.radio.set_password(key + last);
    k.online();
    k.app.check_connection();
    CHECK(k.app.get_improv_state() == improv::STATE_PROVISIONED);
    CHECK(k.wifi.slot.get_password().str() == (last == 'a' ? key + 'a' : ""));
  }

  // The driver can't say which password it used: the app's is saved, as
  // nothing shows the join wasn't its own.
  Panel d;
  d.boot();
  d.app.send("Home", "pw-home");
  d.online();
  get_config_fails = true;
  d.app.check_connection();
  get_config_fails = false;
  CHECK(d.wifi.slot.get_password().str() == "pw-home");
}

// The app sends a network that doesn't join, and one saved on the hotspot
// page meanwhile does. The app's 30 seconds then run out on a working panel,
// which stays on the network it joined: in an outage, in setup after "Reset
// Wi-Fi" and on a new panel.
static void test_hotspot_join_outlives_the_app_setup() {
  Panel p;
  p.wifi.save_wifi_sta("Home", "pw-home");
  p.boot();
  p.join();
  p.wifi.on_air.clear();  // the router goes down
  p.app.send("Hotel", "pw-wrong");
  p.run(10000);
  p.hotspot_save("Cabin", "pw-cabin");
  p.join();
  p.run(20000);
  const std::string live = p.live_pw();
  p.app.give_up();
  CHECK(p.wifi.radio.get_ssid().str() == "Cabin");  // no join of Home on the working link
  CHECK(p.wifi.on_air == "Cabin");
  CHECK(p.wifi.disconnects == 0);
  CHECK(p.live_pw() == live);
  CHECK(p.wifi.get_sta().get_ssid().str() == "Cabin");
  CHECK(p.live() == "Cabin,Home");  // both are tried at the next drop
  CHECK(p.saved() == "Cabin,Home");
  // Over, so nothing goes on waiting for it.
  CHECK(p.app.get_improv_state() == improv::STATE_PROVISIONED);

  // In setup after "Reset Wi-Fi", and on a new panel: not back to the setup
  // network, with no name, which is all the next drop would then try.
  for (const bool reset : {true, false}) {
    Panel s;
    if (reset)
      s.reset_from_home();
    else
      s.boot();
    s.app.send("Hotel", "pw-wrong");
    s.run(10000);
    s.hotspot_save("Cabin", "pw-cabin");
    s.join();
    s.run(20000);
    s.app.give_up();
    CHECK(s.wifi.on_air == "Cabin");
    CHECK(s.wifi.get_sta().get_ssid().str() == "Cabin");
    CHECK(s.wifi.get_sta().get_password().str() == "pw-cabin");
    CHECK(s.saved() == (reset ? "Cabin,Home" : "Cabin"));
    CHECK(s.live() == s.saved());
  }

  // The link from before the send can still read as connected: no join since,
  // so the app's try did fail and the panel goes back.
  Panel o;
  o.wifi.save_wifi_sta("Home", "pw-home");
  o.boot();
  o.join();
  o.app.send("Hotel", "pw-wrong");
  CHECK(o.wifi.is_connected());
  o.app.give_up();
  CHECK(o.wifi.radio.get_ssid().str() == "Home");
  CHECK(o.app.get_improv_state() == improv::STATE_AUTHORIZED);

  // Joined, then lost again before the 30 seconds ran out: off Wi-Fi, so
  // every saved network is tried.
  Panel l;
  l.wifi.save_wifi_sta("Home", "pw-home");
  l.boot();
  l.join();
  l.wifi.on_air.clear();
  l.app.send("Hotel", "pw-wrong");
  l.hotspot_save("Cabin", "pw-cabin");
  l.join();
  l.wifi.on_air.clear();
  l.app.give_up();
  CHECK(l.live() == "Cabin,Home");
}

// The app sends a wrong password in an outage, and the right network is typed
// on the hotspot page before the app's 30 seconds run out. The panel goes on
// with the one typed for the rest of its minute, where it went back to the
// saved networks and the page said Couldn't join.
static void test_hotspot_save_outlives_the_apps_try_in_an_outage() {
  auto outage = [](Panel &p) {
    p.wifi.save_wifi_sta("Home", "pw-home");
    p.boot();
    p.join();
    p.wifi.on_air.clear();
    p.app.send("Hotel", "pw-wrong");
    p.run(20000);
  };
  Panel p;
  outage(p);
  p.hotspot_save("Cabin", "pw-cabin");
  p.run(10000);
  p.app.give_up();
  CHECK(p.nets->hotspot_fix(false).state == wifi_list::TryState::JOINING);
  CHECK(p.live_pw() == "Cabin:pw-cabin");
  CHECK(p.wifi.radio.get_ssid().str() != "Home");  // no join of Home in its place
  CHECK(p.app.unsaved);
  p.join();
  CHECK(p.saved() == "Cabin,Home");
  CHECK(p.live() == "Cabin,Home");
  p.run(SavedNetworks::PENDING_MS);
  CHECK(p.wifi.on_air == "Cabin");
  CHECK(p.live() == "Cabin,Home");

  // One that never joins has its minute from the Save, and then every saved
  // network is tried again.
  Panel t;
  outage(t);
  t.hotspot_save("Cabin", "typo");
  t.run(10000);
  t.app.give_up();
  t.run(SavedNetworks::PENDING_MS - 10000 - 1);
  CHECK(t.live_pw() == "Cabin:typo");
  t.run(1);
  CHECK(t.nets->hotspot_fix(false).state == wifi_list::TryState::FAILED);
  CHECK(t.live_pw() == "Home:pw-home");
  CHECK(!t.app.unsaved);
  CHECK(t.app.failed_ssid() == "Cabin");

  // The router turned its password down twice while the app's try ran: that
  // one is over, and the panel goes back at once.
  Panel w;
  outage(w);
  w.hotspot_save("Cabin", "typo");
  w.wifi.radio = w.wifi.get_sta();  // ESPHome's own next try
  w.nets->note_password_refused();
  w.nets->note_password_refused();
  w.run(5000);
  w.app.give_up();
  CHECK(w.nets->hotspot_fix(false).state == wifi_list::TryState::FAILED);
  CHECK(w.live_pw() == "Home:pw-home");
  CHECK(w.wifi.radio.get_ssid().str() == "Home");

  // Turned down once, which a router starting up does to the right password
  // too: the next join comes at once, as after any Save, not when ESPHome's
  // wait between two joins is over, which is after the app's try.
  Panel g;
  outage(g);
  g.hotspot_save("Cabin", "pw-cabin");
  g.wifi.radio = g.wifi.get_sta();
  g.wifi.set_sta(wifi::WiFiAP{});  // ESPHome between two tries
  g.wifi.no_wait = false;
  g.nets->note_password_refused();
  g.run(0);
  CHECK(g.app.get_improv_state() == improv::STATE_PROVISIONING);
  CHECK(g.wifi.no_wait);
  CHECK(g.live_pw() == "Cabin:pw-cabin");
  // The end of the app's try leaves that join alone.
  g.run(5000);
  g.wifi.no_wait = false;
  g.app.give_up();
  g.run(0);
  CHECK(!g.wifi.no_wait);
  CHECK(g.nets->hotspot_fix(false).state == wifi_list::TryState::JOINING);
  CHECK(g.live_pw() == "Cabin:pw-cabin");
  CHECK(g.wifi.radio.get_ssid().str() == "Cabin");
  g.join();
  CHECK(g.saved() == "Cabin,Home");

  // The same for the one access point its first join was held to not answering.
  Panel s;
  outage(s);
  radio_mode = WIFI_MODE_APSTA;
  radio_channel = 1;
  s.wifi.results = {{"Cabin", -50, 1, 1}, {"Cabin", -60, 11, 11}};
  s.nets->note_hotspot_phones(1);
  s.hotspot_save("Cabin", "pw-cabin");
  wifi_sta_config_t sta{};
  strncpy(reinterpret_cast<char *>(sta.ssid), "Cabin", sizeof(sta.ssid));
  s.nets->pin_hotspot_try(&sta);
  CHECK(sta.bssid_set);
  s.wifi.set_sta(wifi::WiFiAP{});
  s.nets->note_join_failed();
  s.run(0);
  CHECK(s.live_pw() == "Cabin:pw-cabin");

  // A wrong password, with a phone on the hotspot: each join is held to one
  // access point, and the driver's two notes come for each refusal. The
  // second refusal asks for no third join, and the try ends with the app's.
  Panel r;
  outage(r);
  r.wifi.results = {{"Cabin", -50, 1, 1}};
  r.nets->note_hotspot_phones(1);
  r.hotspot_save("Cabin", "typo");
  auto refused_there = [&r]() {
    wifi_sta_config_t held{};
    strncpy(reinterpret_cast<char *>(held.ssid), "Cabin", sizeof(held.ssid));
    r.nets->pin_hotspot_try(&held);
    CHECK(held.bssid_set);
    r.wifi.radio = r.wifi.get_sta();
    r.wifi.set_sta(wifi::WiFiAP{});
    r.wifi.no_wait = false;
    r.nets->note_join_failed();
    r.nets->note_password_refused();
    r.run(0);
  };
  refused_there();
  CHECK(r.wifi.no_wait);
  CHECK(r.live_pw() == "Cabin:typo");
  refused_there();
  CHECK(!r.wifi.no_wait);
  CHECK(r.live_pw() == ":");
  CHECK(r.nets->hotspot_fix(false).state == wifi_list::TryState::JOINING);
  r.app.give_up();
  CHECK(r.nets->hotspot_fix(false).state == wifi_list::TryState::FAILED);
  CHECK(r.live_pw() == "Home:pw-home");

  // Saved before the app's send, the app's network is the one being tried. A
  // refusal of the typed one that the loop gets to after the send leaves it
  // there.
  Panel b;
  b.wifi.save_wifi_sta("Home", "pw-home");
  b.boot();
  b.join();
  b.wifi.on_air.clear();
  b.hotspot_save("Cabin", "pw-cabin");
  b.wifi.radio = b.wifi.get_sta();
  b.nets->note_password_refused();
  b.app.send("Hotel", "pw-wrong");
  b.run(0);
  CHECK(b.live_pw() == "Hotel:pw-wrong");

  // Typed, and then a saved network forgotten, which hands the list back and
  // ends the try: the panel goes back to the ones left.
  Panel f;
  f.wifi.save_wifi_sta("Cafe", "pw-cafe");
  f.boot();
  f.join();
  outage(f);
  CHECK(f.saved() == "Home,Cafe");
  f.hotspot_save("Cabin", "pw-cabin");
  f.nets->forget("Home");
  f.run(10000);
  f.app.give_up();
  CHECK(f.live_pw() == "Cafe:pw-cafe");
  CHECK(!f.app.unsaved);
}

// Save on the hotspot page with no network picked, or with more than a
// network name or password can hold, saves nothing. A blank name with no
// BSSID matches any open network in range (WiFiScanResult::matches()), so a
// new panel joined a stranger's Wi-Fi.
static void test_hotspot_save_needs_a_network() {
  Panel p;
  p.boot();
  CHECK(!p.hotspot_save("", ""));
  CHECK(!p.hotspot_save("", "pw"));
  CHECK(p.wifi.live.empty());
  CHECK(p.wifi.slot.get_ssid().empty() && p.wifi.slot.get_password().empty());

  Panel q;
  q.wifi.save_wifi_sta("Home", "pw-home");
  q.boot();
  const std::string name32(32, 'n'), pw64(64, 'p');
  CHECK(!q.hotspot_save("", ""));
  CHECK(!q.hotspot_save((name32 + "n").c_str(), "pw"));
  CHECK(!q.hotspot_save("Cabin", (pw64 + "p").c_str()));
  CHECK(q.live_pw() == "Home:pw-home");
  CHECK(q.wifi.slot.get_ssid().str() == "Home");
  // The longest of each is saved.
  CHECK(q.hotspot_save(name32.c_str(), pw64.c_str()));
  CHECK(q.live_pw() == name32 + ":" + pw64);
}

// Switch now to a saved network that isn't answering, with others saved out
// of range. At SWITCH_MS the panel goes back to the network it was on, alone:
// with the whole list ESPHome first tried every saved network its scan had
// not shown, as hidden ones, and the panel restarted before it got home
// (bench, 2026-12-15). Once home, the whole list is back for the next drop,
// and the page can still say which network failed.
static void test_failed_switch_goes_home() {
  Panel p;
  five_saved(p);
  CHECK(p.wifi.on_air == "Home");
  CHECK(p.nets->switch_to("Library"));
  p.run(1000);
  CHECK(p.wifi.disconnects == 1);
  CHECK(p.live() == "Library");
  // Library never answers. The radio is on no network, so nothing is
  // dropped: ESPHome's own try at Library fails by itself, where a
  // disconnect made it wait out its 46 s connect timeout.
  p.run(SavedNetworks::SWITCH_MS);
  CHECK(!p.nets->switching());
  CHECK(p.wifi.disconnects == 1);
  CHECK(p.live_pw() == "Home:pw-Home");
  CHECK(p.nets->switch_failed() == "Library");
  // Nothing else widens it meanwhile: a failed setup from the app, a
  // network from the slot or the hotspot page giving up (reapply()), or
  // forgetting another network that rewrites ESPHome's slot.
  p.nets->reapply();
  p.run(100);
  CHECK(p.live() == "Home");
  CHECK(p.nets->forget("Cabin") == Forgot::STAYS);
  p.run(100);
  CHECK(p.live() == "Home");
  // A network added meanwhile is saved but doesn't widen the live list.
  CHECK(p.nets->add("Hotel", "pw-hotel") == AddResult::ADDED);
  p.run(100);
  CHECK(p.live() == "Home");
  p.join();
  CHECK(p.wifi.on_air == "Home");
  CHECK(p.live() == "Home,Hotel,iPhone,Library,Friend");
  CHECK(p.saved() == "Home,Hotel,iPhone,Library,Friend");
  CHECK(p.nets->switch_failed() == "Library");
  // Nothing more happens at the fallback's deadline.
  p.run(SavedNetworks::FALLBACK_MS);
  CHECK(p.wifi.disconnects == 1);
  CHECK(p.live() == "Home,Hotel,iPhone,Library,Friend");
}

// A panel left on its network for weeks scans when the Add network form
// opens and maybe never again, and millis() comes round every 49.7 days. The
// scan and a failed switch are forgotten once their time is up, so they
// don't read as new when millis() reaches their stamps again. The stamps
// here sit just before the wrap, and setting the clock back to just after a
// stamp is the same 32-bit millis() as 49.7 days later.
static size_t nearby(Panel &p) {
  size_t n = 0;
  p.nets->each_nearby([&](const saved_networks::Nearby &) { n++; });
  return n;
}

// The Add network form opens: the page asks for a scan, and this is what the
// panel finds.
static void form_scan(Panel &p, const wifi::wifi_scan_vector_t<wifi::WiFiScanResult> &found) {
  p.nets->scan();
  p.run(0);
  p.nets->on_wifi_scan_results(found);
}

static bool seen(Panel &p, const char *ssid) {
  for (const auto &e : p.nets->list())
    if (e.ssid == ssid)
      return e.seen;
  return false;
}

// To 0xFFFF0000, a minute or so before millis() comes round, in steps the
// timers can follow.
static void near_the_wrap(Panel &p) {
  while (fake_clock::now_ms < 0xFFFF0000u)
    p.nets->run_until(fake_clock::now_ms + std::min<uint32_t>(0x40000000u, 0xFFFF0000u - fake_clock::now_ms));
}

static void test_old_scan_at_the_wrap() {
  Panel p;
  five_saved(p);
  near_the_wrap(p);
  const uint32_t at = fake_clock::now_ms;
  form_scan(p, {wifi::WiFiScanResult("Library", -60), wifi::WiFiScanResult("Cafe", -70)});
  CHECK(nearby(p) == 2);
  CHECK(seen(p, "Library"));
  CHECK(!seen(p, "Cabin"));
  p.run(SavedNetworks::SEEN_MS - 1);  // across the wrap
  CHECK(nearby(p) == 2);
  p.run(1);
  CHECK(nearby(p) == 0);
  CHECK(!seen(p, "Library"));
  // 49.7 days on, a minute after the scan's millis() comes round again.
  fake_clock::now_ms = at + 60000u;
  CHECK(nearby(p) == 0);
  CHECK(!seen(p, "Library"));
  // A new scan counts as usual.
  form_scan(p, {wifi::WiFiScanResult("Cabin", -50)});
  CHECK(nearby(p) == 1);
  CHECK(seen(p, "Cabin"));
}

// The list of networks nearby takes memory only from a scan someone may be
// waiting for until SEEN_MS after the last one.
static void test_scan_list_only_while_needed() {
  Panel p;
  five_saved(p);
  p.run(SavedNetworks::SEEN_MS);  // whatever the boot's scans left
  const size_t none = fake_psram::in_use;
  // 24 names of 33 bytes, a signal and a flag each.
  const size_t list = 24 * 35;

  // ESPHome's own scan while connected: nobody asked.
  p.nets->on_wifi_scan_results({wifi::WiFiScanResult("Library", -60)});
  CHECK(fake_psram::in_use == none);
  CHECK(nearby(p) == 0);

  form_scan(p, {wifi::WiFiScanResult("Library", -60), wifi::WiFiScanResult("Cafe", -70)});
  CHECK(!p.nets->scanning());
  CHECK(fake_psram::in_use == none + list);
  CHECK(nearby(p) == 2);
  // One of ESPHome's own meanwhile, which holds the saved networks only,
  // leaves the form's list alone.
  p.nets->on_wifi_scan_results({wifi::WiFiScanResult("Library", -60)});
  CHECK(nearby(p) == 2);
  // Look again a minute later: the same memory, and two minutes from now.
  p.run(60000);
  form_scan(p, {wifi::WiFiScanResult("Cafe", -70)});
  CHECK(fake_psram::in_use == none + list);
  p.run(SavedNetworks::SEEN_MS - 1);
  CHECK(nearby(p) == 1);
  p.run(1);
  CHECK(nearby(p) == 0);
  CHECK(fake_psram::in_use == none);

  // A scan that finds nothing reaches no listener: the list goes at once.
  form_scan(p, {wifi::WiFiScanResult("Cafe", -70)});
  p.nets->scan();
  p.run(0);
  CHECK(p.nets->scanning());
  p.run(10000);
  CHECK(!p.nets->scanning());
  CHECK(nearby(p) == 0);
  CHECK(fake_psram::in_use == none);

  // Off Wi-Fi every scan counts, for someone on the panel's hotspot, and
  // they share one list.
  p.wifi.on_air.clear();
  p.nets->on_wifi_scan_results({wifi::WiFiScanResult("Neighbor", -40)});
  p.nets->on_wifi_scan_results({wifi::WiFiScanResult("Neighbor", -40), wifi::WiFiScanResult("Cabin", -50)});
  CHECK(nearby(p) == 2);
  CHECK(seen(p, "Cabin"));
  CHECK(fake_psram::in_use == none + list);
  p.run(SavedNetworks::SEEN_MS);
  CHECK(fake_psram::in_use == none);

  // No memory for it: an empty list, and the next scan has it again.
  fake_psram::full = true;
  p.nets->on_wifi_scan_results({wifi::WiFiScanResult("Neighbor", -40)});
  CHECK(nearby(p) == 0);
  CHECK(!seen(p, "Cabin"));
  fake_psram::full = false;
  p.nets->on_wifi_scan_results({wifi::WiFiScanResult("Neighbor", -40)});
  CHECK(nearby(p) == 1);
}

// A crowded building: the 24 strongest names, each once, in order.
static void test_scan_list_full() {
  Panel p;
  five_saved(p);
  wifi::wifi_scan_vector_t<wifi::WiFiScanResult> found;
  for (int i = 0; i < 40; i++)  // Net00 at -90 up to Net39 at -51
    found.push_back(wifi::WiFiScanResult("Net" + std::to_string(i / 10) + std::to_string(i % 10), -90 + i));
  found.push_back(wifi::WiFiScanResult("Net20", -30));  // a second access point
  form_scan(p, found);
  std::string got;
  p.nets->each_nearby([&](const saved_networks::Nearby &n) { got += n.ssid + 3 + std::string(" "); });
  CHECK(got == "20 39 38 37 36 35 34 33 32 31 30 29 28 27 26 25 24 23 22 21 19 18 17 16 ");
}

// The device page's requests come in on another task. One reading the list
// over and over never sees it half filled or freed under it; the build with
// the address sanitizer stops at the first read of freed memory.
static void test_scan_list_read_while_it_goes() {
  Panel p;
  five_saved(p);
  wifi::wifi_scan_vector_t<wifi::WiFiScanResult> found;
  for (int i = 0; i < 24; i++)
    found.push_back(wifi::WiFiScanResult("A network with a long name " + std::to_string(10 + i), -40 - i));
  std::atomic<bool> stop{false};
  std::atomic<int> full{0}, empty{0}, wrong{0};
  std::thread page([&]() {
    while (!stop) {
      size_t n = 0;
      p.nets->each_nearby([&](const saved_networks::Nearby &x) {
        if (x.rssi != -40 - (int) n || strncmp(x.ssid, "A network with a long name ", 27) != 0)
          wrong++;
        n++;
      });
      p.nets->list();
      (n == 24 ? full : n == 0 ? empty : wrong)++;
    }
  });
  // Until the page has read both a full list and none 100 times over at
  // least 500 lists made and freed.
  for (int made = 0; made < 500 || full < 100 || empty < 100; made++) {
    form_scan(p, found);
    std::this_thread::yield();
    p.run(SavedNetworks::SEEN_MS);
    std::this_thread::yield();
  }
  stop = true;
  page.join();
  CHECK(wrong == 0);
}

static void test_old_failed_switch_at_the_wrap() {
  Panel p;
  five_saved(p);
  near_the_wrap(p);
  CHECK(p.nets->switch_to("Library"));
  p.run(1000);
  p.run(SavedNetworks::SWITCH_MS);
  CHECK(!p.nets->switching());
  CHECK(p.nets->switch_failed() == "Library");
  const uint32_t at = p.nets->switch_failed_ms();
  CHECK(at != 0);
  p.join();  // back on Home
  p.run(SavedNetworks::FAILED_MS);
  CHECK(p.nets->switch_failed().empty());
  CHECK(p.nets->switch_failed_ms() == 0);  // firmware/pages/boot.yaml reads it against millis()
  // 49.7 days on, a second after the failure's millis() comes round again.
  fake_clock::now_ms = at + 1000u;
  CHECK(p.nets->switch_failed().empty());
  CHECK(p.nets->switch_failed_ms() == 0);
}

// The same, with Home gone at that moment too: after FALLBACK_MS every saved
// network is tried again, and whichever joins brings the list back as usual.
static void test_failed_switch_home_gone() {
  Panel p;
  five_saved(p);
  CHECK(p.nets->switch_to("Library"));
  p.run(1000);
  p.run(SavedNetworks::SWITCH_MS);
  CHECK(p.live() == "Home");
  p.run(SavedNetworks::FALLBACK_MS);
  CHECK(p.live() == "Home,iPhone,Library,Friend,Cabin");
  CHECK(p.wifi.disconnects == 1);
  // ESPHome joins iPhone: it goes to the front.
  p.wifi.radio = p.wifi.live[1];
  p.land();
  CHECK(p.wifi.on_air == "iPhone");
  CHECK(p.saved() == "iPhone,Home,Library,Friend,Cabin");
}

// The switch's network joins after all, late: it is what the panel is on, it
// goes to the front, and the page no longer says it failed.
static void test_failed_switch_joins_late() {
  Panel p;
  five_saved(p);
  CHECK(p.nets->switch_to("Library"));
  p.run(1000);
  const wifi::WiFiAP library = p.wifi.get_sta();
  p.run(SavedNetworks::SWITCH_MS);
  CHECK(p.live() == "Home");
  p.wifi.radio = library;
  p.land();
  CHECK(p.wifi.on_air == "Library");
  CHECK(p.nets->switch_failed().empty());
  CHECK(p.saved() == "Library,Home,iPhone,Friend,Cabin");
  CHECK(p.live() == "Library,Home,iPhone,Friend,Cabin");
}

// On the switch's network at the deadline but with no address, through the
// grace too: that link is dropped, and the panel goes back home alone.
static void test_failed_switch_drops_a_link() {
  Panel p;
  five_saved(p);
  CHECK(p.nets->switch_to("Library"));
  p.run(1000);
  p.wifi.on_air = "Library";  // associated, no address yet
  p.run(SavedNetworks::SWITCH_MS);
  CHECK(p.nets->switching());
  CHECK(p.wifi.disconnects == 1);
  p.run(SavedNetworks::SWITCH_GRACE_MS);
  CHECK(!p.nets->switching());
  CHECK(p.wifi.disconnects == 2);
  CHECK(p.live() == "Home");
  CHECK(p.nets->switch_failed() == "Library");
}

// Forgetting the network a failed switch is going back to ends the
// fallback: every network left is tried, and it isn't saved again.
static void test_forget_during_fallback() {
  Panel p;
  five_saved(p);
  CHECK(p.nets->switch_to("Library"));
  p.run(1000);
  p.run(SavedNetworks::SWITCH_MS);
  CHECK(p.live() == "Home");
  // The device page has no network to talk to the panel on here, but the
  // app's Bluetooth link does, so Forget can still come in.
  p.nets->forget("Home");
  p.run(100);
  CHECK(p.saved() == "iPhone,Library,Friend,Cabin");
  CHECK(p.live() == "iPhone,Library,Friend,Cabin");
  p.run(SavedNetworks::FALLBACK_MS);
  CHECK(p.live() == "iPhone,Library,Friend,Cabin");
}

// switch_to() couldn't read the network the panel was on from the driver:
// at the deadline every saved network is tried, as before the fallback.
static void test_failed_switch_unknown_home() {
  Panel p;
  five_saved(p);
  p.wifi.radio.set_ssid("Elsewhere");  // the driver's config doesn't match
  CHECK(p.nets->switch_to("Library"));
  p.run(1000);
  p.run(SavedNetworks::SWITCH_MS);
  CHECK(!p.nets->switching());
  CHECK(p.live() == "Home,iPhone,Library,Friend,Cabin");
  CHECK(p.nets->switch_failed() == "Library");
}

// A failed switch while the router went down too, and the owner sends a
// network from the app before FALLBACK_MS are up: Bluetooth comes back 30 s
// after the drop. The app's setup has the live list until it ends, as with a
// network from the slot or the hotspot page, so the fallback's deadline
// doesn't hand ESPHome the saved list, which doesn't have the app's network.
// The fallback is over: the app's network joins and goes to the front.
static void test_app_setup_during_fallback() {
  Panel p;
  five_saved(p);
  CHECK(p.nets->switch_to("Library"));
  p.run(1000);
  p.run(SavedNetworks::SWITCH_MS);
  CHECK(p.live() == "Home");
  p.wifi.on_air.clear();  // Home's router is down
  p.run(15000);
  p.app.send("Hotel", "pw-hotel");
  CHECK(p.live() == "Hotel");
  p.run(SavedNetworks::FALLBACK_MS);
  CHECK(p.live_pw() == "Hotel:pw-hotel");
  // ESPHome's next try is Hotel, and it joins.
  p.join();
  p.app.check_connection();
  CHECK(p.wifi.on_air == "Hotel");
  CHECK(p.saved() == "Hotel,Home,iPhone,Library,Friend");
  CHECK(p.nets->switch_failed() == "Library");
}

// The same, and the app's network doesn't join either: improv_ble gives up
// 30 s after the send and every saved network is tried, not the one the
// panel was on alone, as the fallback's deadline has passed.
static void test_app_setup_fails_during_fallback() {
  Panel p;
  five_saved(p);
  CHECK(p.nets->switch_to("Library"));
  p.run(1000);
  p.run(SavedNetworks::SWITCH_MS);
  p.wifi.on_air.clear();
  p.run(15000);
  p.app.send("Hotel", "pw-wrong");
  p.run(SavedNetworks::FALLBACK_MS);
  CHECK(p.live() == "Hotel");
  p.run(30000 - SavedNetworks::FALLBACK_MS);
  p.app.give_up();
  CHECK(p.live() == "Home,iPhone,Library,Friend,Cabin");
  CHECK(p.saved() == "Home,iPhone,Library,Friend,Cabin");
  // Home's router is back.
  p.wifi.radio = p.wifi.live[0];
  p.land();
  CHECK(p.wifi.on_air == "Home");
  CHECK(p.live() == "Home,iPhone,Library,Friend,Cabin");
}

// A setup from the app sent during a switch to a network that doesn't answer
// began on the switch's target, and fails a second into the fallback that
// follows (improv's 30 s against SWITCH_MS). The live list stays the network
// the panel was on, not the target that just failed, until the fallback ends.
static void test_app_setup_from_a_switch_fails_in_its_fallback() {
  Panel p;
  five_saved(p);
  CHECK(p.nets->switch_to("Library"));
  p.run(1000);
  p.wifi.on_air.clear();
  p.app.send("Hotel", "pw-wrong");
  CHECK(p.live() == "Hotel");
  p.run(SavedNetworks::SWITCH_MS);
  CHECK(p.nets->switch_failed() == "Library");
  CHECK(p.live_pw() == "Home:pw-Home");
  p.app.give_up();
  CHECK(p.live_pw() == "Home:pw-Home");
  // The fallback's end hands the whole list over.
  p.run(SavedNetworks::FALLBACK_MS);
  CHECK(p.live() == "Home,iPhone,Library,Friend,Cabin");
}

// Off Wi-Fi, each scan tells improv_ble whether one of the saved networks was
// in it, half of why the Bluetooth advert says the panel can't get back on
// (lost_reason.h). On Wi-Fi it says nothing.
static void test_scans_tell_the_advert() {
  Panel p;
  five_saved(p);
  p.boot();  // the router is down: nothing joins
  CHECK(!p.wifi.is_connected());
  p.nets->on_wifi_scan_results({wifi::WiFiScanResult("Neighbor", -40), wifi::WiFiScanResult("Library", -70)});
  CHECK(p.app.scans_seen == 1);
  CHECK(p.app.scans_not_seen == 0);
  // Only other people's networks, and a name that only starts like a saved
  // one.
  p.nets->on_wifi_scan_results({wifi::WiFiScanResult("Neighbor", -40), wifi::WiFiScanResult("Home 5G", -45)});
  CHECK(p.app.scans_seen == 1);
  CHECK(p.app.scans_not_seen == 1);
  p.nets->on_wifi_scan_results({});
  CHECK(p.app.scans_not_seen == 2);
  // A network that hides its name could be a saved one: the scan says so,
  // and lost_reason.h decides. A saved name in the scan beats it.
  p.nets->on_wifi_scan_results({wifi::WiFiScanResult("", -40), wifi::WiFiScanResult("Neighbor", -60)});
  CHECK(p.app.scans_only_hidden == 1);
  CHECK(p.app.scans_seen == 1);
  CHECK(p.app.scans_not_seen == 2);
  p.nets->on_wifi_scan_results({wifi::WiFiScanResult("", -40), wifi::WiFiScanResult("Cabin", -60)});
  CHECK(p.app.scans_seen == 2);
  CHECK(p.app.scans_only_hidden == 1);
  CHECK(p.app.scans_not_seen == 2);
  p.join();
  CHECK(p.wifi.is_connected());
  p.nets->on_wifi_scan_results({wifi::WiFiScanResult("Neighbor", -40)});
  p.nets->on_wifi_scan_results({wifi::WiFiScanResult("Home", -40)});
  p.nets->on_wifi_scan_results({wifi::WiFiScanResult("", -40)});
  CHECK(p.app.scans_seen == 2);
  CHECK(p.app.scans_not_seen == 2);
  CHECK(p.app.scans_only_hidden == 1);

  // A scan of its own (the device page's list) asks for networks that hide
  // their name too, as the Wi-Fi component's own scans do: if the panel
  // drops before the results land they reach the advert, and a hidden saved
  // network left out of them read as out of range.
  const int started = scans_started;
  last_scan_config = {};
  p.nets->scan();
  p.run(0);
  CHECK(scans_started == started + 1);
  CHECK(last_scan_config.show_hidden);
}

// What the setup hotspot asks for: the password handed to the Wi-Fi
// component, which is also the one the screen shows. Blank for an open one.
static std::string hotspot_key(Panel &p) {
  CHECK(p.wifi.ap.get_password().str() == p.nets->hotspot_password());
  return p.nets->hotspot_password();
}

static bool in_flash(const std::string &text) {
  for (const auto &b : fake_flash::blobs)
    if (b.second.find(text) != std::string::npos)
      return true;
  return false;
}

// Each outage has its own hotspot password, and none of them is in flash.
static void test_hotspot_password_each_outage() {
  Panel p;
  p.wifi.save_wifi_sta("Home", "pw-home");
  p.boot();
  p.join();
  CHECK(in_flash("pw-home"));  // in_flash() does find a saved password

  // Two outages in one boot: the password changes at the join between them,
  // and stays put during each.
  p.wifi.on_air.clear();
  const std::string first = hotspot_key(p);
  CHECK(first.size() == 8);
  p.run(10 * 60000);
  CHECK(hotspot_key(p) == first);
  p.join();
  p.wifi.on_air.clear();
  const std::string second = hotspot_key(p);
  CHECK(second.size() == 8);
  CHECK(second != first);

  // A restart in the outage makes another: nothing was kept to load.
  p.boot();
  const std::string third = hotspot_key(p);
  CHECK(third.size() == 8);
  CHECK(third != first && third != second);

  // A typo on the hotspot page doesn't change the one the phone joined with.
  CHECK(p.hotspot_save("Cabin", "typo"));
  p.run(2 * 60000);
  CHECK(hotspot_key(p) == third);

  CHECK(!in_flash(first));
  CHECK(!in_flash(second));
  CHECK(!in_flash(third));
}

// A new panel gets a wrong password on its hotspot page, and the owner
// unplugs it. It was never on that network, so it starts as a new panel
// again: nothing saved, nothing to join, its hotspot open for setup. The
// right password is saved once it joins, and from then on every start has a
// network to get back on.
static void test_new_panel_hotspot_typo_then_unplug() {
  Panel p;
  p.boot();
  CHECK(p.hotspot_save("Home", "typo"));
  CHECK(p.live_pw() == "Home:typo");
  CHECK(p.wifi.no_wait);
  p.run(10 * 60000);
  CHECK(p.live_pw() == "Home:typo");
  p.boot();
  CHECK(p.saved().empty());
  CHECK(p.wifi.live.empty());
  CHECK(hotspot_key(p).empty());

  CHECK(p.hotspot_save("Home", "typo"));
  CHECK(p.hotspot_save("Home", "pw-home"));
  p.join();
  CHECK(p.saved() == "Home");
  CHECK(p.live_pw() == "Home:pw-home");
  CHECK(p.wifi.slot.get_ssid().str() == "Home");
  CHECK(p.wifi.slot.get_password().str() == "pw-home");
  p.boot();
  CHECK(p.live_pw() == "Home:pw-home");
  CHECK(hotspot_key(p).size() == 8);
  // Set up now: a typo in an outage goes into the slot as before, for the
  // next start to try first with Home behind it.
  p.hotspot_save("Cabin", "typo");
  CHECK(p.wifi.slot.get_ssid().str() == "Cabin");
  p.boot();
  CHECK(p.live() == "Cabin,Home");
  CHECK(hotspot_key(p).size() == 8);

  // The app sets it up on another network after the typo.
  Panel a;
  a.boot();
  a.hotspot_save("Hoem", "pw-home");
  a.app.send("Home", "pw-home");
  a.land();
  a.app.check_connection();
  CHECK(a.saved() == "Home");
  CHECK(a.wifi.slot.get_ssid().str() == "Home");
  a.boot();
  CHECK(a.live_pw() == "Home:pw-home");
}

// Only a panel that has never been set up starts as a new one again after a
// typo. Every other one keeps what it did: the next start has a network to
// join, and its hotspot asks for a password.
static void test_hotspot_typo_after_a_first_setup() {
  // The only network was forgotten; the slot still has it.
  Panel f;
  f.wifi.save_wifi_sta("Home", "pw-home");
  f.boot();
  f.join();
  f.nets->forget("Home");
  f.run(0);
  f.wifi.on_air.clear();
  f.hotspot_save("Home", "typo");
  CHECK(f.wifi.slot.get_password().str() == "typo");
  f.boot();
  CHECK(!f.wifi.live.empty());
  CHECK(hotspot_key(f).size() == 8);

  // Setup after Reset Wi-Fi.
  Panel r;
  r.reset_from_home();
  r.hotspot_save("Home", "typo");
  CHECK(r.wifi.slot.get_password().str() == "typo");
  r.boot();
  CHECK(r.saved() == "Home");
  CHECK(hotspot_key(r).size() == 8);

  // "Reset Wi-Fi" in older firmware, which left a blank slot and no list.
  Panel o;
  o.slot_blanked = true;
  o.boot();
  CHECK(o.saved().empty());
  o.hotspot_save("Home", "typo");
  CHECK(o.wifi.slot.get_password().str() == "typo");
  o.boot();
  CHECK(o.saved() == "Home");
  CHECK(hotspot_key(o).size() == 8);

}

// A new panel, and two networks typed on its hotspot page in a row. The join
// to the first is already under way and still lands after the second Save
// (ESPHome 2026.12.2's set_sta() doesn't stop it). The panel stays on Guest,
// which it saves, and Home, typed last, is what the next start tries first.
static void test_new_panel_two_networks_typed() {
  Panel p;
  p.boot();
  p.hotspot_save("Guest", "pw-guest");
  p.wifi.radio = p.wifi.get_sta();
  p.hotspot_save("Home", "pw-home");
  p.land();
  CHECK(p.wifi.on_air == "Guest");
  CHECK(p.saved() == "Guest");
  // A drop now goes back to the one that worked.
  CHECK(p.live_pw() == "Guest:pw-guest");
  CHECK(p.wifi.slot.get_ssid().str() == "Home");
  CHECK(p.wifi.slot.get_password().str() == "pw-home");
  p.boot();
  CHECK(p.live_pw() == "Home:pw-home,Guest:pw-guest");
  p.join();
  CHECK(p.saved() == "Home,Guest");

  // The second one was the typo: a minute after the next start the panel is
  // back on the first.
  Panel t;
  t.boot();
  t.hotspot_save("Home", "pw-home");
  t.wifi.radio = t.wifi.get_sta();
  t.hotspot_save("Hoem", "pw-home");
  t.land();
  t.boot();
  CHECK(t.live() == "Hoem,Home");
  t.run(SavedNetworks::PENDING_MS);
  CHECK(t.live_pw() == "Home:pw-home");
  CHECK(t.saved() == "Home");
  // Forgetting the only network: the panel stays on it and saves it again at
  // the next start, not the typo.
  t.join();
  CHECK(t.nets->forget("Home") == Forgot::STAYS);
  t.run(0);
  CHECK(t.live() == "Home");
  t.boot();
  CHECK(t.live_pw() == "Home:pw-home");
  CHECK(t.saved() == "Home");
}

// A new panel, and a network typed on its hotspot page while the app's own
// try runs.
static void test_new_panel_hotspot_save_during_the_apps_try() {
  // A typo there is not in flash, so an unplug offers setup again.
  Panel p;
  p.boot();
  p.app.send("Hotel", "pw-wrong");
  p.hotspot_save("Home", "typo");
  CHECK(p.wifi.slot.get_ssid().empty());
  p.app.give_up();
  p.boot();
  CHECK(p.saved().empty());
  CHECK(p.wifi.live.empty());
  CHECK(hotspot_key(p).empty());

  // The right one outlives the app's try, and is saved once it joins.
  Panel c;
  c.boot();
  c.app.send("Hotel", "pw-wrong");
  c.hotspot_save("Cabin", "pw-cabin");
  c.run(30000);
  c.app.give_up();
  CHECK(c.live_pw() == "Cabin:pw-cabin");
  CHECK(c.saved().empty());
  c.join();
  CHECK(c.saved() == "Cabin");
  CHECK(c.wifi.slot.get_password().str() == "pw-cabin");
  c.boot();
  CHECK(c.live_pw() == "Cabin:pw-cabin");

  // The app's network lands after all, late: both are kept.
  Panel l;
  l.boot();
  l.app.send("Hotel", "pw-hotel");
  l.hotspot_save("Cabin", "pw-cabin");
  l.run(30000);
  l.app.give_up();
  l.land();
  CHECK(l.saved() == "Hotel");
  CHECK(l.live_pw() == "Hotel:pw-hotel");
  l.boot();
  CHECK(l.live_pw() == "Cabin:pw-cabin,Hotel:pw-hotel");

  // The app's network joins in time: set up on it, as with nothing typed.
  Panel a;
  a.boot();
  a.app.send("Hotel", "pw-hotel");
  a.hotspot_save("Cabin", "typo");
  a.land();
  a.app.check_connection();
  a.boot();
  CHECK(a.saved() == "Hotel");
  CHECK(a.live_pw() == "Hotel:pw-hotel");

  // Typed before the app's try, and the app's joins: the app's is the newer.
  Panel b;
  b.boot();
  b.hotspot_save("Cabin", "typo");
  b.app.send("Hotel", "pw-hotel");
  b.land();
  b.app.check_connection();
  CHECK(b.wifi.slot.get_ssid().str() == "Hotel");
  CHECK(b.saved() == "Hotel");

  // Typed before the app's try, which fails, with ESPHome between two scans
  // when the app sent: nothing selected to go back to. Back to the typed one.
  Panel r;
  r.boot();
  r.hotspot_save("Cabin", "pw-cabin");
  r.wifi.set_sta(wifi::WiFiAP{});
  r.app.send("Hotel", "pw-wrong");
  r.run(30000);
  r.app.give_up();
  CHECK(r.live_pw() == "Cabin:pw-cabin");
  r.join();
  CHECK(r.saved() == "Cabin");
  CHECK(r.wifi.slot.get_ssid().str() == "Cabin");

  // The same with the typed one still selected when the app sent: joined at
  // once, not when ESPHome is done with the app's.
  Panel k;
  k.boot();
  k.hotspot_save("Cabin", "pw-cabin");
  k.app.send("Hotel", "pw-wrong");
  k.run(30000);
  k.app.give_up();
  CHECK(k.live_pw() == "Cabin:pw-cabin");
  CHECK(k.wifi.radio.get_ssid().str() == "Cabin");

  // Its minute was up before the app sent: setup again, as on any new panel.
  Panel u;
  u.boot();
  u.hotspot_save("Cabin", "typo");
  u.run(SavedNetworks::PENDING_MS);
  u.wifi.set_sta(wifi::WiFiAP{});
  u.app.send("Hotel", "pw-wrong");
  u.run(30000);
  u.app.give_up();
  CHECK(u.wifi.live.size() == 1 && u.live().empty());
}

// The network from the hotspot page joined during the app's try, and that link
// is down for a moment when the try runs out. The panel goes back to the
// network it just saved, not to the setup network.
static void test_link_down_as_the_apps_try_runs_out() {
  for (const bool reset : {false, true}) {
    Panel p;
    if (reset)
      p.reset_from_home();
    else
      p.boot();
    p.app.send("Hotel", "pw-wrong");
    p.run(5000);
    p.hotspot_save("Cabin", "pw-cabin");
    p.join();
    CHECK(p.saved() == (reset ? "Cabin,Home" : "Cabin"));
    p.wifi.on_air.clear();
    p.run(25000);
    p.app.give_up();
    CHECK(p.live() == (reset ? "Cabin,Home" : "Cabin"));
    p.boot();
    CHECK(p.live() == (reset ? "Cabin,Home" : "Cabin"));
  }
}

// Setup takes no password: a new panel, also after a wrong password on its
// hotspot page, and one after "Reset Wi-Fi", "Reset Wi-Fi" in older firmware
// (a blank slot and no list) or Factory Reset.
static void test_hotspot_open_for_setup() {
  Panel p;
  p.boot();
  CHECK(hotspot_key(p).empty());
  CHECK(p.hotspot_save("Home", "typo"));
  p.run(2 * 60000);
  CHECK(hotspot_key(p).empty());
  p.wifi.save_wifi_sta("Home", "pw-home");
  p.join();
  const std::string before = hotspot_key(p);
  CHECK(before.size() == 8);

  p.nets->start_setup();
  p.boot();
  CHECK(p.nets->in_setup());
  CHECK(hotspot_key(p).empty());
  // Unplugged instead of set up: off its saved network, so a password again.
  p.boot();
  CHECK(hotspot_key(p).size() == 8);
  // Set up again with no restart: the next outage has one too.
  p.nets->start_setup();
  p.boot();
  p.wifi.save_wifi_sta("IoT", "pw-iot");
  p.join();
  CHECK(hotspot_key(p).size() == 8);
  CHECK(hotspot_key(p) != before);

  fake_flash::blobs.clear();
  p.wifi.slot = wifi::WiFiAP{};
  p.boot();
  CHECK(hotspot_key(p).empty());
}

// The fix form's view of a try: "joining Home" and so on, as /wifitry
// answers it, asked by the page.
static std::string page_asks(Panel &p) {
  static const char *const NAMES[] = {"none", "joining", "failed", "back"};
  const auto fix = p.nets->hotspot_fix(true);
  return std::string(NAMES[(int) fix.state]) + " " + fix.ssid;
}
// ESPHome joins and takes the hotspot down, then on_connect reports it
// (check_connecting_finished()).
static void join_from_hotspot(Panel &p) {
  p.wifi.radio = p.wifi.get_sta();
  if (!p.nets->hold_hotspot())
    radio_mode = WIFI_MODE_STA;
  p.land();
}
// The driver tries the network selected in memory and the router refuses it.
static void refused(Panel &p) {
  p.wifi.radio = p.wifi.get_sta();
  p.nets->note_password_refused();
  p.run(0);
}
static void home_lost(Panel &p) {
  p.wifi.save_wifi_sta("Home", "pw-home");
  p.boot();
  p.join();
  p.boot();
  radio_mode = WIFI_MODE_APSTA;
}

// A join the router refused, as improv_ble's on_wifi_event_() takes it.
static void join_failed(Panel &p, const std::string &ssid) {
  p.app.lost_state = wifi_list::lost_step(p.app.lost_state, wifi_list::LostEvent::JOIN_FAILED);
  p.nets->note_join_failed(reinterpret_cast<const uint8_t *>(ssid.data()), ssid.size());
}
// The network the form names, and why.
static std::string form_says(Panel &p) {
  static const char *const WHY[] = {"unknown", "not seen", "join fails"};
  const auto fix = p.nets->hotspot_fix(false);
  return std::string(fix.ssid) + ": " + WHY[(int) fix.reason];
}

// Home and the cabin are saved, Home first. At the cabin, whose password
// changed, the form asks for the cabin's, not Home's.
static void test_form_names_the_network_that_failed() {
  Panel p;
  const std::string longest(32, 'x');  // the driver's name has no terminator then
  home_lost(p);
  p.nets->add("Cabin", "pw-cabin");
  p.nets->add(longest, "pw-long");
  p.run(0);
  CHECK(p.saved() == "Home," + longest + ",Cabin");
  CHECK(form_says(p) == "Home: unknown");
  join_failed(p, "Cabin");
  CHECK(form_says(p) == "Home: unknown");  // one refusal isn't a reason yet
  join_failed(p, "Cabin");
  CHECK(form_says(p) == "Cabin: join fails");
  join_failed(p, longest);
  CHECK(form_says(p) == longest + ": join fails");
  join_failed(p, "Home");
  CHECK(form_says(p) == "Home: join fails");

  // A network typed on the page is the one it names, until that try is over.
  join_failed(p, "Cabin");
  p.hotspot_save("Hotel", "typo");
  CHECK(page_asks(p) == "joining Hotel");
  p.run(SavedNetworks::PENDING_MS);
  CHECK(page_asks(p) == "failed Hotel");

  // Out of range of them all: about the first one.
  p.run(wifi_list::TRY_FAILED_MS);
  p.app.lost_state = wifi_list::lost_step(p.app.lost_state, wifi_list::LostEvent::SCAN_NOT_SEEN);
  CHECK(form_says(p) == "Home: not seen");

  // Forgotten since: its password says nothing about Home's.
  join_failed(p, "Cabin");
  join_failed(p, "Cabin");
  CHECK(form_says(p) == "Cabin: join fails");
  p.nets->forget("Cabin");
  CHECK(form_says(p) == "Home: unknown");
}

// The name on the start-up screen and first in the app's list. No name has
// no hash, so the screen asks again.
static std::string lost_name(Panel &p) {
  char ssid[wifi_list::SSID_SIZE];
  const uint32_t hash = p.nets->lost_network(ssid);
  CHECK(hash == (ssid[0] == '\0' ? 0 : fnv1_hash(ssid)));
  return ssid;
}
static void test_screen_names_the_network_that_failed() {
  using wifi_list::LostEvent;
  Panel p;
  const std::string longest(32, 'x');
  home_lost(p);
  p.nets->add("Cabin", "pw-cabin");
  p.nets->add(longest, "pw-long");
  p.run(0);
  auto lost = [&p](LostEvent e) { p.app.lost_state = wifi_list::lost_step(p.app.lost_state, e); };
  CHECK(lost_name(p) == "Home");  // why isn't known yet
  join_failed(p, "Cabin");
  CHECK(lost_name(p) == "Home");
  join_failed(p, "Cabin");
  CHECK(lost_name(p) == "Cabin");  // "Can't join Cabin", and the page's form agrees
  CHECK(form_says(p) == "Cabin: join fails");

  // A password typed for Cabin starts the reason over: "Type the password
  // for Cabin" still, once that try has failed.
  lost(LostEvent::START_OVER);
  CHECK(lost_name(p) == "Cabin");
  lost(LostEvent::SCAN_SEEN);
  CHECK(lost_name(p) == "Cabin");
  // Out of range of them all: about the first one.
  lost(LostEvent::SCAN_NOT_SEEN);
  CHECK(lost_name(p) == "Home");

  join_failed(p, longest);
  join_failed(p, longest);
  CHECK(lost_name(p) == longest);
  // A forgotten network is never named.
  p.nets->forget(longest);
  CHECK(lost_name(p) == "Home");
  p.nets->forget("Home");
  CHECK(lost_name(p) == "Cabin");

  // Back on, then lost again: about the first one until a reason is known.
  p.nets->add("Lake", "pw-lake");
  p.run(0);
  join_failed(p, "Lake");
  join_failed(p, "Lake");
  CHECK(lost_name(p) == "Lake");
  p.join();
  lost(LostEvent::START_OVER);
  CHECK(p.saved() == "Cabin,Lake");
  CHECK(lost_name(p) == "Cabin");
}

// Home and the cabin are saved and the cabin's password changed. A try on the
// hotspot page fails, and the page is opened again after its "Couldn't join"
// is over: it asks for the network the panel's screen names, where it asked
// for Home's password.
static void test_form_and_screen_agree_after_a_failed_try() {
  using wifi_list::LostEvent;
  Panel p;
  home_lost(p);
  p.nets->add("Cabin", "pw-cabin");
  p.run(0);
  auto lost = [&p](LostEvent e) { p.app.lost_state = wifi_list::lost_step(p.app.lost_state, e); };
  join_failed(p, "Cabin");
  join_failed(p, "Cabin");
  CHECK(lost_name(p) == "Cabin");
  p.hotspot_save("Cabin", "typo");
  lost(LostEvent::START_OVER);  // set_trying_unsaved(), at the try's start and its end
  p.run(SavedNetworks::PENDING_MS);
  lost(LostEvent::START_OVER);
  CHECK(page_asks(p) == "failed Cabin");
  p.run(wifi_list::TRY_FAILED_MS);
  CHECK(lost_name(p) == "Cabin");
  CHECK(form_says(p) == "Cabin: unknown");
  // Forgotten, or out of range of both: the first one, on both.
  lost(LostEvent::SCAN_NOT_SEEN);
  CHECK(form_says(p) == "Home: not seen");
  CHECK(lost_name(p) == "Home");
  lost(LostEvent::START_OVER);
  join_failed(p, "Cabin");
  join_failed(p, "Cabin");
  CHECK(lost_name(p) == "Cabin");
  lost(LostEvent::START_OVER);
  p.nets->forget("Cabin");
  CHECK(form_says(p) == "Home: unknown");
  CHECK(lost_name(p) == "Home");
}

// The only saved network was forgotten and then its router went off. ESPHome
// has no network selected while it scans, so there is no name to read then:
// the screen gets none and no hash, and the name on the next read.
static void test_screen_names_a_forgotten_network() {
  Panel p;
  p.wifi.save_wifi_sta("Home", "pw-home");
  p.boot();
  p.join();
  p.nets->forget("Home");
  p.run(0);
  CHECK(p.saved().empty());
  p.wifi.on_air.clear();
  p.wifi.rescanning = true;
  CHECK(lost_name(p).empty());
  p.wifi.rescanning = false;
  CHECK(lost_name(p) == "Home");
  // Another one typed since is the only one tried.
  p.hotspot_save("Hotel", "typo");
  p.run(SavedNetworks::PENDING_MS);
  CHECK(lost_name(p) == "Hotel");
}

// The hotspot's Joining page is the answer to a GET, so a reload saves again:
// a try of its own, told apart from a new name or password, and from the same
// one after it failed.
static void test_reload_of_the_joining_page() {
  Panel p;
  home_lost(p);
  p.hotspot_save("Hotel", "typo");
  CHECK(!p.app.again);
  p.run(20000);
  p.hotspot_save("Hotel", "typo");
  CHECK(p.app.again);
  p.run(SavedNetworks::PENDING_MS - 1);
  CHECK(p.app.unsaved);
  CHECK(page_asks(p) == "joining Hotel");
  p.run(1);
  CHECK(!p.app.unsaved);
  CHECK(page_asks(p) == "failed Hotel");
  p.hotspot_save("Hotel", "typo");
  CHECK(!p.app.again);
  p.hotspot_save("Hotel", "pw-hotel");
  CHECK(!p.app.again);
}

// A second Save lands between the first one's refusal and its second try.
static void test_second_save_beats_the_retry() {
  Panel p;
  home_lost(p);
  p.hotspot_save("Home", "typo");
  p.wifi.radio = p.wifi.get_sta();
  p.nets->note_password_refused();
  p.hotspot_save("Home", "new-pw");
  p.run(0);
  CHECK(p.live_pw() == "Home:new-pw");
  CHECK(page_asks(p) == "joining Home");
}

// Fix mode, start to end: a wrong password, then the right one.
static void test_hotspot_page_follows_the_try() {
  Panel p;
  home_lost(p);
  CHECK(p.nets->hotspot_fix(false).active);
  CHECK(page_asks(p) == "none Home");
  p.hotspot_save("Home", "typo");
  CHECK(page_asks(p) == "joining Home");
  // The saved password's last join can fail after the new one was typed.
  p.wifi.radio.set_ssid("Home");
  p.wifi.radio.set_password("pw-home");
  p.wifi.no_wait = false;
  p.nets->note_password_refused();
  p.nets->note_password_refused();
  p.run(0);
  CHECK(page_asks(p) == "joining Home");
  CHECK(!p.wifi.no_wait);
  // One refusal can be a router starting up, so the panel tries again at
  // once; two are the password.
  refused(p);
  CHECK(page_asks(p) == "joining Home");
  CHECK(p.wifi.no_wait);
  CHECK(p.live_pw() == "Home:typo");
  refused(p);
  CHECK(page_asks(p) == "failed Home");
  CHECK(p.live_pw() == "Home:pw-home");
  CHECK(!p.app.unsaved);

  p.hotspot_save("Home", "new-pw");
  CHECK(page_asks(p) == "joining Home");
  p.run(5000);
  CHECK(page_asks(p) == "joining Home");
  join_from_hotspot(p);
  CHECK(p.nets->hotspot_held());
  CHECK(radio_mode == WIFI_MODE_APSTA);
  p.run(1000);
  CHECK(page_asks(p) == "back Home");
  // 8 s from the first answer, and asking again doesn't stretch it.
  p.run(5000);
  CHECK(page_asks(p) == "back Home");
  p.run(2999);
  CHECK(radio_mode == WIFI_MODE_APSTA);
  p.run(1);
  CHECK(radio_mode == WIFI_MODE_STA);
  CHECK(!p.nets->hotspot_held());
  CHECK(p.nets->hotspot_fix(false).state == wifi_list::TryState::NONE);
}

// The hotspot goes down with the join, as ESPHome has it, unless a page is
// waiting: nobody typed anything, or the phone left.
static void test_hotspot_not_held_for_nobody() {
  Panel p;
  home_lost(p);
  join_from_hotspot(p);
  CHECK(radio_mode == WIFI_MODE_STA);

  Panel q;
  home_lost(q);
  q.hotspot_save("Home", "new-pw");
  CHECK(page_asks(q) == "joining Home");
  q.run(30000);
  join_from_hotspot(q);
  CHECK(!q.nets->hotspot_held());
  CHECK(radio_mode == WIFI_MODE_STA);
  CHECK(q.nets->hotspot_fix(false).state == wifi_list::TryState::NONE);

  // A page that never comes back for the answer: down after 12 s.
  Panel r;
  home_lost(r);
  r.hotspot_save("Home", "new-pw");
  page_asks(r);
  join_from_hotspot(r);
  r.run(11999);
  CHECK(radio_mode == WIFI_MODE_APSTA);
  r.run(1);
  CHECK(radio_mode == WIFI_MODE_STA);
}

// The panel rejoins just as Save is tapped: the join lands before the main
// loop gets to the Save. The page ends on Back on, not on Joining for good.
static void test_hotspot_page_when_the_panel_joins_at_save() {
  Panel p;
  home_lost(p);
  p.nets->hotspot_save("Home", "pw-home");
  CHECK(page_asks(p) == "joining Home");
  join_from_hotspot(p);
  p.run(0);
  CHECK(page_asks(p) == "back Home");
  p.run(SavedNetworks::PENDING_MS);
  CHECK(radio_mode == WIFI_MODE_STA);
  CHECK(!p.app.unsaved);
  // The next outage opens on the form.
  CHECK(p.nets->hotspot_fix(false).state == wifi_list::TryState::NONE);

  // The page never got to ask.
  Panel q;
  home_lost(q);
  q.nets->hotspot_save("Home", "pw-home");
  join_from_hotspot(q);
  q.run(0);
  CHECK(q.nets->hotspot_fix(false).state == wifi_list::TryState::NONE);

  // Save on the held hotspot, with the panel already back on.
  Panel r;
  home_lost(r);
  r.hotspot_save("Home", "new-pw");
  page_asks(r);
  join_from_hotspot(r);
  r.hotspot_save("Home", "new-pw");
  r.run(SavedNetworks::PENDING_MS);
  CHECK(r.nets->hotspot_fix(false).state != wifi_list::TryState::JOINING);
}

// Something else hands the saved networks back in the middle of a try. The
// panel has stopped trying the network typed, so the page asks for it again.
static void test_hotspot_page_when_the_try_is_cut_short() {
  // A network is added on the device page.
  Panel p;
  home_lost(p);
  p.hotspot_save("Home", "typo");
  p.run(1000);
  CHECK(page_asks(p) == "joining Home");
  p.wifi.radio = p.wifi.get_sta();
  CHECK(p.nets->add("Cabin", "pw-cabin") == AddResult::ADDED);
  p.run(100);
  CHECK(page_asks(p) == "failed Home");
  // The typo's last join is refused after that.
  p.nets->note_password_refused();
  p.run(0);
  CHECK(p.live_pw() == "Home:pw-home,Cabin:pw-cabin");

  // The app's setup fails.
  Panel q;
  home_lost(q);
  q.hotspot_save("Home", "typo");
  q.run(15000);
  q.app.send("Hotel", "pw-wrong");
  CHECK(page_asks(q) == "joining Home");
  q.app.give_up();
  CHECK(page_asks(q) == "failed Home");
  CHECK(q.live_pw() == "Home:pw-home");
}

// A Save that lands just as the last one's second refusal ends its try.
static void test_new_save_outlives_the_old_refusals() {
  Panel p;
  home_lost(p);
  p.hotspot_save("Home", "typo");
  refused(p);
  p.wifi.radio = p.wifi.get_sta();
  p.nets->note_password_refused();
  CHECK(p.nets->hotspot_save("Home", "new-pw"));
  p.run(0);
  CHECK(page_asks(p) == "joining Home");
  CHECK(p.live_pw() == "Home:new-pw");
  p.run(SavedNetworks::PENDING_MS);  // it has a minute of its own
  CHECK(page_asks(p) == "failed Home");

  // A network added on the device page just before the Save: handing the list
  // back is still queued when the new try begins.
  Panel q;
  home_lost(q);
  CHECK(q.nets->add("Cabin", "pw-cabin") == AddResult::ADDED);
  CHECK(q.nets->hotspot_save("Home", "new-pw"));
  q.run(0);
  CHECK(page_asks(q) == "joining Home");
  CHECK(q.live_pw() == "Home:new-pw");
}

// The driver won't take the held hotspot down the first time.
static void test_held_hotspot_goes_off_on_the_next_try() {
  Panel p;
  home_lost(p);
  p.hotspot_save("Home", "new-pw");
  page_asks(p);
  join_from_hotspot(p);
  set_mode_failures = 1;
  p.run(wifi_list::HOTSPOT_HOLD_MS);
  CHECK(radio_mode == WIFI_MODE_APSTA);
  CHECK(p.nets->hotspot_held());
  p.run(5000);
  CHECK(radio_mode == WIFI_MODE_STA);
  CHECK(!p.nets->hotspot_held());
}

// A name no scan finds has no refusal, so it gets its whole minute. "Couldn't
// join" stays on the form for two more.
static void test_hotspot_try_runs_out() {
  Panel p;
  home_lost(p);
  p.hotspot_save("Hoem", "pw-home");
  p.run(SavedNetworks::PENDING_MS - 1);
  CHECK(page_asks(p) == "joining Hoem");
  p.run(1);
  CHECK(page_asks(p) == "failed Hoem");
  p.run(119999);
  CHECK(page_asks(p) == "failed Hoem");
  p.run(1);
  CHECK(page_asks(p) == "none Home");
}

// A new panel and one after "Reset Wi-Fi" keep the list of networks, and a
// refused password there doesn't end the try.
static void test_no_fix_mode_in_setup() {
  Panel p;
  p.boot();
  CHECK(!p.nets->hotspot_fix(false).active);
  Panel q;
  q.reset_from_home();
  CHECK(!q.nets->hotspot_fix(false).active);
  q.hotspot_save("IoT", "typo");
  refused(q);
  refused(q);
  CHECK(q.live_pw() == "IoT:typo");
}

// The panel's own tries wait for a phone on the hotspot: a minute from joining
// it, three from opening the page, and ten in all.
static void test_tries_wait_for_the_phone() {
  Panel p;
  home_lost(p);
  CHECK(!p.nets->tries_held());
  p.nets->note_hotspot_phones(1);
  CHECK(p.nets->tries_held());
  p.run(59999);
  CHECK(p.nets->tries_held());
  p.run(1);
  CHECK(!p.nets->tries_held());
  p.nets->note_hotspot_page();
  p.run(179999);
  CHECK(p.nets->tries_held());
  p.run(1);
  CHECK(!p.nets->tries_held());
  // A phone in a pocket that asks for the page every minute.
  while (fake_clock::now_ms < 1000 + 599000) {
    p.nets->note_hotspot_page();
    CHECK(p.nets->tries_held());
    p.run(60000);
  }
  p.nets->note_hotspot_page();
  CHECK(!p.nets->tries_held());
  // Ten minutes are up for one that drops and joins again too, until a press.
  p.nets->note_hotspot_phones(0);
  p.nets->note_hotspot_phones(1);
  CHECK(!p.nets->tries_held());
  p.nets->note_hotspot_press();
  p.run(120000);
  CHECK(!p.nets->tries_held());
  // The phone that leaves lets the panel try at once, and its page is over.
  p.nets->note_hotspot_phones(0);
  p.nets->note_hotspot_phones(1);
  CHECK(p.nets->tries_held());
  p.run(60000);
  CHECK(!p.nets->tries_held());
  p.nets->note_hotspot_page();
  CHECK(p.nets->tries_held());
  p.nets->note_hotspot_phones(0);
  CHECK(!p.nets->tries_held());
}

// The press that shows the hotspot's password holds the panel's tries before
// a phone is on it, ends one under way, and runs out with nobody there.
static void test_tries_wait_from_the_press() {
  Panel p;
  home_lost(p);
  const int before = p.wifi.disconnects;
  p.nets->note_hotspot_press();
  p.run(0);
  CHECK(p.wifi.disconnects == before + 1);
  CHECK(p.nets->tries_held());
  p.run(119999);
  CHECK(p.nets->tries_held());
  p.run(1);
  CHECK(!p.nets->tries_held());
  // A phone that joined and dropped has the rest of it to come back.
  p.nets->note_hotspot_press();
  p.nets->note_hotspot_phones(1);
  p.nets->note_hotspot_phones(0);
  CHECK(p.nets->tries_held());
  // A phone that joined late has its own minute.
  p.run(119000);
  p.nets->note_hotspot_phones(1);
  p.run(59999);
  CHECK(p.nets->tries_held());
  p.run(1);
  CHECK(!p.nets->tries_held());
  // The password typed is tried within it.
  p.nets->note_hotspot_press();
  p.hotspot_save("Home", "new-pw");
  CHECK(!p.nets->tries_held());
}

// The page's Save is tried at once, and after "Couldn't join" the panel waits
// for the next password.
static void test_a_save_is_tried_at_once() {
  Panel p;
  home_lost(p);
  p.nets->note_hotspot_phones(1);
  p.nets->note_hotspot_page();
  p.hotspot_save("Home", "typo");
  CHECK(!p.nets->tries_held());
  CHECK(page_asks(p) == "joining Home");
  refused(p);
  CHECK(!p.nets->tries_held());
  refused(p);
  CHECK(page_asks(p) == "failed Home");
  CHECK(p.nets->tries_held());
  p.hotspot_save("Home", "new-pw");
  CHECK(!p.nets->tries_held());
}

// No phone's page was opened, only its Save's answer: a try that runs out
// after a minute still leaves time to type again.
static void test_tries_wait_after_a_slow_failure() {
  Panel p;
  home_lost(p);
  p.nets->note_hotspot_phones(1);
  p.hotspot_save("Hoem", "pw-home");
  p.run(SavedNetworks::PENDING_MS - 1000);
  CHECK(page_asks(p) == "joining Hoem");
  p.run(1000);
  CHECK(page_asks(p) == "failed Hoem");
  p.run(170000);
  CHECK(p.nets->tries_held());
}

// Setup has only the network typed to try, and the app's setup over Bluetooth
// is somebody waiting too.
static void test_no_wait_in_setup() {
  Panel p;
  p.boot();
  p.nets->note_hotspot_phones(1);
  CHECK(!p.nets->tries_held());
  Panel q;
  q.reset_from_home();
  q.nets->note_hotspot_phones(1);
  CHECK(!q.nets->tries_held());
  Panel r;
  home_lost(r);
  r.nets->note_hotspot_phones(1);
  CHECK(r.nets->tries_held());
  r.app.send("Hotel", "pw-hotel");
  CHECK(!r.nets->tries_held());
}

// What the driver is given for a join of `ssid`: the channel it is held to, 0
// for any access point.
static int pinned_to(Panel &p, const char *ssid) {
  wifi_sta_config_t sta{};
  sta.scan_method = WIFI_ALL_CHANNEL_SCAN;
  strncpy(reinterpret_cast<char *>(sta.ssid), ssid, sizeof(sta.ssid));
  p.nets->pin_hotspot_try(&sta);
  if (!sta.bssid_set || sta.scan_method != WIFI_FAST_SCAN)
    return 0;
  return sta.bssid[5] == sta.channel ? sta.channel : -1;
}

// Two access points of one network: a Save's try stays on the one on the
// hotspot's channel, and never goes through both.
static void test_a_save_keeps_to_one_access_point() {
  Panel p;
  home_lost(p);
  radio_channel = 1;
  p.wifi.results = {{"Cafe", -30, 1, 1}, {"Home", -50, 11, 11}, {"Home", -70, 1, 1}, {"Home", -72, 1, 9}};
  p.nets->note_hotspot_phones(1);
  CHECK(pinned_to(p, "Home") == 0);  // the panel's own try
  p.hotspot_save("Home", "typo");
  CHECK(pinned_to(p, "Cafe") == 0);
  CHECK(pinned_to(p, "Home") == 1);
  // Refused there: once more on the same one.
  p.nets->note_join_failed();
  refused(p);
  CHECK(pinned_to(p, "Home") == 1);
  // No strong one on the hotspot's channel: the strongest.
  radio_channel = 6;
  p.hotspot_save("Home", "typo");
  CHECK(pinned_to(p, "Home") == 11);
  radio_channel = 1;
  p.wifi.results = {{"Home", -76, 1, 1}, {"Home", -60, 11, 11}, {"Home", -62, 6, 6}};
  p.hotspot_save("Home", "typo");
  CHECK(pinned_to(p, "Home") == 11);
  // A name no scan shows, a hidden network, and a phone that left.
  p.hotspot_save("Hidden", "pw-hidden");
  CHECK(pinned_to(p, "Hidden") == 0);
  p.hotspot_save("Home", "typo");
  p.nets->note_hotspot_phones(0);
  CHECK(pinned_to(p, "Home") == 0);
}

// An access point that doesn't answer: any of them next, and at once.
static void test_a_save_gives_up_a_silent_access_point() {
  Panel p;
  home_lost(p);
  radio_channel = 1;
  p.wifi.results = {{"Home", -50, 1, 1}, {"Home", -60, 11, 11}};
  p.nets->note_hotspot_phones(1);
  p.hotspot_save("Home", "new-pw");
  CHECK(pinned_to(p, "Home") == 1);
  p.wifi.set_sta(wifi::WiFiAP{});
  p.nets->note_join_failed();
  p.run(0);
  CHECK(p.live_pw() == "Home:new-pw");  // handed over again: ESPHome skips its wait
  CHECK(pinned_to(p, "Home") == 0);
  p.wifi.set_sta(wifi::WiFiAP{});
  p.nets->note_join_failed();
  p.run(0);
  CHECK(p.live_pw() == ":");  // this one wasn't held, so ESPHome's own wait stands
}

// The screen asks for the press while the hotspot is still 50 s off.
static void test_an_early_press_counts_from_the_hotspots_start() {
  Panel p;
  home_lost(p);
  radio_mode = WIFI_MODE_STA;
  const int before = p.wifi.disconnects;
  const int retries = p.wifi.retries;
  // With no press the hotspot waits ESPHome's 90 s.
  CHECK(p.wifi.ap_timeout == 90000);
  p.nets->note_hotspot_press();
  CHECK(p.wifi.ap_timeout == wifi_list::USE_HOTSPOT_MS);
  p.run(50000);
  // No hotspot, no phone to keep: the panel's own try goes on.
  CHECK(p.wifi.disconnects == before);
  CHECK(p.wifi.retries == retries);
  radio_mode = WIFI_MODE_APSTA;
  p.nets->note_hotspot_up();
  p.run(0);
  CHECK(p.wifi.disconnects == before + 1);
  CHECK(p.wifi.retries == retries + 1);
  p.run(119999);
  CHECK(p.nets->tries_held());
  // Once a press.
  p.nets->note_hotspot_up();
  p.run(1);
  CHECK(!p.nets->tries_held());

  // Too old a press, and none at all.
  Panel q;
  home_lost(q);
  q.nets->note_hotspot_press();
  q.run(180000);
  q.nets->note_hotspot_up();
  CHECK(!q.nets->tries_held());
  Panel r;
  home_lost(r);
  r.nets->note_hotspot_up();
  CHECK(!r.nets->tries_held());
}

// The router drops the panel again within two minutes of a press that ended
// the last outage.
static void test_a_press_ends_with_its_outage() {
  Panel p;
  home_lost(p);
  p.nets->note_hotspot_press();
  p.run(1000);
  CHECK(p.nets->tries_held());
  p.join();
  CHECK(!p.nets->tries_held());
  p.nets->note_hotspot_up();
  CHECK(!p.nets->tries_held());
}

// A phone in a pocket that keeps leaving a hotspot with no internet and
// joining it again gets ten minutes in all, not a minute each time.
static void test_a_phone_that_comes_and_goes_runs_out() {
  Panel p;
  home_lost(p);
  for (int i = 0; i < 10; i++) {
    p.nets->note_hotspot_phones(1);
    CHECK(p.nets->tries_held());
    p.run(50000);
    p.nets->note_hotspot_phones(0);
    p.run(10000);
  }
  const int before = p.wifi.disconnects;
  p.nets->note_hotspot_phones(1);
  p.run(0);
  CHECK(!p.nets->tries_held());
  CHECK(p.wifi.disconnects == before);
  // The next outage starts over.
  p.join();
  p.nets->note_hotspot_phones(0);
  p.wifi.on_air.clear();
  radio_mode = WIFI_MODE_APSTA;
  p.nets->note_hotspot_phones(1);
  CHECK(p.nets->tries_held());
}

// The list on the hotspot page, loaded again every minute for a network that
// isn't in it yet: only the scan the hold keeps back can bring it.
static void test_loading_the_list_again_lets_the_panel_scan() {
  Panel p;
  home_lost(p);
  p.nets->note_hotspot_phones(1);
  p.run(60000);
  CHECK(!p.nets->tries_held());
  p.nets->note_hotspot_list();
  CHECK(p.nets->tries_held());
  for (int i = 0; i < 3; i++) {
    p.run(60000);
    p.nets->note_hotspot_list();
  }
  CHECK(!p.nets->tries_held());
  // A new list to read.
  p.wifi.results = {{"Home", -50, 1, 1}};
  p.nets->on_wifi_scan_results(p.wifi.results);
  p.nets->note_hotspot_list();
  CHECK(p.nets->tries_held());
}

// An extender with the network's old password is the one a Save is held to.
// The right password, typed again, goes to any access point.
static void test_the_same_password_again_is_tried_anywhere() {
  Panel p;
  home_lost(p);
  radio_channel = 1;
  p.wifi.results = {{"Home", -50, 1, 1}, {"Home", -60, 11, 11}};
  p.nets->note_hotspot_phones(1);
  p.hotspot_save("Home", "new-pw");
  CHECK(pinned_to(p, "Home") == 1);
  refused(p);
  CHECK(pinned_to(p, "Home") == 1);
  refused(p);
  CHECK(page_asks(p) == "failed Home");
  p.hotspot_save("Home", "new-pw");
  CHECK(page_asks(p) == "joining Home");
  CHECK(pinned_to(p, "Home") == 0);
  refused(p);
  CHECK(pinned_to(p, "Home") == 0);
  refused(p);
  CHECK(page_asks(p) == "failed Home");
  // Another password is a new guess, held to one again.
  p.hotspot_save("Home", "other-pw");
  CHECK(pinned_to(p, "Home") == 1);
  // Save tapped twice is one try.
  p.hotspot_save("Home", "other-pw");
  CHECK(pinned_to(p, "Home") == 1);
}

// A phone that joins during the panel's own try ends it. A Save's try, a
// join that landed and a second phone's Save are left alone.
static void test_a_phone_ends_the_panels_own_try() {
  Panel p;
  home_lost(p);
  const int before = p.wifi.disconnects;
  p.nets->note_hotspot_phones(1);
  p.run(0);
  CHECK(p.wifi.disconnects == before + 1);
  p.nets->note_hotspot_phones(1);
  p.nets->note_hotspot_phones(0);
  p.run(0);
  CHECK(p.wifi.disconnects == before + 1);
  p.nets->note_hotspot_phones(1);
  p.hotspot_save("Home", "new-pw");
  CHECK(p.wifi.disconnects == before + 1);
  p.nets->note_hotspot_phones(2);
  p.run(0);
  CHECK(p.wifi.disconnects == before + 1);
  p.join();
  p.nets->note_hotspot_phones(3);
  p.run(0);
  CHECK(p.wifi.disconnects == before + 1);
}

// Who holds the restart for lost Wi-Fi and the move to the storage area: each
// of the app, a press and a phone on the hotspot, and nobody else.
static void test_at_setup() {
  using saved_networks::at_setup;
  Panel p;
  p.boot();
  CHECK(!at_setup().any());

  // With the hotspot up and nobody on it, then a phone, then the phone gone.
  radio_mode = WIFI_MODE_APSTA;
  CHECK(!at_setup().any());
  hotspot_phones = 1;
  CHECK(at_setup().hotspot && at_setup().any());
  CHECK(!at_setup().app && !at_setup().pressed);
  hotspot_phones = 0;
  CHECK(!at_setup().any());
  // The hotspot down: the driver's list can't be read, whatever it held.
  hotspot_phones = 1;
  radio_mode = WIFI_MODE_STA;
  CHECK(!at_setup().any());
  hotspot_phones = 0;

  // The top button, until its time is up.
  p.app.pressed_until = fake_clock::now_ms + 180000;
  CHECK(at_setup().pressed && at_setup().any() && !at_setup().app);
  p.run(180000);
  CHECK(!at_setup().any());

  // The app connected, then handing over a network after its link dropped.
  esp32_ble_server::BLEServer ble;
  esp32_ble_server::global_ble_server = &ble;
  CHECK(!at_setup().any());
  ble.clients = 1;
  CHECK(at_setup().app && at_setup().any());
  ble.clients = 0;
  p.app.send("Home", "password");
  CHECK(at_setup().app);
  p.app.give_up();
  CHECK(!at_setup().any());
  esp32_ble_server::global_ble_server = nullptr;
}

int main() {
  test_a_save_keeps_to_one_access_point();
  test_a_save_gives_up_a_silent_access_point();
  test_a_phone_ends_the_panels_own_try();
  test_tries_wait_for_the_phone();
  test_tries_wait_from_the_press();
  test_an_early_press_counts_from_the_hotspots_start();
  test_a_press_ends_with_its_outage();
  test_a_phone_that_comes_and_goes_runs_out();
  test_loading_the_list_again_lets_the_panel_scan();
  test_the_same_password_again_is_tried_anywhere();
  test_a_save_is_tried_at_once();
  test_tries_wait_after_a_slow_failure();
  test_no_wait_in_setup();
  test_form_names_the_network_that_failed();
  test_screen_names_the_network_that_failed();
  test_form_and_screen_agree_after_a_failed_try();
  test_screen_names_a_forgotten_network();
  test_reload_of_the_joining_page();
  test_hotspot_page_follows_the_try();
  test_second_save_beats_the_retry();
  test_hotspot_not_held_for_nobody();
  test_hotspot_page_when_the_panel_joins_at_save();
  test_hotspot_page_when_the_try_is_cut_short();
  test_new_save_outlives_the_old_refusals();
  test_held_hotspot_goes_off_on_the_next_try();
  test_hotspot_try_runs_out();
  test_no_fix_mode_in_setup();
  test_reset_stays_in_setup();
  test_joining_ends_setup();
  test_switch_after_setup();
  test_forget_after_setup();
  test_forget_another_after_setup();
  test_add_after_setup();
  test_join_after_app_gave_up();
  test_new_panel_joins_after_app_gave_up();
  test_forget_the_only_one_then_add();
  test_hotspot_typo_in_an_outage();
  test_hotspot_typo_then_restart();
  test_fix_in_an_outage_keeps_every_network();
  test_hotspot_join_lands_after_its_minute();
  test_usb_setup_keeps_every_network();
  test_usb_setup_that_fails();
  test_rejoin_leaves_the_list();
  test_hotspot_typo_as_home_comes_back();
  test_hotspot_save_that_joins();
  test_hotspot_try_kept_out_of_the_advert();
  test_hotspot_typo_not_tried_after_its_try();
  test_app_setup_fails_with_nothing_saved();
  test_app_setup_sent_during_a_rescan();
  test_app_setup_fails_after_reset();
  test_app_setup_fails_on_a_new_panel();
  test_old_link_is_not_the_app_network();
  test_app_typo_then_hotspot_password();
  test_hotspot_join_outlives_the_app_setup();
  test_hotspot_save_outlives_the_apps_try_in_an_outage();
  test_hotspot_save_needs_a_network();
  test_failed_switch_goes_home();
  test_old_scan_at_the_wrap();
  test_scan_list_only_while_needed();
  test_scan_list_full();
  test_scan_list_read_while_it_goes();
  test_old_failed_switch_at_the_wrap();
  test_failed_switch_home_gone();
  test_failed_switch_joins_late();
  test_failed_switch_drops_a_link();
  test_forget_during_fallback();
  test_failed_switch_unknown_home();
  test_app_setup_during_fallback();
  test_app_setup_fails_during_fallback();
  test_app_setup_from_a_switch_fails_in_its_fallback();
  test_scans_tell_the_advert();
  test_hotspot_password_each_outage();
  test_new_panel_hotspot_typo_then_unplug();
  test_hotspot_typo_after_a_first_setup();
  test_new_panel_two_networks_typed();
  test_new_panel_hotspot_save_during_the_apps_try();
  test_link_down_as_the_apps_try_runs_out();
  test_hotspot_open_for_setup();
  test_at_setup();
  printf("%d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
