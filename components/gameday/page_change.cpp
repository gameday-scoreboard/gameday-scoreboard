// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#include "page_change.h"

#ifdef USE_LVGL
#include <lvgl_private.h>  // lv_display_t's prev_scr, the screen LVGL draws under the new one

#include "esphome/core/hal.h"
#include "esphome/core/log.h"

namespace esphome::gameday {

static const char *const TAG = "page_change";

// Short enough that a change still feels instant: 30 frames a second
// (CONFIG_LV_DEF_REFR_PERIOD 33 ms), so 8 frames of fade or wipe.
constexpr uint32_t kFadeMs = 250;
constexpr uint32_t kWipeMs = 250;
constexpr uint32_t kBlackMs = 100;
// A board read takes under a second (0.7 s on 12/6); past this the board goes
// up as it is.
constexpr uint32_t kHoldMaxMs = 2500;

PageChanger &PageChanger::get() {
  static PageChanger one;
  return one;
}

void PageChanger::hook(lv_display_t *disp) {
  if (disp == nullptr || this->disp_ != nullptr)
    return;
  this->disp_ = disp;
  // ESPHome's LVGL rounds every area to its draw_rounding (2 unless set) on
  // this same event; what the wipe changes has to stay on that grid, or LVGL
  // finds no row count that fits and draws one area forever (a watchdog
  // restart, 12/6). One pixel through the rounder gives the grid.
  lv_area_t probe{1, 1, 1, 1};
  lv_display_send_event(disp, LV_EVENT_INVALIDATE_AREA, &probe);
  this->grid_ = probe.x2 - probe.x1 + 1 > 1 ? probe.x2 - probe.x1 + 1 : 1;
  lv_display_add_event_cb(disp, display_event_, LV_EVENT_SCREEN_UNLOAD_START, this);
  lv_display_add_event_cb(disp, display_event_, LV_EVENT_SCREEN_LOADED, this);
  lv_display_add_event_cb(disp, display_event_, LV_EVENT_INVALIDATE_AREA, this);
}

void PageChanger::skip(lv_obj_t *screen) {
  for (auto &s : this->skip_)
    if (s == nullptr || s == screen) {
      s = screen;
      return;
    }
}

void PageChanger::hold_for(lv_obj_t *screen, bool (*stale)()) {
  this->hold_screen_ = screen;
  this->stale_ = stale;
}

void PageChanger::release() {
  if (!this->holding_)
    return;
  lv_obj_t *from = this->held_from_, *to = this->held_to_;
  this->end_hold_();
  ESP_LOGD(TAG, "Page drawn after %u ms: changing", (unsigned) (millis() - this->held_ms_));
  // A page drawn outside LVGL (Effects) ran on through the hold; it ends now.
  if (this->on_release_ != nullptr)
    this->on_release_();
  this->start_(from, to);
  if (!this->busy_ && to != nullptr)
    lv_obj_invalidate(to);  // a cut: the new page now
}

void PageChanger::tick(uint32_t now) {
  if (this->holding_ && now - this->held_ms_ >= kHoldMaxMs) {
    ESP_LOGD(TAG, "Page not drawn after %u ms: changing anyway", (unsigned) kHoldMaxMs);
    this->release();
  }
}

bool PageChanger::skipped_(lv_obj_t *s) const {
  for (auto *k : this->skip_)
    if (k != nullptr && k == s)
      return true;
  return false;
}

void PageChanger::display_event_(lv_event_t *e) {
  auto *self = static_cast<PageChanger *>(lv_event_get_user_data(e));
  switch (lv_event_get_code(e)) {
    case LV_EVENT_SCREEN_UNLOAD_START:
      // A change while one is under way: that one ends where it is. While
      // holding, the panel still shows the held page, so the change is from it.
      self->leaving_ = self->holding_ ? self->held_from_ : static_cast<lv_obj_t *>(lv_event_get_param(e));
      self->end_hold_();
      self->finish_();
      break;
    case LV_EVENT_SCREEN_LOADED: {
      lv_obj_t *from = self->leaving_;
      lv_obj_t *to = static_cast<lv_obj_t *>(lv_event_get_param(e));
      self->leaving_ = nullptr;
      if (from != nullptr && from != to && to == self->hold_screen_ && self->stale_ != nullptr &&
          self->stale_()) {
        self->hold_(from, to);
        break;
      }
      self->start_(from, to);
      break;
    }
    case LV_EVENT_INVALIDATE_AREA: {
      // LVGL also sends this while it draws, to round its row count
      // (get_max_row in lv_refr.c); that area is left alone.
      if (!self->busy_ || self->style_now_ != PageChange::WIPE || self->disp_->rendering_in_progress)
        break;
      // Only left of the edge is redrawn; right of it the panel keeps the old
      // page. An area wholly right of it becomes the last strip already drawn
      // (the first strip before the edge moves). The edge moves on the grid.
      auto *a = static_cast<lv_area_t *>(lv_event_get_param(e));
      const lv_area_t in = *a;
      const int32_t g = self->grid_;
      const int32_t last = self->edge_ - 1;
      if (a->x1 > last) {
        a->x1 = self->edge_ >= g ? self->edge_ - g : 0;
        a->x2 = a->x1 + g - 1;
      } else if (a->x2 > last) {
        a->x2 = last;
      }
      if (a->x2 < a->x1 || a->y2 < a->y1) {
        ESP_LOGW(TAG, "Wipe left area %d,%d %d,%d as it was (edge %d)", (int) in.x1, (int) in.y1, (int) in.x2,
                 (int) in.y2, (int) self->edge_);
        *a = in;
      }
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

// Ends a hold: release() goes on to the change, a change that came first
// doesn't.
void PageChanger::end_hold_() {
  if (!this->holding_)
    return;
  this->holding_ = false;
  this->held_from_ = this->held_to_ = nullptr;
  this->disp_->prev_scr = nullptr;
  this->disp_->draw_prev_over_act = 0;
}

void PageChanger::start_(lv_obj_t *from, lv_obj_t *to) {
  const PageChange s = this->style_;
  if (s == PageChange::CUT || from == nullptr || to == nullptr || from == to || skipped_(from) || skipped_(to))
    return;
  this->to_ = to;
  this->style_now_ = s;
  this->busy_ = true;
  switch (s) {
    case PageChange::FADE: {
      // LVGL draws prev_scr first and the active screen over it.
      this->disp_->prev_scr = from;
      this->disp_->draw_prev_over_act = 0;
      lv_obj_set_style_opa(to, LV_OPA_TRANSP, 0);
      lv_anim_t a;
      lv_anim_init(&a);
      lv_anim_set_var(&a, to);
      lv_anim_set_exec_cb(&a, fade_step_);
      lv_anim_set_values(&a, LV_OPA_TRANSP, LV_OPA_COVER);
      lv_anim_set_duration(&a, kFadeMs);
      lv_anim_set_completed_cb(&a, done_);
      lv_anim_start(&a);
      break;
    }
    case PageChange::WIPE: {
      // The load marked the whole new page to draw; none of it until the
      // edge moves.
      this->edge_ = 0;
      lv_inv_area(this->disp_, nullptr);
      lv_anim_t a;
      lv_anim_init(&a);
      lv_anim_set_var(&a, to);
      lv_anim_set_exec_cb(&a, wipe_step_);
      lv_anim_set_values(&a, 0, lv_display_get_horizontal_resolution(this->disp_));
      lv_anim_set_duration(&a, kWipeMs);
      lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
      lv_anim_set_completed_cb(&a, done_);
      lv_anim_start(&a);
      break;
    }
    case PageChange::BLACK: {
      if (this->cover_ == nullptr) {
        this->cover_ = lv_obj_create(lv_layer_top());
        lv_obj_remove_style_all(this->cover_);
        lv_obj_set_size(this->cover_, LV_PCT(100), LV_PCT(100));
        lv_obj_set_style_bg_color(this->cover_, lv_color_black(), 0);
        lv_obj_set_style_bg_opa(this->cover_, LV_OPA_COVER, 0);
        lv_obj_remove_flag(this->cover_, LV_OBJ_FLAG_CLICKABLE);
      }
      lv_obj_remove_flag(this->cover_, LV_OBJ_FLAG_HIDDEN);
      lv_obj_move_foreground(this->cover_);
      this->black_ = lv_timer_create(black_done_, kBlackMs, this);
      lv_timer_set_repeat_count(this->black_, 1);
      break;
    }
    default:
      this->busy_ = false;
      break;
  }
}

void PageChanger::fade_step_(void *obj, int32_t v) {
  lv_obj_set_style_opa(static_cast<lv_obj_t *>(obj), (lv_opa_t) v, 0);
}

void PageChanger::wipe_step_(void *obj, int32_t v) {
  PageChanger &self = get();
  v = v / self.grid_ * self.grid_;
  const int32_t was = self.edge_;
  if (v <= was)
    return;
  self.edge_ = v;
  lv_area_t a;
  a.x1 = was;
  a.y1 = 0;
  a.x2 = v - 1;
  a.y2 = lv_display_get_vertical_resolution(self.disp_) - 1;
  lv_inv_area(self.disp_, &a);
}

void PageChanger::done_(lv_anim_t *a) { get().finish_(); }

void PageChanger::black_done_(lv_timer_t *t) {
  PageChanger &self = get();
  self.black_ = nullptr;  // a one-shot timer deletes itself
  self.finish_();
}

void PageChanger::finish_() {
  if (!this->busy_)
    return;
  this->busy_ = false;
  lv_obj_t *to = this->to_;
  this->to_ = nullptr;
  switch (this->style_now_) {
    case PageChange::FADE:
      if (to != nullptr) {
        lv_anim_delete(to, fade_step_);
        lv_obj_remove_local_style_prop(to, LV_STYLE_OPA, 0);
      }
      this->disp_->prev_scr = nullptr;
      break;
    case PageChange::WIPE:
      if (to != nullptr)
        lv_anim_delete(to, wipe_step_);
      break;
    case PageChange::BLACK:
      if (this->black_ != nullptr) {
        lv_timer_delete(this->black_);
        this->black_ = nullptr;
      }
      if (this->cover_ != nullptr)
        lv_obj_add_flag(this->cover_, LV_OBJ_FLAG_HIDDEN);
      break;
    default:
      break;
  }
  // Whatever was held back is drawn now.
  lv_obj_t *act = lv_screen_active();
  if (act != nullptr)
    lv_obj_invalidate(act);
  lv_obj_invalidate(lv_layer_top());
  ESP_LOGV(TAG, "Page change done");
}

}  // namespace esphome::gameday

#endif  // USE_LVGL
