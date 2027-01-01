// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#include "page_change.h"

#ifdef USE_LVGL
#include <lvgl_private.h>  // lv_display_t's prev_scr, the screen LVGL draws over the new one

#include "esphome/core/hal.h"
#include "esphome/core/log.h"

namespace esphome::gameday {

static const char *const TAG = "page_change";

// A board read takes under a second (0.5 to 0.9 s on 12/6); past this the
// board goes up as it is.
constexpr uint32_t kHoldMaxMs = 2500;

PageChanger &PageChanger::get() {
  static PageChanger one;
  return one;
}

void PageChanger::hook(lv_display_t *disp) {
  if (disp == nullptr || this->disp_ != nullptr)
    return;
  this->disp_ = disp;
  lv_display_add_event_cb(disp, display_event_, LV_EVENT_SCREEN_UNLOAD_START, this);
  lv_display_add_event_cb(disp, display_event_, LV_EVENT_SCREEN_LOADED, this);
  lv_display_add_event_cb(disp, display_event_, LV_EVENT_REFR_READY, this);
}

void PageChanger::hold_for(lv_obj_t *screen, bool (*stale)()) {
  this->hold_screen_ = screen;
  this->stale_ = stale;
}

void PageChanger::release() {
  if (!this->holding_)
    return;
  lv_obj_t *to = this->held_to_;
  lv_obj_t *from = this->held_from_;
  this->end_hold_();
  ESP_LOGD(TAG, "Page drawn after %u ms: changing", (unsigned) (millis() - this->held_ms_));
  if (from != nullptr && to != nullptr && this->slide_wanted_())
    this->slide_(from, to);
  // A page drawn outside LVGL (Effects) ran on through the hold; it ends now.
  if (this->on_release_ != nullptr)
    this->on_release_();
  if (to != nullptr)
    lv_obj_invalidate(to);  // the new page, all of it, on the next frame
}

void PageChanger::tick(uint32_t now) {
  if (this->holding_ && now - this->held_ms_ >= kHoldMaxMs) {
    ESP_LOGD(TAG, "Page not drawn after %u ms: changing anyway", (unsigned) kHoldMaxMs);
    this->release();
  }
}

void PageChanger::display_event_(lv_event_t *e) {
  auto *self = static_cast<PageChanger *>(lv_event_get_user_data(e));
  switch (lv_event_get_code(e)) {
    case LV_EVENT_SCREEN_UNLOAD_START:
      // A change while holding: the panel still shows the held page, so the
      // change is from it, and the hold ends.
      self->leaving_ = self->holding_ ? self->held_from_ : static_cast<lv_obj_t *>(lv_event_get_param(e));
      self->end_hold_();
      // A change during a slide: the slide ends where it was going.
      self->end_slide_(false);
      break;
    case LV_EVENT_REFR_READY:
      if (self->sliding_)
        self->slide_frames_++;
      break;
    case LV_EVENT_SCREEN_LOADED: {
      lv_obj_t *from = self->leaving_;
      lv_obj_t *to = static_cast<lv_obj_t *>(lv_event_get_param(e));
      self->leaving_ = nullptr;
      if (from != nullptr && from != to && to == self->hold_screen_ && self->stale_ != nullptr && self->stale_())
        self->hold_(from, to);
      else if (from != nullptr && from != to && self->slide_wanted_())
        self->slide_(from, to);
      break;
    }
    default:
      break;
  }
}

void PageChanger::hold_(lv_obj_t *from, lv_obj_t *to) {
  this->holding_ = true;
  this->held_from_ = from;
  this->held_to_ = to;
  this->held_ms_ = millis();
  // The page it is leaving drawn over the new one, still live (the clock
  // still ticks), until release(). An effect keeps painting the panel itself.
  this->disp_->prev_scr = from;
  this->disp_->draw_prev_over_act = 1;
  ESP_LOGD(TAG, "Holding the page change until the page is drawn");
}

// Ends a hold: release() goes on to show the new page, a change that came
// first shows its own.
void PageChanger::end_hold_() {
  if (!this->holding_)
    return;
  this->holding_ = false;
  this->held_from_ = this->held_to_ = nullptr;
  this->disp_->prev_scr = nullptr;
  this->disp_->draw_prev_over_act = 0;
}

void PageChanger::slide_(lv_obj_t *from, lv_obj_t *to) {
  const int32_t w = lv_display_get_horizontal_resolution(this->disp_);
  this->sliding_ = true;
  this->slide_from_ = from;
  this->slide_to_ = to;
  this->slide_start_ = millis();
  this->slide_frames_ = 0;
  // Both pages drawn, the one being left first, as LVGL's own screen
  // animations do it.
  this->disp_->prev_scr = from;
  this->disp_->draw_prev_over_act = 0;
  lv_obj_set_x(to, w);
  lv_anim_t a;
  lv_anim_init(&a);
  lv_anim_set_var(&a, this);
  lv_anim_set_values(&a, 0, w);
  lv_anim_set_duration(&a, this->slide_ms_);
  lv_anim_set_exec_cb(&a, slide_step_);
  lv_anim_set_completed_cb(&a, slide_done_);
  lv_anim_set_path_cb(&a, lv_anim_path_ease_in_out);
  lv_anim_start(&a);
  ESP_LOGD(TAG, "Sliding to the new page over %u ms", (unsigned) this->slide_ms_);
  if (this->on_slide_ != nullptr)
    this->on_slide_();
}

void PageChanger::slide_step_(void *var, int32_t x) {
  auto *self = static_cast<PageChanger *>(var);
  if (!self->sliding_)
    return;
  const int32_t w = lv_display_get_horizontal_resolution(self->disp_);
  lv_obj_set_x(self->slide_from_, -x);
  lv_obj_set_x(self->slide_to_, w - x);
}

void PageChanger::slide_done_(lv_anim_t *a) { static_cast<PageChanger *>(a->var)->end_slide_(true); }

void PageChanger::end_slide_(bool from_anim) {
  if (!this->sliding_)
    return;
  this->sliding_ = false;
  if (!from_anim)
    lv_anim_delete(this, slide_step_);
  lv_obj_t *to = this->slide_to_;
  lv_obj_set_x(this->slide_from_, 0);
  lv_obj_set_x(to, 0);
  this->slide_from_ = this->slide_to_ = nullptr;
  this->disp_->prev_scr = nullptr;
  this->disp_->draw_prev_over_act = 0;
  lv_obj_invalidate(to);
  const uint32_t took = millis() - this->slide_start_;
  ESP_LOGD(TAG, "Slide %s: %u frames in %u ms", from_anim ? "done" : "cut short", (unsigned) this->slide_frames_,
           (unsigned) took);
  if (this->on_slide_ != nullptr)
    this->on_slide_();
}

}  // namespace esphome::gameday

#endif  // USE_LVGL
