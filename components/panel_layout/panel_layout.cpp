// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#include "panel_layout.h"

#include "esphome/core/application.h"
#include "esphome/core/helpers.h"
#include "esphome/core/log.h"

namespace esphome {
namespace panel_layout {

static const char *const TAG = "panel_layout";

// HUB75Display keeps its Hub75Config protected and only reads it when the
// driver is created in setup(). The class is final, so no derived shim; this
// uses the explicit-instantiation rule instead: naming a protected member as
// a template argument of an explicit instantiation is exempt from access
// checks (C++ [temp.explicit]). The instantiation defines get(ConfigTag) to
// return the pointer-to-member. If a future ESPHome renames config_, makes
// the driver earlier, or otherwise moves things, this stops compiling and the
// runtime panel picker needs another route.
struct ConfigTag {
  using type = Hub75Config hub75::HUB75Display::*;
  friend type get(ConfigTag);
};
template<typename Tag, typename Tag::type M> struct Rob {
  friend typename Tag::type get(Tag) { return M; }
};
template struct Rob<ConfigTag, &hub75::HUB75Display::config_>;

// The zigzag twin of a serpentine layout: the same start corner, every row
// the same way up (esp-hub75's hub75_types.h pairs them).
static Hub75PanelLayout zigzag(Hub75PanelLayout serpentine) {
  switch (serpentine) {
    case Hub75PanelLayout::TOP_RIGHT_DOWN:
      return Hub75PanelLayout::TOP_RIGHT_DOWN_ZIGZAG;
    case Hub75PanelLayout::BOTTOM_LEFT_UP:
      return Hub75PanelLayout::BOTTOM_LEFT_UP_ZIGZAG;
    case Hub75PanelLayout::BOTTOM_RIGHT_UP:
      return Hub75PanelLayout::BOTTOM_RIGHT_UP_ZIGZAG;
    default:
      return Hub75PanelLayout::TOP_LEFT_DOWN_ZIGZAG;
  }
}

// One row is a plain chain. Two rows take the build's serpentine layout, the
// bottom row upside down (the short cable), or its zigzag twin, every row the
// same way up (the long cable back to the start side). The data enters the
// top row first either way.
static void set_layout(hub75::HUB75Display *display, uint16_t cols, uint16_t rows, Hub75PanelLayout layout) {
  Hub75Config &config = display->*get(ConfigTag());
  config.layout_cols = cols;
  config.layout_rows = rows;
  config.layout = layout;
}

static const char *layout_name(Hub75PanelLayout layout) {
  switch (layout) {
    case Hub75PanelLayout::HORIZONTAL:
      return "HORIZONTAL";
    case Hub75PanelLayout::TOP_LEFT_DOWN:
      return "TOP_LEFT_DOWN";
    case Hub75PanelLayout::TOP_RIGHT_DOWN:
      return "TOP_RIGHT_DOWN";
    case Hub75PanelLayout::BOTTOM_LEFT_UP:
      return "BOTTOM_LEFT_UP";
    case Hub75PanelLayout::BOTTOM_RIGHT_UP:
      return "BOTTOM_RIGHT_UP";
    case Hub75PanelLayout::TOP_LEFT_DOWN_ZIGZAG:
      return "TOP_LEFT_DOWN_ZIGZAG";
    case Hub75PanelLayout::TOP_RIGHT_DOWN_ZIGZAG:
      return "TOP_RIGHT_DOWN_ZIGZAG";
    case Hub75PanelLayout::BOTTOM_LEFT_UP_ZIGZAG:
      return "BOTTOM_LEFT_UP_ZIGZAG";
    case Hub75PanelLayout::BOTTOM_RIGHT_UP_ZIGZAG:
      return "BOTTOM_RIGHT_UP_ZIGZAG";
  }
  return "?";
}

bool PanelLayout::store_(ESPPreferenceObject &pref, uint8_t value) {
  if (pref.save(&value) && global_preferences->sync())
    return true;
  // sync() reports a failure when any pending save fails, often another
  // setting's from the same request, and drops them all either way (ESPHome
  // 2026.11.2 esp32/preferences.cpp clears s_pending_save after its loop), so
  // a load now reads what flash holds.
  uint8_t stored = value ^ 1;
  return pref.load(&stored) && stored == value;
}

void PanelLayout::setup() {
  this->pref_ = global_preferences->make_preference<uint8_t>(fnv1_hash("panel_layout_cols_v1"));
  this->rows_pref_ = global_preferences->make_preference<uint8_t>(fnv1_hash("panel_layout_rows_v1"));
  uint8_t cols = 0, rows = 1;
  const bool had_cols = this->pref_.load(&cols);
  if (!this->rows_pref_.load(&rows))
    rows = 1;  // saved before there were rows
  if (!had_cols || !panel_shape::shape_ok(cols, rows, this->max_cols_, this->max_rows_)) {
    // First boot (or after Factory Reset): keep the build's default as the
    // choice, so an update from a build with another default can't change it.
    // The DIY installer flashes a one-panel or a two-panel build and both
    // update from the one-panel stream.
    cols = this->default_cols_;
    rows = 1;
    ESP_LOGI(TAG, "No saved panel shape, saving the default %ux%u", cols, rows);
    this->pref_.save(&cols);
    this->rows_pref_.save(&rows);
    global_preferences->sync();
  }
  this->cols_ = cols;
  this->rows_ = rows;
  this->big_pref_ = global_preferences->make_preference<uint8_t>(fnv1_hash("panel_layout_big_v1"));
  uint8_t big = panel_shape::kBigGame;
  if (this->big_pref_.load(&big) && big < panel_shape::kBigCount)
    this->big_ = big;
  this->serpentine_pref_ = global_preferences->make_preference<uint8_t>(fnv1_hash("panel_layout_serp_v1"));
  uint8_t serpentine = 0;
  if (this->serpentine_pref_.load(&serpentine))
    this->serpentine_ = serpentine == 1;
  this->layout_ = this->rows_ <= 1     ? Hub75PanelLayout::HORIZONTAL
                  : this->serpentine_ ? this->grid_start_
                                      : zigzag(this->grid_start_);
  if (this->display_ != nullptr)
    set_layout(this->display_, this->cols_, this->rows_, this->layout_);
}

void PanelLayout::set_shape(uint8_t cols, uint8_t rows) {
  if (!panel_shape::shape_ok(cols, rows, this->max_cols_, this->max_rows_)) {
    ESP_LOGW(TAG, "Ignoring panel shape %ux%u (not one this build drives)", cols, rows);
    return;
  }
  if (cols == this->cols_ && rows == this->rows_)
    return;
  ESP_LOGI(TAG, "Panel shape %ux%u -> %ux%u, restarting", this->cols_, this->rows_, cols, rows);
  this->cols_ = cols;
  this->rows_ = rows;
  this->pref_.save(&this->cols_);
  this->rows_pref_.save(&this->rows_);
  global_preferences->sync();
  App.scheduler.set_timeout(this, "reboot", 1000, []() { App.safe_reboot(); });
}

void PanelLayout::set_big(uint8_t big) {
  if (big >= panel_shape::kBigCount || big == this->big_)
    return;
  // One card draws the same either way: saved for the day the screen grows.
  const bool drawn = this->bigger();
  ESP_LOGI(TAG, "Bigger screen shows %s -> %s%s", panel_shape::big_word(this->big_), panel_shape::big_word(big),
           drawn ? ", restarting" : "");
  // Keep the old choice when ours didn't stick: a restart would come back on
  // the old layout.
  if (!this->store_(this->big_pref_, big)) {
    ESP_LOGW(TAG, "Couldn't save what a bigger screen shows, keeping %s", panel_shape::big_word(this->big_));
    return;
  }
  this->big_ = big;
  if (drawn)
    App.scheduler.set_timeout(this, "reboot", 1000, []() { App.safe_reboot(); });
}

void PanelLayout::set_serpentine(bool on) {
  if (on == this->serpentine_)
    return;
  // One row has no second row to turn over: saved for the day it gets one.
  const bool drawn = this->rows_ > 1;
  ESP_LOGI(TAG, "Serpentine %s%s", on ? "on" : "off", drawn ? ", restarting" : "");
  if (!this->store_(this->serpentine_pref_, on ? 1 : 0)) {
    ESP_LOGW(TAG, "Couldn't save serpentine, keeping it %s", this->serpentine_ ? "on" : "off");
    return;
  }
  this->serpentine_ = on;
  if (drawn)
    App.scheduler.set_timeout(this, "reboot", 1000, []() { App.safe_reboot(); });
}

void PanelLayout::dump_config() {
  ESP_LOGCONFIG(TAG,
                "Panel layout:\n  Modules: %u wide, %u rows (max %u wide, %u rows)\n  Bigger screen shows: %s\n"
                "  Serpentine: %s\n  Driver layout: %s",
                this->cols_, this->rows_, this->max_cols_, this->max_rows_, panel_shape::big_word(this->big_),
                YESNO(this->serpentine_), layout_name(this->layout_));
}

}  // namespace panel_layout
}  // namespace esphome
