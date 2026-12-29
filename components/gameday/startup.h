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
// state has one (the hotspot), and a last 5 s: for setup after "Reset Wi-Fi"
// saying that unplugging the panel goes back to its saved networks, and on a
// 64 px panel in a Wi-Fi fix the hotspot's password. Round and round. The
// owner says whose run it is (1 invited, 2 a Wi-Fi fix after the press, 3
// setup, 4 setup after "Reset Wi-Fi", 5 sign-in, 6 the boot button, 7 a
// Wi-Fi fix with nobody on the app after FIX_NO_PHONE_MS, 0 none). A new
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
  QR_LOST_JOIN = 7,
};

// The turns: 0 the state's text, 1 the QR, 2 the extra turn, 3 the last.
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
      const bool last = owner == QR_SETUP_RESET || (owner == QR_LOST_JOIN && extra);
      const uint32_t period = TEXT_MS + QR_MS + extra_ms + (last ? UNPLUG_MS : 0);
      const uint32_t t = (now_ms - this->since_ms_) % period;
      frame = t < TEXT_MS ? 0 : t < TEXT_MS + QR_MS ? 1 : t < TEXT_MS + QR_MS + extra_ms ? 2 : 3;
    }
    this->key_ = key;
    return frame;
  }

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

// The QR code that joins a phone to the panel's hotspot with one scan, in
// the form phone cameras read (WIFI:T:WPA;S:Game Day 2f6a70;P:K7MQ3XRD;;).
// The hotspot is "Game Day <suffix>" (on_boot in gameday-common.yaml) and its
// password eight characters from hotspot_key.h's alphabet, so nothing in
// either needs the format's backslash escapes. 41 bytes. False, writing
// nothing, for a suffix or password that isn't that shape, or out too small.
static constexpr size_t HOTSPOT_KEY_CHARS = 8;
inline bool wifi_join_qr(char *out, size_t out_size, const char *suffix, const char *password) {
  if (out == nullptr || suffix == nullptr || password == nullptr || strlen(suffix) != PANEL_SUFFIX_LEN ||
      strlen(password) != HOTSPOT_KEY_CHARS)
    return false;
  for (const char *p = password; *p != '\0'; p++)
    if (!((*p >= 'A' && *p <= 'Z') || (*p >= '2' && *p <= '9')))
      return false;
  const int n = snprintf(out, out_size, "WIFI:T:WPA;S:Game Day %s;P:%s;;", suffix, password);
  if (n < 0 || (size_t) n >= out_size || (size_t) n > QR_LINK_MAX) {
    if (out_size > 0)
      out[0] = '\0';
    return false;
  }
  return true;
}

// Which code the QR box draws: the app link (or the panel's page on Wi-Fi),
// Lost Wi-Fi's link that names the panel, or the hotspot's join code.
enum QrCode : int { QR_CODE_NONE = 0, QR_CODE_LINK = 1, QR_CODE_LOST = 2, QR_CODE_WIFI = 3 };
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
  SETUP,          // no saved network, or the hotspot is up
  CONNECTING,     // starting up, before the 30 s grace runs out
  FIX,            // a panel with a saved network off it: a step of the fix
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
  // The step of the Wi-Fi fix the panel is on (wifi_list::fix_step), and
  // whether step 4 asks for the password (wifi_list::fix_wants_password).
  uint8_t step = 0;
  bool join_fails = false;
  uint32_t press_ms = 0;        // since the button press while it holds, else 0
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
  uint8_t step = 0;    // FIX: the step it shows, 1 to 5 or 7
  bool join_fails = false;  // FIX step 4: ask for the password, not a network
  bool typed = false;       // FIX step 5: the network was typed on the hotspot page
  int8_t left = -1;         // FIX step 3: the press's 3 minutes left, percent
};

// The Wi-Fi fix (the steps are wifi_list::fix_step's). After the press, the
// app's link for FIX_NO_PHONE_MS, then with no phone the hotspot's join code
// and its name and password, while the hotspot is up. FIX_PRESS_MS is the
// press's window, improv_ble's authorized_duration in gameday-common.yaml.
static const uint32_t FIX_NO_PHONE_MS = 20 * 1000;
static const uint32_t FIX_PRESS_MS = 3 * 60 * 1000;

// What the boot screen (firmware/pages/boot.yaml) keeps between polls, most
// of it for the fix, in one static where YAML globals cost a component
// apiece. All zero at start, so it sits in .bss with no copy in flash. Main
// loop only.
struct BootFixKeep {
  uint32_t back_on_ms = 0;  // millis() when Back on started, 0 for none
  uint8_t bar_still = 0;    // the bar stands still at BootLines.left + 1 percent, 0 while it moves
  bool shown = false;       // a step of the fix showed since the panel last joined
  bool join_fails = false;  // OffWifiFacts.join_fails, since the panel last joined
  uint8_t drawn = 0;        // boot_drawn_key of the lines on the screen, 0 before the first
};
inline BootFixKeep &boot_fix_keep() {
  static BootFixKeep keep;
  return keep;
}

// Whether the lost steps' name has to be read again. shown: the hash of the
// one on the screen. picked: SavedNetworks::lost_network()'s, 0 for no name
// yet, which leaves the one shown and is asked again on the next poll.
inline bool boot_lost_renamed(uint32_t &shown, uint32_t picked) {
  if (picked == 0 || picked == shown)
    return false;
  shown = picked;
  return true;
}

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

// The step of the fix the screen shows, 0 for none. Only with a saved
// network: setup has screens of its own. Steps 1 and 2 (and a 0 or 6 there,
// which the rule gives on Wi-Fi) only once the panel counts as lost: before
// that it is Connecting, or Waiting for a router after a power cut. The
// press, a phone, a join and a failed join show at once, the wait included:
// someone acting on the panel is past the power cut. A press in the first
// BOOT_GRACE_MS of a start waits those out: nothing is known to be wrong yet,
// and the panel is likely about to join. Still off Wi-Fi then, it shows.
inline uint8_t boot_fix_step(const OffWifiFacts &f) {
  if (!f.had_creds)
    return 0;
  if (f.step == 3 && !f.ever_connected && f.now_ms <= BOOT_GRACE_MS)
    return 0;
  if (f.step >= 3 && f.step != 6 && f.step <= 7)
    return f.step;
  if (!boot_lost(f))
    return 0;
  return f.step == 2 ? 2 : 1;
}

inline OffWifiScreen off_wifi_screen(const OffWifiFacts &f, bool wide) {
  OffWifiScreen s{OffWifi::CONNECTING, false, CantJoin::APP, QR_NONE, false, false};
  const bool switch_failed = f.switch_failed_ms != 0 && f.now_ms - f.switch_failed_ms < BOOT_CANT_JOIN_MS;
  const bool app_failed = f.app_failed_ms != 0 && f.now_ms - f.app_failed_ms < BOOT_CANT_JOIN_MS;
  const uint8_t step = boot_fix_step(f);
  if (step != 0) {
    // Ahead of setup on purpose: the hotspot starts 90 s into any outage (30
    // with a press), and setup would then tell an owner whose settings are
    // fine to set the panel up again. One screen a step, no QR before the
    // press and none once a phone is connected, nothing taking turns but
    // step 3's codes.
    s.what = OffWifi::FIX;
    s.step = step;
    s.join_fails = f.join_fails;
    s.typed = f.typed == TypedJoin::Show::JOINING;
    s.cant_join = switch_failed ? CantJoin::SWITCH : f.typed == TypedJoin::Show::FAILED ? CantJoin::TYPED : CantJoin::APP;
    if (step == 3) {
      const bool no_phone = f.press_ms >= FIX_NO_PHONE_MS && f.ap_active;
      s.owner = no_phone ? QR_LOST_JOIN : QR_LOST;
      s.extra = no_phone && !wide;
      s.side = wide;
      const uint32_t used = f.press_ms < FIX_PRESS_MS ? f.press_ms : FIX_PRESS_MS;
      s.left = (int8_t) ((FIX_PRESS_MS - used) * 100 / FIX_PRESS_MS);
    }
    return s;
  }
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
// the one it is trying (WAITING, CONNECTING), the one the app or a switch
// hands over (joining), on the hotspot turn the panel's suffix, which names
// its hotspot, and in a fix the network of its step (see fix_lines).
struct BootLines {
  const char *line[4];
  bool qr;
  bool busy;  // the bar moves
  // A 128 px screen with no QR that leads with its first line, in the big
  // font (boot_layout in firmware/pages/boot.yaml).
  bool lead = false;
  int8_t side = -1;          // 0 or 1 for this turn's own layout, -1 the screen's side
  int code = QR_CODE_LINK;   // QrCode, when qr
  int8_t left = -1;          // the bar standing still at this percent, -1 none
};

// What the lines' places depend on besides their words. Never 0.
inline uint8_t boot_drawn_key(int layout, bool busy) { return (uint8_t) (0x80 | layout << 1 | (busy ? 1 : 0)); }

// True when the screen already shows these lines in this layout: shown is the
// four labels' text and key the boot_drawn_key they were drawn with.
inline bool boot_lines_drawn(const char *const shown[4], uint8_t key, const BootLines &l, int layout) {
  if (key != boot_drawn_key(layout, l.busy))
    return false;
  for (int i = 0; i < 4; i++) {
    if (strcmp(shown[i], l.line[i]) != 0)
      return false;
  }
  return true;
}

// Room for the fix's lines that write a name into the words.
struct FixText {
  char lead[56];     // "Can't find <network>" and the like: a network's name is up to 32 bytes
  char tail[40];     // "the top button", "New Wi-Fi? Press the BOOT button"
  char hotspot[24];  // "Game Day 2f6a70"
};

// One step of the fix (OffWifi::FIX). The words are the same in the app at
// each step. On 128 px, about 20 characters a line, a verb first, one thing
// to do a screen; 64 px gets a shorter version, with no hotspot join code.
// net is the network of the step: the lost one for 1, 2 and 4, the one it is
// joining for 5, the one it couldn't join for 7. button is what the board
// calls its button, suffix the panel's six characters, pw the hotspot's
// password.
inline BootLines fix_lines(const OffWifiScreen &s, int frame, bool wide, const char *net, const char *button,
                           FixText &t, const char *suffix, const char *pw) {
  BootLines l{{"", "", "", ""}, false, false};
  switch (s.step) {
    case 1:
      if (!wide)
        return {{"Can't find", net, "Press the", button}, false, true};
      snprintf(t.lead, sizeof(t.lead), "Can't find %s", net);
      snprintf(t.tail, sizeof(t.tail), "the %s", button);
      l = {{t.lead, "Still trying.", "New Wi-Fi? Press", t.tail}, false, true};
      l.lead = true;
      return l;
    case 2:
      if (!wide)
        return {{"Can't join", net, "Press the", button}, false, true};
      snprintf(t.lead, sizeof(t.lead), "Can't join %s", net);
      snprintf(t.tail, sizeof(t.tail), "Press the %s", button);
      l = {{t.lead, "Password changed?", t.tail, ""}, false, true};
      l.lead = true;
      return l;
    case 3:
      // The app's link beside the words, taking turns with them on 64 px.
      // With nobody on the app: on 128 px the hotspot's join code beside
      // No app? (8 s), then its name and password full width (5 s); on
      // 64 px the name (5 s) and the password (5 s) after the link.
      if (s.owner == QR_LOST_JOIN && wide && frame == 1) {
        l = {{"No app?", "Scan to", "connect", "your phone"}, true, false};
        l.code = QR_CODE_WIFI;
      } else if (s.owner == QR_LOST_JOIN && wide) {
        snprintf(t.hotspot, sizeof(t.hotspot), "Game Day %s", suffix);
        l = {{"Wi-Fi name:", t.hotspot, "Password:", pw}, false, false};
        l.side = 0;
      } else if (s.owner == QR_LOST_JOIN && frame == 2) {
        l = {{"Wi-Fi name:", "Game Day", suffix, ""}, false, false};
      } else if (s.owner == QR_LOST_JOIN && frame == 3) {
        l = {{"Password:", pw, "", ""}, false, false};
      } else {
        l = {{"Got it!", "Now open", "the Game Day", "app"}, wide || frame == 1, false};
        l.code = QR_CODE_LOST;
      }
      l.left = s.left;
      return l;
    case 4:
      // From step 2 a password to type, from step 1 a network to pick.
      if (!wide)
        return {{"Connected!", "Look at", "your phone", ""}, false, false};
      if (s.join_fails) {
        snprintf(t.lead, sizeof(t.lead), "for %s", net);
        l = {{"Phone connected", "Type the password", t.lead, "on your phone"}, false, false};
      } else {
        l = {{"Phone connected", "Pick your Wi-Fi", "on your phone", ""}, false, false};
      }
      l.lead = true;
      return l;
    case 5:
      if (!wide)
        return {{"Joining", net, "", ""}, false, true};
      snprintf(t.lead, sizeof(t.lead), "Joining %s", net);
      return {{"", t.lead, "", ""}, false, true};
    case 7:
      if (!wide)
        return {{"Didn't join", net, "Check the", "password"}, false, false};
      snprintf(t.lead, sizeof(t.lead), "Didn't join %s", net);
      l = {{t.lead, "Check the password", "on your phone", ""}, false, false};
      l.lead = true;
      return l;
    default:
      return l;
  }
}

// Step 6 of the fix, on Wi-Fi again: about 5 s before the board, the same
// as the step's own time (wifi_list::FIX_BACK_ON_MS).
static const uint32_t BOOT_BACK_ON_MS = 5 * 1000;

inline BootLines back_on_lines(bool wide, const char *net, FixText &t) {
  if (!wide)
    return {{"Back on", net, "", ""}, false, false};
  snprintf(t.lead, sizeof(t.lead), "Back on %s", net);
  return {{"", t.lead, "", ""}, false, false};
}

inline BootLines off_wifi_lines(const OffWifiScreen &s, int frame, bool wide, uint32_t now_ms, const char *name,
                                const char *button = "", FixText *t = nullptr, const char *suffix = "",
                                const char *pw = "") {
  const char *net = name[0] != '\0' ? name : "Wi-Fi";
  const bool qr = s.owner != QR_NONE && (wide || frame == 1);
  if (s.what == OffWifi::FIX) {
    if (t == nullptr)
      return {{"", "", "", ""}, false, false};
    return fix_lines(s, frame, wide, net, button, *t, suffix, pw);
  }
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
  bool fix = false;         // the screen showed a step of the Wi-Fi fix since the last join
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
  bool back_on;        // Back on <network> plays, in place of the joined moment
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
  // The end of a Wi-Fi fix someone watched on the screen, the panel's own
  // rejoin included, says Back on: the fix's last step, the same in the app.
  j.back_on = f.fix;
  j.moment = !j.back_on && !j.same && (j.app || given);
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
  const uint32_t joined = j.back_on ? BOOT_BACK_ON_MS : j.moment ? BOOT_JOINED_MS : 0;
  if (j.invite)
    return joined + BOOT_INVITE_MS;
  if (j.addr)
    return joined + BOOT_ADDRESS_MS;
  return joined;
}

// What the boot screen shows on Wi-Fi, in the order boot_refresh tests them.
enum class OnWifi : uint8_t {
  BACK_ON,  // Back on <network>, the end of a Wi-Fi fix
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
  bool back_on = false;  // Back on plays (Join.back_on, for BOOT_BACK_ON_MS)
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
  if (f.back_on && !f.button) {
    s.what = OnWifi::BACK_ON;
  } else if (f.joined_on && !f.button) {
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
