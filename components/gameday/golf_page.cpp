// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
//
// The golf page's part of GamedayComponent, in its own file: golf_page.h's
// drawing inlined into gameday.cpp put that file's literal pool out of
// reach of its code ("l32r: literal target out of range" at the link,
// ESPHome 2026.11.2 / ESP-IDF's xtensa-esp-elf 14.2.0, seen building the
// Waveshare firmware on 2026-12-03).
#include "gameday.h"

#include <cctype>
#include <cstring>
#include <ctime>
#include <new>

#include "esp_heap_caps.h"
#include "esphome/core/hal.h"
#include "esphome/core/helpers.h"
#include "esphome/core/log.h"
#include "esphome/core/preferences.h"

// Built for size, as golf_page.h is.
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize("Os")
#endif

namespace esphome {
namespace gameday {

static const char *const TAG = "gameday.golfpage";

// ---- The golf page (golf_page.h) --------------------------------------------

void GamedayComponent::load_golf_page_() {
  this->golf_page_pref_ = global_preferences->make_preference<PrefsGolfPage>(fnv1_hash("gameday_golfpage_v1"));
  PrefsGolfPage &p = this->golf_page_.prefs;
  if (!this->golf_page_pref_.load(&p))
    p = PrefsGolfPage{};
  p.scenes &= ::espn::kGolfAllScenes;
  if (p.scenes == 0)
    p.scenes = ::espn::kGolfAllScenes;
  p.pinned = p.pinned != 0 ? 1 : 0;
  if (p.moments_off > 1)
    p.moments_off = 0;
  if (p.look >= ::espn::kGolfLookPicks)
    p.look = 0;
}

void GamedayComponent::set_golf_pinned(bool pinned) {
  if (pinned == this->golf_pinned())
    return;
  this->golf_page_.prefs.pinned = pinned ? 1 : 0;
  this->golf_page_pref_.save(&this->golf_page_.prefs);
  ESP_LOGI(TAG, pinned ? "Golf picked under Showing" : "Golf no longer picked under Showing");
  this->sync_soon();
}

void GamedayComponent::set_golf_scenes_(uint8_t scenes) {
  scenes &= ::espn::kGolfAllScenes;
  if (scenes == 0 || scenes == this->golf_page_.prefs.scenes)
    return;
  this->golf_page_.prefs.scenes = scenes;
  this->golf_page_pref_.save(&this->golf_page_.prefs);
  char text[48];
  ::espn::golf_scenes_text(scenes, text, sizeof(text));
  ESP_LOGI(TAG, "Golf page: scenes %s", text);
  this->sync_prefs_();
  this->rebuild_state_(&this->last_fields_);
}

::espn::GolfPageLook GamedayComponent::golf_look_() const {
  lv_display_t *disp = lv_display_get_default();
  return ::espn::golf_look_now(this->golf_page_.prefs.look, lv_display_get_horizontal_resolution(disp),
                               lv_display_get_vertical_resolution(disp));
}

void GamedayComponent::set_golf_look_(uint8_t look) {
  if (look >= ::espn::kGolfLookPicks || look == this->golf_page_.prefs.look)
    return;
  this->golf_page_.prefs.look = look;
  this->golf_page_pref_.save(&this->golf_page_.prefs);
  ESP_LOGI(TAG, "Golf page: look %s",
           look == 0 ? "by the screen's size" : look == (uint8_t) ::espn::GolfPageLook::SPOTLIGHT ? "Spotlight" : "Broadcast");
  this->sync_prefs_();
  this->rebuild_state_(&this->last_fields_);  // the page draws it at its next frame
}

void GamedayComponent::set_golf_moments_(bool on) {
  const uint8_t off = on ? 0 : 1;
  if (off == this->golf_page_.prefs.moments_off)
    return;
  this->golf_page_.prefs.moments_off = off;
  this->golf_page_pref_.save(&this->golf_page_.prefs);
  ESP_LOGI(TAG, "Golf page: moments %s", on ? "on" : "off");
  if (!on)
    this->golf_page_.ps.nfilm = 0;
  // Back on: the next read learns the field again, so nothing that
  // happened while Moments was off plays as new
  if (on) {
    for (::espn::GolfMomentsSeen &seen : this->golf_page_.moment_seen)
      seen = ::espn::GolfMomentsSeen{};
  }
  this->sync_prefs_();
  this->rebuild_state_(&this->last_fields_);
}

// The golf moments (golf_moments.h) in a new read of the tour the Golf
// page shows, each queued as a film, the page up or waiting for its turn.
// The first read of an event, the first after a gap (golf_moments_event) and
// the first after Moments is turned back on only learn the field. Empties
// the read's whole-field copy either way.
void GamedayComponent::golf_find_moments_(uint8_t slot, ::espn::GolfBoard &b) {
  if (slot >= ::espn::kGolfSlots || b.all.empty()) {
    b.all.clear();
    b.all_names.clear();
    b.all_gone.clear();
    return;
  }
  ::espn::golf::GolfMomentState *&st = this->golf_page_.moment_state[slot];
  if (st == nullptr) {
    void *mem = heap_caps_malloc(sizeof(::espn::golf::GolfMomentState), MALLOC_CAP_SPIRAM);
    if (mem == nullptr) {
      ESP_LOGW(TAG, "Golf moments: no room for the state (%u bytes)",
               (unsigned) sizeof(::espn::golf::GolfMomentState));
      b.all.clear();
      b.all_names.clear();
      b.all_gone.clear();
      return;
    }
    st = new (mem) ::espn::golf::GolfMomentState();
  }
  const uint32_t now = millis() == 0 ? 1 : millis();
  if (::espn::golf_moments_event(*st, this->golf_page_.moment_seen[slot], b.event_id, b.round_live, now))
    ESP_LOGI(TAG, "Golf moments: learning the field of event %u", (unsigned) b.event_id);
  char ids[FAV_MAX][12];
  const char *followed[FAV_MAX];
  uint8_t nf = 0;
  for (uint8_t i = 0; i < this->job_.golf_fav_n && nf < FAV_MAX; i++, nf++) {
    snprintf(ids[nf], sizeof(ids[nf]), "%u", (unsigned) this->job_.golf_favs[i]);
    followed[nf] = ids[nf];
  }
  ::espn::golf::GolfRead r;
  r.field = b.all.data();
  r.count = (uint16_t) b.all.size();
  r.round = b.round;
  r.round_complete = b.round_done;
  r.cut = ::espn::golf_moments_cut(b);
  r.gone = b.all_gone.size() == b.all.size() ? b.all_gone.data() : nullptr;
  r.playoff = b.playoff;
  r.winner_id = ::espn::golf_playoff_winner(b, st->playoff_done);
  r.followed = followed;
  r.followed_count = nf;
  ::espn::golf::GolfMoments found;
  // Every tour's memory keeps up, but only the tour on screen plays films.
  ::espn::golf::detect_golf_moments(r, *st, found);
  const bool shown = ::espn::golf_film_for_shown(slot, this->golf_page_pick_());
  for (uint8_t i = 0; i < found.count; i++) {
    ::espn::GolfFilmCue q;
    if (!::espn::golf_film_cue(found.list[i], b, now, q))
      continue;
    ESP_LOGI(TAG, "Golf moment: %s, %s", ::espn::golf_film_name(q.film), q.name[0] != '\0' ? q.name : q.top[0]);
    if (this->golf_page_.prefs.moments_off == 0 && shown)
      ::espn::golf_film_push(this->golf_page_.ps, q);
  }
  if (found.dropped > 0)
    ESP_LOGI(TAG, "Golf moments: %u more dropped", (unsigned) found.dropped);
  b.all.clear();
  b.all.shrink_to_fit();
  b.all_names.clear();
  b.all_names.shrink_to_fit();
  b.all_gone.clear();
  b.all_gone.shrink_to_fit();
}

// The tours the page reads: the ones the golf card shows (the leaderboards
// setting and followed golfers' tours), or the PGA Tour when none is.
uint8_t GamedayComponent::golf_page_slots_() const {
  const uint8_t s = this->golf_slots_();
  return s != 0 ? s : (uint8_t) (1u << ::espn::golf_slot(League::PGA));
}

// The board or message the page puts up (golf_page_pick, golf_page.h): by
// the boards themselves, so a read made due again (a favorite changed, the
// page back up) leaves the board up until the new one lands.
::espn::GolfPagePick GamedayComponent::golf_page_pick_() const {
  if (this->golf_ == nullptr)
    return ::espn::GolfPagePick{};
  bool failed[::espn::kGolfSlots];
  for (int s = 0; s < ::espn::kGolfSlots; s++)
    failed[s] = this->golf_->fail_ms[s] != 0;
  const bool clock = this->clock_set_() && this->time_ != nullptr;
  const int64_t epoch = clock ? (int64_t) this->time_->now().timestamp : 0;
  return ::espn::golf_page_pick(this->golf_->board, failed, this->golf_page_slots_() & ~this->sport_.golf_held,
                                clock, epoch);
}

// Whether the golf page is up on a lit screen (only then are its tours
// read for it).
void GamedayComponent::golf_page_tick_() {
  const uint32_t now = millis();
  // Ten frames a second: the balls roll, the lines climb, the ticker slides
  // and Director takes its turns
  if (this->golf_page_.on && now - this->golf_page_.frame_ms >= 100) {
    this->golf_page_.frame_ms = now;
    this->golf_page_frame_();
  }
  if (now - this->golf_page_.tick_ms < 250)
    return;
  this->golf_page_.tick_ms = now;
  if (this->golf_page_.state_due) {
    this->golf_page_.state_due = false;
    this->rebuild_state_(&this->last_fields_);
  }
  // Up only when the Scoreboard puts it up (sport_up.cpp): Showing has no
  // page of its own for it.
  const bool on = this->sport_up_(::espn::SportUp::GOLF) && this->power_on_ && this->display_on() && this->guard_brightness(255) != 0;
  if (on == this->golf_page_.on)
    return;
  this->golf_page_.on = on;
  if (on && this->golf_ != nullptr) {
    // Up again: each of its tours read at once, unless one is fresh
    const uint8_t slots = this->golf_page_slots_();
    for (int s = 0; s < ::espn::kGolfSlots; s++)
      if ((slots & (1u << s)) && this->golf_->read_ms[s] != 0 &&
          now - this->golf_->read_ms[s] >= ::espn::kGolfLiveReadMs)
        this->golf_->read_ms[s] = 0;
  }
  ESP_LOGI(TAG, on ? "Golf page: up" : "Golf page: down");
  this->rebuild_state_(&this->last_fields_);
}

// One frame into the canvas at the display's width: a single panel draws
// the left half. A screen bigger than 128 x 64 (the long strip, the square,
// three panels in a row) gets a picture its own size in PSRAM the first
// time the page draws, made once and kept: the size is set at start-up.
void GamedayComponent::golf_page_frame_() {
  lv_obj_t *cv = this->golf_page_.canvas;
  lv_draw_buf_t *buf = cv == nullptr ? nullptr : lv_canvas_get_draw_buf(cv);
  if (buf == nullptr || buf->data == nullptr)
    return;
  lv_display_t *disp = lv_display_get_default();
  const int32_t w = lv_display_get_horizontal_resolution(disp), h = lv_display_get_vertical_resolution(disp);
  if (::espn::golf_fills_screen(w, h) && (w > (int32_t) buf->header.w || h > (int32_t) buf->header.h) &&
      !this->golf_page_.big_tried) {
    this->golf_page_.big_tried = true;
    const uint32_t size = LV_DRAW_BUF_SIZE(w, h, LV_COLOR_FORMAT_RGB565);
    void *data = heap_caps_malloc(size, MALLOC_CAP_SPIRAM);
    void *head = heap_caps_malloc(sizeof(lv_draw_buf_t), MALLOC_CAP_SPIRAM);
    if (data == nullptr || head == nullptr) {
      // Without it the page keeps its 128 x 64 picture
      ESP_LOGW(TAG, "Golf page: no room for a %dx%d picture", (int) w, (int) h);
      heap_caps_free(data);
      heap_caps_free(head);
    } else {
      lv_draw_buf_t *big = new (head) lv_draw_buf_t();
      lv_draw_buf_init(big, w, h, LV_COLOR_FORMAT_RGB565, 0, data, size);
      lv_draw_buf_set_flag(big, LV_IMAGE_FLAGS_MODIFIABLE);
      lv_canvas_set_draw_buf(cv, big);
      lv_obj_set_size(cv, w, h);  // the page's canvas was sized 128 x 64
      buf = big;
      ::espn::frame_rows_reset(this->golf_page_.rows);
    }
  }
  ::espn::GolfCanvas c;
  c.px = (uint16_t *) buf->data;
  c.stride = (int) (buf->header.stride / 2);
  c.w = w < (int32_t) buf->header.w ? (int) w : (int) buf->header.w;
  c.h = h < (int32_t) buf->header.h ? (int) h : (int) buf->header.h;
  this->golf_page_draw(c);
  // Only the rows that changed go to the panel: the balls, the lines and the
  // ticker move, the rest of the frame mostly stands still
  const ::espn::FrameBand band = ::espn::frame_rows_changed(this->golf_page_.rows, c.px, c.stride, c.w, c.h);
  if (band.any()) {
    lv_area_t a;
    lv_obj_get_coords(cv, &a);
    a.y2 = a.y1 + band.y1;
    a.y1 += band.y0;
    lv_obj_invalidate_area(cv, &a);
  }
}

::espn::GolfScene GamedayComponent::golf_page_draw(::espn::GolfCanvas &c) {
  GolfPage &g = this->golf_page_;
  const ::espn::GolfScene was = g.ps.scene;
  // Every frame ends here: a new scene goes into the state's golfpage.scene,
  // built by golf_page_tick_ (the state document is on the heap)
  auto drawn = [&](::espn::GolfScene now) {
    if (now != was) {
      ESP_LOGD(TAG, "Golf page: %s", now == ::espn::GolfScene::COUNT ? "message" : ::espn::golf_scene_key(now));
      g.state_due = true;
    }
    return now;
  };
  ::espn::GolfPageIn in;
  in.now_ms = millis() == 0 ? 1 : millis();
  in.scenes = g.prefs.scenes;
  in.look = g.prefs.look;
  in.moments = g.prefs.moments_off == 0;
  // The map and the hole cam's backgrounds at the scene's size (at least
  // the 128 x 64 canvas's, which a single panel draws the left half of;
  // three panels in a row draw the scene at 128 x 64 beside the column).
  // The size is set at start-up, so they're made once.
  const bool column = ::espn::golf_side_column(c.w, c.h);
  const size_t w = c.w > 128 && !column ? (size_t) c.w : 128, h = c.h > 64 ? (size_t) c.h : 64;
  if (g.map_bg == nullptr && (g.prefs.scenes & (1u << (uint8_t) ::espn::GolfScene::COURSE)))
    g.map_bg = (uint16_t *) ::espn::psram_alloc(sizeof(uint16_t) * w * h);
  in.map_bg = g.map_bg;
  if (g.cam_hole_bg == nullptr && (g.prefs.scenes & (1u << (uint8_t) ::espn::GolfScene::HOLECAM))) {
    g.cam_hole_bg = (uint16_t *) ::espn::psram_alloc(sizeof(uint16_t) * w * (h - 8));
    g.cam_green_bg = (uint16_t *) ::espn::psram_alloc(sizeof(uint16_t) * w * (h - 8));
  }
  in.cam_hole_bg = g.cam_hole_bg;
  in.cam_green_bg = g.cam_green_bg;
  const ::espn::GolfPagePick pick = this->golf_page_pick_();
  char title[48] = "", sub[32] = "";
  uint32_t follow[FAV_MAX];
  using Show = ::espn::GolfPageShow;
  if (pick.show != Show::BOARD) {
    in.msg_title = "GOLF";
    if (pick.show == Show::STARTS) {
      // An event to come: its name and when it starts
      if (pick.name != nullptr) {
        ::espn::golf_upper(title, sizeof(title), pick.name, 40);
        in.msg_title = title;
      }
      ::espn::golf_starts_text(sub, sizeof(sub), pick.start);
      in.msg_sub = sub;
    } else {
      in.msg_sub = pick.show == Show::NO_CLOCK   ? "Waiting for the clock"
                   : pick.show == Show::RETRYING ? "No scores right now, trying again"
                   : pick.show == Show::NONE     ? "No tournament this week"
                                                 : "Loading the leaderboard";
    }
    return drawn(::espn::golf_draw(c, in, g.ps));
  }
  const ::espn::GolfBoard &b = this->golf_->board[pick.slot];
  in.board = &b;
  uint8_t n = 0;
  for (uint8_t i = 0; i < FAV_MAX; i++)
    if (this->fav_id_(i) != 0 && (League) this->fav_league_(i) == b.league)
      follow[n++] = this->fav_id_(i);
  in.follow = follow;
  in.nfollow = n;
  // Flags, places after each round and your golfer's holes, from the read
  ::espn::GolfExtra extra[::espn::kGolfRowsMax];
  ::golf::CardRound card;
  ::espn::golf_page_feed(in, extra, card);
  return drawn(::espn::golf_draw(c, in, g.ps));
}

}  // namespace gameday
}  // namespace esphome

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif
