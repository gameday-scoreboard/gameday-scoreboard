// Host tests for the saved Wi-Fi network list (components/saved_networks/network_list.h),
// the setup window after "Reset Wi-Fi" (setup_window.h) and why a panel that
// lost its network can't get back on it (lost_reason.h), and which step of
// the fix it is on (fix_step.h).
// Build with `make` in tests/.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <string>

#include "fix_step.h"
#include "lost_reason.h"
#include "hotspot_key.h"
#include "network_list.h"
#include "setup_window.h"

using namespace wifi_list;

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

// The names in order, "a,b,c".
static std::string names(const NetworkList &l) {
  std::string out;
  for (size_t i = 0; i < l.count; i++)
    out += std::string(i ? "," : "") + l.nets[i].ssid;
  return out;
}

static void test_put_front_and_order() {
  NetworkList l;
  clear(l);
  CHECK(l.count == 0);
  CHECK(valid(l));
  CHECK(find(l, "Home") == -1);

  CHECK(put_front(l, "Home", "pw-home"));
  CHECK(names(l) == "Home");
  CHECK(strcmp(l.nets[0].password, "pw-home") == 0);
  // Connecting to the same network again with the same password changes nothing.
  CHECK(!put_front(l, "Home", "pw-home"));
  // A new network goes first; the old one is still there.
  CHECK(put_front(l, "iPhone", "pw-phone"));
  CHECK(names(l) == "iPhone,Home");
  CHECK(find(l, "Home") == 1);
  // Back home: Home moves up, iPhone stays known.
  CHECK(put_front(l, "Home", "pw-home"));
  CHECK(names(l) == "Home,iPhone");
  CHECK(l.count == 2);
  // A changed password for a known network replaces the old one and moves it up.
  CHECK(put_front(l, "iPhone", "pw-new"));
  CHECK(names(l) == "iPhone,Home");
  CHECK(strcmp(l.nets[0].password, "pw-new") == 0);
  // Same network at the front with a new password is a change too.
  CHECK(put_front(l, "iPhone", "pw-newer"));
  CHECK(strcmp(l.nets[0].password, "pw-newer") == 0);
  CHECK(valid(l));
}

// front_change() says which rejoins the firmware saves at once (CONTENT) and
// which wait (ORDER). Expected kinds follow from the list the test builds.
static void test_front_change() {
  NetworkList l;
  clear(l);
  CHECK(front_change(l, "Home", "pw-home") == Front::CONTENT);
  put_front(l, "Home", "pw-home");
  CHECK(front_change(l, "Home", "pw-home") == Front::SAME);
  CHECK(front_change(l, "Home", "pw-other") == Front::CONTENT);
  put_front(l, "Extender", "pw-ext");
  // Home is second now, saved with this password: only the order changes.
  CHECK(front_change(l, "Home", "pw-home") == Front::ORDER);
  CHECK(front_change(l, "Home", "") == Front::CONTENT);
  CHECK(front_change(l, "Home", nullptr) == Front::CONTENT);
  CHECK(front_change(l, "Guest", "pw-home") == Front::CONTENT);
  // An open network saved with no password.
  put_front(l, "Cafe", "");
  CHECK(front_change(l, "Cafe", nullptr) == Front::SAME);
  CHECK(front_change(l, "Extender", "pw-ext") == Front::ORDER);

  // A flaky network with two saved in range, rejoining one then the other 20
  // times. Each rejoin reorders the list, which the firmware wrote to flash
  // every time; none brings a new network or password.
  NetworkList two;
  clear(two);
  put_front(two, "Extender", "pw-ext");
  put_front(two, "Home", "pw-home");
  int reorders = 0, now = 0;
  for (int i = 0; i < 20; i++) {
    const char *ssid = i % 2 == 0 ? "Extender" : "Home";
    const char *password = i % 2 == 0 ? "pw-ext" : "pw-home";
    const Front kind = front_change(two, ssid, password);
    if (put_front(two, ssid, password))
      reorders++;
    if (kind == Front::CONTENT)
      now++;
  }
  CHECK(reorders == 20);
  CHECK(now == 0);
  CHECK(names(two) == "Home,Extender");
}

static void test_cap_at_max() {
  NetworkList l;
  clear(l);
  CHECK(put_front(l, "n1", ""));
  CHECK(put_front(l, "n2", ""));
  CHECK(put_front(l, "n3", ""));
  CHECK(put_front(l, "n4", ""));
  CHECK(put_front(l, "n5", ""));
  CHECK(l.count == MAX_NETWORKS);
  CHECK(names(l) == "n5,n4,n3,n2,n1");
  // The sixth pushes the oldest off the end.
  CHECK(put_front(l, "n6", ""));
  CHECK(l.count == MAX_NETWORKS);
  CHECK(names(l) == "n6,n5,n4,n3,n2");
  CHECK(find(l, "n1") == -1);
  // Moving a known one up on a full list drops nothing.
  CHECK(put_front(l, "n3", ""));
  CHECK(names(l) == "n3,n6,n5,n4,n2");
  CHECK(l.count == MAX_NETWORKS);
  CHECK(valid(l));
}

static void test_remove() {
  NetworkList l;
  clear(l);
  put_front(l, "c", "");
  put_front(l, "b", "");
  put_front(l, "a", "");
  CHECK(!remove(l, "zzz"));
  CHECK(!remove(l, ""));
  CHECK(!remove(l, nullptr));
  CHECK(remove(l, "b"));
  CHECK(names(l) == "a,c");
  CHECK(l.count == 2);
  // The freed slot is blank, so a saved list carries no stale password.
  CHECK(l.nets[2].ssid[0] == '\0');
  CHECK(l.nets[2].password[0] == '\0');
  CHECK(remove(l, "a"));
  CHECK(names(l) == "c");
  CHECK(remove(l, "c"));
  CHECK(l.count == 0);
  CHECK(valid(l));
  CHECK(!remove(l, "c"));
}

static void test_blank_and_long_names() {
  NetworkList l;
  clear(l);
  CHECK(!put_front(l, "", "pw"));
  CHECK(!put_front(l, nullptr, "pw"));
  CHECK(l.count == 0);
  // 32 characters is the longest a network name can be; 33 is refused.
  std::string max(32, 'x'), over(33, 'x');
  CHECK(put_front(l, max.c_str(), ""));
  CHECK(l.count == 1);
  CHECK(strlen(l.nets[0].ssid) == 32);
  CHECK(!put_front(l, over.c_str(), ""));
  CHECK(l.count == 1);
  // Likewise a 64 character password fits and 65 does not.
  std::string pmax(64, 'p'), pover(65, 'p');
  CHECK(put_front(l, "n", pmax.c_str()));
  CHECK(strlen(l.nets[0].password) == 64);
  CHECK(!put_front(l, "m", pover.c_str()));
  CHECK(find(l, "m") == -1);
  // A null password is an open network.
  CHECK(put_front(l, "open", nullptr));
  CHECK(l.nets[0].password[0] == '\0');
  CHECK(valid(l));
}

static void test_valid_rejects_bad_flash() {
  NetworkList l;
  clear(l);
  CHECK(valid(l));
  l.count = MAX_NETWORKS + 1;
  CHECK(!valid(l));
  clear(l);
  put_front(l, "ok", "");
  // A blank name inside the count is corrupt.
  l.count = 2;
  CHECK(!valid(l));
  l.count = 1;
  CHECK(valid(l));
  // An unterminated name or password is corrupt.
  memset(l.nets[0].ssid, 'x', SSID_SIZE);
  CHECK(!valid(l));
  clear(l);
  put_front(l, "ok", "");
  memset(l.nets[0].password, 'x', PASSWORD_SIZE);
  CHECK(!valid(l));
}

// ESPHome's one slot, as the app's setup, the hotspot page and Reset Wi-Fi
// in older firmware write it and as the component rewrites it after a forget.
struct Slot {
  std::string ssid, password;
};

// A boot as SavedNetworks::setup() does it: the list from flash meets the slot.
static bool boot(NetworkList &l, const Slot &slot, Network *pending = nullptr) {
  return merge_slot(l, slot.ssid.c_str(), slot.password.c_str(), pending);
}

// POST /gameday/wifi?forget= as SavedNetworks::forget() does it.
static bool forget_net(NetworkList &l, Slot &slot, const char *ssid) {
  bool removed = false;
  const Network *front = forget(l, ssid, &removed);
  if (front != nullptr)
    slot = Slot{front->ssid, front->password};
  return removed;
}

static void test_slot_hash() {
  CHECK(slot_hash("Home", "pw") != 0);
  CHECK(slot_hash("", "") != 0);
  CHECK(slot_hash("Home", "pw") == slot_hash("Home", "pw"));
  CHECK(slot_hash("Home", "pw") != slot_hash("Home", "pw2"));
  CHECK(slot_hash("Home", "pw") != slot_hash("Home2", "pw"));
  // The separator keeps the name and password apart.
  CHECK(slot_hash("ab", "c") != slot_hash("a", "bc"));
  CHECK(slot_hash("Home", nullptr) == slot_hash("Home", ""));
}

static void test_migration_from_one_network() {
  // A panel updating from 1.5.5: no list in flash, home in ESPHome's slot.
  NetworkList l;
  clear(l);
  Slot slot{"Home", "pw-home"};
  CHECK(boot(l, slot));
  CHECK(names(l) == "Home");
  CHECK(strcmp(l.nets[0].password, "pw-home") == 0);
  CHECK(l.slot_hash == slot_hash("Home", "pw-home"));
  // The next boot has nothing new to take.
  CHECK(!boot(l, slot));
  CHECK(names(l) == "Home");
  // An open network in the slot comes over too.
  clear(l);
  CHECK(boot(l, Slot{"Cafe", ""}));
  CHECK(names(l) == "Cafe");
}

static void test_changed_slot_is_added() {
  NetworkList l;
  clear(l);
  Slot slot{"Home", "pw-home"};
  boot(l, slot);
  // The app sets the panel up on a phone hotspot, and the panel restarts
  // before it connects: the slot is new, so it is tried first this boot,
  // and stored once it connects.
  Network pending{};
  slot = Slot{"iPhone", "pw-phone"};
  CHECK(boot(l, slot, &pending));
  CHECK(names(l) == "Home");
  CHECK(strcmp(pending.ssid, "iPhone") == 0);
  CHECK(strcmp(pending.password, "pw-phone") == 0);
  CHECK(put_front(l, pending.ssid, pending.password));  // wifi: on_connect
  CHECK(names(l) == "iPhone,Home");
  CHECK(!boot(l, slot, &pending));
  CHECK(pending.ssid[0] == '\0');

  // Set up on the hotspot without a restart: it connects and goes first,
  // then the panel gets home and Home goes first again. At the next boot
  // the slot still holds the hotspot, which the list already has with that
  // password: the order the panel learned since stays, only the hash is
  // recorded.
  clear(l);
  slot = Slot{"Home", "pw-home"};
  boot(l, slot);
  slot = Slot{"iPhone", "pw-phone"};    // the app's setup writes the slot
  put_front(l, "iPhone", "pw-phone");  // wifi: on_connect
  put_front(l, "Home", "pw-home");     // back home
  CHECK(boot(l, slot));
  CHECK(names(l) == "Home,iPhone");
  CHECK(l.slot_hash == slot_hash("iPhone", "pw-phone"));
  CHECK(!boot(l, slot));
  // A new password for a known network may be mistyped: the list keeps the
  // one that worked, and the new one comes back as pending, to try first
  // this boot. Connecting with it (wifi: on_connect) is what stores it.
  slot = Slot{"Home", "pw-new"};
  CHECK(boot(l, slot, &pending));
  CHECK(names(l) == "Home,iPhone");
  CHECK(strcmp(l.nets[0].password, "pw-home") == 0);
  CHECK(strcmp(pending.ssid, "Home") == 0);
  CHECK(strcmp(pending.password, "pw-new") == 0);
  CHECK(l.slot_hash == slot_hash("Home", "pw-new"));
  // It did not connect: the next boot has nothing pending and the saved
  // password is still there.
  CHECK(!boot(l, slot, &pending));
  CHECK(pending.ssid[0] == '\0');
  CHECK(strcmp(l.nets[0].password, "pw-home") == 0);
  // A later network, iPhone, with a new password that does connect.
  slot = Slot{"iPhone", "pw-phone2"};
  CHECK(boot(l, slot, &pending));
  CHECK(names(l) == "Home,iPhone");
  CHECK(strcmp(l.nets[1].password, "pw-phone") == 0);
  CHECK(strcmp(pending.ssid, "iPhone") == 0);
  CHECK(put_front(l, pending.ssid, pending.password));  // wifi: on_connect
  CHECK(names(l) == "iPhone,Home");
  CHECK(strcmp(l.nets[0].password, "pw-phone2") == 0);
  CHECK(!boot(l, slot, &pending));
  CHECK(pending.ssid[0] == '\0');
  // Without somewhere to put it the new password is dropped, never saved.
  slot = Slot{"Home", "pw-other"};
  CHECK(boot(l, slot));
  CHECK(strcmp(l.nets[1].password, "pw-home") == 0);
  // A network the list does not have is pending the same way.
  slot = Slot{"Cabin", "pw-cabin"};
  CHECK(boot(l, slot, &pending));
  CHECK(names(l) == "iPhone,Home");
  CHECK(strcmp(pending.ssid, "Cabin") == 0);
  // Without somewhere to put it, it is dropped too.
  slot = Slot{"Lake", "pw-lake"};
  CHECK(boot(l, slot));
  CHECK(names(l) == "iPhone,Home");
}

// A name typed wrong on the hotspot page, in an outage or in setup after
// Reset Wi-Fi, and the panel restarts before it joins anything: the typo is
// tried first that boot only, never listed, and a full list keeps its
// bottom network, which works.
static void test_never_joined_name_is_not_stored() {
  NetworkList l;
  clear(l);
  Slot slot{"Cabin", "pw-cabin"};
  boot(l, slot);
  put_front(l, "Friend", "pw-friend");
  put_front(l, "Library", "");
  put_front(l, "iPhone", "pw-phone");
  put_front(l, "Home", "pw-home");
  CHECK(names(l) == "Home,iPhone,Library,Friend,Cabin");
  // The hotspot page writes the typo to ESPHome's slot.
  slot = Slot{"Hoem", "pw-home"};
  Network pending{};
  CHECK(boot(l, slot, &pending));  // changed: the hash is recorded
  CHECK(names(l) == "Home,iPhone,Library,Friend,Cabin");
  CHECK(strcmp(l.nets[4].password, "pw-cabin") == 0);
  CHECK(strcmp(pending.ssid, "Hoem") == 0);
  CHECK(find(l, "Hoem") == -1);
  // The minute passes and nothing connects. The restart after: nothing new
  // in the slot, nothing pending, the five as they were.
  CHECK(!boot(l, slot, &pending));
  CHECK(pending.ssid[0] == '\0');
  CHECK(names(l) == "Home,iPhone,Library,Friend,Cabin");
  // A flash round trip keeps it that way.
  NetworkList back;
  memcpy(&back, &l, sizeof(back));
  CHECK(valid(back));
  CHECK(!boot(back, slot, &pending));
  CHECK(names(back) == "Home,iPhone,Library,Friend,Cabin");
  // The right name typed next time joins, and only then goes first; the
  // bottom one drops as for any new network that worked.
  slot = Slot{"Hotel", "pw-hotel"};
  CHECK(boot(l, slot, &pending));
  CHECK(names(l) == "Home,iPhone,Library,Friend,Cabin");
  CHECK(put_front(l, pending.ssid, pending.password));  // wifi: on_connect
  CHECK(names(l) == "Hotel,Home,iPhone,Library,Friend");
  // A name too long to keep is not pending either.
  slot = Slot{std::string(SSID_SIZE, 'n'), "pw"};
  CHECK(boot(l, slot, &pending));
  CHECK(pending.ssid[0] == '\0');
  CHECK(names(l) == "Hotel,Home,iPhone,Library,Friend");
}

static void test_blank_slot_keeps_the_list() {
  NetworkList l;
  clear(l);
  Slot slot{"Home", "pw-home"};
  boot(l, slot);
  put_front(l, "iPhone", "pw-phone");
  const uint32_t hash = l.slot_hash;
  // Save on the hotspot page with no network picked blanks ESPHome's slot.
  // The saved networks stay, and so does what the list last saw in the slot.
  slot = Slot{"", ""};
  CHECK(!boot(l, slot));
  CHECK(names(l) == "iPhone,Home");
  CHECK(l.slot_hash == hash);
  CHECK(!merge_slot(l, nullptr, nullptr));
  CHECK(l.count == 2);
  // A real setup afterwards is tried first, and stored once it connects.
  Network pending{};
  slot = Slot{"Cabin", "pw-cabin"};
  CHECK(boot(l, slot, &pending));
  CHECK(strcmp(pending.ssid, "Cabin") == 0);
  CHECK(names(l) == "iPhone,Home");
}

static void test_forget_survives_a_restart() {
  // Home first, then set up on a phone hotspot at a bar: the slot holds the
  // hotspot. Back home the panel connects to Home again.
  NetworkList l;
  clear(l);
  Slot slot{"Home", "pw-home"};
  boot(l, slot);
  slot = Slot{"iPhone", "pw-phone"};
  boot(l, slot);
  put_front(l, "iPhone", "pw-phone");  // wifi: on_connect
  put_front(l, "Home", "pw-home");
  CHECK(names(l) == "Home,iPhone");
  // Forget the hotspot, the slot's network, and restart: it stays forgotten,
  // and the slot now holds Home for firmware rolled back to one network.
  CHECK(forget_net(l, slot, "iPhone"));
  CHECK(names(l) == "Home");
  CHECK(slot.ssid == "Home");
  CHECK(slot.password == "pw-home");
  CHECK(!boot(l, slot));
  CHECK(names(l) == "Home");
  CHECK(find(l, "iPhone") == -1);

  // A setup made since boot is in the slot but not yet hashed: the panel
  // was set up on a friend's network and connected, then it is forgotten
  // before any restart. It must not come back from the slot either.
  slot = Slot{"Friend", "pw-friend"};
  put_front(l, "Friend", "pw-friend");  // wifi: on_connect
  CHECK(names(l) == "Friend,Home");
  CHECK(forget_net(l, slot, "Friend"));
  CHECK(slot.ssid == "Home");
  CHECK(!boot(l, slot));
  CHECK(names(l) == "Home");

  // Forgetting one that is not the slot's leaves the slot on the front one.
  put_front(l, "Office", "pw-office");
  put_front(l, "Home", "pw-home");
  CHECK(forget_net(l, slot, "Office"));
  CHECK(slot.ssid == "Home");
  CHECK(!boot(l, slot));
  CHECK(names(l) == "Home");

  // Not saved: nothing changes.
  Slot before = slot;
  CHECK(!forget_net(l, slot, "nope"));
  CHECK(slot.ssid == before.ssid);
}

static void test_forget_the_last_network() {
  NetworkList l;
  clear(l);
  Slot slot{"Home", "pw-home"};
  boot(l, slot);
  // The list empties but the slot keeps Home, so the panel is never left
  // with nothing to join, and the next boot reads it back into the list.
  CHECK(forget_net(l, slot, "Home"));
  CHECK(l.count == 0);
  CHECK(slot.ssid == "Home");
  CHECK(boot(l, slot));
  CHECK(names(l) == "Home");
  CHECK(strcmp(l.nets[0].password, "pw-home") == 0);
  CHECK(!boot(l, slot));
  CHECK(names(l) == "Home");
}

// Forget the only network, then add another before a restart: the one in
// the slot, which still works, comes back ahead of it at the next boot.
static void test_forget_the_last_then_add() {
  NetworkList l;
  clear(l);
  Slot slot{"Home", "pw-home"};
  boot(l, slot);
  CHECK(forget_net(l, slot, "Home"));
  CHECK(add_second(l, "iPhone", "pw-phone") == Added::NEW);
  CHECK(names(l) == "iPhone");
  boot(l, slot);
  CHECK(find(l, "Home") >= 0);
  CHECK(names(l) == "Home,iPhone");
}

// Forget on the device page or in the app: the panel leaves the network it
// is on only when that is the one forgotten and another is left to join.
static void test_forget_leaves_now() {
  NetworkList l;
  clear(l);
  put_front(l, "iPhone", "pw-phone");
  put_front(l, "Home", "pw-home");
  bool removed = false;
  // On Home, Home forgotten, iPhone left: it moves now.
  forget(l, "Home", &removed);
  CHECK(removed && leaves_now(l, "Home", "Home"));
  // On iPhone, a network it is not on forgotten: it stays.
  clear(l);
  put_front(l, "iPhone", "pw-phone");
  put_front(l, "Home", "pw-home");
  forget(l, "Home", &removed);
  CHECK(!leaves_now(l, "Home", "iPhone"));
  // On nothing (setup mode, or between networks): nothing to leave.
  CHECK(!leaves_now(l, "Home", ""));
  CHECK(!leaves_now(l, "Home", nullptr));
  // On Home, the only one, forgotten: the slot keeps it, so it stays.
  clear(l);
  put_front(l, "Home", "pw-home");
  forget(l, "Home", &removed);
  CHECK(removed && l.count == 0 && !leaves_now(l, "Home", "Home"));
  // A name that only starts like the one it is on is another network.
  clear(l);
  put_front(l, "Home", "pw-home");
  put_front(l, "Home-5G", "pw-5g");
  forget(l, "Home", &removed);
  CHECK(!leaves_now(l, "Home", "Home-5G"));
  // Three saved, on the front one: it leaves, and the next one is tried first.
  clear(l);
  put_front(l, "Friend", "pw-friend");
  put_front(l, "iPhone", "pw-phone");
  put_front(l, "Home", "pw-home");
  const Network *next = forget(l, "Home", &removed);
  CHECK(leaves_now(l, "Home", "Home"));
  CHECK(next != nullptr && strcmp(next->ssid, "iPhone") == 0);
  // On the second one and it is forgotten: it leaves too.
  clear(l);
  put_front(l, "iPhone", "pw-phone");
  put_front(l, "Home", "pw-home");
  forget(l, "iPhone", &removed);
  CHECK(leaves_now(l, "iPhone", "iPhone"));
}

// Ticks every 10 s like gd_setup_window; the first second it restarts at, or 0.
static uint32_t restart_at(bool (*busy)(uint32_t), uint32_t failed_at) {
  SetupWindow w;
  for (uint32_t t = 10; t <= 30 * 60; t += 10)
    if (w.restart_due(t, busy(t), t >= failed_at))
      return t;
  return 0;
}

static void test_setup_window() {
  const uint32_t never = UINT32_MAX;
  // Nobody comes: the 15 minutes run out.
  CHECK(restart_at([](uint32_t) { return false; }, never) == 15 * 60);
  // Someone on Bluetooth or the hotspot the whole time: 10 more minutes at most.
  CHECK(restart_at([](uint32_t) { return true; }, never) == 25 * 60);
  // Still there at 15 minutes, gone at 18: restart at once.
  CHECK(restart_at([](uint32_t t) { return t >= 14 * 60 && t < 18 * 60; }, never) == 18 * 60);
  // Comes and goes without a failed handover: the window stays 15 minutes.
  CHECK(restart_at([](uint32_t t) { return t >= 60 && t < 120; }, never) == 15 * 60);

  // The app connects at 1 min, the handover fails at 2, the owner retries
  // over Bluetooth until 5 and closes the app: a minute later, back on the
  // saved networks.
  CHECK(restart_at([](uint32_t t) { return t >= 60 && t < 300; }, 120) == 360);
  // Back in the app 30 s after leaving: the minute starts over when it leaves again.
  CHECK(restart_at([](uint32_t t) { return (t >= 60 && t < 300) || (t >= 330 && t < 400); }, 120) == 460);
  // The app drops during the handover; the failure 30 s later starts the minute.
  // (A handover under way counts as busy, so idle starts at the failure.)
  CHECK(restart_at([](uint32_t t) { return t >= 60 && t < 200; }, 200) == 260);
  // Never more than 25 minutes, failure or not.
  CHECK(restart_at([](uint32_t) { return true; }, 120) == 25 * 60);
}

// A name that starts another one, or differs from it only in case, is a
// network of its own: a router's 2.4 GHz and 5 GHz names often share a start.
static void test_names_that_share_a_start() {
  NetworkList l;
  clear(l);
  CHECK(put_front(l, "Home-5G", "pw-5g"));
  CHECK(find(l, "Home") == -1);
  CHECK(put_front(l, "Home", "pw-home"));
  CHECK(names(l) == "Home,Home-5G");
  CHECK(find(l, "Home-5G") == 1);
  CHECK(put_front(l, "home", "pw-lower"));
  CHECK(names(l) == "home,Home,Home-5G");
  CHECK(find(l, "Home-5G-2") == -1);
  CHECK(strcmp(l.nets[2].password, "pw-5g") == 0);
  // Forgetting the short name keeps the longer one, and the other way round.
  bool removed = false;
  const Network *slot = forget(l, "Home", &removed);
  CHECK(removed && names(l) == "home,Home-5G");
  CHECK(slot != nullptr && strcmp(slot->ssid, "home") == 0);
  CHECK(remove(l, "Home-5G"));
  CHECK(names(l) == "home");
  CHECK(!remove(l, "hom"));
  // A changed slot under the longer name is that network, not the shorter
  // one: a new network, pending, and the shorter one keeps its password.
  clear(l);
  CHECK(merge_slot(l, "Home", "pw-home"));
  Network pending;
  CHECK(merge_slot(l, "Home-5G", "pw-5g", &pending));
  CHECK(names(l) == "Home");
  CHECK(strcmp(pending.ssid, "Home-5G") == 0);
  CHECK(strcmp(l.nets[0].password, "pw-home") == 0);
}

// A network typed in on the device page or in the app goes second, behind
// the one the panel is on, and joining it later moves it up as usual.
static void test_add_second() {
  NetworkList l;
  clear(l);
  // Nothing saved: it is the only one.
  CHECK(add_second(l, "Home", "pw-home") == Added::NEW);
  CHECK(names(l) == "Home");
  CHECK(add_second(l, "iPhone", "pw-phone") == Added::NEW);
  CHECK(names(l) == "Home,iPhone");
  CHECK(add_second(l, "Cabin", "pw-cabin") == Added::NEW);
  CHECK(names(l) == "Home,Cabin,iPhone");
  // A saved one keeps its place and takes the new password, shorter too.
  CHECK(add_second(l, "iPhone", "pw2") == Added::UPDATED);
  CHECK(names(l) == "Home,Cabin,iPhone");
  CHECK(strcmp(l.nets[2].password, "pw2") == 0);
  CHECK(l.nets[2].password[4] == '\0' && l.nets[2].password[6] == '\0');
  // An open network has no password.
  CHECK(add_second(l, "Library", nullptr) == Added::NEW);
  CHECK(names(l) == "Home,Library,Cabin,iPhone");
  CHECK(l.nets[1].password[0] == '\0');
  // Full: the last one drops off, the front one stays.
  CHECK(add_second(l, "Bar", "pw-bar") == Added::NEW);
  CHECK(l.count == MAX_NETWORKS);
  CHECK(add_second(l, "Friend", "pw-friend") == Added::NEW);
  CHECK(l.count == MAX_NETWORKS);
  CHECK(names(l) == "Home,Friend,Bar,Library,Cabin");
  CHECK(find(l, "iPhone") == -1);
  // Joining it puts it at the front.
  CHECK(put_front(l, "Friend", "pw-friend"));
  CHECK(names(l) == "Friend,Home,Bar,Library,Cabin");
  CHECK(valid(l));
  // Blank and too long names and passwords change nothing.
  const std::string before = names(l);
  CHECK(add_second(l, "", "pw") == Added::NONE);
  CHECK(add_second(l, nullptr, "pw") == Added::NONE);
  CHECK(add_second(l, std::string(SSID_SIZE, 'n').c_str(), "pw") == Added::NONE);
  CHECK(add_second(l, "Long", std::string(PASSWORD_SIZE, 'p').c_str()) == Added::NONE);
  CHECK(add_second(l, std::string(SSID_SIZE - 1, 'n').c_str(), std::string(PASSWORD_SIZE - 1, 'p').c_str()) ==
        Added::NEW);
  CHECK(l.nets[1].ssid[SSID_SIZE - 2] == 'n' && l.nets[1].password[PASSWORD_SIZE - 2] == 'p');
  CHECK(names(l) != before);
  CHECK(valid(l));
  // A slot hash is untouched: adding writes nothing to ESPHome's slot.
  clear(l);
  CHECK(merge_slot(l, "Home", "pw-home"));
  const uint32_t h = l.slot_hash;
  add_second(l, "Cabin", "pw-cabin");
  CHECK(l.slot_hash == h);
  CHECK(!merge_slot(l, "Home", "pw-home"));
  CHECK(names(l) == "Home,Cabin");
}

// Steps a fresh state through the events in order and returns the reason.
static LostReason after(std::initializer_list<LostEvent> events) {
  uint8_t s = 0;
  for (LostEvent e : events)
    s = lost_step(s, e);
  return lost_reason(s);
}

static void test_lost_reason() {
  using E = LostEvent;
  using R = LostReason;
  // Nothing known yet: just dropped, or a scan that showed the network.
  CHECK(after({}) == R::UNKNOWN);
  CHECK(after({E::SCAN_SEEN}) == R::UNKNOWN);
  // Router off or out of range: the scan has none of the saved networks.
  CHECK(after({E::SCAN_NOT_SEEN}) == R::NOT_SEEN);
  CHECK(after({E::SCAN_SEEN, E::SCAN_NOT_SEEN}) == R::NOT_SEEN);
  // A changed password: in the scan, then the handshake fails, twice.
  CHECK(after({E::SCAN_SEEN, E::JOIN_FAILED}) == R::UNKNOWN);
  CHECK(after({E::SCAN_SEEN, E::JOIN_FAILED, E::JOIN_FAILED}) == R::JOIN_FAILS);
  // ESPHome scans again between rounds of tries; a scan that shows the
  // network keeps the count.
  CHECK(after({E::SCAN_SEEN, E::JOIN_FAILED, E::SCAN_SEEN, E::JOIN_FAILED}) == R::JOIN_FAILS);
  CHECK(after({E::SCAN_SEEN, E::JOIN_FAILED, E::JOIN_FAILED, E::SCAN_SEEN}) == R::JOIN_FAILS);
  // Many failures stay JOIN_FAILS: the count stops at two and never wraps
  // into the scan bits.
  {
    uint8_t s = 0;
    for (int i = 0; i < 300; i++)
      s = lost_step(s, E::JOIN_FAILED);
    CHECK(lost_reason(s) == R::JOIN_FAILS);
    CHECK(lost_fails(s) == JOIN_FAILS_NEEDED);
    CHECK((s & LOST_SCAN_MASK) == LOST_SCAN_SEEN);
  }
  // The router went off after the password failures: the scan without it
  // wins, and the count starts again.
  CHECK(after({E::JOIN_FAILED, E::JOIN_FAILED, E::SCAN_NOT_SEEN}) == R::NOT_SEEN);
  CHECK(after({E::JOIN_FAILED, E::SCAN_NOT_SEEN, E::JOIN_FAILED}) == R::UNKNOWN);
  // A failed join means the network was there.
  CHECK(after({E::SCAN_NOT_SEEN, E::JOIN_FAILED}) == R::UNKNOWN);
  CHECK(after({E::SCAN_NOT_SEEN, E::JOIN_FAILED, E::JOIN_FAILED}) == R::JOIN_FAILS);
  // Back on a network, or the app's handover began or ended: start over.
  CHECK(after({E::JOIN_FAILED, E::JOIN_FAILED, E::START_OVER}) == R::UNKNOWN);
  CHECK(after({E::SCAN_NOT_SEEN, E::START_OVER}) == R::UNKNOWN);
  CHECK(lost_step(0x0E, E::START_OVER) == 0);
  // The count after a connect starts from zero.
  CHECK(after({E::JOIN_FAILED, E::START_OVER, E::JOIN_FAILED}) == R::UNKNOWN);

  // Which disconnect reasons are failed joins (numbers from ESP-IDF 5.5's
  // esp_wifi_types_generic.h). A wrong WPA2 password, a wrong WPA3 password,
  // and a router changed to a security the panel can't use are; the drop
  // itself, a network not found, one too weak and a leave are not.
  CHECK(join_failure(15));   // 4-way handshake timeout
  CHECK(join_failure(204));  // handshake timeout
  CHECK(join_failure(202));  // auth fail
  CHECK(join_failure(210));  // no AP with a compatible security
  CHECK(join_failure(211));  // no AP above the auth mode threshold
  CHECK(join_failure(2) && join_failure(14) && join_failure(23) && join_failure(203) && join_failure(205));
  CHECK(!join_failure(200));  // beacon timeout: the drop
  CHECK(!join_failure(201));  // no AP found
  CHECK(!join_failure(212));  // too weak
  CHECK(!join_failure(8));    // assoc leave, ESPHome's own
  CHECK(!join_failure(0));
  CHECK(!join_failure(255));
  CHECK(!join_failure(15 + 256));  // ESP-IDF's reason is 16 bits; no wrap onto 15

  // A network that hides its name, and no saved name: on its own it reads as
  // not seen (a neighbor's hidden network beside a router that is off), and
  // after a failed join it keeps the count (the saved network may be the
  // hidden one, and the failure proved it in range).
  CHECK(after({E::SCAN_ONLY_HIDDEN}) == R::NOT_SEEN);
  CHECK(after({E::SCAN_SEEN, E::SCAN_ONLY_HIDDEN}) == R::NOT_SEEN);
  CHECK(after({E::SCAN_ONLY_HIDDEN, E::JOIN_FAILED, E::SCAN_ONLY_HIDDEN}) == R::UNKNOWN);
  CHECK(after({E::SCAN_ONLY_HIDDEN, E::JOIN_FAILED, E::SCAN_ONLY_HIDDEN, E::JOIN_FAILED}) == R::JOIN_FAILS);
  CHECK(after({E::SCAN_ONLY_HIDDEN, E::JOIN_FAILED, E::JOIN_FAILED, E::SCAN_ONLY_HIDDEN}) == R::JOIN_FAILS);
  // A scan with nothing at all still starts over: the hidden one is gone too.
  CHECK(after({E::SCAN_ONLY_HIDDEN, E::JOIN_FAILED, E::JOIN_FAILED, E::SCAN_NOT_SEEN}) == R::NOT_SEEN);
  // The app's Look again with a hidden saved network whose password changed,
  // after two failed joins. Its scan left hidden networks out, so it read as
  // the scan above, without the saved network: not in range. It lists them
  // now, as the Wi-Fi component's own scans do, and the count stays.
  CHECK(after({E::SCAN_ONLY_HIDDEN, E::JOIN_FAILED, E::JOIN_FAILED, E::SCAN_ONLY_HIDDEN}) == R::JOIN_FAILS);

  // The advert's flags byte, worked out by hand: 0x80 always, 0x01 with a
  // saved network, the reason times 2 on top.
  CHECK(advert_flags(false, R::UNKNOWN) == 0x80);
  CHECK(advert_flags(false, R::JOIN_FAILS) == 0x80);
  CHECK(advert_flags(true, R::UNKNOWN) == 0x81);
  CHECK(advert_flags(true, R::NOT_SEEN) == 0x83);
  CHECK(advert_flags(true, R::JOIN_FAILS) == 0x85);
}

// Which events count, by hand: the app's handover and the quiet after it keep
// failed joins out, and a scan counts only off Wi-Fi.
static void test_lost_gate() {
  using E = LostEvent;
  LostGate off;  // off Wi-Fi, no handover
  CHECK(lost_counts(off, E::JOIN_FAILED, 5000));
  CHECK(lost_counts(off, E::SCAN_SEEN, 5000));
  CHECK(lost_counts(off, E::SCAN_NOT_SEEN, 5000));
  CHECK(lost_counts(off, E::START_OVER, 5000));

  LostGate app = off;  // the app's network is being tried
  app.handover = true;
  CHECK(!lost_counts(app, E::JOIN_FAILED, 5000));
  CHECK(lost_counts(app, E::SCAN_NOT_SEEN, 5000));  // scans still say whether a saved one is there
  CHECK(lost_counts(app, E::START_OVER, 5000));

  // The handover failed at 40000 ms: quiet until 43000.
  LostGate quiet = off;
  quiet.quiet_until_ms = 40000 + HANDOVER_QUIET_MS;
  CHECK(quiet.quiet_until_ms == 43000);
  CHECK(!lost_counts(quiet, E::JOIN_FAILED, 40000));
  CHECK(!lost_counts(quiet, E::JOIN_FAILED, 42999));
  CHECK(lost_counts(quiet, E::JOIN_FAILED, 43000));
  CHECK(lost_counts(quiet, E::JOIN_FAILED, 100000));
  CHECK(lost_counts(quiet, E::SCAN_SEEN, 41000));
  // Across millis() coming round: failed at 0xFFFFFC00, 1024 ms before it,
  // so quiet until 3000 - 1024 = 1976 = 0x7B8.
  LostGate wrap = off;
  wrap.quiet_until_ms = 0xFFFFFC00u + HANDOVER_QUIET_MS;
  CHECK(wrap.quiet_until_ms == 0x000007B8u);
  CHECK(!lost_counts(wrap, E::JOIN_FAILED, 0xFFFFFE00u));
  CHECK(!lost_counts(wrap, E::JOIN_FAILED, 0x00000100u));
  CHECK(!lost_counts(wrap, E::JOIN_FAILED, 0x000007B7u));
  CHECK(lost_counts(wrap, E::JOIN_FAILED, 0x000007B8u));

  // A quiet left set after it passed, read half a turn of millis() (2^31 ms,
  // about 24.9 days) or more later. Its end at 43000 = 0xA7F8:
  // - at 0x8000A7F8 the difference is -2^31: over;
  // - at 0x8000A7F9, 2^31 + 1 ms on, the difference is 0x7FFFFFFF, positive,
  //   which read as 24.9 days still to wait until the quiet's end is bounded;
  // - at 0xFFFFA7F8, 2^32 - 2^16 ms on, the difference is 0x10000 = 65536 ms,
  //   more than a quiet ever is: over;
  // - at 0x0000A7F8 + 0xFFFFE890 = 0x00009088 (37000), a whole turn on less
  //   6000 ms, it is 6000 ms ahead again, which the bound can't tell from a
  //   real quiet. improv_ble clears a quiet once it is over (any event, a
  //   join), so a stale one is never read that late.
  CHECK(quiet_over(0, 5000));
  CHECK(!quiet_over(43000, 42999));
  CHECK(quiet_over(43000, 43000));
  CHECK(quiet_over(43000, 43000u + 0x80000000u));
  CHECK(quiet_over(43000, 0x8000A7F9u));
  CHECK(lost_counts(quiet, E::JOIN_FAILED, 0x8000A7F9u));
  CHECK(lost_counts(quiet, E::JOIN_FAILED, 0xFFFFA7F8u));
  CHECK(!lost_counts(quiet, E::JOIN_FAILED, 40000u));
  // The furthest a quiet is ever set, HANDOVER_QUIET_MS ahead, holds, and so
  // does 1 ms more: where millis() + 3000 comes to 0 (millis() 0xFFFFF448)
  // it is set to 1, which means 1 rather than none. So does one read against
  // a time taken a moment before it was set. Twice the quiet, 6000 ms, is the
  // furthest that still holds.
  CHECK(!quiet_over(43000, 40000));
  CHECK(!quiet_over(1, 0xFFFFF448u));
  CHECK(!quiet_over(43001, 40000));
  CHECK(!quiet_over(46000, 40000));
  CHECK(quiet_over(46001, 40000));
  // Across the wrap the bound still holds the real quiet: 0x7B8 at
  // 0xFFFFFE00 is 2488 ms ahead.
  CHECK(!quiet_over(0x000007B8u, 0xFFFFFE00u));

  // A network not saved yet is being tried (the hotspot page): its failed
  // joins are not the saved networks', scans still are, and either try on
  // its own is enough to keep failed joins out.
  LostGate unsaved = off;
  unsaved.unsaved = true;
  CHECK(!lost_counts(unsaved, E::JOIN_FAILED, 5000));
  CHECK(lost_counts(unsaved, E::SCAN_SEEN, 5000));
  CHECK(lost_counts(unsaved, E::SCAN_NOT_SEEN, 5000));
  CHECK(lost_counts(unsaved, E::SCAN_ONLY_HIDDEN, 5000));
  CHECK(lost_counts(unsaved, E::START_OVER, 5000));
  LostGate both = unsaved;
  both.handover = true;
  CHECK(!lost_counts(both, E::JOIN_FAILED, 5000));
  // Over, with the quiet after it: 43000 as above.
  LostGate after_try = off;
  after_try.quiet_until_ms = 43000;
  CHECK(!lost_counts(after_try, E::JOIN_FAILED, 42000));
  CHECK(lost_counts(after_try, E::JOIN_FAILED, 43000));

  // On a network: scans say nothing; a failed join (the link dropping into a
  // wrong password) still counts, and the disconnect clears link_up first.
  LostGate on = off;
  on.link_up = true;
  CHECK(!lost_counts(on, E::SCAN_SEEN, 5000));
  CHECK(!lost_counts(on, E::SCAN_NOT_SEEN, 5000));
  CHECK(!lost_counts(on, E::SCAN_ONLY_HIDDEN, 5000));
  CHECK(lost_counts(on, E::JOIN_FAILED, 5000));
  CHECK(lost_counts(on, E::START_OVER, 5000));
}

// The hotspot's password: eight characters, five bits each from the random
// source, a value past the 31-letter alphabet dropped. Expected keys worked
// out by hand from the alphabet ABCDEFGHJKMNPQRSTUVWXYZ23456789.
static void test_hotspot_key() {
  HotspotKey k{};

  // 1, 2, 3, 4, 5, 6 in the six 5-bit groups, then 7 and 8: B C D E F G H J
  // (the alphabet skips I).
  const uint32_t first[] = {1u | 2u << 5 | 3u << 10 | 4u << 15 | 5u << 20 | 6u << 25, 7u | 8u << 5};
  size_t at = 0;
  hotspot_key_make(k, [&]() { return first[at++]; });
  CHECK(strcmp(k, "BCDEFGHJ") == 0);
  CHECK(at == 2);

  // All ones: every group is 31, past the alphabet, so the whole number is
  // dropped. Then zeros: A for each group, six from one number, two from the
  // next.
  const uint32_t second[] = {0xFFFFFFFFu, 0u, 0u};
  at = 0;
  hotspot_key_make(k, [&]() { return second[at++]; });
  CHECK(strcmp(k, "AAAAAAAA") == 0);
  CHECK(at == 3);

  // 30, the last letter, is kept: 9.
  const uint32_t third[] = {30u | 30u << 5 | 30u << 10 | 30u << 15 | 30u << 20 | 30u << 25, 30u | 30u << 5};
  at = 0;
  hotspot_key_make(k, [&]() { return third[at++]; });
  CHECK(strcmp(k, "99999999") == 0);
}


// A panel through an outage, one event at a time, the way improv_ble gathers
// its facts. Times are made up; only the order and the gaps matter.
struct FixPanel {
  FixFacts f;
  uint32_t authorized_until = 0;  // the press holds for 3 minutes, as the YAML sets
  uint8_t last = FIX_NONE;
  bool was_on = true;  // it had been on Wi-Fi this boot before the outage
  FixPanel() {
    f.saved = true;
    f.on_wifi = true;
    f.now_ms = 600000;
  }
  uint8_t step() {
    f.pressed = authorized_until != 0 && (int32_t) (authorized_until - f.now_ms) > 0;
    // Improv doesn't time out the press while a phone is connected.
    if (f.ble_link && authorized_until != 0)
      f.pressed = true;
    last = fix_step(f);
    return last;
  }
  void wait(uint32_t s) { f.now_ms += s * 1000; }
  void drop(LostReason r) {
    f.on_wifi = false;
    f.back_on_ms = 0;
    f.reason = r;
  }
  void press() { authorized_until = f.now_ms + 180000; }
  void join() {
    const uint8_t before = step();
    f.on_wifi = true;
    f.joining = false;
    f.failed_ms = 0;
    f.ble_link = false;
    authorized_until = 0;
    f.back_on_ms = fix_back_on(before, was_on, true) ? f.now_ms : 0;
  }
};

static void test_fix_step() {
  using R = LostReason;
  // Router off: lost, press, no phone, the press times out, the router comes
  // back, and a few seconds later the board.
  {
    FixPanel p;
    CHECK(p.step() == FIX_NONE);
    p.drop(R::NOT_SEEN);
    CHECK(p.step() == 1);
    p.press();
    CHECK(p.step() == 3);
    p.wait(25);
    CHECK(p.step() == 3);
    p.wait(180);
    CHECK(p.step() == 1);
    p.join();
    CHECK(p.step() == 6);
    p.wait(10);
    CHECK(p.step() == 0);
  }
  // Password changed: 1 while the reason is unknown, 2 after two failed
  // joins, press, the phone connects and sends the new password, back on.
  {
    FixPanel p;
    p.drop(R::UNKNOWN);
    CHECK(p.step() == 1);
    p.f.reason = R::JOIN_FAILS;
    CHECK(p.step() == 2);
    p.press();
    CHECK(p.step() == 3);
    p.f.ble_link = true;
    CHECK(p.step() == 4);
    p.f.joining = true;
    CHECK(p.step() == 5);
    p.wait(6);
    p.join();
    CHECK(p.step() == 6);
    p.wait(10);
    CHECK(p.step() == 0);
  }
  // New router: the old network is gone, a phone on the hotspot sends the new
  // one.
  {
    FixPanel p;
    p.drop(R::NOT_SEEN);
    CHECK(p.step() == 1);
    p.press();
    CHECK(p.step() == 3);
    p.f.hotspot_client = true;
    CHECK(p.step() == 4);
    p.f.joining = true;
    CHECK(p.step() == 5);
    p.join();
    CHECK(p.step() == 6);
    p.wait(10);
    CHECK(p.step() == 0);
  }
  // A wrong password typed: didn't join for 30 s, then back to the phone,
  // which sends it again right.
  {
    FixPanel p;
    p.drop(R::JOIN_FAILS);
    p.press();
    p.f.ble_link = true;
    CHECK(p.step() == 4);
    p.f.joining = true;
    CHECK(p.step() == 5);
    p.wait(30);
    p.f.joining = false;
    p.f.failed_ms = p.f.now_ms;
    CHECK(p.step() == 7);
    p.wait(29);
    CHECK(p.step() == 7);
    p.wait(6);
    CHECK(p.step() == 4);
    p.f.joining = true;
    CHECK(p.step() == 5);
    p.join();
    CHECK(p.step() == 6);
    p.wait(10);
    CHECK(p.step() == 0);
  }
  // No press: a phone connects over Bluetooth and nothing moves, then the
  // router comes back by itself, which is back on too.
  {
    FixPanel p;
    p.drop(R::JOIN_FAILS);
    CHECK(p.step() == 2);
    p.f.ble_link = true;
    CHECK(p.step() == 2);
    p.wait(200);
    CHECK(p.step() == 2);
    p.join();
    CHECK(p.step() == 6);
    p.wait(10);
    CHECK(p.step() == 0);
  }
  // A failed join with the phone gone afterwards goes back to the press while
  // it holds, then to the lost step.
  {
    FixFacts f;
    f.saved = true;
    f.now_ms = 100000;
    f.failed_ms = 100000 - FIX_DIDNT_JOIN_MS;
    f.pressed = true;
    CHECK(fix_step(f) == 3);
    f.pressed = false;
    f.reason = R::JOIN_FAILS;
    CHECK(fix_step(f) == 2);
    f.failed_ms = 100000 - FIX_DIDNT_JOIN_MS + 1;
    CHECK(fix_step(f) == 7);
  }
  // Joining outranks a failure still showing: the second try is on its way.
  {
    FixFacts f;
    f.saved = true;
    f.now_ms = 50000;
    f.failed_ms = 45000;
    f.joining = true;
    f.ble_link = true;
    f.pressed = true;
    CHECK(fix_step(f) == 5);
  }
  // First setup is never a fix: a new panel, or one after "Reset Wi-Fi",
  // whatever else is going on.
  {
    FixFacts f;
    f.now_ms = 50000;
    f.joining = true;
    f.ble_link = true;
    f.hotspot_client = true;
    f.pressed = true;
    f.failed_ms = 49000;
    f.reason = R::JOIN_FAILS;
    CHECK(fix_step(f) == 0);
  }
  // On Wi-Fi: back on for 5 s after the join, then nothing; a join with no
  // time saved is nothing at once.
  {
    FixFacts f;
    f.saved = true;
    f.on_wifi = true;
    f.now_ms = 70000;
    CHECK(fix_step(f) == 0);
    f.back_on_ms = 70000;
    CHECK(fix_step(f) == 6);
    f.now_ms = 70000 + FIX_BACK_ON_MS - 1;
    CHECK(fix_step(f) == 6);
    f.now_ms = 70000 + FIX_BACK_ON_MS;
    CHECK(fix_step(f) == 0);
    // Across millis() coming round.
    f.back_on_ms = 0xFFFFF000u;
    f.now_ms = 0x00000100u;  // 0x1100 = 4352 ms later
    CHECK(fix_step(f) == 6);
    f.now_ms = 0x00000800u;  // 6144 ms later
    CHECK(fix_step(f) == 0);
  }
  // Which joins are back on: not the first one after power-up with the
  // router there; yes after a drop, or once Bluetooth came on at boot.
  CHECK(!fix_back_on(FIX_LOST_NOT_SEEN, false, false));
  CHECK(fix_back_on(FIX_LOST_NOT_SEEN, true, false));
  CHECK(fix_back_on(FIX_LOST_JOIN_FAILS, false, true));
  CHECK(!fix_back_on(FIX_NONE, true, true));  // first setup

  // The step byte, by hand: 0x80 plus the step.
  CHECK(fix_step_byte(0) == 0x80);
  CHECK(fix_step_byte(1) == 0x81);
  CHECK(fix_step_byte(4) == 0x84);
  CHECK(fix_step_byte(7) == 0x87);

  // Names go out only after the press, on a panel that asks for it.
  CHECK(fix_names_readable(true, true));
  CHECK(!fix_names_readable(true, false));
  CHECK(!fix_names_readable(false, true));
  CHECK(!fix_names_readable(false, false));
}

static void test_fix_names_answer() {
  uint8_t out[300];
  // Two names, worked out by hand: A0, payload 7 (1+4 for "Home", 1+1 for
  // "B"), then 04 'H' 'o' 'm' 'e' 01 'B', then the sum's low byte.
  {
    const char *names[] = {"Home", "B"};
    const size_t n = fix_names_answer(out, sizeof(out), names, 2);
    const uint8_t want[] = {0xA0, 0x07, 0x04, 'H', 'o', 'm', 'e', 0x01, 'B', 0x00};
    unsigned sum = 0;
    for (size_t i = 0; i + 1 < sizeof(want); i++)
      sum += want[i];
    CHECK(n == sizeof(want));
    CHECK(memcmp(out, want, sizeof(want) - 1) == 0);
    CHECK(out[n - 1] == (uint8_t) sum);
    CHECK((uint8_t) sum == 0x77);  // A0+07+04+48+6F+6D+65+01+42 = 0x277
  }
  // The network that refused the panel goes first: the app asks for its
  // password. One not saved, or none, changes nothing.
  {
    const char *names[] = {"Home", "Lake", "Cabin"};
    auto order = [&names]() { return std::string(names[0]) + "," + names[1] + "," + names[2]; };
    fix_names_lost_first(names, 3, "Cabin");
    CHECK(order() == "Cabin,Home,Lake");
    fix_names_lost_first(names, 3, "Cabin");
    CHECK(order() == "Cabin,Home,Lake");
    fix_names_lost_first(names, 3, "Hotel");
    fix_names_lost_first(names, 3, "");
    fix_names_lost_first(names, 0, "Lake");
    CHECK(order() == "Cabin,Home,Lake");
  }
  // Before the press: an empty list, A0 00 A0.
  {
    const size_t n = fix_names_answer(out, sizeof(out), nullptr, 0);
    CHECK(n == 3);
    CHECK(out[0] == 0xA0 && out[1] == 0x00 && out[2] == 0xA0);
  }
  // Five networks with 32-character names, the most the panel keeps: 165
  // bytes of payload, all of them fit.
  {
    char a[5][33];
    const char *names[5];
    for (int i = 0; i < 5; i++) {
      memset(a[i], 'a' + i, 32);
      a[i][32] = 0;
      names[i] = a[i];
    }
    const size_t n = fix_names_answer(out, sizeof(out), names, 5);
    CHECK(n == 3 + 5 * 33);
    CHECK(out[1] == 165);
    CHECK(out[2 + 4 * 33] == 32 && out[3 + 4 * 33] == 'e');
  }
  // A buffer too small: the names that fit, the rest left out, never past
  // the end. 10 bytes hold "Home" (5) but not "Cabin" (6) after it.
  {
    const char *names[] = {"Home", "Cabin"};
    memset(out, 0xEE, sizeof(out));
    const size_t n = fix_names_answer(out, 10, names, 2);
    CHECK(n == 8);
    CHECK(out[1] == 5);
    CHECK(out[10] == 0xEE);
    CHECK(fix_names_answer(out, 2, names, 2) == 0);
    CHECK(fix_names_answer(nullptr, 10, names, 2) == 0);
  }
  // The payload caps at 255 bytes: a ninth 32-character name would make 297.
  {
    char a[9][33];
    const char *names[9];
    for (int i = 0; i < 9; i++) {
      memset(a[i], 'k', 32);
      a[i][32] = 0;
      names[i] = a[i];
    }
    const size_t n = fix_names_answer(out, sizeof(out), names, 9);
    CHECK(out[1] == 7 * 33);  // 231; an eighth would make 264
    CHECK(n == 3 + 7 * 33);
  }
}

int main() {
  test_add_second();
  test_put_front_and_order();
  test_front_change();
  test_names_that_share_a_start();
  test_cap_at_max();
  test_remove();
  test_blank_and_long_names();
  test_valid_rejects_bad_flash();
  test_slot_hash();
  test_migration_from_one_network();
  test_changed_slot_is_added();
  test_never_joined_name_is_not_stored();
  test_blank_slot_keeps_the_list();
  test_forget_survives_a_restart();
  test_forget_the_last_network();
  test_forget_the_last_then_add();
  test_forget_leaves_now();
  test_setup_window();
  test_lost_reason();
  test_lost_gate();
  test_fix_step();
  test_fix_names_answer();
  test_hotspot_key();
  printf("%d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
