// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#pragma once

// The panel's list of saved Wi-Fi networks, as it is kept in flash: up to
// MAX_NETWORKS name and password pairs, the one that connected most recently
// first. Plain C++ with no ESPHome in it, so tests/test_networks.cpp can
// build it on a PC.

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace wifi_list {

static constexpr size_t MAX_NETWORKS = 5;
// IEEE 802.11 limits, plus the terminator; the same sizes ESPHome's own
// SavedWifiSettings uses.
static constexpr size_t SSID_SIZE = 33;
static constexpr size_t PASSWORD_SIZE = 65;

struct Network {
  char ssid[SSID_SIZE];
  char password[PASSWORD_SIZE];
};

struct NetworkList {
  // slot_hash() of what ESPHome's own slot held when the list last took a
  // network from it or wrote one to it; 0 for none. A slot that still
  // hashes the same at boot has nothing new in it.
  uint32_t slot_hash;
  uint8_t count;
  Network nets[MAX_NETWORKS];
};
static_assert(sizeof(NetworkList) == 496,
              "NetworkList is saved: a new size needs a new preference key or a migration, not a new number");

// FNV-1a over the name, a zero byte and the password. Never 0, which
// stands for "nothing taken from the slot yet".
inline uint32_t slot_hash(const char *ssid, const char *password) {
  uint32_t h = 2166136261UL;
  auto mix = [&h](const char *s) {
    for (; s != nullptr && *s != '\0'; s++) {
      h ^= (uint8_t) *s;
      h *= 16777619UL;
    }
  };
  mix(ssid);
  h *= 16777619UL;  // the zero byte between the two
  mix(password);
  return h == 0 ? 1 : h;
}

// Index of the network named ssid, or -1.
inline int find(const NetworkList &list, const char *ssid) {
  if (ssid == nullptr || ssid[0] == '\0')
    return -1;
  for (size_t i = 0; i < list.count && i < MAX_NETWORKS; i++)
    if (strncmp(list.nets[i].ssid, ssid, SSID_SIZE) == 0)
      return (int) i;
  return -1;
}

// A list read back from flash: the count fits and every name is terminated
// and not blank.
inline bool valid(const NetworkList &list) {
  if (list.count > MAX_NETWORKS)
    return false;
  for (size_t i = 0; i < list.count; i++) {
    const Network &n = list.nets[i];
    if (n.ssid[0] == '\0' || n.ssid[SSID_SIZE - 1] != '\0' || n.password[PASSWORD_SIZE - 1] != '\0')
      return false;
  }
  return true;
}

inline void clear(NetworkList &list) { memset(&list, 0, sizeof(list)); }

// A name and password that fit a Network, and a name that is not blank.
inline bool storable(const char *ssid, const char *password) {
  return ssid != nullptr && ssid[0] != '\0' && strlen(ssid) < SSID_SIZE &&
         (password == nullptr || strlen(password) < PASSWORD_SIZE);
}

// Puts a network at the front, where it is tried first. A network already in
// the list moves up and takes the password given here (a router's password
// may have changed since). A new one pushes the rest down, and when the list
// is full the last one drops off. A blank name is ignored. Returns true when
// the list changed.
inline bool put_front(NetworkList &list, const char *ssid, const char *password) {
  if (ssid == nullptr || ssid[0] == '\0' || strlen(ssid) >= SSID_SIZE)
    return false;
  if (password == nullptr)
    password = "";
  if (strlen(password) >= PASSWORD_SIZE)
    return false;
  const int at = find(list, ssid);
  if (at == 0 && strncmp(list.nets[0].password, password, PASSWORD_SIZE) == 0)
    return false;
  Network entry{};
  strncpy(entry.ssid, ssid, SSID_SIZE - 1);
  strncpy(entry.password, password, PASSWORD_SIZE - 1);
  // Close the gap the moving entry leaves, or make room at the front.
  size_t last = at >= 0 ? (size_t) at : (list.count < MAX_NETWORKS ? list.count : MAX_NETWORKS - 1);
  for (size_t i = last; i > 0; i--)
    list.nets[i] = list.nets[i - 1];
  list.nets[0] = entry;
  if (at < 0 && list.count < MAX_NETWORKS)
    list.count++;
  return true;
}

// What put_front() would change for this network.
enum class Front {
  SAME,     // it is first already, with this password: nothing
  ORDER,    // it is saved further down with this password: only the order
  CONTENT,  // a network or password the list does not have
};

inline Front front_change(const NetworkList &list, const char *ssid, const char *password) {
  if (password == nullptr)
    password = "";
  const int at = find(list, ssid);
  if (at < 0 || strncmp(list.nets[at].password, password, PASSWORD_SIZE) != 0)
    return Front::CONTENT;
  return at == 0 ? Front::SAME : Front::ORDER;
}

enum class Added { NONE, NEW, UPDATED };

// Saves a network typed in on the device page or in the app, which the panel
// has not joined. A new one goes second, behind the front network (the one
// the panel is on), so a typo in it never comes ahead of a network that
// works; when the list is full the last one drops off. A network already in
// the list keeps its place and takes the password given here. A blank or too
// long name or password is refused (NONE).
inline Added add_second(NetworkList &list, const char *ssid, const char *password) {
  if (ssid == nullptr || ssid[0] == '\0' || strlen(ssid) >= SSID_SIZE)
    return Added::NONE;
  if (password == nullptr)
    password = "";
  if (strlen(password) >= PASSWORD_SIZE)
    return Added::NONE;
  const int at = find(list, ssid);
  if (at >= 0) {
    memset(list.nets[at].password, 0, PASSWORD_SIZE);
    strncpy(list.nets[at].password, password, PASSWORD_SIZE - 1);
    return Added::UPDATED;
  }
  const size_t pos = list.count == 0 ? 0 : 1;
  const size_t last = list.count < MAX_NETWORKS ? list.count : MAX_NETWORKS - 1;
  for (size_t i = last; i > pos; i--)
    list.nets[i] = list.nets[i - 1];
  Network entry{};
  strncpy(entry.ssid, ssid, SSID_SIZE - 1);
  strncpy(entry.password, password, PASSWORD_SIZE - 1);
  list.nets[pos] = entry;
  if (list.count < MAX_NETWORKS)
    list.count++;
  return Added::NEW;
}

// Takes a network out. Returns true when it was there.
inline bool remove(NetworkList &list, const char *ssid) {
  const int at = find(list, ssid);
  if (at < 0)
    return false;
  for (size_t i = (size_t) at; i + 1 < list.count; i++)
    list.nets[i] = list.nets[i + 1];
  list.count--;
  memset(&list.nets[list.count], 0, sizeof(Network));
  return true;
}

// What the list does at boot with ESPHome's one slot, which holds the last
// network set up through the app or the hotspot page. A blank name changes
// nothing: the hotspot page saves one when Save is tapped with no network
// picked, and that must not cost the owner every saved network. (Firmware
// from before the setup flag blanked the slot on "Reset Wi-Fi", but a panel
// left that way has no Wi-Fi to take an update over.) A slot that hashes as
// it did when the list last looked is left alone, so a network forgotten
// since stays forgotten. A changed slot is a new setup, or a panel updating
// from firmware that kept one network. One the list has with the same
// password keeps the order. With nothing saved yet, or after the last
// network was forgotten (slot_hash 0: the slot kept that network, which
// worked), a network the list does not have goes to the front. Otherwise a
// new name or password may be mistyped (typed on the hotspot page during an
// outage, or in setup after Reset Wi-Fi, and the panel restarted before it
// joined), so the list keeps what worked: a new network is not added, and a
// saved one keeps its password. The slot's network comes back in *pending
// instead, for the caller to try first this boot; wifi: on_connect stores
// it once it connects. So a full list keeps its bottom network. The hash is
// recorded either way, so a wrong one is tried for one boot only.
// Returns true when the list changed and needs saving (the hash counts).
inline bool merge_slot(NetworkList &list, const char *ssid, const char *password, Network *pending = nullptr) {
  if (pending != nullptr)
    memset(pending, 0, sizeof(Network));
  if (ssid == nullptr || ssid[0] == '\0')
    return false;
  if (password == nullptr)
    password = "";
  const uint32_t h = slot_hash(ssid, password);
  if (h == list.slot_hash)
    return false;
  const bool trusted = list.count == 0 || list.slot_hash == 0;
  list.slot_hash = h;
  const int at = find(list, ssid);
  if (at < 0 && trusted) {
    put_front(list, ssid, password);
    return true;
  }
  const bool known = at >= 0 && strncmp(list.nets[at].password, password, PASSWORD_SIZE) == 0;
  if (!known && pending != nullptr && storable(ssid, password)) {
    strncpy(pending->ssid, ssid, SSID_SIZE - 1);
    strncpy(pending->password, password, PASSWORD_SIZE - 1);
  }
  return true;
}

// Forgets a network for good. Returns the network ESPHome's slot should hold
// now, the new front one, with slot_hash already matching it; the caller
// writes it to the slot. Rewriting the slot after every forget, not only
// when the forgotten network looks like the slot's, also covers a setup made
// since boot that the list has not seen in the slot yet, and leaves firmware
// rolled back to one network with one that was not forgotten.
// Returns nullptr when nothing was removed, and when the list is now empty:
// the slot then keeps its network, so the panel always has one to join
// (Factory Reset is what clears everything). slot_hash goes to 0 then, so
// the next boot reads that network back into the list; otherwise a network
// added before that boot would be the only one tried.
// *removed says whether the network was there.
inline const Network *forget(NetworkList &list, const char *ssid, bool *removed) {
  *removed = remove(list, ssid);
  if (*removed && list.count == 0)
    list.slot_hash = 0;
  if (!*removed || list.count == 0)
    return nullptr;
  list.slot_hash = slot_hash(list.nets[0].ssid, list.nets[0].password);
  return &list.nets[0];
}

// Whether forgetting a network takes the panel off it at once, to join the
// networks left in the list, the front one first. Only the network it is on
// now (connected; blank when it is on none), and only when another one is
// left: with none, ESPHome's slot keeps the forgotten network (forget()
// above), so the panel stays on it. list is the list after forget().
inline bool leaves_now(const NetworkList &list, const char *forgotten, const char *connected) {
  if (forgotten == nullptr || connected == nullptr || connected[0] == '\0')
    return false;
  return strncmp(forgotten, connected, SSID_SIZE) == 0 && list.count > 0 && find(list, forgotten) < 0;
}

}  // namespace wifi_list
