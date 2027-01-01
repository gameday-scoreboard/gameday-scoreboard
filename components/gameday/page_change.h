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
    if (this->sliding_)
      return screen == this->slide_from_ || screen == this->slide_to_;
    return screen == (this->holding_ ? this->held_from_ : lv_screen_active());
  }
  uint32_t held_since() const { return this->held_ms_; }

  // A change slides when want() says so: the page being left goes off to the
  // left while the new one comes in from the right, both still drawn live.
  // A held change slides at its release. Anything else is a cut, as before.
  void set_slide(bool (*want)()) { this->slide_want_ = want; }
  void set_slide_ms(uint32_t ms) { this->slide_ms_ = ms; }
  // Called as a slide starts and as it ends.
  void set_on_slide(void (*fn)()) { this->on_slide_ = fn; }
  bool sliding() const { return this->sliding_; }
  // screen is one of the two pages of the slide under way.
  bool sliding_with(const lv_obj_t *screen) const {
    return this->sliding_ && (screen == this->slide_from_ || screen == this->slide_to_);
  }

 private:
  static void display_event_(lv_event_t *e);
  void hold_(lv_obj_t *from, lv_obj_t *to);
  void end_hold_();
  bool slide_wanted_() const { return this->slide_want_ != nullptr && this->slide_ms_ > 0 && this->slide_want_(); }
  void slide_(lv_obj_t *from, lv_obj_t *to);
  void end_slide_(bool from_anim);
  static void slide_step_(void *var, int32_t x);
  static void slide_done_(lv_anim_t *a);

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
  // Sliding: LVGL draws both pages, each moved sideways, until the new one
  // is in place.
  bool (*slide_want_)(){nullptr};
  void (*on_slide_)(){nullptr};
  lv_obj_t *slide_from_{nullptr};
  lv_obj_t *slide_to_{nullptr};
  uint32_t slide_ms_{300};
  uint32_t slide_start_{0};
  uint16_t slide_frames_{0};
  bool sliding_{false};
};

}  // namespace esphome::gameday

#endif  // USE_LVGL
