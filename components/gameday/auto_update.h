// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// "Install updates automatically": when an opted-in panel may install a new
// release on its own. Pure, with no ESPHome includes, so the host tests
// compile it directly.
//
// The rules: only between 3 and 5 AM panel time, never while a game the
// panel follows is live, only on a manifest answer from the last two hours
// with the network up, and one try a night. A failed or interrupted
// install leaves the old firmware running (the new image only boots once it
// is fully written and checked), and the next try is the next night. A
// release that rolled back on the panel is not installed on its own again
// (UpdateMark below).
#pragma once

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>

#include "health.h"  // the reset reasons, for rollback_counts()

namespace espn {

// The quiet window, local hours [start, end).
static const int kAutoUpdateStartHour = 3;
static const int kAutoUpdateEndHour = 5;
// Each panel starts at its own minute in the first hour so a house full of
// panels, or the whole fleet, doesn't download at once. The second hour is
// left for a panel held off by a late game.
static const int kAutoUpdateSpreadMinutes = 60;

// The panel's own start minute, 0 to kAutoUpdateSpreadMinutes - 1, from the
// last two bytes of its MAC.
inline int auto_update_slot(uint8_t mac4, uint8_t mac5) {
  return (int) (((uint32_t) mac4 << 8 | mac5) % kAutoUpdateSpreadMinutes);
}

// A number that changes once per local calendar day, for "tried tonight".
inline int32_t auto_update_day(int year, int day_of_year) { return (int32_t) year * 1000 + day_of_year; }

// The beta channel's versions are the next release's number plus
// "-beta.<build>" ("2026.11.1-beta.812", scripts/beta_version.py), so a
// beta sits just below the release of the same number: 2026.11.1 is newer
// than every 2026.11.1 beta, and each beta than the one before it.
static const char kBetaTag[] = "-beta.";

struct VersionParts {
  long n[4];
  bool beta;   // a "-beta.<build>" version
  long build;  // its build number
};

// The dotted numbers (up to four) and the beta build of a version that
// starts with a digit; false otherwise. Anything else after the numbers
// ("-dev", "-beta" with no build) is ignored.
inline bool parse_version_parts(const char *p, VersionParts &v) {
  v = VersionParts{};
  if (*p < '0' || *p > '9')
    return false;
  for (int part = 0; part < 4; part++) {
    char *e;
    long x = strtol(p, &e, 10);
    if (e == p)
      break;
    v.n[part] = x;
    p = e;
    if (*p != '.')
      break;
    p++;
  }
  if (strncmp(p, kBetaTag, sizeof(kBetaTag) - 1) == 0) {
    p += sizeof(kBetaTag) - 1;
    char *e;
    long b = strtol(p, &e, 10);
    if (e != p) {
      v.beta = true;
      v.build = b;
    }
  }
  return true;
}

// True when `latest` is a higher version than `current`. A panel on a test
// build newer than the release never "updates" down to it, and a malformed
// version never installs.
inline bool version_newer(const char *latest, const char *current) {
  VersionParts a, b;
  if (!parse_version_parts(latest, a) || !parse_version_parts(current, b))
    return false;
  for (int part = 0; part < 4; part++)
    if (a.n[part] != b.n[part])
      return a.n[part] > b.n[part];
  if (a.beta != b.beta)
    return !a.beta;  // the release is newer than its own betas
  return a.beta && a.build > b.build;
}
inline bool version_newer(const std::string &latest, const std::string &current) {
  return version_newer(latest.c_str(), current.c_str());
}

// An update that rolled back. The new image only counts once it has run a
// minute (safe_mode); a crash before that and the bootloader puts the old
// firmware back, which still sees the same release in the manifest. So the
// panel saves the version before any install starts, manual or automatic,
// and the next boot settles it: running that version means it took, running
// another one after a rollback means it failed here, and automatic installs
// skip it until the panel runs it or something newer.
static const size_t kUpdateVersionLen = 24;  // "2026.10.0-beta.812" with room to spare

struct UpdateMark {
  char installing[kUpdateVersionLen];  // the install under way, "" = none
  char failed[kUpdateVersionLen];      // the version that rolled back here, "" = none
  // The new image was written: the panel shut down cleanly into it. Only
  // then can a rollback be this install's. The bootloader's invalid-image
  // flag outlives the rollback that set it, so a crash partway through a
  // later download would otherwise blame that release.
  uint8_t written;
} __attribute__((packed));
static_assert(sizeof(UpdateMark) == 49,
              "UpdateMark is saved: a new size needs a new preference key or a migration, not a new number");

inline void update_mark_set(char *dst, const std::string &version) {
  strncpy(dst, version.c_str(), kUpdateVersionLen - 1);
  dst[kUpdateVersionLen - 1] = '\0';
}

enum class UpdateOutcome : uint8_t {
  NONE,         // nothing was being installed
  PENDING,      // running the version being installed, not yet a good boot
  ROLLED_BACK,  // the bootloader put the old firmware back
  NOT_INSTALLED,  // still on the old firmware with no rollback (power cut mid-download)
};

// Whether a rollback found at boot counts against the release. The
// bootloader rolls back any image that restarts before its first good
// minute, whatever the reason (ESP-IDF 5.5.6, bootloader_utility.c). A power
// cut, a brownout or a power glitch in that minute is the supply's doing,
// not the release's, so that release is tried again.
inline bool rollback_counts(int reset_reason) {
  return reset_reason != kResetPowerOn && reset_reason != kResetBrownout && reset_reason != kResetPowerGlitch;
}

// At boot: what became of the install in the mark. `rolled_back` is the
// bootloader's word that an app image was rolled back. Clears `installing`
// unless it is PENDING (the caller clears that once the boot is good), and
// drops `failed` once the panel runs that version or a newer one.
inline UpdateOutcome update_mark_boot(UpdateMark &m, const std::string &running, bool rolled_back) {
  UpdateOutcome out = UpdateOutcome::NONE;
  if (m.installing[0] != '\0') {
    if (running == m.installing) {
      out = UpdateOutcome::PENDING;
    } else {
      rolled_back = rolled_back && m.written != 0;
      out = rolled_back ? UpdateOutcome::ROLLED_BACK : UpdateOutcome::NOT_INSTALLED;
      if (rolled_back)
        update_mark_set(m.failed, m.installing);
      m.installing[0] = '\0';
      m.written = 0;
    }
  }
  m.failed[kUpdateVersionLen - 1] = '\0';
  if (m.failed[0] != '\0' && !version_newer(m.failed, running))
    m.failed[0] = '\0';
  return out;
}

// The release on offer is the one that rolled back on this panel.
inline bool update_failed_here(const UpdateMark &m, const std::string &latest) {
  return m.failed[0] != '\0' && !latest.empty() && strncmp(latest.c_str(), m.failed, kUpdateVersionLen) == 0;
}

// "Check for updates", tapped. ESPHome's update entity keeps the last answer
// it got when a check fails (http_request_update.cpp, 2026.11.2), so after one
// good check a failed one still reads "no update". The result goes out beside
// it, as update_check in /gameday/state.
enum class UpdateCheck : uint8_t { DONE, RUNNING, FAILED };
// A check that ends without a word (no memory for its task) is given up on.
static const uint32_t kUpdateCheckWaitMs = 60 * 1000;

// `error` is the updater's error flag, cleared when the check started.
inline UpdateCheck update_check_next(UpdateCheck c, bool error, uint32_t waited_ms) {
  if (c == UpdateCheck::RUNNING && (error || waited_ms >= kUpdateCheckWaitMs))
    return UpdateCheck::FAILED;
  return c;
}

// The updater published: an answer from the server ends the check, and takes
// back a failed one. `answered` is false for an install or a forgotten release.
inline UpdateCheck update_check_published(UpdateCheck c, bool error, bool answered) {
  return answered && !error ? UpdateCheck::DONE : c;
}

// nullptr when there is nothing to say.
inline const char *update_check_word(UpdateCheck c) {
  return c == UpdateCheck::RUNNING ? "checking" : c == UpdateCheck::FAILED ? "failed" : nullptr;
}

// When the panel checks the release manifest on its own. ESPHome's updater
// (http_request_update.cpp, 2026.11.2) starts its first check at a random
// moment after boot: a 0 to 5 s offset, then every 10 s until Wi-Fi is up.
// A check holds an 8 KB task stack and its own HTTPS client in internal RAM.
// Landing beside the boot scan's last ESPN read and the first logo download,
// it took the least free internal heap from about 107 KiB to about 100 on 6
// of 27 boots measured on dev (Waveshare, Dec 2026). So the updater keeps no
// schedule of its own (update_interval: never in gameday-common.yaml), and
// the first check waits for the board to be up with no ESPN read and no logo
// download running, and for the clock, which the manifest's HTTPS needs.
// A panel that never gets there (no games read, a server that never
// answers) checks anyway, kFirstUpdateCheckLatestMs after boot. Then every
// `every_ms` after that check.
static const uint32_t kFirstUpdateCheckLatestMs = 2 * 60 * 1000;

struct UpdateScheduleInputs {
  bool network{false};      // Wi-Fi (or Ethernet) is up
  bool clock{false};        // the clock is set
  bool board_ready{false};  // the first real board since boot is up
  bool reading{false};      // an ESPN read is running
  bool logos{false};        // a logo is downloading
  uint32_t now_ms{0};       // millis()
  uint32_t last_ms{0};      // when the last scheduled check started, 0 for none yet this boot
  uint32_t every_ms{0};
};

// A first check that ran with no clock (the 2 minute fallback) failed its
// HTTPS, so it runs again once the clock is set: but only once that check is
// surely over, or the updater refuses the new one ("Update check already in
// progress") and nothing tries again for hours. 30 s is the http_request
// watchdog in gameday-common.yaml; its 20 s timeout ends a check before that.
static const uint32_t kUpdateCheckAgainAfterMs = 30 * 1000;

inline bool update_check_again_due(bool pending, bool clock, bool network, uint32_t now_ms, uint32_t last_ms) {
  return pending && clock && network && now_ms - last_ms >= kUpdateCheckAgainAfterMs;
}

inline bool update_check_due(const UpdateScheduleInputs &in) {
  if (!in.network)
    return false;  // the updater skips a check with no network; try again once it is up
  if (in.last_ms != 0)
    return in.now_ms - in.last_ms >= in.every_ms;
  if (in.now_ms >= kFirstUpdateCheckLatestMs)
    return true;
  return in.clock && in.board_ready && !in.reading && !in.logos;
}

// How fresh the manifest answer the night's install goes on must be. The
// scheduled check runs every 6 hours, so one in the last 2 hours spares the
// night's own read; an older one is read again first. The afternoon's
// answer, kept through a router's nightly restart, would otherwise send the
// install to a server it can't reach and spend the night's one try.
static const int64_t kAutoUpdateFreshS = 2 * 60 * 60;
// A check with no answer (no network for it, a server error, a task that
// couldn't start, which ESPHome 2026.11 doesn't log) is asked again this
// long after, while the window is open.
static const int64_t kAutoUpdateRecheckS = 10 * 60;

enum class AutoUpdateStep : uint8_t {
  IDLE,       // off, outside the window, before the panel's minute, no network, waiting on a read, or done for tonight
  CHECK,      // read the manifest now, then come back
  WAIT_GAME,  // an update is waiting but a followed game is live
  INSTALL,    // record tonight's try, then install
  SKIP_FAILED,  // the release on offer rolled back here; leave it to a manual install
};

struct AutoUpdateInputs {
  bool enabled{false};
  bool clock_valid{false};
  int hour{0};  // local
  int minute{0};
  int32_t today{0};      // auto_update_day() for the local date
  int32_t tried_day{0};  // the night of the last install try, saved in flash
  int slot{0};           // auto_update_slot()
  bool network{false};   // Wi-Fi (or Ethernet) is up now
  int64_t now{0};        // the clock, Unix seconds
  int64_t answered{0};   // when the updater last published an answer from the server with no error, 0 = none
  int64_t checked{0};    // when this last asked for a read, 0 = none since boot
  bool available{false};   // the update entity says a different version is out
  bool newer{false};       // and version_newer() agrees it is newer
  bool live{false};        // a game the panel follows is in progress
  bool failed{false};      // update_failed_here() for the release on offer
};

// `then` happened less than `span` seconds before `now`. A clock set back
// past it doesn't count.
inline bool auto_update_within(int64_t now, int64_t then, int64_t span) {
  return then != 0 && now >= then && now - then < span;
}

inline AutoUpdateStep auto_update_step(const AutoUpdateInputs &in) {
  if (!in.enabled || !in.clock_valid || in.tried_day == in.today)
    return AutoUpdateStep::IDLE;
  if (in.hour < kAutoUpdateStartHour || in.hour >= kAutoUpdateEndHour)
    return AutoUpdateStep::IDLE;
  int minutes = (in.hour - kAutoUpdateStartHour) * 60 + in.minute;
  if (minutes < in.slot)
    return AutoUpdateStep::IDLE;
  // With no network a read does nothing and an install fails at once. Both
  // wait for it to come back while the window is open.
  if (!in.network)
    return AutoUpdateStep::IDLE;
  if (!auto_update_within(in.now, in.answered, kAutoUpdateFreshS)) {
    if (auto_update_within(in.now, in.checked, kAutoUpdateRecheckS))
      return AutoUpdateStep::IDLE;  // the read is out, or came back with no answer
    return AutoUpdateStep::CHECK;
  }
  if (!in.available || !in.newer)
    return AutoUpdateStep::IDLE;
  if (in.failed)
    return AutoUpdateStep::SKIP_FAILED;
  if (in.live)
    return AutoUpdateStep::WAIT_GAME;
  return AutoUpdateStep::INSTALL;
}

// Whether a manifest result came from the manifest at `source`. Our
// manifests give the ota path relative to their folder, so the updater's
// firmware URL starts with that folder; one read from the other channel
// (a check still running when Follow beta switched) starts with the other
// folder. A result with no firmware URL counts as matching.
inline bool firmware_from_source(const std::string &firmware_url, const char *source) {
  if (firmware_url.empty() || source == nullptr)
    return true;
  const char *slash = strrchr(source, '/');
  size_t n = slash != nullptr ? (size_t) (slash - source) + 1 : 0;
  return firmware_url.compare(0, n, source, n) == 0;
}

}  // namespace espn
