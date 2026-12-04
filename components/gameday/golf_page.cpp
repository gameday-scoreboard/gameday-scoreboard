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
  if (p.moments_off > 1)
    p.moments_off = 0;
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

void GamedayComponent::set_golf_moments_(bool on) {
  const uint8_t off = on ? 0 : 1;
  if (off == this->golf_page_.prefs.moments_off)
    return;
  this->golf_page_.prefs.moments_off = off;
  this->golf_page_pref_.save(&this->golf_page_.prefs);
  ESP_LOGI(TAG, "Golf page: moments %s", on ? "on" : "off");
  if (!on)
    this->golf_page_.ps.nfilm = 0;
  this->sync_prefs_();
  this->rebuild_state_(&this->last_fields_);
}

// The golf moments (golf_moments.h) in a new read of the tour the Golf
// page shows, each queued as a film. The first read of an event only
// learns the field. Empties the read's whole-field copy either way.
void GamedayComponent::golf_find_moments_(uint8_t slot, ::espn::GolfBoard &b) {
  if (slot >= ::espn::kGolfSlots || b.all.empty()) {
    b.all.clear();
    b.all_names.clear();
    return;
  }
  ::espn::golf::GolfMomentState *&st = this->golf_moment_state_[slot];
  if (st == nullptr) {
    void *mem = heap_caps_malloc(sizeof(::espn::golf::GolfMomentState), MALLOC_CAP_SPIRAM);
    if (mem == nullptr) {
      ESP_LOGW(TAG, "Golf moments: no room for the state (%u bytes)",
               (unsigned) sizeof(::espn::golf::GolfMomentState));
      b.all.clear();
      b.all_names.clear();
      return;
    }
    st = new (mem) ::espn::golf::GolfMomentState();
  }
  char &seen = this->golf_moment_event_[slot][0];
  if (strncmp(&seen, b.event, sizeof(this->golf_moment_event_[slot]) - 1) != 0) {
    ::espn::golf::reset_golf_moments(*st);
    snprintf(this->golf_moment_event_[slot], sizeof(this->golf_moment_event_[slot]), "%s", b.event);
  }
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
  r.playoff = b.playoff;
  // ESPN names no winner the read keeps; once a playoff's event is final,
  // the field's first (ESPN lists it by position) is the one who won it.
  if (b.state == ::espn::GolfState::POST && b.playoff)
    r.winner_id = b.all[0].id.data();
  r.followed = followed;
  r.followed_count = nf;
  ::espn::golf::GolfMoments found;
  ::espn::golf::detect_golf_moments(r, *st, found);
  const uint32_t now = millis() == 0 ? 1 : millis();
  for (uint8_t i = 0; i < found.count; i++) {
    ::espn::GolfFilmCue q;
    if (!::espn::golf_film_cue(found.list[i], b, now, q))
      continue;
    ESP_LOGI(TAG, "Golf moment: %s, %s", ::espn::golf_film_name(q.film), q.name[0] != '\0' ? q.name : q.top[0]);
    if (this->golf_page_.on && this->golf_page_.prefs.moments_off == 0)
      ::espn::golf_film_push(this->golf_page_.ps, q);
  }
  if (found.dropped > 0)
    ESP_LOGI(TAG, "Golf moments: %u more dropped", (unsigned) found.dropped);
  b.all.clear();
  b.all.shrink_to_fit();
  b.all_names.clear();
  b.all_names.shrink_to_fit();
}

// The tours the page reads: the ones the golf card shows (the leaderboards
// setting and followed golfers' tours), or the PGA Tour when none is.
uint8_t GamedayComponent::golf_page_slots_() const {
  const uint8_t s = this->golf_slots_();
  return s != 0 ? s : (uint8_t) (1u << ::espn::golf_slot(League::PGA));
}

// The tour drawn: of those read, a round being played first, then an event
// in progress, then one over; a tour with a followed golfer on its board
// before one without; then the tours' order.
int GamedayComponent::golf_page_slot_() const {
  if (this->golf_ == nullptr || this->time_ == nullptr)
    return -1;
  const int64_t epoch = (int64_t) this->time_->now().timestamp;
  const uint8_t slots = this->golf_page_slots_();
  int best = -1, best_rank = -1;
  for (int s = 0; s < ::espn::kGolfSlots; s++) {
    if (!(slots & (1u << s)) || this->golf_->read_ms[s] == 0)
      continue;
    const ::espn::GolfBoard &b = this->golf_->board[s];
    int rank = 0;
    if (::espn::golf_fresh(b, epoch))
      rank = b.state == ::espn::GolfState::POST ? 2 : b.round_live ? 4 : 3;
    rank *= 2;
    for (const auto &r : b.rows)
      if (r.favorite) {
        rank++;
        break;
      }
    if (rank > best_rank) {
      best = s;
      best_rank = rank;
    }
  }
  return best;
}

// Whether the golf page is up on a lit screen (only then are its tours
// read for it).
void GamedayComponent::golf_page_tick_() {
  const uint32_t now = millis();
  if (now - this->golf_page_.tick_ms < 250)
    return;
  this->golf_page_.tick_ms = now;
  bool on = false;
  const FxState *f = this->fx_state_;
  if (f != nullptr && f->page != nullptr) {
    auto at = f->page->active_index();
    const char *page = at.has_value() ? f->page->option_at(*at) : nullptr;
    on = page != nullptr && strcmp(page, "Golf") == 0;
  }
  on = on && this->power_on_ && this->display_on() && this->guard_brightness(255) != 0;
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

::espn::GolfScene GamedayComponent::golf_page_draw(::espn::GolfCanvas &c) {
  GolfPage &g = this->golf_page_;
  const ::espn::GolfScene was = g.ps.scene;
  // Every frame ends here: a new scene goes into the state's golfpage.scene
  auto drawn = [&](::espn::GolfScene now) {
    if (now != was) {
      ESP_LOGD(TAG, "Golf page: %s", now == ::espn::GolfScene::COUNT ? "message" : ::espn::golf_scene_key(now));
      this->rebuild_state_(&this->last_fields_);
    }
    return now;
  };
  ::espn::GolfPageIn in;
  in.now_ms = millis() == 0 ? 1 : millis();
  in.scenes = g.prefs.scenes;
  in.moments = g.prefs.moments_off == 0;
  if (g.map_bg == nullptr && (g.prefs.scenes & (1u << (uint8_t) ::espn::GolfScene::COURSE)))
    g.map_bg = (uint16_t *) ::espn::psram_alloc(sizeof(uint16_t) * 128 * 64);
  in.map_bg = g.map_bg;
  if (g.cam_hole_bg == nullptr && (g.prefs.scenes & (1u << (uint8_t) ::espn::GolfScene::HOLECAM))) {
    g.cam_hole_bg = (uint16_t *) ::espn::psram_alloc(sizeof(uint16_t) * 128 * 56);
    g.cam_green_bg = (uint16_t *) ::espn::psram_alloc(sizeof(uint16_t) * 128 * 56);
  }
  in.cam_hole_bg = g.cam_hole_bg;
  in.cam_green_bg = g.cam_green_bg;
  const int s = this->golf_page_slot_();
  char title[48] = "", sub[32] = "";
  uint32_t follow[FAV_MAX];
  if (s < 0) {
    in.msg_title = "GOLF";
    const bool failed = this->golf_ != nullptr && this->golf_->fail_ms[::espn::golf_slot(League::PGA)] != 0;
    in.msg_sub = !this->clock_set_() ? "Waiting for the clock"
                 : failed            ? "No scores right now, trying again"
                                     : "Loading the leaderboard";
    return drawn(::espn::golf_draw(c, in, g.ps));
  }
  const ::espn::GolfBoard &b = this->golf_->board[s];
  in.board = &b;
  if (!::espn::golf_scored(b)) {
    // Before the event: its name and when it starts, else that none is on
    if (b.event[0] != '\0' && b.start_epoch != 0) {
      ::espn::golf_upper(title, sizeof(title), b.event, 40);
      struct tm lt {};
      const time_t at = (time_t) b.start_epoch;
      localtime_r(&at, &lt);
      char raw[24];
      strftime(raw, sizeof(raw), "STARTS %a %b %e", &lt);
      size_t o = 0;
      for (size_t i = 0; raw[i] != '\0' && o + 1 < sizeof(sub); i++) {
        const char ch = (char) toupper((unsigned char) raw[i]);
        if (ch == ' ' && (o == 0 || sub[o - 1] == ' '))
          continue;  // %e pads with a space
        sub[o++] = ch;
      }
      sub[o] = '\0';
      in.msg_title = title;
      in.msg_sub = sub;
    } else {
      in.msg_title = "GOLF";
      in.msg_sub = "No tournament this week";
    }
    return drawn(::espn::golf_draw(c, in, g.ps));
  }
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
