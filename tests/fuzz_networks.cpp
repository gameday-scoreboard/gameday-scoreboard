// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// Fuzz target: the saved Wi-Fi list (components/saved_networks/network_list.h).
// The input is a list read back from flash, raw or with its count and
// terminators made to fit, then a run of steps: join a network, switch to a
// saved one, add one from the device page, forget one, boot with a network in
// ESPHome's slot, and reboot through a flash read that may be corrupted.
// Names and passwords run from empty to past the 802.11 limits.
// After every step the list passes valid() and matches a model written from
// the comments in network_list.h, and each function's result matches the
// model's.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "network_list.h"

using namespace wifi_list;

namespace {

struct Input {
  const uint8_t *data;
  size_t size;
  size_t pos = 0;

  bool done() const { return this->pos >= this->size; }
  uint8_t byte() { return this->done() ? 0 : this->data[this->pos++]; }
};

struct ModelNet {
  std::string ssid, password;
};

struct Model {
  std::vector<ModelNet> nets;
  uint32_t slot_hash = 0;

  int find(const std::string &ssid) const {
    for (size_t i = 0; i < this->nets.size(); i++)
      if (this->nets[i].ssid == ssid)
        return (int) i;
    return -1;
  }
};

int step_no = 0;

void require(bool ok, const char *what) {
  if (ok)
    return;
  fprintf(stderr, "fuzz_networks: step %d: %s\n", step_no, what);
  abort();
}

// FNV-1a over the name, a zero byte and the password, never 0
uint32_t model_hash(const std::string &ssid, const std::string &password) {
  uint32_t h = 2166136261UL;
  std::string bytes = ssid;
  bytes.push_back('\0');
  bytes += password;
  for (char c : bytes) {
    h ^= (uint8_t) c;
    h *= 16777619UL;
  }
  return h == 0 ? 1 : h;
}

// A count of five or fewer, and in each saved entry a name that isn't blank,
// with the last byte of the name and of the password zero
bool model_valid(const NetworkList &l) {
  if (l.count > MAX_NETWORKS)
    return false;
  for (size_t i = 0; i < l.count; i++) {
    const Network &n = l.nets[i];
    if (n.ssid[0] == '\0' || n.ssid[SSID_SIZE - 1] != '\0' || n.password[PASSWORD_SIZE - 1] != '\0')
      return false;
  }
  return true;
}

// The firmware's load: a list that fails valid() starts over empty

void boot_from(NetworkList &list, Model &m) {
  const bool ok = model_valid(list);
  require(valid(list) == ok, "valid() disagrees about a list read from flash");
  if (!ok) {
    clear(list);
    m = Model{};
    return;
  }
  m = Model{};
  m.slot_hash = list.slot_hash;
  for (size_t i = 0; i < list.count; i++)
    m.nets.push_back({list.nets[i].ssid, list.nets[i].password});
}

void check(const NetworkList &list, const Model &m) {
  require(valid(list), "the list fails valid()");
  require(list.count == m.nets.size(), "the count differs from the model's");
  require(list.slot_hash == m.slot_hash, "slot_hash differs from the model's");
  for (size_t i = 0; i < list.count; i++) {
    require(m.nets[i].ssid == list.nets[i].ssid, "a name differs from the model's");
    require(m.nets[i].password == list.nets[i].password, "a password differs from the model's");
  }
}

// A name or password: a saved one, a value at or past a limit, or raw bytes up
// to 255 long. Returns false for a null pointer.
bool text(Input &in, const NetworkList &list, bool password, std::string &out) {
  const uint8_t kind = in.byte();
  out.clear();
  switch (kind % 8) {
    case 0:
      if (list.count > 0) {
        const Network &n = list.nets[in.byte() % list.count];
        out = password ? n.password : n.ssid;
      }
      return true;
    case 1:
      out = "Home";
      return true;
    case 2:
      out = (in.byte() & 1) ? "home" : "Home ";
      return true;
    case 3: {
      // One under, at and one past the limit
      const size_t limit = password ? PASSWORD_SIZE - 1 : SSID_SIZE - 1;
      // Read each byte on its own line so an input replays the same under
      // any compiler's argument order
      const size_t len = limit - 1 + in.byte() % 3;
      const char fill = (char) ('A' + in.byte() % 3);
      out.assign(len, fill);
      return true;
    }
    case 4:
      return kind < 128;
    default: {
      const size_t len = in.byte();
      for (size_t i = 0; i < len && !in.done(); i++)
        out.push_back((char) in.byte());
      // A C string ends at its first zero byte, as c_str() hands it over
      out.resize(strlen(out.c_str()));
      return true;
    }
  }
}

bool fits(const std::string &ssid, const std::string &password) {
  return !ssid.empty() && ssid.size() < SSID_SIZE && password.size() < PASSWORD_SIZE;
}

bool model_put_front(Model &m, const std::string &ssid, const std::string &password) {
  if (!fits(ssid, password))
    return false;
  const int at = m.find(ssid);
  if (at == 0 && m.nets[0].password == password)
    return false;
  if (at >= 0)
    m.nets.erase(m.nets.begin() + at);
  else if (m.nets.size() == MAX_NETWORKS)
    m.nets.pop_back();
  m.nets.insert(m.nets.begin(), {ssid, password});
  return true;
}

// Steps take copies, as the firmware passes std::string values, never
// pointers into the list
void step(Input &in, NetworkList &list, Model &m) {
  std::string ssid, password;
  const uint8_t op = in.byte() % 6;
  const bool has_ssid = text(in, list, false, ssid);
  const bool has_password = text(in, list, true, password);
  const char *s = has_ssid ? ssid.c_str() : nullptr;
  const char *p = has_password ? password.c_str() : nullptr;
  switch (op) {
    case 0: {  // The panel joins a network (note_connected)
      const Front kind = front_change(list, s, p);
      const NetworkList before = list;
      const bool changed = put_front(list, s, p);
      require(changed == (has_ssid && model_put_front(m, ssid, password)), "put_front()'s result");
      // The firmware defers the save of a reorder, so a reorder must hold
      // the same networks and passwords, only moved.
      require(changed || kind != Front::ORDER, "front_change() said reorder where put_front() changed nothing");
      require(!changed || kind != Front::SAME, "front_change() said same where put_front() changed the list");
      if (changed && kind == Front::ORDER) {
        // The same entries, moved: each one appears as often after as
        // before. A list from flash can hold a name twice.
        require(list.count == before.count, "a reorder changed the count");
        for (size_t i = 0; i < before.count; i++) {
          auto same = [&before, i](const Network &n) {
            return strcmp(n.ssid, before.nets[i].ssid) == 0 && strcmp(n.password, before.nets[i].password) == 0;
          };
          int was = 0, now = 0;
          for (size_t j = 0; j < before.count; j++) {
            was += same(before.nets[j]);
            now += same(list.nets[j]);
          }
          require(was == now, "a reorder lost a network or changed a password");
        }
      }
      break;
    }
    case 1: {  // Switch now to a saved network, which then connects
      if (list.count == 0)
        break;
      const Network target = list.nets[in.byte() % list.count];
      const bool changed = put_front(list, target.ssid, target.password);
      require(changed == model_put_front(m, target.ssid, target.password), "put_front()'s result on a switch");
      require(strcmp(list.nets[0].ssid, target.ssid) == 0, "the network switched to is not first");
      break;
    }
    case 2: {  // Add network on the device page or in the app
      const Added got = add_second(list, s, p);
      Added want = Added::NONE;
      if (has_ssid && fits(ssid, password)) {
        const int at = m.find(ssid);
        if (at >= 0) {
          m.nets[at].password = password;
          want = Added::UPDATED;
        } else {
          const size_t pos = m.nets.empty() ? 0 : 1;
          if (m.nets.size() == MAX_NETWORKS)
            m.nets.pop_back();
          m.nets.insert(m.nets.begin() + pos, {ssid, password});
          want = Added::NEW;
        }
      }
      require(got == want, "add_second()'s result");
      break;
    }
    case 3: {  // Forget, while on the network named connected
      std::string connected;
      const bool has_connected = text(in, list, false, connected);
      bool removed = true;
      const Network *front = forget(list, s, &removed);
      const int at = has_ssid ? m.find(ssid) : -1;
      require(removed == (at >= 0), "forget() says removed for a network the model lacks, or the reverse");
      if (at >= 0)
        m.nets.erase(m.nets.begin() + at);
      if (at < 0 || m.nets.empty()) {
        require(front == nullptr, "forget() names a slot network when there is none to name");
        // The last one gone: the next boot reads the slot back.
        if (at >= 0)
          m.slot_hash = 0;
      } else {
        m.slot_hash = model_hash(m.nets[0].ssid, m.nets[0].password);
        require(front == &list.nets[0], "forget() names a network other than the front one");
      }
      const bool leaves = leaves_now(list, s, has_connected ? connected.c_str() : nullptr);
      const bool want = has_ssid && has_connected && !connected.empty() && strncmp(s, connected.c_str(), SSID_SIZE) == 0 &&
                        !m.nets.empty() && m.find(ssid) < 0;
      require(leaves == want, "leaves_now()'s result");
      break;
    }
    case 4: {  // Boot with this network in ESPHome's slot
      const bool want_pending = in.byte() & 1;
      Network pending;
      memset(&pending, 0x5a, sizeof(pending));
      const bool changed = merge_slot(list, s, p, want_pending ? &pending : nullptr);
      bool want = false;
      std::string want_pending_ssid, want_pending_password;
      if (has_ssid && !ssid.empty()) {
        const uint32_t h = model_hash(ssid, password);
        if (h != m.slot_hash) {
          want = true;
          // Nothing saved, or the last one forgotten: the slot's network
          // worked. Otherwise a new name or password waits until it connects.
          const bool trusted = m.nets.empty() || m.slot_hash == 0;
          m.slot_hash = h;
          const int at = m.find(ssid);
          if (at < 0 && trusted) {
            model_put_front(m, ssid, password);
          } else if ((at < 0 || m.nets[at].password != password) && ssid.size() < SSID_SIZE &&
                     password.size() < PASSWORD_SIZE) {
            want_pending_ssid = ssid;
            want_pending_password = password;
          }
        }
      }
      require(changed == want, "merge_slot()'s result");
      if (want_pending) {
        require(pending.ssid[SSID_SIZE - 1] == '\0' && pending.password[PASSWORD_SIZE - 1] == '\0',
                "the pending network is not terminated");
        require(want_pending_ssid == pending.ssid && want_pending_password == pending.password,
                "the pending network differs from the model's");
      }
      break;
    }
    default: {  // Reboot: the list goes to flash and back, perhaps damaged
      uint8_t blob[sizeof(NetworkList)];
      memcpy(blob, &list, sizeof(blob));
      const size_t flips = in.byte() % 4;
      for (size_t i = 0; i < flips; i++) {
        const size_t hi = in.byte();
        const size_t lo = in.byte();
        const size_t at = (hi << 8 | lo) % sizeof(blob);
        blob[at] = in.byte();
      }
      memcpy(&list, blob, sizeof(list));
      boot_from(list, m);
      break;
    }
  }
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
  Input in{data, size};
  NetworkList list;
  clear(list);
  step_no = 0;
  const uint8_t start = in.byte();
  if (start & 1) {
    // A blob from flash, short ones padded with zeros
    uint8_t blob[sizeof(NetworkList)] = {};
    for (size_t i = 0; i < sizeof(blob) && !in.done(); i++)
      blob[i] = in.byte();
    memcpy(&list, blob, sizeof(list));
    if (start & 2) {
      // Fit the count and terminators so valid() takes it and the steps run
      // on whatever else the blob holds
      list.count %= MAX_NETWORKS + 1;
      for (Network &n : list.nets) {
        n.ssid[SSID_SIZE - 1] = '\0';
        n.password[PASSWORD_SIZE - 1] = '\0';
      }
    }
  }
  Model m;
  boot_from(list, m);
  check(list, m);
  while (!in.done() && step_no < 256) {
    step_no++;
    step(in, list, m);
    check(list, m);
  }
  return 0;
}
