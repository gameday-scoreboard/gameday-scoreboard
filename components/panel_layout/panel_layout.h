// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#pragma once

#include "esphome/components/hub75/hub75_component.h"
#include "esphome/core/component.h"
#include "esphome/core/preferences.h"

#include "panel_shape.h"

namespace esphome {
namespace panel_layout {

// Applies a saved screen shape to the HUB75 display before its driver starts,
// then restarts the device when the shape changes. Runs just ahead of the
// display in setup order; LVGL sizes itself from the display after that.
class PanelLayout : public Component {
 public:
  void set_display(hub75::HUB75Display *display) { this->display_ = display; }
  void set_default_cols(uint8_t cols) { this->default_cols_ = cols; }
  void set_max_cols(uint8_t cols) { this->max_cols_ = cols; }
  void set_max_rows(uint8_t rows) { this->max_rows_ = rows; }
  void set_grid_layout(Hub75PanelLayout layout) { this->grid_layout_ = layout; }

  // Modules wide and rows of them (panel_shape.h); a module is 64x64.
  uint8_t cols() const { return this->cols_; }
  uint8_t rows() const { return this->rows_; }
  uint8_t max_cols() const { return this->max_cols_; }
  uint8_t max_rows() const { return this->max_rows_; }
  // Saves the new shape and reboots a second later so the page can answer.
  void set_shape(uint8_t cols, uint8_t rows);
  // What a bigger screen shows (panel_shape.h kBigGame, kBigScores). A change
  // is saved and restarts the device, as a new shape does.
  uint8_t big() const { return this->big_; }
  bool bigger() const { return panel_shape::bigger(this->cols_, this->rows_); }
  bool big_game() const { return panel_shape::big_game(this->cols_, this->rows_, this->big_); }
  void set_big(uint8_t big);

  void setup() override;
  void dump_config() override;
  float get_setup_priority() const override { return setup_priority::PROCESSOR + 10.0f; }

 protected:
  hub75::HUB75Display *display_{nullptr};
  uint8_t default_cols_{1};
  uint8_t max_cols_{2};
  uint8_t max_rows_{1};
  uint8_t cols_{1};
  uint8_t rows_{1};
  uint8_t big_{panel_shape::kBigGame};
  Hub75PanelLayout grid_layout_{Hub75PanelLayout::TOP_LEFT_DOWN};  // the chain's path through two rows
  ESPPreferenceObject pref_;       // modules wide
  ESPPreferenceObject rows_pref_;  // rows, under its own key: panels from before rows have none and read as 1
  ESPPreferenceObject big_pref_;   // the bigger screen's choice, under its own key for the same reason
};

}  // namespace panel_layout
}  // namespace esphome
