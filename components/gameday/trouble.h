// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// Whose problem it is when scores or the forecast stop: the internet, ESPN or
// the weather service. The words are here and nowhere else: the panel's
// screen draws them, and the device page and the apps show them as they come
// in the state document (trouble, wx.trouble). Pure, with no ESPHome
// includes, so the host tests compile it directly.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdio>

namespace espn {

enum class Net : uint8_t {
  UNKNOWN,  // not checked since reads began to fail
  ONLINE,   // something on the internet answered
  OFFLINE,  // nothing did
};

enum class Trouble : uint8_t { NONE, OFFLINE, ESPN, WEATHER };

inline const char *trouble_key(Trouble t) {
  return t == Trouble::OFFLINE ? "offline" : t == Trouble::ESPN ? "espn" : t == Trouble::WEATHER ? "weather" : "";
}

// The headline. The panel's own screen has only this.
inline const char *trouble_head(Trouble t) {
  return t == Trouble::OFFLINE   ? "Can't get online"
         : t == Trouble::ESPN    ? "Waiting on ESPN"
         : t == Trouble::WEATHER ? "Waiting on the forecast"
                                 : "";
}

// The end of the bottom line while a score stays up: "no update for 12 min: waiting on ESPN".
inline const char *trouble_tail(Trouble t) {
  return t == Trouble::OFFLINE ? "can't get online" : t == Trouble::ESPN ? "waiting on ESPN" : "";
}

// The minutes trouble_text says for a wait of wait_s, never "0 minutes".
inline uint32_t trouble_minutes(uint32_t wait_s) { return wait_s <= 60 ? 1 : (wait_s + 59) / 60; }

// The line under the headline. Empty until the check has answered, so "Your
// internet is fine" is never a guess. wait_s is what's left before the
// weather's next try.
inline void trouble_text(char *out, size_t n, Trouble t, Net net, uint32_t wait_s = 0) {
  out[0] = '\0';
  if (t == Trouble::OFFLINE && net == Net::OFFLINE) {
    snprintf(out, n, "No internet on this Wi-Fi. Try restarting the router.");
  } else if (t == Trouble::ESPN && net == Net::ONLINE) {
    snprintf(out, n, "Your internet is fine. Scores will be back soon.");
  } else if (t == Trouble::WEATHER && net == Net::ONLINE) {
    const unsigned m = trouble_minutes(wait_s);
    snprintf(out, n, "Your internet is fine. Trying again in %u minute%s.", m, m == 1 ? "" : "s");
  }
}
constexpr size_t kTroubleText = 72;

// What stands in the way of the scores. no_clock: the clock is still unset
// past its grace (espn_parse.h, clock_late), so neither a time server nor
// ESPN has answered.
inline Trouble score_trouble(bool no_clock, uint32_t misses, Net net) {
  if (no_clock)
    return net == Net::ONLINE ? Trouble::ESPN : Trouble::OFFLINE;
  if (misses == 0)
    return Trouble::NONE;
  return net == Net::OFFLINE ? Trouble::OFFLINE : Trouble::ESPN;
}

// The two addresses tried when reads fail, run by different companies
// (Cloudflare and Quad9) and reached with no name lookup. The panel has no
// internet only when neither takes a connection, so one that is blocked or
// down never sends anyone to restart a router that works.
constexpr const char *kNetAddresses[] = {"1.1.1.1", "9.9.9.9"};
constexpr uint16_t kNetPort = 443;
constexpr uint32_t kNetConnectMs = 3000;
// Their names. A router that passes traffic but looks up no names leaves
// every device on it offline, so that counts as no internet too.
constexpr const char *kNetNames[] = {"one.one.one.one", "dns.quad9.net"};

// ESPN reads that fail in a row before the check: one miss is often a blip.
constexpr uint32_t kNetMisses = 2;
// With no clock nothing is read, so the check runs this long after joining,
// in time for the words that come at kClockGraceMs.
constexpr uint32_t kNetNoClockMs = 15 * 1000;

// What the panel knows of the internet, from its reads and the check. Main
// loop only.
class NetWatch {
 public:
  Net net() const { return this->net_; }
  // The check should run. Only a failed read asks for it.
  bool due() const { return this->due_; }
  // A read failed. answered: the server itself sent an error, so the
  // internet works. enough: worth a check (kNetMisses).
  void failed(bool answered, bool enough) {
    if (answered) {
      this->online();
      this->failing_ = true;
      return;
    }
    // The last good read says nothing of a failure after it.
    if (!this->failing_)
      this->net_ = Net::UNKNOWN;
    this->failing_ = true;
    this->due_ = this->due_ || enough;
  }
  // A read worked.
  void worked() {
    this->online();
    this->failing_ = false;
  }
  void started() {
    this->due_ = false;
    this->out_ = true;
  }
  // The check's answer; UNKNOWN keeps what was known. One a read overtook is dropped.
  void checked(Net r) {
    if (this->out_ && r != Net::UNKNOWN)
      this->net_ = r;
    this->out_ = false;
  }
  // Off Wi-Fi: nothing known holds for the next network.
  void reset() { *this = NetWatch{}; }

 private:
  void online() {
    this->net_ = Net::ONLINE;
    this->due_ = false;
    this->out_ = false;
  }
  Net net_{Net::UNKNOWN};
  bool due_{false};
  bool failing_{false};
  bool out_{false};  // a check is running and nothing has answered since it started
};

}  // namespace espn
