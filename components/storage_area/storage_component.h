// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#pragma once

// The ESPHome component that mounts the storage area at boot, and moves
// a panel on the older map to the one that has it (storage.h has what other
// code calls).

#include "esphome/core/component.h"

namespace esphome::storage_area {

class StorageComponent : public Component {
 public:
  void setup() override;
  void loop() override;  // the move to the map with the area (storage_move.cpp)
  void dump_config() override;
  void on_shutdown() override;  // a last try at a flash map that didn't write (storage_move.cpp)
  // Before every component that might keep files (the gameday component
  // sets up at DATA and later), and just after crash_report (BUS), so its
  // log ring (log_ring.h keeps the "storage" tag) is already listening for
  // the format warning that GET /gameday/report shows. At the same priority
  // the order between the two isn't fixed.
  float get_setup_priority() const override { return setup_priority::BUS - 1.0f; }
  // The partition table this build was made with, 0xC00 bytes.
  void set_table(const uint8_t *table) { this->table_ = table; }

 protected:
  void move_setup_();
  const uint8_t *table_{nullptr};
};

}  // namespace esphome::storage_area
