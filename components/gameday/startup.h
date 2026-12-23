// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// Startup helpers: the fallback team info a boot can start from, and how long
// the boot screen waits for the first scoreboard. Pure, with no ESPHome
// includes, so the host tests compile it directly.
#pragma once

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

#include "espn_parse.h"
#include "typed_join.h"

namespace espn {

// The "Switch every" setting, in minutes. A saved value outside the range is
// treated as corrupt at boot and replaced with the default.
static const int kRotateMinMinutes = 1;
static const int kRotateMaxMinutes = 30;
static const int kRotateDefaultMinutes = 1;

inline bool rotate_minutes_valid(int minutes) {
  return minutes >= kRotateMinMinutes && minutes <= kRotateMaxMinutes;
}

inline int clamp_rotate_minutes(int minutes) {
  if (minutes < kRotateMinMinutes)
    return kRotateMinMinutes;
  if (minutes > kRotateMaxMinutes)
    return kRotateMaxMinutes;
  return minutes;
}

// Under a minute, Switch every takes one of these steps, in seconds. They are
// saved apart from the minutes (a byte of their own), so the minutes stay a
// valid 1 and firmware from before reads a 1 minute switch.
static const uint8_t kRotateSecondSteps[] = {5, 10, 15, 30, 45};

inline bool rotate_seconds_valid(int seconds) {
  for (uint8_t s : kRotateSecondSteps)
    if (seconds == s)
      return true;
  return false;
}

// The switch in seconds from what is saved: the seconds when they are one of
// the steps, else the minutes.
inline int rotate_switch_s(int minutes, int seconds) {
  if (rotate_seconds_valid(seconds))
    return seconds;
  return clamp_rotate_minutes(minutes) * 60;
}

// The saved seconds at startup: they stand only while the saved minutes
// are still the 1 they were saved beside. Firmware without the seconds
// changes only the minutes, so other minutes mean the owner picked a time
// there since, and that time rules. 0 is none.
inline int rotate_saved_seconds(int seconds, int minutes) {
  return rotate_seconds_valid(seconds) && minutes == kRotateMinMinutes ? seconds : 0;
}

// A requested switch in seconds onto the nearest step: 5 to 45 s under a
// minute, then whole minutes from 1 to 30, the way minus and plus step.
inline int snap_rotate_seconds(int seconds) {
  if (seconds >= 60) {
    int minutes = seconds / 60 + (seconds % 60 >= 30 ? 1 : 0);
    return clamp_rotate_minutes(minutes) * 60;
  }
  int best = kRotateSecondSteps[0];
  for (uint8_t s : kRotateSecondSteps) {
    int d = seconds > s ? seconds - s : s - seconds;
    int bd = seconds > best ? seconds - best : best - seconds;
    if (d <= bd)
      best = s;
  }
  // Between 45 s and a minute, a minute is the closer step.
  if (seconds > 45 && 60 - seconds <= seconds - 45)
    return 60;
  return best;
}

// The team endpoint's answer for the fallback team (favorite #1), kept in
// flash so a boot can go straight to the scoreboard instead of reading the
// team endpoint (about 23 KB) first. Only what the scoreboard request needs.
struct TeamCache {
  uint8_t league;
  uint32_t team_id;
  char event_id[16];
  int64_t kickoff_epoch;
  uint32_t group;
  int64_t saved_epoch;
} __attribute__((packed));
static_assert(sizeof(TeamCache) == 41,
              "TeamCache is saved: a new size needs a new preference key or a migration, not a new number");

// Older than this, the team endpoint is read again first.
static const int64_t TEAM_CACHE_MAX_AGE = 24 * 3600;
// A cached game that kicked off longer ago than this is over: read again.
static const int64_t TEAM_CACHE_GAME_OVER = 4 * 3600;

// Fills `out` from the schedule just read for this team. False when the read
// had nothing to say (no schedule, or no clock yet). A cup game, one with no
// kickoff time yet, no next game at all, or an event id too long for the
// record saves a blank record, which never loads: the record has no room
// for them, and an older game must not load in their place.
inline bool team_cache_save(const Schedule &s, League league, uint32_t team_id, int64_t now_epoch,
                            TeamCache &out) {
  if (!s.valid || now_epoch <= 0)
    return false;
  if (s.comp_slug != nullptr || s.time_tbd || s.event_id.empty() || s.event_id.size() >= sizeof(out.event_id)) {
    out = TeamCache{};
    return true;
  }
  out = TeamCache{};
  out.league = (uint8_t) league;
  out.team_id = team_id;
  memcpy(out.event_id, s.event_id.c_str(), s.event_id.size());
  out.kickoff_epoch = s.kickoff_epoch;
  out.group = s.group;
  out.saved_epoch = now_epoch;
  return true;
}

// The cached schedule, only while it can still be right: the same team,
// saved in the last day, and a game that has not been over for hours.
inline bool team_cache_load(const TeamCache &c, League league, uint32_t team_id, int64_t now_epoch,
                            Schedule &out) {
  char id[sizeof(c.event_id) + 1];
  memcpy(id, c.event_id, sizeof(c.event_id));
  id[sizeof(c.event_id)] = '\0';
  if (c.league != (uint8_t) league || c.team_id != team_id || id[0] == '\0')
    return false;
  int64_t age = now_epoch - c.saved_epoch;
  if (age < 0 || age > TEAM_CACHE_MAX_AGE)
    return false;
  if (c.kickoff_epoch < now_epoch - TEAM_CACHE_GAME_OVER)
    return false;
  out = Schedule{};
  out.valid = true;
  out.event_id = id;
  out.kickoff_epoch = c.kickoff_epoch;
  out.group = c.group;
  adopt_league(out, league);
  return true;
}

// Live games: the game the board followed, kept in flash so a restart in the
// middle of it goes back to it instead of to the first live game a scan
// reads. Saved when the board starts following a game, blank when nothing
// is live.
struct LiveCache {
  uint8_t league;
  char event_id[16];
  uint32_t group;
  uint32_t away_id;     // the side the board names first (live_away_id_)
  int64_t saved_epoch;  // when the board started following it
} __attribute__((packed));
static_assert(sizeof(LiveCache) == 33,
              "LiveCache is saved: a new size needs a new preference key or a migration, not a new number");

// Started longer ago than this, a followed game is over.
static const int64_t LIVE_CACHE_MAX_AGE = 4 * 3600;

// The record for the game just followed; a blank one for an id too long
// for it, so an older game can't load in its place.
inline LiveCache live_cache_save(const Schedule &s, uint32_t away_id, int64_t now_epoch) {
  LiveCache out{};
  if (!s.valid || now_epoch <= 0 || s.event_id.empty() || s.event_id.size() >= sizeof(out.event_id))
    return out;
  out.league = s.league;
  memcpy(out.event_id, s.event_id.c_str(), s.event_id.size());
  out.group = s.group;
  out.away_id = away_id;
  out.saved_epoch = now_epoch;
  return out;
}

// The saved game, while it can still be on: followed within the last four
// hours. The first read of it says whether it is.
inline bool live_cache_load(const LiveCache &c, int64_t now_epoch, Schedule &out, uint32_t &away_id) {
  char id[sizeof(c.event_id) + 1];
  memcpy(id, c.event_id, sizeof(c.event_id));
  id[sizeof(c.event_id)] = '\0';
  if (id[0] == '\0' || now_epoch <= 0)
    return false;
  const int64_t age = now_epoch - c.saved_epoch;
  if (age < 0 || age > LIVE_CACHE_MAX_AGE)
    return false;
  out = Schedule{};
  out.valid = true;
  out.event_id = id;
  out.group = c.group;
  out.kickoff_epoch = c.saved_epoch;
  adopt_league(out, (League) c.league);
  away_id = c.away_id;
  return true;
}

// Once something asks the boot screen to hide, it stays up until the first
// real scoreboard is ready, and never longer than this after that ask. Then
// it hides over whatever the board has.
static const uint32_t BOOT_HOLD_CAP_MS = 10 * 1000;

// How long the boot screen's joined moment (firmware/pages/boot.yaml,
// boot_joined_show) holds after the panel joins a network it was just
// given, before the invitation, the address or the board.
static const uint32_t BOOT_JOINED_MS = 4 * 1000;

// since_ms is millis() when the hold started; 0 means no hold is running.
// Unsigned subtraction keeps the age right across the millis() wrap.
inline bool boot_hold(bool board_ready, uint32_t since_ms, uint32_t now_ms) {
  return !board_ready && since_ms != 0 && (uint32_t) (now_ms - since_ms) < BOOT_HOLD_CAP_MS;
}

// The boot screen's turns (boot_qr_cycle in firmware/pages/boot.yaml): a
// state's own text for 5 s, the QR for 8 s, then an extra 5 s turn when the
// state has one (the hotspot), and for setup after "Reset Wi-Fi" a last 5 s
// saying that unplugging the panel goes back to its saved networks, round and
// round. The owner says whose run it is (1 invited, 2 Wi-Fi lost, 3 setup, 4
// setup after "Reset Wi-Fi", 5 sign-in, 6 the boot button, 0 none). A new
// owner, or the same one gaining or losing its extra turn, starts again at
// the text, so a run never opens partway through. Owner 0 stops the turns.
enum BootQrOwner : int {
  QR_NONE = 0,
  QR_INVITED = 1,
  QR_LOST = 2,
  QR_SETUP = 3,
  QR_SETUP_RESET = 4,
  QR_SIGN_IN = 5,
  QR_BUTTON = 6,
};

// The turns: 0 the state's text, 1 the QR, 2 the extra turn, 3 unplug.
class BootQrTurns {
 public:
  static constexpr uint32_t TEXT_MS = 5000, QR_MS = 8000, EXTRA_MS = 5000, UNPLUG_MS = 5000;

  int frame(uint32_t now_ms, int owner, bool extra) {
    int frame = 0;
    const int key = owner == QR_NONE ? 0 : owner * 2 + (extra ? 1 : 0);
    if (key == 0) {
      this->since_ms_ = 0;
    } else {
      if (key != this->key_ || this->since_ms_ == 0)
        this->since_ms_ = now_ms == 0 ? 1 : now_ms;
      const uint32_t extra_ms = extra ? EXTRA_MS : 0;
      const uint32_t period = TEXT_MS + QR_MS + extra_ms + (owner == QR_SETUP_RESET ? UNPLUG_MS : 0);
      const uint32_t t = (now_ms - this->since_ms_) % period;
      frame = t < TEXT_MS ? 0 : t < TEXT_MS + QR_MS ? 1 : t < TEXT_MS + QR_MS + extra_ms ? 2 : 3;
    }
    this->key_ = key;
    return frame;
  }

  // Whose run the last frame() was for (BootQrOwner).
  int owner() const { return this->key_ / 2; }

 private:
  uint32_t since_ms_{0};
  int key_{0};
};

// The QR codes off Wi-Fi. Setup's opens the app, or the setup guide in a
// browser without it. Lost Wi-Fi's names the panel too, by the six
// characters that end its network name (gameday-2f6a70), so the app can
// open Fix for that panel: https://app.gameday-scoreboard.com/w2f6a70. The
// "w" keeps it apart from the site's own pages. 42 bytes, the most a QR
// code drawn 2 px a module fits (firmware/pages/boot.yaml); "/setup?2f6a70"
// would take 47.
static constexpr char QR_APP_LINK[] = "https://app.gameday-scoreboard.com/setup";
static constexpr char QR_LOST_LINK[] = "https://app.gameday-scoreboard.com/w";
static constexpr size_t QR_LINK_MAX = 42;
static constexpr size_t PANEL_SUFFIX_LEN = 6;

// Writes Lost Wi-Fi's link for the panel named panel_name into out. False,
// writing nothing, when the name doesn't end in a dash and six lowercase hex
// characters (a build renamed by hand), or out is too small: the QR then
// opens the app link.
inline bool lost_wifi_link(char *out, size_t out_size, const char *panel_name) {
  if (panel_name == nullptr)
    return false;
  const size_t len = strlen(panel_name);
  if (len < PANEL_SUFFIX_LEN + 1 || panel_name[len - PANEL_SUFFIX_LEN - 1] != '-')
    return false;
  const char *suffix = panel_name + len - PANEL_SUFFIX_LEN;
  for (size_t i = 0; i < PANEL_SUFFIX_LEN; i++) {
    const char c = suffix[i];
    if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f')))
      return false;
  }
  const size_t need = sizeof(QR_LOST_LINK) - 1 + PANEL_SUFFIX_LEN + 1;
  if (out == nullptr || out_size < need)
    return false;
  memcpy(out, QR_LOST_LINK, sizeof(QR_LOST_LINK) - 1);
  memcpy(out + sizeof(QR_LOST_LINK) - 1, suffix, PANEL_SUFFIX_LEN);
  out[need - 1] = '\0';
  return true;
}
static_assert(sizeof(QR_LOST_LINK) - 1 + PANEL_SUFFIX_LEN <= QR_LINK_MAX, "Lost Wi-Fi's QR link must fit QR version 3");
static_assert(sizeof(QR_APP_LINK) - 1 <= QR_LINK_MAX, "the app link must fit QR version 3");

// A network in the Wi-Fi component's memory that was typed on the hotspot
// page or sent over USB and that the panel hasn't joined yet: any network
// that turns up during setup, and in an outage one that isn't saved and that
// the panel wasn't on this boot. is_saved() is only asked when it matters,
// since it walks the saved list.
template <typename IsSaved>
inline bool boot_typed_network(bool have_creds, bool was_setup, bool any_saved, bool same_as_joined,
                               IsSaved is_saved) {
  if (!have_creds)
    return false;
  if (was_setup)
    return true;
  return any_saved && !same_as_joined && !is_saved();
}

// What the boot screen shows while the panel is off Wi-Fi, in the order
// boot_refresh tests them.
enum class OffWifi : uint8_t {
  TYPED_JOINING,  // a network typed on the hotspot page or sent over USB, for up to 30 s
  CANT_JOIN,      // the network just tried didn't work, for 30 s
  WAITING,        // maybe a power cut, the router still starting
  LOST,           // the network the panel had went away
  SETUP,          // no saved network, or the hotspot is up
  CONNECTING,     // starting up, before the 30 s grace runs out
};

// Which network Can't join names.
enum class CantJoin : uint8_t { APP, TYPED, SWITCH };

struct OffWifiFacts {
  uint32_t now_ms;              // millis()
  bool provisioning;            // the app is handing over a network, or a switch to one is running
  TypedJoin::Show typed;        // what TypedJoin says about a network typed by hand
  uint32_t app_failed_ms;       // millis() when the app's last handover failed, 0 for none
  uint32_t switch_failed_ms;    // millis() when the last switch failed, 0 for none
  bool had_creds;               // the panel has had a real saved network this boot
  bool ever_connected;          // the panel has been on its network this boot
  bool power_cut_grace;         // this boot may follow a power cut (not a software restart)
  bool has_sta;                 // the Wi-Fi component has a network in memory
  bool ap_active;               // the hotspot is up
  bool in_setup;                // setup after "Reset Wi-Fi"
  bool needs_press = false;     // Bluetooth is on and waits for the button before setup
  bool pressed = false;         // the button was pressed: setup over Bluetooth is open for a while
  bool app_linked = false;      // a phone is connected over Bluetooth
};

struct OffWifiScreen {
  OffWifi what;
  // The app's handover or a switch is running: Joining over the state's
  // own lines, no QR and no turns.
  bool joining;
  CantJoin cant_join;  // CANT_JOIN only
  int owner;           // BootQrOwner, for BootQrTurns
  bool extra;          // the hotspot turn
  bool side;           // on a 128 px chain, the QR on the left and the lines on the right
  bool press;          // LOST: say to press the button
};

// Lost means there is a real saved network and the panel is not on it, in
// two cases, deliberately different. On it at some point this boot and not
// now is a drop: say so at once, the owner is watching a board that just
// stopped updating. Never on it this boot could just be a panel still coming
// up, so wait out BOOT_GRACE_MS first: joining takes a few seconds, and 30
// leaves room for a scan and a retry without ever flashing the alarm on a
// healthy boot.
//
// After a power cut the panel is up in seconds and the router takes minutes,
// so a boot that may follow one (not a software restart: the offline
// restart, an update, the Reboot button) says it is waiting for the network
// until BOOT_ROUTER_MS, and only then that Wi-Fi is lost. Bluetooth and the
// hotspot still start on time.
//
// A network the app, the hotspot page or a switch just tried says Can't join
// for BOOT_CANT_JOIN_MS.
static const uint32_t BOOT_GRACE_MS = 30 * 1000;
static const uint32_t BOOT_ROUTER_MS = 3 * 60 * 1000;
static const uint32_t BOOT_CANT_JOIN_MS = 30 * 1000;

inline bool boot_waiting(const OffWifiFacts &f) {
  return f.had_creds && !f.ever_connected && f.power_cut_grace && f.now_ms > BOOT_GRACE_MS &&
         f.now_ms <= BOOT_ROUTER_MS;
}

inline bool boot_lost(const OffWifiFacts &f) {
  return f.had_creds && !boot_waiting(f) && (f.ever_connected || f.now_ms > BOOT_GRACE_MS);
}

inline OffWifiScreen off_wifi_screen(const OffWifiFacts &f, bool wide) {
  OffWifiScreen s{OffWifi::CONNECTING, false, CantJoin::APP, QR_NONE, false, false, false};
  const bool switch_failed = f.switch_failed_ms != 0 && f.now_ms - f.switch_failed_ms < BOOT_CANT_JOIN_MS;
  const bool app_failed = f.app_failed_ms != 0 && f.now_ms - f.app_failed_ms < BOOT_CANT_JOIN_MS;
  if (f.typed == TypedJoin::Show::JOINING) {
    s.what = OffWifi::TYPED_JOINING;
  } else if (!f.provisioning && (f.typed == TypedJoin::Show::FAILED || app_failed || switch_failed)) {
    // Ahead of setup and Wi-Fi lost, so someone watching the panel rather
    // than the phone knows why it is back where it was.
    s.what = OffWifi::CANT_JOIN;
    s.cant_join = switch_failed                          ? CantJoin::SWITCH
                  : f.typed == TypedJoin::Show::FAILED ? CantJoin::TYPED
                                                       : CantJoin::APP;
  } else if (boot_waiting(f)) {
    // Ahead of setup for the same reason as lost: the hotspot comes up
    // inside these 3 minutes. No QR: nothing needs the app yet.
    s.what = OffWifi::WAITING;
    s.joining = f.provisioning;
  } else if (boot_lost(f)) {
    // Ahead of setup on purpose. The hotspot starts 90 s into any outage,
    // and setup would then tell an owner whose settings are fine to set the
    // panel up again. No hotspot turn here for the same reason, until
    // someone at the panel presses the button: its password is only on this
    // screen (components/saved_networks/hotspot_key.h). Nor while a phone is
    // connected over Bluetooth: the app doesn't need the password, and on
    // the bench (2026-12-18) it was taken for something to type into the app.
    s.what = OffWifi::LOST;
    s.joining = f.provisioning;
    s.owner = f.provisioning ? QR_NONE : QR_LOST;
    s.extra = !f.provisioning && f.pressed && f.ap_active && !f.app_linked;
    s.press = f.needs_press;
    s.side = wide && !f.provisioning;
  } else if (!f.has_sta || f.ap_active) {
    // Lead with the app, then the hotspot once it is really up.
    s.what = OffWifi::SETUP;
    s.joining = f.provisioning;
    s.owner = f.provisioning ? QR_NONE : f.in_setup ? QR_SETUP_RESET : QR_SETUP;
    s.extra = f.ap_active;
    s.side = wide && !f.provisioning;
  }
  return s;
}

// The four lines and the QR for one turn. name is the one network the
// screen names: the one typed (TYPED_JOINING), the one tried (CANT_JOIN),
// the one it is trying (WAITING, CONNECTING), the saved one it lost (LOST),
// the one the app or a switch hands over (joining), or on the hotspot turn
// the panel's suffix, which names its hotspot. For LOST, button is what the
// board calls the button to press, and pw the line with the hotspot's
// password.
struct BootLines {
  const char *line[4];
  bool qr;
  bool busy;  // the bar moves
};

inline BootLines off_wifi_lines(const OffWifiScreen &s, int frame, bool wide, uint32_t now_ms, const char *name,
                                const char *button = "", const char *pw = "") {
  const char *net = name[0] != '\0' ? name : "Wi-Fi";
  const bool qr = s.owner != QR_NONE && (wide || frame == 1);
  if (s.what == OffWifi::TYPED_JOINING)
    return {{"Joining", name, "", ""}, false, true};
  if (s.what == OffWifi::CANT_JOIN)
    return {{"Can't join", net, wide ? "Check the name and" : "Check name",
             !wide                           ? "and password"
             : s.cant_join == CantJoin::TYPED ? "password"
                                              : "password in the app"},
            false,
            false};
  if (s.joining)
    return {{"Joining", net, "", ""}, false, true};
  switch (s.what) {
    case OffWifi::WAITING:
      // On a 64 px panel the network and the power cut take turns.
      if (wide)
        return {{"Waiting for", name, "Power cut? Routers take", "a few minutes to start"}, false, true};
      if ((now_ms - BOOT_GRACE_MS) % 10000 < 5000)
        return {{"Waiting for", name, "", ""}, false, true};
      return {{"Power cut?", "Routers take", "a few", "minutes"}, false, true};
    case OffWifi::LOST:
      if (frame == 2)
        return {{"Join Wi-Fi", "Game Day", name, pw}, qr, true};
      if (s.press)
        return {{"Lost Wi-Fi", name, "Press the", button}, qr, true};
      // Not "Connecting to", which reads like a first boot and doesn't say
      // what to do.
      return {{"Lost Wi-Fi", name, "Trying again", "Scan to fix"}, qr, true};
    case OffWifi::SETUP:
      if (frame == 3)
        return {{"Unplug it to", "use saved", "Wi-Fi again", ""}, qr, true};
      if (frame == 2)
        return {{"Join Wi-Fi", "Game Day", name, "to set up"}, qr, true};
      return {{"Scan to", "set up", "or open the", "Game Day app"}, qr, true};
    default:
      return {{wide ? "Connecting to" : "Connecting", name, "", ""}, false, true};
  }
}

// On Wi-Fi (boot_refresh's other half). What a join shows after the joined
// moment is decided once, at its first poll on the network: the invitation
// to pick a team, with the QR to the panel's page only after a setup on the
// hotspot page, or the address alone with "Show address at boot" on, or
// nothing and the board. The invitation holds BOOT_INVITE_MS, the address
// BOOT_ADDRESS_MS, both after the joined moment when there is one.
static const uint32_t BOOT_INVITE_MS = 45 * 1000;
static const uint32_t BOOT_ADDRESS_MS = 8 * 1000;

struct JoinFacts {
  const char *ssid;         // the network it is on
  const char *joined_ssid;  // the one it last joined this boot, "" before the first
  const char *app_ssid;     // the one the app last handed over, "" for none
  const char *typed_ssid;   // one typed on the hotspot page in an outage (TypedJoin), "" for none
  bool was_setup;           // in setup this boot (the hotspot page open) and not joined since
  bool hotspot_setup;       // saved: set up on the hotspot page, the invitation not drawn since
  bool invited;             // saved: the invitation has drawn
  bool setup_done;          // the panel has a team or another pick
  bool show_address;        // "Show address at boot"
};

struct Join {
  bool same;           // back on the network it was on this boot: not a new join
  bool app;            // the network the app handed over
  bool moment;         // the joined moment plays (boot_joined_show)
  bool hotspot_setup;  // the saved flag after this join
  bool save;           // it changed: write it now
  bool invite;         // the invitation
  bool qr;             // with the QR to the panel's page
  bool addr;           // the address ("Show address at boot")
};

inline Join boot_join(const JoinFacts &f) {
  Join j{};
  // A new join is every boot, and any network the panel was not on before
  // this boot (the app handing over a new router's network mid-outage).
  j.same = f.joined_ssid[0] != '\0' && strcmp(f.ssid, f.joined_ssid) == 0;
  // A network setup just handed over, by the app or on the hotspot page,
  // which in an outage is open with no setup screen before it. A switch on
  // its own, such as a fallback to another saved network mid-game, is not
  // one.
  j.app = f.app_ssid[0] != '\0' && strcmp(f.ssid, f.app_ssid) == 0;
  const bool given = f.was_setup || (f.ssid[0] != '\0' && strcmp(f.ssid, f.typed_ssid) == 0);
  j.moment = !j.same && (j.app || given);
  // Set up on the hotspot page: given a network this boot, and not the
  // app's. Saved, so an invitation put off by a drop, a sign-in page or a
  // restart still gets the QR, and nothing else does. The app's handover
  // clears it.
  const bool hotspot = given && !j.app;
  j.hotspot_setup = f.hotspot_setup;
  if (hotspot != f.hotspot_setup && (hotspot || j.app)) {
    j.hotspot_setup = hotspot;
    j.save = true;
  }
  j.qr = j.hotspot_setup;
  // After a hotspot setup it shows even on a panel with a team: the
  // phone's last screen there points at its QR.
  j.invite = j.qr || (!f.setup_done && !f.invited);
  j.addr = !j.same && f.show_address;
  return j;
}

// How long after this join's first poll the screen hides; 0 hides it at
// once. A panel with nothing to show, or back on its network after a drop,
// goes straight to the board, or to Loading until it is ready.
inline uint32_t join_hide_ms(const Join &j) {
  const uint32_t joined = j.moment ? BOOT_JOINED_MS : 0;
  if (j.invite)
    return joined + BOOT_INVITE_MS;
  if (j.addr)
    return joined + BOOT_ADDRESS_MS;
  return joined;
}

// What the boot screen shows on Wi-Fi, in the order boot_refresh tests them.
enum class OnWifi : uint8_t {
  JOINED,   // the joined moment covers the lines
  BUTTON,   // the boot button's 20 s: the panel's QR, then the address
  SIGN_IN,  // the Wi-Fi holds everything behind a sign-in page
  LOADING,  // holding for the first scoreboard
  INVITE,   // the invitation to pick a team
  ADDRESS,  // the address alone
};

struct OnWifiFacts {
  bool joined_on;      // the joined moment plays
  bool button;         // the boot button's 20 s
  bool captive;        // the Wi-Fi wants a sign-in (components/gameday/captive.h)
  bool holding;        // holding for the first scoreboard (boot_hide)
  bool invite, qr, addr;  // this join's, from boot_join
  bool invited;        // saved: the invitation has drawn
  bool hotspot_setup;  // saved: set up on the hotspot page
  bool screen_dark;    // the night schedule or the panel turned off has the screen dark
};

struct OnWifiScreen {
  OnWifi what;
  int owner;  // BootQrOwner, for BootQrTurns
  bool extra;
  bool side;  // on a 128 px chain, the QR on the left and the lines on the right
  // The invitation draws where someone can see it: save boot_invited, and
  // clear boot_hotspot_setup with it, also on a panel invited before (it
  // gets the invitation again after a hotspot setup), so it shows once;
  // this join keeps its QR. Not while the screen is dark (the night
  // schedule, the panel turned off): nobody saw it, so it waits for a later
  // boot.
  bool mark_invited;
};

inline OnWifiScreen on_wifi_screen(const OnWifiFacts &f, bool wide) {
  OnWifiScreen s{OnWifi::LOADING, QR_NONE, false, false, false};
  if (f.joined_on && !f.button) {
    s.what = OnWifi::JOINED;
  } else if (f.button) {
    // A Wi-Fi that wants a sign-in often keeps phones from reaching the
    // panel, so there the address alone, full width.
    s.what = OnWifi::BUTTON;
    s.owner = f.captive ? QR_NONE : QR_BUTTON;
    s.extra = !f.captive;
    s.side = wide && !f.captive;
  } else if (f.captive) {
    // The panel can't sign in, so the QR opens the app, which hands it a
    // home network or a phone hotspot.
    s.what = OnWifi::SIGN_IN;
    s.owner = QR_SIGN_IN;
    s.side = wide;
  } else if (f.holding) {
    s.what = OnWifi::LOADING;
  } else if (f.invite) {
    s.what = OnWifi::INVITE;
    s.owner = f.qr ? QR_INVITED : QR_NONE;
    s.side = wide && f.qr;
    s.mark_invited = (!f.invited || f.hotspot_setup) && !f.screen_dark;
  } else if (f.addr) {
    s.what = OnWifi::ADDRESS;
  }
  return s;
}

// The panel's address as the boot screen writes it: whole, and split after
// the dash into two lines of up to 12 characters (gameday- / 2f6a70.local).
// A name that will not split that way stays in h1 and scrolls, slowly, with
// h2 empty.
struct BootAddress {
  char host[40];  // ESPHome caps the name at 31 characters, then ".local"
  char h1[40];
  char h2[13];
  char ip[16];     // the panel's IPv4 address
  char or_ip[20];  // "or <ip>"
};

inline void boot_address(BootAddress &a, const char *name, const char *ip) {
  snprintf(a.host, sizeof(a.host), "%s.local", name);
  snprintf(a.h1, sizeof(a.h1), "%s", a.host);
  a.h2[0] = '\0';
  const size_t n = strlen(a.host);
  const char *dash = strrchr(a.host, '-');
  if (n > 12 && dash != nullptr) {
    const size_t at = (size_t) (dash - a.host) + 1;
    if (at <= 12 && n - at <= 12) {
      snprintf(a.h1, sizeof(a.h1), "%.*s", (int) at, a.host);
      snprintf(a.h2, sizeof(a.h2), "%s", a.host + at);
    }
  }
  snprintf(a.ip, sizeof(a.ip), "%s", ip);
  snprintf(a.or_ip, sizeof(a.or_ip), "or %s", a.ip);
}

// Waiting for the first scoreboard, at boot or after a team change
// (boot_hold_view): full width, no QR, the bar moving. what is
// GamedayComponent::looking_for(): the team, "live NFL games", "your teams".
inline BootLines loading_lines(bool wide, const char *what) {
  return {{"", wide ? "Loading scores" : "Loading", what, ""}, false, true};
}

// The lines and the QR for one turn on Wi-Fi. what is as for loading_lines.
inline BootLines on_wifi_lines(const OnWifiScreen &s, int frame, bool wide, const BootAddress &a, const char *what) {
  const bool h2 = a.h2[0] != '\0';
  switch (s.what) {
    case OnWifi::JOINED:
      return {{"", "", "", ""}, false, false};
    case OnWifi::BUTTON: {
      // The panel's QR, then the address and IP to type. On 64 they take
      // turns: the words (5 s), the QR (8 s), the address (5 s). On 128 the
      // QR stays on the left and the right half goes from the words to the
      // address.
      const bool qr = s.owner != QR_NONE;
      const bool show = qr && (wide || frame == 1);
      if (!qr && wide)
        return {{"In a browser, open", a.host, a.or_ip, ""}, false, false};
      if (!qr)
        return {{h2 ? a.h1 : "Open", h2 ? a.h2 : a.h1, a.ip, ""}, false, false};
      if (frame == 1 && !wide)
        return {{"", "", "", ""}, show, false};
      if (frame == 0)
        return {{"Scan to open", "settings", "or type the", "address"}, show, false};
      return {{a.h1, h2 ? a.h2 : a.ip, h2 ? a.ip : "", ""}, show, false};
    }
    case OnWifi::SIGN_IN:
      return {{"Wi-Fi needs", "sign-in", "use home or", "a hotspot"}, wide || frame == 1, false};
    case OnWifi::INVITE:
      if (s.owner == QR_NONE)
        // Set up from the app, which is open on the phone that did it: no
        // QR and no address.
        return {{"Next:", "Pick a team", wide ? "in the Game Day app" : "in the app", ""}, false, false};
      // The panel's own page: on 64 the words (5 s), then the QR (8 s); on
      // 128 the QR stays beside them.
      if (!wide && frame == 1)
        return {{"", "", "", ""}, true, false};
      return {{"Scan to", "pick a team", "", ""}, wide || frame == 1, false};
    case OnWifi::ADDRESS:
      return {{wide ? "Open in a browser" : "Browser:", wide ? a.host : a.h1, wide ? "" : a.h2, ""}, false, false};
    default:
      return loading_lines(wide, what);
  }
}

}  // namespace espn
