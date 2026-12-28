// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The screen as the panel draws it, for the device page and the apps to show
// live (GET /gameday/screen). A copy of every area LVGL flushes goes into an
// RGB565 picture the size of the screen, in PSRAM. Nothing is made until the
// first request, and the copying stops a while after the last one, so a
// panel nobody is watching pays only for the picture it kept.
#pragma once

#include "esphome/core/defines.h"
#include "esphome/core/hal.h"

#ifdef USE_LVGL
#include <atomic>
#include <cstdint>
#include <cstring>

#include <lvgl.h>

#include "frame_guard.h"
#include "psram.h"

namespace esphome::gameday {

class ScreenMirror {
 public:
  // The copying stops this long after the last request.
  static constexpr uint32_t kIdleMs = 30 * 1000;
  // A copy a redraw cut into is taken again, this many times in all, 2 ms
  // apart, so a request waits at most about 20 ms for a redraw to finish;
  // after the last, it gets 409 and the page asks again in 300 ms.
  static constexpr int kCopyTries = 10;

  // Web server task: a request came in. True when there is a picture to send.
  bool asked(uint32_t now) {
    this->asked_ms_.store(now == 0 ? 1 : now);
    return this->on_.load();
  }
  // The loop (LVGL's task): starts the copying when asked, stops it when idle.
  void tick(uint32_t now) {
    const uint32_t asked = this->asked_ms_.load();
    const bool want = asked != 0 && now - asked < kIdleMs;
    if (want == this->on_.load())
      return;
    lv_display_t *disp = lv_display_get_default();
    if (disp == nullptr)
      return;
    if (!want) {
      this->on_.store(false);
      lv_display_remove_event_cb_with_user_data(disp, render_start_, this);
      lv_display_remove_event_cb_with_user_data(disp, flush_, this);
      lv_display_remove_event_cb_with_user_data(disp, render_ready_, this);
      return;
    }
    if (this->live_ == nullptr) {
      this->w_ = lv_display_get_horizontal_resolution(disp);
      this->h_ = lv_display_get_vertical_resolution(disp);
      this->live_ = static_cast<uint16_t *>(::espn::psram_alloc(this->bytes()));
      if (this->live_ == nullptr)
        return;
      memset(this->live_, 0, this->bytes());
    }
    // Retry a copy buffer that failed on its own, so a request can't wait on 409 forever
    if (this->out_ == nullptr)
      this->out_ = static_cast<uint16_t *>(::espn::psram_alloc(this->bytes()));
    if (this->out_ == nullptr)
      return;
    // One redraw is a guarded write from its first area to its last: LVGL
    // draws and flushes the areas one after another between these two events
    // (refr_invalid_areas in lv_refr.c, LVGL 9.6), so a copy taken between
    // two areas would hold half the old screen and half the new.
    lv_display_add_event_cb(disp, render_start_, LV_EVENT_RENDER_START, this);
    lv_display_add_event_cb(disp, flush_, LV_EVENT_FLUSH_START, this);
    lv_display_add_event_cb(disp, render_ready_, LV_EVENT_RENDER_READY, this);
    // Everything drawn again, so the picture starts whole.
    lv_obj_invalidate(lv_screen_active());
    lv_obj_invalidate(lv_layer_top());
    this->on_.store(true);
  }
  // Web server task: the latest picture, copied out so a redraw can't change
  // it while it is sent, and copied again when a redraw was under way during
  // the copy (guard_). nullptr when the copying is off, or no copy came out
  // whole.
  const uint8_t *snapshot() {
    if (!this->on_.load() || this->out_ == nullptr)
      return nullptr;
    for (int i = 0; i < kCopyTries; i++) {
      if (i > 0)
        delay(2);
      if (this->guard_.read([this] { memcpy(this->out_, this->live_, this->bytes()); }))
        return reinterpret_cast<const uint8_t *>(this->out_);
    }
    return nullptr;
  }
  // LVGL paused for a dark screen (gd_dark_check in pages/guard.yaml), so the
  // picture is the last lit one and GET /gameday/screen answers "dark".
  void set_dark(bool dark) { this->dark_.store(dark); }
  bool dark() const { return this->dark_.load(); }
  // Counts the redraws, so a request can ask whether anything changed.
  uint32_t seq() const { return this->seq_.load(); }
  int width() const { return this->w_; }
  int height() const { return this->h_; }
  size_t bytes() const { return (size_t) this->w_ * this->h_ * 2; }

 protected:
  static void render_start_(lv_event_t *e) {
    auto *self = static_cast<ScreenMirror *>(lv_event_get_user_data(e));
    if (self == nullptr || self->drawing_)
      return;
    self->drawing_ = true;
    self->guard_.begin_write();
  }
  static void render_ready_(lv_event_t *e) {
    auto *self = static_cast<ScreenMirror *>(lv_event_get_user_data(e));
    if (self == nullptr || !self->drawing_)
      return;
    self->drawing_ = false;
    self->guard_.end_write();
    self->seq_.fetch_add(1);
  }
  static void flush_(lv_event_t *e) {
    auto *self = static_cast<ScreenMirror *>(lv_event_get_user_data(e));
    lv_display_t *disp = static_cast<lv_display_t *>(lv_event_get_target(e));
    const lv_area_t *a = static_cast<const lv_area_t *>(lv_event_get_param(e));
    lv_draw_buf_t *buf = lv_display_get_buf_active(disp);
    if (self == nullptr || self->live_ == nullptr || a == nullptr || buf == nullptr)
      return;
    const int w = lv_area_get_width(a), h = lv_area_get_height(a);
    if (a->x1 < 0 || a->y1 < 0 || a->x1 + w > self->w_ || a->y1 + h > self->h_)
      return;
    const uint32_t stride = buf->header.stride != 0 ? buf->header.stride : (uint32_t) w * 2;
    for (int y = 0; y < h; y++)
      memcpy(&self->live_[(a->y1 + y) * self->w_ + a->x1], buf->data + y * stride, (size_t) w * 2);
  }

  // What the flushes write, in PSRAM. Written by the loop (LVGL's flush,
  // flush_), read by the web server task (snapshot), guarded by guard_: each
  // redraw is one write, from render_start_ to render_ready_, and a copy is
  // kept only when no redraw overlapped it. The pointer itself is set once by the loop (tick) before
  // on_ goes true, and the web server reads it only while on_ is true.
  uint16_t *live_{nullptr};
  // The copy a request sends, in PSRAM. Web server task only (one request
  // at a time), allocated by the loop (tick) before on_ goes true.
  uint16_t *out_{nullptr};
  ::espn::FrameGuard guard_;
  bool drawing_{false};  // the loop only: between render_start_ and render_ready_
  int w_{0}, h_{0};
  std::atomic<uint32_t> asked_ms_{0};
  std::atomic<uint32_t> seq_{0};
  std::atomic<bool> on_{false};
  // Written by the loop (gd_dark_check, through set_screen_paused_dark), read
  // by the web server task; the atomic is the guard.
  std::atomic<bool> dark_{false};
};

}  // namespace esphome::gameday

#endif  // USE_LVGL
