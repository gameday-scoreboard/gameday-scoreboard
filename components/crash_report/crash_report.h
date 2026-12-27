// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#pragma once

// Keeps the last crash's backtrace where it can still be read days later.
//
// ESPHome's own crash handler (components/esp32/crash_handler.cpp) already
// saves the faulting PC and backtrace when the panel crashes, and prints
// them on the next boot and to the first log client. But it keeps them in
// RAM that an unplug wipes, the first log client clears them, and the boot
// lines never reach a log read over Wi-Fi. A crash on a panel nobody was
// watching left nothing to decode.
//
// On a boot after a crash, a watchdog reset or a brownout, this component
// has the crash handler print its report again, keeps the lines it logs, and
// saves them in flash with the reset reason, the firmware version and its
// build time, plus a count of such restarts since the report was last
// cleared. GET /gameday/crash returns it as JSON and POST /gameday/crash?clear=1
// empties it (gameday.cpp). scripts/crash_report.py fetches it and decodes
// the addresses against the release's ELF.
//
// It also keeps the panel's recent warnings and errors (log_ring.h) for the problem
// report, GET /gameday/report (gameday.cpp): its logger listener is
// registered before almost every other component starts, so the ring has
// the boot's lines too.
//
// Only a crash or watchdog boot reads the crash handler, and it clears the
// handler's report once saved: that report also survives the soft restarts
// that follow (OTA, the Reboot button), and those must not save it a second
// time. A restart the firmware asked for that comes back as a watchdog reset
// (esp_restart() on the S3 with PSRAM) is not one: on_shutdown() marks it. A
// brownout saves the reason alone, since any report still in RAM then is
// from an earlier crash, and over a saved backtrace it only adds to the count.

#include <atomic>
#include <mutex>
#include <string>

#include "esphome/core/component.h"
#include "esphome/core/preferences.h"

#include "log_ring.h"

namespace esphome {
namespace crash_report {

// Room for the crash handler's lines: the reason, the PC, the faulting
// address and up to 16 backtrace addresses for each core, about 1.2 KB.
static constexpr size_t REPORT_SIZE = 1536;
static constexpr size_t VERSION_SIZE = 24;

struct Record {
  uint32_t count;       // unexpected restarts since the last clear; 0 is none
  uint32_t time;        // the clock on the boot after the crash (Unix time), 0 until it had one
  uint32_t build_time;  // ESPHOME_BUILD_TIME of the firmware that saved it
  uint8_t reason;       // esp_reset_reason_t of that boot
  char version[VERSION_SIZE];
  char report[REPORT_SIZE];  // the crash handler's lines, one per line; empty for a brownout
};
static_assert(sizeof(Record) == 1576,
              "Record is saved: a new size needs a new preference key or a migration, not a new number");

// The recent warnings and errors, in PSRAM: about 170 lines of 90 bytes.
static constexpr size_t LOG_SIZE = 16384;

// "crash", "task watchdog", "brownout" for an esp_reset_reason_t.
const char *reason_name(uint8_t reason);

class CrashReport : public Component {
 public:
  void setup() override;
  void loop() override;
  void dump_config() override;
  void on_shutdown() override;
  // After the preferences are ready and before the API, so a log client
  // that connects and clears the crash handler's report can't beat us to it.
  float get_setup_priority() const override { return setup_priority::BUS; }

  void set_variant(const char *variant) { this->variant_ = variant; }

  // The saved record as JSON. Safe from the HTTP task.
  std::string json();
  // Empties the saved record. Safe from the HTTP task; the flash write runs
  // on the main loop.
  void clear();

  const char *variant() const { return this->variant_; }

  // Copies the recent log's whole lines, oldest first, into out (at most
  // cap bytes, no NUL) and returns the length; *dropped is how many lines
  // the ring missed because a copy held it. Safe from the HTTP task.
  size_t copy_log(char *out, size_t cap, uint32_t *dropped);
  // False when setup found no PSRAM for the ring, so the log is always empty.
  // Set once in setup(), before the web server runs.
  bool log_on() const { return this->ring_.ready(); }

  // Runs f(const Record *) with the saved record, nullptr when there is
  // none, under the lock: f must not call back in here. Safe from the HTTP
  // task.
  template<typename F> void with_record(F f) {
    std::lock_guard<std::mutex> lock(this->mutex_);
    f(static_cast<const Record *>(this->record_));
  }

 protected:
  void on_log_(uint8_t level, const char *tag, const char *message, size_t len);
  void capture_(const char *tag, const char *message, size_t len);
  void save_();  // main loop only

  Record *record_{nullptr};  // PSRAM, only while a record is saved
  std::mutex mutex_;
  ESPPreferenceObject pref_;
  const char *variant_{""};
  size_t report_len_{0};
  bool capturing_{false};
  bool need_time_{false};
  std::atomic<bool> clear_pending_{false};

  // The recent log. The logger calls its listeners on the main loop only:
  // in ESPHome 2026.11 a line from another task (the fetch tasks, the web
  // server) is queued and handed over in Logger::loop(), so on_log_() is the
  // one writer. When the logger's task queue is full such a line goes to the
  // serial console alone and the ring never sees it. The reader is the HTTP
  // task (copy_log()). ring_mutex_ guards ring_; the writer only try_locks
  // it, so a report being copied never holds up the main loop, and counts
  // the line it skips in ring_dropped_.
  log_ring::LogRing ring_;
  log_ring::Repeats ring_repeats_;  // under ring_mutex_ too
  std::mutex ring_mutex_;
  std::atomic<uint32_t> ring_dropped_{0};
};

// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables)
extern CrashReport *global_crash_report;

}  // namespace crash_report
}  // namespace esphome
