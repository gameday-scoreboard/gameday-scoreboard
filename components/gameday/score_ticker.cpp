// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
//
// The Score ticker page's part of GamedayComponent, in its own file as the
// golf and UFC pages' are. The day reads are the ticker's (start_strip_job_
// in gameday.cpp): with this page up they cover every league followed, and
// nothing cuts them short.
#include "gameday.h"
#include "scroll_speed.h"

#include <cstring>

#include "esphome/core/hal.h"
#include "esphome/core/helpers.h"
#include "esphome/core/log.h"
#include "esphome/core/preferences.h"

// Built for size, as ufc_page.cpp is.
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize("Os")
#endif

namespace esphome {
namespace gameday {

static const char *const TAG = "gameday.ticker";

static ::espn::TkrLook look_of(const lv_draw_buf_t &buf) { return ::espn::tkr_look(buf.header.w, buf.header.h); }

void GamedayComponent::load_tkr_() {
  Strip::Page &p = this->strip_.page;
  p.pref = global_preferences->make_preference<uint8_t>(fnv1_hash("gameday_scoreticker_v1"));
  if (!p.pref.load(&p.pinned) || p.pinned > 1)
    p.pinned = 0;
}

void GamedayComponent::set_tkr_pinned(bool pinned) {
  Strip::Page &p = this->strip_.page;
  if (pinned == this->tkr_pinned())
    return;
  p.pinned = pinned ? 1 : 0;
  p.pref.save(&p.pinned);
  ESP_LOGI(TAG, pinned ? "Score ticker picked under Showing" : "Score ticker no longer picked under Showing");
  this->sync_soon();
}

// The favorites' leagues and Live games' own. A remote button's league or a
// playlist's sports count while they play, as they do on the board.
bool GamedayComponent::tkr_mask_() {
  Strip::Page &p = this->strip_.page;
  uint16_t favs = 0, live = 0;
  for (uint8_t i = 0; i < FAV_MAX; i++)
    if (this->fav_counts_(i) && this->fav_league_(i) < 16)
      favs |= (uint16_t) (1u << this->fav_league_(i));
  if (this->held_league_() >= 0) {
    live = (uint16_t) (1u << this->held_league_());
  } else if (this->sport_list_() != 0) {
    live = this->sport_list_();
  } else {
    switch ((Mode) this->effective_mode_()) {
      case Mode::LIVE_NFL:
        live = 1u << (uint8_t) League::NFL;
        break;
      case Mode::LIVE_NCAA:
        live = 1u << (uint8_t) League::NCAA;
        break;
      case Mode::LIVE_ANY:
        live = (1u << (uint8_t) League::NFL) | (1u << (uint8_t) League::NCAA);
        break;
      case Mode::LIVE:
        live = this->prefs7_.live_mask;  // 0: the favorites' leagues
        break;
      default:
        break;
    }
  }
  const uint16_t mask = ::espn::tkr_leagues(favs, live);
  if (mask == p.mask && favs == p.favs)
    return false;
  p.mask = mask;
  p.favs = favs;
  return true;
}

// Four times a second while the page is up: what there is to show. again: the
// page just came up or its leagues changed, and days read before that show
// only while they are current (strip_show). The crawl starts over from the
// first game then, when the first games come in or the last ones go, and when
// a league's scores got too old to stay up.
void GamedayComponent::tkr_look_(bool again) {
  Strip &st = this->strip_;
  Strip::Page &p = st.page;
  const uint32_t now = millis();
  uint8_t lg[::espn::kStripKept];
  const size_t n = this->strip_leagues_(lg);
  if (again) {
    for (auto &g : st.games)
      g.on = false;
    ::espn::strip_show(st.reads, st.games, lg, n, now, (int64_t) this->time_->timestamp_now());
    ::espn::tkr_start_over(st.reads, st.games, lg, n, now, st.cut);
    st.cut = 0;
  }
  const uint16_t was = p.fresh;
  p.fresh = ::espn::tkr_fresh(st.reads, st.games, lg, n, now);
  const bool held = ::espn::clock_late(this->clock_set_(), this->since_join_ms_()) || this->backing_off_() ||
                    p.refused.waiting(now);
  const ::espn::TkrSays says = ::espn::tkr_says(st.reads, st.games, lg, n, p.fresh, held);
  if (!again && says == p.says && (was & ~p.fresh) == 0 &&
      (says != ::espn::TkrSays::CARDS || !p.crawl.cur.empty()))
    return;
  p.says = says;
  p.crawl.x = 0;
  p.crawl.acc = 0;
  p.crawl.has_next = false;
  ::espn::tkr_take(p.crawl.cur, st.games, p.fresh);
  p.step_ms = now;
  p.dirty = true;
}

void GamedayComponent::tkr_day_(uint8_t league, bool ok) {
  Strip::Page &p = this->strip_.page;
  if (!p.on)
    return;
  const uint32_t now = millis() == 0 ? 1 : millis();
  if (ok) {
    p.refused = F1Data::Fail{};
    ::espn::tkr_update(p.crawl, this->strip_.games, league, look_of(p.buf));
    p.dirty = true;
  } else if (this->job_.throttled) {
    p.refused.ms = now;
    p.refused.backoff_ms = p.refused.b.fail(true, this->job_.retry_after_ms, random_uint32());
    ESP_LOGW(TAG, "ESPN refused a day read, next in %us", (unsigned) (p.refused.backoff_ms / 1000));
  }
}

// Whether the page is up on a lit screen (only then does it read), and its
// crawl at the ticker's own Scroll Speed.
void GamedayComponent::tkr_tick_() {
  Strip::Page &p = this->strip_.page;
  const uint32_t now = millis();
  if (now - p.tick_ms >= 250) {
    p.tick_ms = now;
    bool on = false;
    const FxState *f = this->fx_state_;
    if (f != nullptr && f->page != nullptr && p.obj != nullptr) {
      auto at = f->page->active_index();
      const char *page = at.has_value() ? f->page->option_at(*at) : nullptr;
      on = page != nullptr && strcmp(page, "Score ticker") == 0;
    }
    on = on && this->power_on_ && this->display_on() && this->guard_brightness(255) != 0;
    const bool was = p.on;
    p.on = on;
    if (on) {
      if (p.canvas == nullptr) {
        lv_display_t *d = lv_display_get_default();
        const int32_t w = lv_display_get_horizontal_resolution(d), h = lv_display_get_vertical_resolution(d);
        const uint32_t size = LV_DRAW_BUF_SIZE(w, h, LV_COLOR_FORMAT_RGB565);
        lv_draw_buf_init(&p.buf, w, h, LV_COLOR_FORMAT_RGB565, 0, ::espn::psram_alloc(size), size);
        lv_draw_buf_set_flag(&p.buf, LV_IMAGE_FLAGS_MODIFIABLE);
        p.canvas = lv_canvas_create(p.obj);
        lv_canvas_set_draw_buf(p.canvas, &p.buf);
      }
      const bool changed = this->tkr_mask_();
      this->tkr_look_(changed || !was);
    }
    if (on != was) {
      ESP_LOGI(TAG, on ? "Score ticker page: up" : "Score ticker page: down");
      // Down: the board's own ticker takes the list back, and shows a day
      // from here only while it is current.
      if (!on)
        for (auto &g : this->strip_.games)
          g.on = false;
      this->ticker_put_();
    }
  }
  if (!p.on)
    return;
  const ::espn::TkrLook k = look_of(p.buf);
  const number::Number *s = this->scroll_number_;
  const float speed = s != nullptr && s->has_state() ? s->state : NAN;
  const int px = ::espn::tkr_step(p.crawl.acc, now - p.step_ms, k.cell(), ::espn::scroll_ms_per_char(speed));
  p.step_ms = now;
  if (p.says != ::espn::TkrSays::CARDS) {
    if (p.dirty)
      this->tkr_frame_();
    return;
  }
  if (px == 0 && !p.dirty)
    return;
  ::espn::tkr_advance(p.crawl, px, k, p.buf.header.w, [this](::espn::StripList &out) {
    ::espn::tkr_take(out, this->strip_.games, this->strip_.page.fresh);
  });
  this->tkr_frame_();
}

void GamedayComponent::tkr_frame_() {
  Strip::Page &p = this->strip_.page;
  p.dirty = false;
  if (p.canvas == nullptr || p.buf.data == nullptr)
    return;
  ::espn::TkrCanvas c;
  c.px = (uint16_t *) p.buf.data;
  c.stride = (int) (p.buf.header.stride / 2);
  c.w = p.buf.header.w;
  c.h = p.buf.header.h;
  if (p.says == ::espn::TkrSays::CARDS)
    ::espn::tkr_draw(c, p.crawl, look_of(p.buf));
  else
    ::espn::tkr_message(c, p.says, look_of(p.buf));
  lv_obj_invalidate(p.canvas);
}

}  // namespace gameday
}  // namespace esphome

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif
