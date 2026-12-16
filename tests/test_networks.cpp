// Host tests for the saved Wi-Fi network list (components/saved_networks/network_list.h)
// the setup window after "Reset Wi-Fi" (setup_window.h) and the setup
// hotspot's password (hotspot_key.h).
// Build with `make` in tests/.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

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

// The hotspot's password: eight characters, five bits each from the random
// source, a value past the 31-letter alphabet dropped. Expected keys worked
// out by hand from the alphabet ABCDEFGHJKMNPQRSTUVWXYZ23456789.
static void test_hotspot_key() {
  HotspotKey k{};
  CHECK(!hotspot_key_valid(k));  // flash never written: no key, an open hotspot

  // 1, 2, 3, 4, 5, 6 in the six 5-bit groups, then 7 and 8: B C D E F G H J
  // (the alphabet skips I).
  const uint32_t first[] = {1u | 2u << 5 | 3u << 10 | 4u << 15 | 5u << 20 | 6u << 25, 7u | 8u << 5};
  size_t at = 0;
  hotspot_key_make(k, [&]() { return first[at++]; });
  CHECK(strcmp(k.key, "BCDEFGHJ") == 0);
  CHECK(at == 2);
  CHECK(hotspot_key_valid(k));

  // All ones: every group is 31, past the alphabet, so the whole number is
  // dropped. Then zeros: A for each group, six from one number, two from the
  // next.
  const uint32_t second[] = {0xFFFFFFFFu, 0u, 0u};
  at = 0;
  hotspot_key_make(k, [&]() { return second[at++]; });
  CHECK(strcmp(k.key, "AAAAAAAA") == 0);
  CHECK(at == 3);

  // 30, the last letter, is kept: 9.
  const uint32_t third[] = {30u | 30u << 5 | 30u << 10 | 30u << 15 | 30u << 20 | 30u << 25,
                            30u | 30u << 5};
  at = 0;
  hotspot_key_make(k, [&]() { return third[at++]; });
  CHECK(strcmp(k.key, "99999999") == 0);

  // What a later format or a bad write would leave: not a key.
  HotspotKey bad{};
  memcpy(bad.key, "ABCDEFG", 7);  // seven characters
  CHECK(!hotspot_key_valid(bad));
  memcpy(bad.key, "ABCDEFGI", 8);  // I is not in the alphabet
  CHECK(!hotspot_key_valid(bad));
  memcpy(bad.key, "ABCDEFGH", 8);
  bad.key[10] = 'X';  // something after the terminator
  CHECK(!hotspot_key_valid(bad));
  bad.key[10] = '\0';
  CHECK(hotspot_key_valid(bad));
  memcpy(bad.key, "abcdefgh", 8);  // lower case is not what the panel makes
  CHECK(!hotspot_key_valid(bad));
}

int main() {
  test_add_second();
  test_put_front_and_order();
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
  test_hotspot_key();
  printf("%d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
