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
  void set_grid_start(Hub75PanelLayout layout) { this->grid_start_ = layout; }

  // Modules wide and rows of them (panel_shape.h); a module is 64x64.
  uint8_t cols() const { return this->cols_; }
  uint8_t rows() const { return this->rows_; }
  uint8_t max_cols() const { return this->max_cols_; }
  uint8_t max_rows() const { return this->max_rows_; }
  // Saves the new shape and reboots a second later so the page can answer;
  // a shape that didn't save keeps the old one and doesn't reboot.
  void set_shape(uint8_t cols, uint8_t rows);
  // What a bigger screen shows (panel_shape.h kBigGame, kBigScores). A change
  // is saved and restarts the device, as a new shape does.
  uint8_t big() const { return this->big_; }
  bool bigger() const { return panel_shape::bigger(this->cols_, this->rows_); }
  bool big_game() const { return panel_shape::big_game(this->cols_, this->rows_, this->big_); }
  void set_big(uint8_t big);
  // Two rows wired serpentine: the bottom row hangs upside down, for builds
  // whose short cables can't reach back across. Off, every row is the same way
  // up. A change is saved and restarts a screen that has two rows.
  bool serpentine() const { return this->serpentine_; }
  void set_serpentine(bool on);
  // The shape a ready-made unit was built as, written at the bench
  // (panel_shape.h shape_byte), what Factory Reset comes back to. False on a
  // panel built at home. Panel size changes the setting, not this.
  bool has_built() const { return this->has_built_; }
  uint8_t built_cols() const { return this->built_.cols; }
  uint8_t built_rows() const { return this->built_.rows; }
  // Erases every setting and the storage area's files (the picture library)
  // and restarts, keeping only the bench's built-as byte. The Factory Reset
  // button and the boot button's long hold run it.
  void factory_reset();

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
  bool serpentine_{false};
  bool has_built_{false};
  panel_shape::Shape built_{0, 0};
  bool built_byte_present_{false};  // the bench's byte, kept through Factory Reset as read
  uint8_t built_byte_{0};
  Hub75PanelLayout grid_start_{Hub75PanelLayout::TOP_RIGHT_DOWN};  // two rows, serpentine: the bottom row turned over
  Hub75PanelLayout layout_{Hub75PanelLayout::HORIZONTAL};          // what setup() gave the driver
  ESPPreferenceObject shape_pref_;  // the whole shape in one record (panel_shape.h SavedShape), read first
  ESPPreferenceObject pref_;        // modules wide, for releases before the record
  ESPPreferenceObject rows_pref_;   // rows, under its own key: panels from before rows have none and read as 1
  panel_shape::Shape keys_{0, 1};   // what pref_ and rows_pref_ hold in flash (0 wide: no width key)
  ESPPreferenceObject big_pref_;   // the bigger screen's choice, under its own key for the same reason
  ESPPreferenceObject serpentine_pref_;  // 1 for serpentine, under its own key too

  // Saves one value and syncs; true when flash holds it afterwards.
  template<typename T> bool store_(ESPPreferenceObject &pref, const T &value);
  // Saves the shape: the record, then the older keys. True when the record
  // holds it, whatever the older keys did.
  bool save_shape_(uint8_t cols, uint8_t rows);
};

}  // namespace panel_layout
}  // namespace esphome
