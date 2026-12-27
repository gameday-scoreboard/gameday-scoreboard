// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#pragma once

// The ESPHome component that mounts the storage area at boot (storage.h has
// what other code calls).

#include "esphome/core/component.h"

namespace esphome::storage_area {

class StorageComponent : public Component {
 public:
  void setup() override;
  void dump_config() override;
  // Before every component that might keep files (the gameday component
  // sets up at DATA and later), and just after crash_report (BUS), so its
  // log ring (log_ring.h keeps the "storage" tag) is already listening for
  // the format warning that GET /gameday/report shows. At the same priority
  // the order between the two isn't fixed.
  float get_setup_priority() const override { return setup_priority::BUS - 1.0f; }
};

}  // namespace esphome::storage_area
