// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#pragma once

// The ESPHome component that mounts the storage area at boot (storage.h has
// what other code calls).

#include "esphome/core/component.h"

namespace esphome::storage {

class StorageComponent : public Component {
 public:
  void setup() override;
  void dump_config() override;
  // Before every component that might keep files (the gameday component
  // sets up at DATA and later).
  float get_setup_priority() const override { return setup_priority::BUS; }
};

}  // namespace esphome::storage
