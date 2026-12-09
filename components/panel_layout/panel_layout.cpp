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

// One row is a plain chain. Two rows use the grid layout the build names:
// which corner the chain starts in and whether the second row hangs upside
// down (serpentine, the short cable) or the same way up (zigzag).
static void set_layout(hub75::HUB75Display *display, uint16_t cols, uint16_t rows, Hub75PanelLayout grid) {
  Hub75Config &config = display->*get(ConfigTag());
  config.layout_cols = cols;
  config.layout_rows = rows;
  config.layout = rows > 1 ? grid : Hub75PanelLayout::HORIZONTAL;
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
  if (this->display_ != nullptr)
    set_layout(this->display_, this->cols_, this->rows_, this->grid_layout_);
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
  const uint8_t was = this->big_;
  this->big_ = big;
  if (!this->big_pref_.save(&this->big_) || !global_preferences->sync()) {
    // sync() reports a failure when any pending save fails, often another
    // setting's from the same request, and drops them all either way, so a
    // load now reads what flash holds. Keep the old choice only when ours
    // didn't stick: a restart would come back on the old layout.
    uint8_t stored = was;
    if (!this->big_pref_.load(&stored) || stored != big) {
      ESP_LOGW(TAG, "Couldn't save what a bigger screen shows, keeping %s", panel_shape::big_word(was));
      this->big_ = was;
      return;
    }
  }
  if (drawn)
    App.scheduler.set_timeout(this, "reboot", 1000, []() { App.safe_reboot(); });
}

void PanelLayout::dump_config() {
  ESP_LOGCONFIG(TAG, "Panel layout:\n  Modules: %u wide, %u rows (max %u wide, %u rows)\n  Bigger screen shows: %s",
                this->cols_, this->rows_, this->max_cols_, this->max_rows_, panel_shape::big_word(this->big_));
}

}  // namespace panel_layout
}  // namespace esphome
