// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#pragma once

// Moves a panel to another flash map over Wi-Fi, once.
//
// The build carries the target partition table (built from the same CSV the
// target firmware is built with). After a boot that ESPHome's safe mode has
// marked good, and move_after since boot, it compares the table in flash with
// the one it carries. If they differ:
//
//  1. Checks: otadata, phy_init and nvs sit at the same offset and size in
//     both tables (so saved settings survive), the target's first app slot
//     starts where an app slot starts today, and the running image fits it.
//  2. Not running from that first slot: copies the running image into it,
//     checks the copy, points the next boot at it and restarts. The old
//     table and the running slot are untouched until the copy is checked,
//     so a power cut here boots the old copy.
//  3. Running from it: hands the table to ESPHome's partition-table update
//     (ota_partitions_esp_idf.cpp, built in by allow_partition_access),
//     which checks it again, rewrites the table sector, points the next boot
//     at the same slot and restarts. This is the only step a power cut can
//     break: from the erase of the table sector to the otadata write, about
//     a tenth of a second.
//
// Each step is logged and kept in RTC memory, which a restart keeps, so the
// boot after it can report how the last one ended. GET /flashmap returns the
// map in flash, the running slot and those steps as JSON.

#include "esphome/components/web_server_base/web_server_base.h"
#include "esphome/core/component.h"

#include <cstddef>
#include <cstdint>

namespace esphome {
namespace flash_map {

class FlashMap : public Component, public AsyncWebHandler {
 public:
  void setup() override;
  void loop() override;
  void dump_config() override;
  float get_setup_priority() const override { return setup_priority::AFTER_WIFI; }

  void set_web_server_base(web_server_base::WebServerBase *base) { this->base_ = base; }
  void set_table(const uint8_t *table) { this->table_ = table; }
  void set_move_after(uint32_t ms) { this->move_after_ = ms; }
  void set_auto_move(bool on) { this->auto_move_ = on; }

  // AsyncWebHandler (web server task)
  bool canHandle(AsyncWebServerRequest *request) const override;
  void handleRequest(AsyncWebServerRequest *request) override;
  bool isRequestHandlerTrivial() const override { return false; }

 protected:
  enum class State : uint8_t { CHECKING, SAME, WAITING, MOVING, REFUSED, FAILED };

  bool read_flash_table_();
  // Fills why_ and returns false when the move must not start.
  bool check_tables_();
  void copy_to_first_slot_();
  void write_table_();
  void step_(const char *fmt, ...) __attribute__((format(printf, 2, 3)));
  void fail_(State state, const char *fmt, ...) __attribute__((format(printf, 3, 4)));

  web_server_base::WebServerBase *base_{nullptr};
  const uint8_t *table_{nullptr};  // the target table, ESP_PARTITION_TABLE_MAX_LEN bytes in flash
  // The table read from flash, in PSRAM (3 KB). Written in setup() and
  // loop() (main task); the web server task reads it for /flashmap after
  // setup, while only the main loop could change it, and a change is always
  // followed by a restart.
  uint8_t *flash_table_{nullptr};
  uint32_t move_after_{90000};
  bool auto_move_{true};
  // Set by POST /flashmap?move=1 on the web server task, read by loop().
  volatile bool move_requested_{false};
  State state_{State::CHECKING};
  char why_[96]{};
};

}  // namespace flash_map
}  // namespace esphome
