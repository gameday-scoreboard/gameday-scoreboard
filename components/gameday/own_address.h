// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>

namespace espn {

// The owner's own address for the panel, "scoreboard" for scoreboard.local.
// It is a second name: the panel's hostname, gameday-xxxxxx, stays, because
// the apps, Home Assistant and Wi-Fi setup know the panel by it. This file is
// the rules for a name and what to do next; own_address.cpp does the asking
// and answering.

// The longest name, without .local. Saved in PrefsAddr, which has its size.
static constexpr size_t kAddrMax = 31;
// How often a saved name that something else on the network has is tried again.
static constexpr uint32_t kAddrRetryMs = 5 * 60 * 1000;
// Two panels that start together both find a name free, so each asks once more,
// at a time of its own this long after it began to answer. mDNS drops an answer
// for a name the panel answers to itself (mdns_receive.c of esp-mdns 1.16.1),
// so the panel stops answering while it asks. The first one to ask hears the
// other, and leaves the name to it.
static constexpr uint32_t kAddrCheckMs = 5 * 1000, kAddrCheckSpreadMs = 30 * 1000;

// Lower case, with the spaces around it and a typed ".local" taken off.
inline std::string addr_clean(const std::string &typed) {
  size_t a = 0, b = typed.size();
  while (a < b && (typed[a] == ' ' || typed[a] == '\t'))
    a++;
  while (b > a && (typed[b - 1] == ' ' || typed[b - 1] == '\t'))
    b--;
  std::string name = typed.substr(a, b - a);
  for (char &c : name)
    if (c >= 'A' && c <= 'Z')
      c = (char) (c - 'A' + 'a');
  static const char kLocal[] = ".local";
  const size_t n = sizeof(kLocal) - 1;
  if (name.size() >= n && name.compare(name.size() - n, n, kLocal) == 0)
    name.resize(name.size() - n);
  return name;
}

// "gameday-" and six hex digits: a panel's hostname, this one's or another's.
inline bool addr_is_hostname(const std::string &name) {
  return name.size() == 14 && name.compare(0, 8, "gameday-") == 0 &&
         strspn(name.c_str() + 8, "0123456789abcdef") == 6;
}

// Whether a cleaned name can be the panel's: letters a to z, digits and
// hyphens, no hyphen at either end, and not a panel's hostname.
inline bool addr_ok(const std::string &name) {
  return !name.empty() && name.size() <= kAddrMax &&
         strspn(name.c_str(), "abcdefghijklmnopqrstuvwxyz0123456789-") == name.size() && name.front() != '-' &&
         name.back() != '-' && !addr_is_hostname(name);
}

// Main loop only, but for the name SiteGuard reads (own_address.cpp).
struct OwnAddress {
  char saved[kAddrMax + 1]{};   // the name in flash, "" for none
  char wanted[kAddrMax + 1]{};  // one asked for and not saved: being checked, or taken
  char asked[kAddrMax + 1]{};   // the name the search under way is for
  bool wanted_taken{false};     // something else on the network has wanted
  bool saved_taken{false};      // and saved, so the panel doesn't answer to it
  bool answering{false};        // the panel answers to saved
  bool unsaved{false};          // the flash didn't take the last change, so saved stands
  uint32_t taken_ms{0};         // when saved_taken was last found
  bool checked{false};          // it asked once more on this network (kAddrCheckMs)
  uint32_t answer_ms{0};        // when it began to answer to saved
  uint32_t check_in{0};         // and how long after that it asks once more
  char gone[kAddrMax + 1]{};    // a name mDNS had no memory to take off, "" for none
};

inline void addr_copy(char (&to)[kAddrMax + 1], const char *from) {
  strncpy(to, from, kAddrMax);
  to[kAddrMax] = '\0';
}

// The panel answers to saved from now on.
inline void addr_answers(OwnAddress &a, uint32_t now, uint32_t random) {
  a.answering = true;
  a.saved_taken = false;
  a.answer_ms = now;
  a.check_in = kAddrCheckMs + random % kAddrCheckSpreadMs;
}

// Time to stop answering to saved and ask once more (addr_check). A name the
// owner is waiting on goes first.
inline bool addr_check_due(const OwnAddress &a, uint32_t now) {
  return a.answering && !a.checked && now - a.answer_ms >= a.check_in &&
         (a.wanted[0] == '\0' || a.wanted_taken || a.unsaved);
}

// The panel stopped answering to saved, to ask once more.
inline void addr_check(OwnAddress &a) {
  a.answering = false;
  a.checked = true;
}

// The name to take off again, "" for none. One the panel answers to once more
// stays.
inline const char *addr_to_drop(OwnAddress &a) {
  if (a.answering && strcmp(a.gone, a.saved) == 0)
    a.gone[0] = '\0';
  return a.gone;
}

// What the device page and the apps are told, about wanted while there is
// one and saved otherwise: "checking" the network for it, "taken" by
// something else on it, "unsaved" when the flash didn't take the change, or "".
inline const char *addr_note(const OwnAddress &a) {
  if (a.unsaved)
    return "unsaved";
  if (a.wanted[0] != '\0')
    return a.wanted_taken ? "taken" : "checking";
  if (a.saved[0] == '\0' || a.answering)
    return "";
  return a.saved_taken ? "taken" : "checking";
}

// The owner asked for name (addr_ok), or "" to go without. hostname is the
// panel's own, which needs no second name. Returns true when the saved name
// is to be erased. A new name is only saved once addr_heard finds it free.
inline bool addr_want(OwnAddress &a, const char *name, const char *hostname) {
  a.wanted[0] = '\0';
  a.wanted_taken = false;
  a.unsaved = false;
  if (*name == '\0' || strcmp(name, hostname) == 0)
    return a.saved[0] != '\0';
  if (strcmp(name, a.saved) != 0)
    addr_copy(a.wanted, name);
  else
    a.saved_taken = false;  // saved again by hand: ask now
  return false;
}

// The name to ask the network about now, or "" for none. The caller asks when
// no search is under way and the panel has an IP address.
inline const char *addr_to_ask(const OwnAddress &a, uint32_t now) {
  if (a.wanted[0] != '\0' && !a.wanted_taken && !a.unsaved)
    return a.wanted;
  // The saved name, before the panel answers to it: after a start, and again
  // now and then while something else has it.
  if (a.answering || (a.saved_taken && now - a.taken_ms < kAddrRetryMs))
    return "";
  return a.saved;
}

// The panel left the network, or has another IP address: who has the saved name
// is to be asked again, as after a start.
inline void addr_left(OwnAddress &a) {
  a.answering = false;
  a.checked = false;
  a.saved_taken = false;
}

// The name still being checked, "" for none. A restart keeps it (a restored
// backup can change the panel size too, which restarts the panel before the
// network has answered) and addr_resume puts it back.
inline const char *addr_pending(const OwnAddress &a) { return a.wanted_taken || a.unsaved ? "" : a.wanted; }
inline void addr_resume(OwnAddress &a, const char *name) {
  if (addr_ok(name) && strcmp(name, a.saved) != 0)
    addr_copy(a.wanted, name);
}

enum class AddrStep : uint8_t {
  NOTHING,  // taken, or the answer was for a name nobody wants any more
  ANSWER,   // answer to saved
  SAVE,     // save wanted and answer to it in place of the one before
};

// The search for asked is over. taken: another device answered.
inline AddrStep addr_heard(OwnAddress &a, bool taken, uint32_t now) {
  if (a.wanted[0] != '\0' && strcmp(a.asked, a.wanted) == 0) {
    a.wanted_taken = taken;
    return taken ? AddrStep::NOTHING : AddrStep::SAVE;
  }
  if (a.saved[0] == '\0' || a.answering || strcmp(a.asked, a.saved) != 0)
    return AddrStep::NOTHING;
  a.saved_taken = taken;
  a.taken_ms = now;
  return taken ? AddrStep::NOTHING : AddrStep::ANSWER;
}

}  // namespace espn
