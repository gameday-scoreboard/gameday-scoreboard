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

#include "captive.h"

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

// The failed ESPN reads in a row that say something of now. paused: the screen
// is dark or another page is up, and the next score read can be hours away, so
// an old miss doesn't blame ESPN. No internet still counts: the Wi-Fi check
// keeps looking for it.
inline uint32_t misses_now(uint32_t misses, bool paused, Net net) {
  return paused && net != Net::OFFLINE ? 0 : misses;
}

// Whether an old miss says nothing under a picked page or a dark screen
// (paused), for misses_now. One that watches the owner's games (watching)
// reads on, so its misses count while its reads fail (streak, the failed
// reads in a row). After that any read that worked has answered for ESPN: the
// count itself waits for the board's own favorite to be read, hours later.
inline bool misses_old(bool paused, bool watching, uint32_t streak) { return paused && (!watching || streak == 0); }

// What stands in the way of the forecast, while there is none to show.
// reading: the panel reads the weather now, so a retry is coming; with the
// screen dark none is, and an old failure says nothing. failed: the last read
// did. With no clock none is made, so none can fail.
inline Trouble wx_trouble(bool reading, bool no_clock, bool failed, Net net) {
  if (!reading || !(failed || no_clock))
    return Trouble::NONE;
  return net == Net::OFFLINE || (no_clock && net == Net::UNKNOWN) ? Trouble::OFFLINE : Trouble::WEATHER;
}

// The two addresses tried when reads fail, run by different companies
// (Cloudflare and Quad9) and reached with no name lookup. The panel has no
// internet only when neither takes a connection, so one that is blocked or
// down never sends anyone to restart a router that works.
constexpr const char *kNetAddresses[] = {"1.1.1.1", "9.9.9.9"};
constexpr uint16_t kNetPort = 443;
constexpr uint32_t kNetConnectMs = 3000;
// Two names the panel looks up anyway: the time servers and the forecast. A
// router that passes traffic but looks up no names leaves every device on it
// offline, so that counts as no internet too. Not the two addresses' own
// names: filters that keep devices on the home's DNS block those.
constexpr const char *kNetNames[] = {"pool.ntp.org", "api.open-meteo.com"};

// One try at an address or a name. COULDNT: the panel had no socket or no
// memory for it, which says nothing of the internet.
enum class Try : uint8_t { NO, YES, COULDNT };

// The check: connect(address) and look_up(name) each give a Try.
template<typename Connect, typename LookUp> Net check_internet(Connect connect, LookUp look_up) {
  Try got = Try::NO;
  const auto any = [&got](const char *const(&list)[2], auto &ask) {
    got = Try::NO;
    for (const char *one : list) {
      const Try t = ask(one);
      if (t != Try::NO)
        got = t;
      if (t == Try::YES)
        break;
    }
    return got == Try::YES;
  };
  if (any(kNetAddresses, connect) && any(kNetNames, look_up))
    return Net::ONLINE;
  return got == Try::COULDNT ? Net::UNKNOWN : Net::OFFLINE;
}

// What a Wi-Fi check says of the internet. Only ESPN's own answer proves it
// works: a router or a filter can answer in its place, with a sign-in page or
// with an error that proves nothing, so then the two addresses are asked.
template<typename Check> Net net_after_probe(Probe r, bool asked, Check check) {
  if (r == Probe::OPEN)
    return Net::ONLINE;
  return r == Probe::UNKNOWN && asked ? check() : Net::UNKNOWN;
}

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
  // ESPN's good reads so far, counted as each answer comes in. A new one
  // means the internet works.
  void good_reads(uint32_t n) {
    if (n == this->good_)
      return;
    this->good_ = n;
    this->worked();
  }
  // The same count as a read fails: a good one before the failure says
  // nothing of the internet after it.
  void good_before_failure(uint32_t n) { this->good_ = n; }
  // True once when the internet came back after there was none.
  bool take_back() {
    const bool back = this->back_;
    this->back_ = false;
    return back;
  }
  void started() {
    this->due_ = false;
    this->out_ = true;
  }
  // The check's answer; UNKNOWN keeps what was known. One a read overtook is dropped.
  void checked(Net r) {
    if (this->out_ && r != Net::UNKNOWN)
      this->set(r);
    this->out_ = false;
  }
  // Off Wi-Fi: nothing known holds for the next network.
  void reset() {
    const uint32_t good = this->good_;
    *this = NetWatch{};
    this->good_ = good;
  }
  // Joined. failing: reads were failing before the drop, and the next one can
  // be minutes away, so the check doesn't wait for it to fail too.
  void joined(bool failing) {
    if (failing)
      this->failed(false, true);
  }

 private:
  void set(Net r) {
    this->back_ = r == Net::ONLINE && (this->back_ || this->net_ == Net::OFFLINE);
    this->net_ = r;
  }
  void online() {
    this->set(Net::ONLINE);
    this->due_ = false;
    this->out_ = false;
  }
  Net net_{Net::UNKNOWN};
  bool due_{false};
  bool failing_{false};
  bool out_{false};  // a check is running and nothing has answered since it started
  bool back_{false};
  uint32_t good_{0};
};

}  // namespace espn
