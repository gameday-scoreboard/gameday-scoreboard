// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// A short transition on every page change (Showing, the remote, After the
// game, the night schedule). LVGL tells the display a new screen is loaded
// before it draws a frame of it, so the change starts from the frame the
// panel shows and ends on the new page as it is drawn now:
//   FADE   the new page fades in over the old one (LVGL draws both).
//   WIPE   the new page is drawn from the left edge across: redraws are kept
//          left of the edge, and the panel keeps the old page's pixels right
//          of it until the edge gets there.
//   BLACK  a black frame between the two.
//   CUT    straight to the new page, as before.
// Pages LVGL doesn't draw (Effects paints the panel itself) change with a cut.
//
// A page whose content is old until a read lands (the Scoreboard back from a
// picked page, the same board with a read of it on the way) is held: the
// panel keeps showing the page it is leaving until release() says the new
// one is drawn from the fresh read, or kHoldMaxMs passes, and the change
// starts then. So the old board never shows.
#pragma once

#include "esphome/core/defines.h"

#ifdef USE_LVGL
#include <lvgl.h>

#include <cstdint>

namespace esphome::gameday {

enum class PageChange : uint8_t { CUT = 0, FADE, WIPE, BLACK };

class PageChanger {
 public:
  static PageChanger &get();
  // Once, after LVGL is up (on_boot).
  void hook(lv_display_t *disp);
  void set_style(PageChange s) { this->style_ = s; }
  PageChange style() const { return this->style_; }
  // A screen that changes with a cut, both ways.
  void skip(lv_obj_t *screen);
  // Changes to screen wait for release() while stale() says its content is
  // from before the change.
  void hold_for(lv_obj_t *screen, bool (*stale)());
  // The held screen is drawn now: the change goes ahead.
  void release();
  // Every loop: a hold past kHoldMaxMs goes ahead with the page as it is.
  // Not an LVGL timer, which doesn't run while an effect has LVGL paused.
  void tick(uint32_t now);
  // Called as a hold ends in its change, before the change starts.
  void set_on_release(void (*fn)()) { this->on_release_ = fn; }
  bool holding() const { return this->holding_; }
  uint32_t held_since() const { return this->held_ms_; }
  // A change under way.
  bool busy() const { return this->busy_; }

 private:
  static void display_event_(lv_event_t *e);
  static void fade_step_(void *obj, int32_t v);
  static void wipe_step_(void *obj, int32_t v);
  static void done_(lv_anim_t *a);
  static void black_done_(lv_timer_t *t);
  void start_(lv_obj_t *from, lv_obj_t *to);
  void hold_(lv_obj_t *from, lv_obj_t *to);
  void end_hold_();
  void finish_();
  bool skipped_(lv_obj_t *s) const;

  lv_display_t *disp_{nullptr};
  PageChange style_{PageChange::CUT};
  PageChange style_now_{PageChange::CUT};  // the change under way's
  lv_obj_t *leaving_{nullptr};  // the screen being unloaded, between the two events
  lv_obj_t *to_{nullptr};
  lv_obj_t *cover_{nullptr};    // BLACK's frame, on the top layer
  lv_timer_t *black_{nullptr};
  lv_obj_t *skip_[4]{};
  int32_t edge_{0};             // WIPE: columns left of this are the new page
  int32_t grid_{1};             // ESPHome's draw_rounding, learned in hook()
  bool busy_{false};
  // Holding: LVGL draws held_from_ over the new screen until release().
  lv_obj_t *hold_screen_{nullptr};
  bool (*stale_)(){nullptr};
  lv_obj_t *held_from_{nullptr};
  lv_obj_t *held_to_{nullptr};
  void (*on_release_)(){nullptr};
  uint32_t held_ms_{0};
  bool holding_{false};
};

}  // namespace esphome::gameday

#endif  // USE_LVGL
