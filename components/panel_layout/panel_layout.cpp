// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#include "panel_layout.h"

#include "esphome/core/application.h"
#include "esphome/core/defines.h"
#include "esphome/core/helpers.h"
#include "esphome/core/log.h"
#ifdef USE_STORAGE_AREA
#include "esphome/components/storage_area/storage.h"
#endif

#include <cstring>
#include <type_traits>

#include <nvs.h>
#include <nvs_flash.h>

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

// One row is a plain chain. Two rows take the build's serpentine layout, or
// its zigzag twin, every row the same way up (the long cable back to the
// start side). With the default grid_start, TOP_RIGHT_DOWN, the serpentine
// layout turns the bottom row upside down (the short cable) and the data
// enters the top row first either way; the other grid_start corners differ.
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

// The built-as shape lives outside ESPHome's settings, in the "gameday" NVS
// namespace that scripts/factory_flash.py writes at the factory (its QC flag
// is there too, components/gameday/qc.h). Factory Reset erases all of NVS
// and then writes this one byte back (factory_reset() below). Change the
// names here and in factory_flash.py together.
static const char *const BUILT_NAMESPACE = "gameday";
static const char *const BUILT_KEY = "built_shape";

static bool load_built(uint8_t *value) {
  nvs_handle_t h;
  if (nvs_open(BUILT_NAMESPACE, NVS_READONLY, &h) != ESP_OK)
    return false;
  const bool ok = nvs_get_u8(h, BUILT_KEY, value) == ESP_OK;
  nvs_close(h);
  return ok;
}

static bool save_built(uint8_t value) {
  nvs_handle_t h;
  if (nvs_open(BUILT_NAMESPACE, NVS_READWRITE, &h) != ESP_OK)
    return false;
  const bool ok = nvs_set_u8(h, BUILT_KEY, value) == ESP_OK && nvs_commit(h) == ESP_OK;
  nvs_close(h);
  return ok;
}

template<typename T> bool PanelLayout::store_(ESPPreferenceObject &pref, const T &value) {
  // A blob loads only at the size it was saved with: a setting saved from an
  // int would never read back into its byte at boot.
  static_assert(std::is_same<T, uint8_t>::value || std::is_same<T, panel_shape::SavedShape>::value,
                "panel_layout saves a byte or the shape record");
  if (pref.save(&value) && global_preferences->sync())
    return true;
  // sync() reports a failure when any pending save fails, often another
  // setting's from the same request, and drops them all either way (ESPHome
  // 2026.11.2 esp32/preferences.cpp clears s_pending_save after its loop), so
  // a load now reads what flash holds.
  T stored = value;
  reinterpret_cast<uint8_t *>(&stored)[0] ^= 1;
  return pref.load(&stored) && memcmp(&stored, &value, sizeof(T)) == 0;
}

bool PanelLayout::save_shape_(uint8_t cols, uint8_t rows) {
  const bool saved = panel_shape::save_shape(
      cols, rows, this->keys_,
      [this](const panel_shape::SavedShape &record) { return this->store_(this->shape_pref_, record); },
      [this](bool rows_key, uint8_t value) { return this->store_(rows_key ? this->rows_pref_ : this->pref_, value); });
  if (saved && (this->keys_.cols != cols || this->keys_.rows != rows))
    ESP_LOGW(TAG, "Saved panel shape %ux%u, but an older release would start at %ux%u", cols, rows, this->keys_.cols,
             this->keys_.rows);
  return saved;
}

void PanelLayout::setup() {
  this->shape_pref_ = global_preferences->make_preference<panel_shape::SavedShape>(fnv1_hash("panel_layout_shape_v2"));
  this->pref_ = global_preferences->make_preference<uint8_t>(fnv1_hash("panel_layout_cols_v1"));
  this->rows_pref_ = global_preferences->make_preference<uint8_t>(fnv1_hash("panel_layout_rows_v1"));
  panel_shape::SavedShape record{};
  const bool had_record = this->shape_pref_.load(&record);
  uint8_t cols = 0, rows = 1;
  if (!this->pref_.load(&cols))
    cols = 0;
  if (!this->rows_pref_.load(&rows))
    rows = 1;  // saved before there were rows
  this->keys_ = panel_shape::Shape{cols, rows};
  const panel_shape::Saved saved = panel_shape::saved_shape(had_record, record, this->keys_);
  if (had_record && (saved.shape.cols != record.cols || saved.shape.rows != record.rows))
    ESP_LOGI(TAG, "Panel shape %ux%u was saved by an older release, using it", saved.shape.cols, saved.shape.rows);
  this->built_byte_present_ = load_built(&this->built_byte_);
  const panel_shape::BootShape boot =
      panel_shape::boot_shape(saved.has, saved.shape, this->built_byte_present_, this->built_byte_,
                              this->default_cols_, this->max_cols_, this->max_rows_);
  if (boot.save_shape) {
    // A fresh install or a Factory Reset: start in the built-as shape, or
    // the build's default on a panel built at home. Saved, so an update to a
    // build with another default can't change it.
    ESP_LOGI(TAG, "No saved panel shape, starting as %ux%u", boot.shape.cols, boot.shape.rows);
    this->save_shape_(boot.shape.cols, boot.shape.rows);
  } else if (panel_shape::keys_lag(had_record, record, saved, this->keys_)) {
    ESP_LOGI(TAG, "Copying panel shape %ux%u to the keys older releases read, which hold %ux%u", record.cols,
             record.rows, this->keys_.cols, this->keys_.rows);
    panel_shape::copy_to_keys(saved.shape, this->keys_, [this](bool rows_key, uint8_t value) {
      return this->store_(rows_key ? this->rows_pref_ : this->pref_, value);
    });
  }
  cols = boot.shape.cols;
  rows = boot.shape.rows;
  this->has_built_ = boot.has_built;
  this->built_ = boot.built;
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
  // One write holds the whole shape, so a change that didn't save leaves the
  // old one in flash and a later restart comes back at it. No restart now
  // either: the device page reads the state back and says the change didn't
  // save.
  if (!this->save_shape_(cols, rows)) {
    ESP_LOGW(TAG, "Couldn't save panel shape %ux%u, keeping %ux%u", cols, rows, this->cols_, this->rows_);
    return;
  }
  ESP_LOGI(TAG, "Panel shape %ux%u -> %ux%u, restarting", this->cols_, this->rows_, cols, rows);
  this->cols_ = cols;
  this->rows_ = rows;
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
  if (!this->store_(this->serpentine_pref_, (uint8_t) (on ? 1 : 0))) {
    ESP_LOGW(TAG, "Couldn't save serpentine, keeping it %s", this->serpentine_ ? "on" : "off");
    return;
  }
  this->serpentine_ = on;
  if (drawn)
    App.scheduler.set_timeout(this, "reboot", 1000, []() { App.safe_reboot(); });
}

void PanelLayout::factory_reset() {
  if (this->built_byte_present_)
    ESP_LOGI(TAG, "Factory reset: erasing every setting, keeping the built-as byte 0x%02X", this->built_byte_);
  else
    ESP_LOGI(TAG, "Factory reset: erasing every setting");
#ifdef USE_STORAGE_AREA
  // The storage area's files (the picture library) aren't in NVS. They go
  // first, so a power cut can't leave them on a panel whose settings are
  // erased (components/storage_area/storage_path.h erase_for_reset). One that
  // won't erase doesn't stop the reset: the next start tries again.
  storage_area::erase_for_reset();
#endif
  // ESPHome's own reset, as its factory_reset button does it: erases the
  // whole NVS partition and stops ESPHome's saves until the restart, so no
  // pending setting is written back. It leaves NVS shut down (ESPHome
  // 2026.11 esp32/preferences.cpp: nvs_flash_deinit, nvs_flash_erase).
  global_preferences->reset();
  // Then the bench's built-as byte alone goes back, as it was read at boot,
  // and NVS is shut again so nothing else writes before the restart. A panel
  // built at home has none to keep. A power cut between the erase and this
  // write loses it: the unit then starts in the build's default, as every
  // reset did before, and setup treats it as built at home.
  // The storage area's note is written again too, since the erase took it: it
  // has the next start empty the area before it mounts. A power cut before
  // this write leaves no note, and the next start formats the area because
  // it reads blank, unless the flash refused both erases above.
  bool keep = this->built_byte_present_;
#ifdef USE_STORAGE_AREA
  keep = true;
#endif
  if (keep) {
    const esp_err_t err = nvs_flash_init();
    if (err != ESP_OK) {
      ESP_LOGW(TAG, "Factory reset: couldn't open the settings again (%s), so nothing more is kept", esp_err_to_name(err));
    } else {
      if (this->built_byte_present_ && !save_built(this->built_byte_))
        ESP_LOGW(TAG, "Couldn't keep the built-as byte");
#ifdef USE_STORAGE_AREA
      storage_area::note_after_reset();
#endif
      nvs_flash_deinit();
    }
  }
  App.safe_reboot();
}

void PanelLayout::dump_config() {
  ESP_LOGCONFIG(TAG,
                "Panel layout:\n  Modules: %u wide, %u rows (max %u wide, %u rows)\n  Bigger screen shows: %s\n"
                "  Serpentine: %s\n  Driver layout: %s",
                this->cols_, this->rows_, this->max_cols_, this->max_rows_, panel_shape::big_word(this->big_),
                YESNO(this->serpentine_), layout_name(this->layout_));
  if (this->has_built_)
    ESP_LOGCONFIG(TAG, "  Built as: %ux%u", this->built_.cols, this->built_.rows);
  else
    ESP_LOGCONFIG(TAG, "  Built as: none (built at home)");
}

}  // namespace panel_layout
}  // namespace esphome
