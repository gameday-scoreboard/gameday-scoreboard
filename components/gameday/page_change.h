// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// Holds a page change back until the new page is current. A page whose
// content is old until a read lands (the Scoreboard back from a picked page,
// the same board with a read of it on the way) is held: the panel keeps
// showing the page it is leaving, still live, until release() says the new
// one is drawn from the fresh read, or kHoldMaxMs passes, and the change is a
// cut then. So the old board never shows. Every other change is a plain cut.
//
// It hooks LVGL's display events, so every page change goes through it
// (Showing, the remote, After the game, the night schedule).
#pragma once

#include "esphome/core/defines.h"

#ifdef USE_LVGL
#include <lvgl.h>

#include <cstdint>

namespace esphome::gameday {

class PageChanger {
 public:
  static PageChanger &get();
  // Once, after LVGL is up (on_boot).
  void hook(lv_display_t *disp);
  // Changes to screen wait for release() while stale() says its content is
  // from before the change.
  void hold_for(lv_obj_t *screen, bool (*stale)());
  // The held screen is drawn now: the change goes ahead.
  void release();
  // Every loop: a hold past kHoldMaxMs goes ahead with the page as it is.
  // Not an LVGL timer, which doesn't run while an effect has LVGL paused.
  void tick(uint32_t now);
  // Called as a hold ends in its change, before the new page shows.
  void set_on_release(void (*fn)()) { this->on_release_ = fn; }
  bool holding() const { return this->holding_; }
  // screen is the one the panel shows: the active one, or during a hold the
  // page it is leaving. A page drawn frame by frame asks this, not
  // lv_screen_active(), which is already the new page during a hold.
  bool shows(const lv_obj_t *screen) const {
    return screen == (this->holding_ ? this->held_from_ : lv_screen_active());
  }
  uint32_t held_since() const { return this->held_ms_; }

 private:
  static void display_event_(lv_event_t *e);
  void hold_(lv_obj_t *from, lv_obj_t *to);
  void end_hold_();

  lv_display_t *disp_{nullptr};
  lv_obj_t *leaving_{nullptr};  // the screen being unloaded, between the two events
  lv_obj_t *hold_screen_{nullptr};
  bool (*stale_)(){nullptr};
  // Holding: LVGL draws held_from_ over the new screen until release().
  lv_obj_t *held_from_{nullptr};
  lv_obj_t *held_to_{nullptr};
  void (*on_release_)(){nullptr};
  uint32_t held_ms_{0};
  bool holding_{false};
};

}  // namespace esphome::gameday

#endif  // USE_LVGL
