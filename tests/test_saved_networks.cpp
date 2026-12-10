// Host tests for components/saved_networks/saved_networks.cpp: what the live
// list, the saved slot and the radio do across "Reset Wi-Fi", the setup after
// it, and Switch, Forget and Add network. ESPHome's Wi-Fi component and the
// ESP-IDF calls are the stand-ins in wifi_stubs/.
// Build with `make` in tests/.
#include <cstdio>
#include <memory>
#include <string>

#include "esp_wifi.h"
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

// A panel: the Wi-Fi component and the saved list over it. Flash and the
// saved slot outlive a restart.
struct Panel {
  wifi::WiFiComponent wifi;
  std::unique_ptr<SavedNetworks> nets;

  Panel() { fake_flash::blobs.clear(); }
  ~Panel() { wifi::global_wifi_component = nullptr; }

  void boot() {
    fake_clock::now_ms = 1000;
    const wifi::WiFiAP slot = this->wifi.slot;
    this->wifi = {};
    this->wifi.slot = slot;
    // WiFiComponent::start() hands its slot to set_sta().
    if (!slot.get_ssid().empty())
      this->wifi.set_sta(slot);
    wifi::global_wifi_component = &this->wifi;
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
  // then, and on_connect reports get_sta() as always.
  void land() {
    this->wifi.on_air = this->wifi.radio.get_ssid().str();
    this->nets->note_connected(this->wifi.get_sta());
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

int main() {
  test_reset_stays_in_setup();
  test_joining_ends_setup();
  test_switch_after_setup();
  test_forget_after_setup();
  test_forget_another_after_setup();
  test_add_after_setup();
  test_join_after_app_gave_up();
  test_forget_the_only_one_then_add();
  printf("%d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
