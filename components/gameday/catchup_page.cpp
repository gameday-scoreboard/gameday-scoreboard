// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
//
// What did I miss on the board (catchup.h): when the owner is owed a replay,
// reads the game's summary once, plays it over the board and gives the board
// back. A new score, another game or another page stops it at once. The
// picture is a canvas made for the replay and freed after it, in PSRAM.
#include "gameday.h"

#include "in_place.h"
#include "story.h"

#include <esp_heap_caps.h>

// Built for size, as games_page.cpp is.
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize("Os")
#endif

namespace esphome::gameday {

static const char *const TAG = "gameday.catchup";

static_assert(::espn::kCatchGames >= FAV_MAX, "a favorite's seen score would be forgotten");

// The board's page is what the panel shows: Scoreboard on a lit screen, past
// its first read, with setup closed and nothing over it: Keep score, a
// picture on Show now or in the list, a preview.
bool GamedayComponent::catchup_board_() {
  return this->showing_ == ::espn::Showing::BOARD && !this->standby_ && !this->screen_dark() && this->board_ready_ &&
         !this->walk_open() && !this->demo_playing_() && !this->keep_up() && !this->show_now_up() &&
         !this->preview_on();
}

::espn::CatchLook GamedayComponent::catchup_look_() const {
  const GameSnapshot &g = this->game_;
  ::espn::CatchLook l;
  if (!g.valid || this->recap_on_)
    return l;
  l.event = ::espn::spot_event(g.event_id);
  l.football_live = g.sport == ::espn::Sport::FOOTBALL && g.state == GameState::IN;
  l.home = g.team_home;
  l.us = (int16_t) g.team_score;
  l.them = (int16_t) g.opp_score;
  return l;
}

// Live games, or two favorites on Alternate, taking turns so fast that they
// would only cut a replay short: ENDS. A game that keeps the board STAYS. Back
// from minutes away it is UNKNOWN until the next scan, and the replay waits.
::espn::LiveTurn GamedayComponent::catchup_turn_() const {
  uint32_t switch_ms = 0;  // less what the next scan takes, so not the turn's length
  if (this->live_mode_())
    return this->live_switch_s_() < ::espn::kCatchTurnS ? this->live_turn_(millis(), switch_ms)
                                                        : ::espn::LiveTurn::STAYS;
  return this->rotate_s() < ::espn::kCatchTurnS && this->alt_flip_in_ms_() != UINT32_MAX ? ::espn::LiveTurn::ENDS
                                                                                         : ::espn::LiveTurn::STAYS;
}

void GamedayComponent::catchup_tick_() {
  CatchPage &p = this->catch_;
  const uint32_t now = millis();
  const bool up = this->catchup_board_();
  // F1, Golf, UFC or several games at once have the board's turn: a read of
  // this game says nothing about what the owner saw. A long turn of the first
  // three is time away from the board, as another page is.
  const ::espn::SportUp page = this->sport_page_();
  const bool clear = up && page == ::espn::SportUp::NONE;
  p.when.board(clear || (up && page == ::espn::SportUp::GAMES), now);
  // Let go once it has passed: an old stamp reads as still to come after 24 days
  if (p.splash_ms != 0 && (int32_t) (now - p.splash_ms) >= 0)
    p.splash_ms = 0;
  // Text the owner sent is over the board: a replay waits for it to go, and one
  // it cut off plays again
  if (this->say_up_(now)) {
    if (p.start_ms != 0) {
      this->catchup_stop_();
      p.step = CatchPage::Step::PLAY;
    }
    if (p.step == CatchPage::Step::PLAY)
      p.due_ms = now;
  }
  if (up && page == ::espn::SportUp::GAMES)
    this->catchup_games_();
  if (p.start_ms != 0) {
    const ::espn::CatchLook l = this->catchup_look_();
    if (!clear || !this->catchup_on() || !l.football_live || l.event != p.up.event || l.home != p.home ||
        l.us != p.up.us || l.them != p.up.them) {
      this->catchup_stop_();
    } else if (now - p.frame_ms >= ::espn::kCatchFrameMs) {
      if (::espn::catch_at(p.up.n, now - p.start_ms).over)
        this->catchup_stop_();
      else
        this->catchup_frame_();
    }
  }
  // With Sync with my TV on, a read waits before the board has it (tv_tick_
  // says when it does). Until then the board's score is from an older one, and
  // taking it for the news would leave nothing to replay when it does come.
  if (this->tv_.hold.held() == 0)
    p.board_ms = this->last_good_ms_;
  if (!clear) {
    p.good_ms = p.board_ms;  // only a read that lands with the board up counts
  } else if (p.board_ms != p.good_ms) {
    p.good_ms = p.board_ms;
    ::espn::CatchSaw from;
    const ::espn::CatchLook l = this->catchup_look_();
    if (p.when.read(l, now, from) && this->catchup_on() && this->catchup_turn_() != ::espn::LiveTurn::ENDS) {
      ESP_LOGI(TAG, "What did I miss: %d-%d now, %d-%d seen", l.us, l.them, from.us, from.them);
      ::espn::reset_in_place(p.up);
      p.up.event = l.event;
      p.up.saw = from;
      p.home = l.home;
      p.step = CatchPage::Step::READ;
      p.due_ms = now;
    }
  }
  if (p.step == CatchPage::Step::IDLE)
    return;
  if (!clear || !this->catchup_on() || now - p.due_ms > ::espn::kCatchLateMs ||
      this->catchup_look_().event != p.up.event) {
    ESP_LOGI(TAG, "What did I miss: no replay, the moment passed");
    p.step = CatchPage::Step::IDLE;
  } else if (p.step == CatchPage::Step::PLAY && now - p.due_ms >= ::espn::kCatchBoardMs &&
             p.splash_ms == 0 && this->catchup_turn_() != ::espn::LiveTurn::UNKNOWN) {
    p.step = CatchPage::Step::IDLE;
    this->catchup_play_();
  }
}

// Two or four games at once: the owner sees each one's score.
void GamedayComponent::catchup_games_() {
  const ::espn::GamesFeed &f = this->sport_.games.feed;
  for (const uint32_t event : f.place) {
    const ::espn::GamesRead *r = f.find(event);
    if (r == nullptr || !r->ok)
      continue;
    this->catch_.when.see(::espn::catch_tile(event, r->spot.side[0].score, r->spot.side[1].score));
  }
}

// A celebration, which has the board to itself, or another favorite's score
// banner: a replay makes way, and one still to come waits its turn.
void GamedayComponent::catchup_splash_(uint32_t ms) {
  this->catchup_stop_();
  this->catch_.splash_ms = ::espn::ms_stamp(millis() + std::max<uint32_t>(ms, 5000) + 500);
}

void GamedayComponent::catchup_stop_() {
  CatchPage &p = this->catch_;
  if (p.start_ms == 0)
    return;
  ESP_LOGI(TAG, "What did I miss: %s after %u ms",
           ::espn::catch_at(p.up.n, millis() - p.start_ms).over ? "done" : "stopped",
           (unsigned) (millis() - p.start_ms));
  p.start_ms = 0;
  // The canvas first: nothing may point at its picture once that is freed
  if (p.canvas != nullptr)
    lv_obj_delete(p.canvas);
  p.canvas = nullptr;
  heap_caps_free(p.px);
  p.px = nullptr;
}

void GamedayComponent::start_catchup_job_() {
  CatchPage &p = this->catch_;
  p.step = CatchPage::Step::READING;
  ::espn::reset_in_place(this->job_);
  Job &j = this->job_;
  j.generation = this->generation_;
  j.need_catchup = true;
  j.catch_league = (uint8_t) this->board_league_();
  j.catch_event = this->game_.event_id;
  j.catch_home = p.home;
  j.catchup = p.up;
  this->start_worker_();
}

// Main loop.
void GamedayComponent::apply_catchup_job_() {
  Job &j = this->job_;
  CatchPage &p = this->catch_;
  if (p.step != CatchPage::Step::READING || j.catchup.event != p.up.event)
    return;  // the board moved on while it was read
  if (!j.catchup_ok) {
    ESP_LOGW(TAG, "What did I miss: no replay, the scores didn't come");
    p.step = CatchPage::Step::IDLE;
    return;
  }
  p.up = j.catchup;
  p.home = j.catch_home;
  p.step = CatchPage::Step::PLAY;
}

// The scores are here and nothing else has the board: up to the score on it
// now, which can be newer than the one that asked for them.
void GamedayComponent::catchup_play_() {
  CatchPage &p = this->catch_;
  const GameSnapshot &g = this->game_;
  ::espn::CatchUp &u = p.up;
  if (!this->catchup_look_().football_live || g.team_home != p.home) {
    ESP_LOGI(TAG, "What did I miss: no replay, the game ended or turned to its other side");
    return;
  }
  // Asked again: a second favorite's game can be found after the first is up
  if (this->catchup_turn_() == ::espn::LiveTurn::ENDS) {
    ESP_LOGI(TAG, "What did I miss: no replay, games take turns too fast");
    return;
  }
  u.us = (int16_t) g.team_score;
  u.them = (int16_t) g.opp_score;
  u.period = (uint8_t) (g.period < 1 ? 1 : g.period > 13 ? 13 : g.period);
  u.left = (int16_t) std::max(0, ::espn::clock_left(g.display_clock));
  if (!::espn::catch_trim(u)) {
    ESP_LOGI(TAG, "What did I miss: no replay, ESPN lists none of the scores missed");
    return;
  }
  auto side = [](::espn::CatchSide &s, const std::string &abbr, const std::string &rgb, uint32_t alt) {
    snprintf(s.abbr, sizeof(s.abbr), "%s", abbr.c_str());
    s.rgb = rgb.size() == 6 ? (uint32_t) strtoul(rgb.c_str(), nullptr, 16) : 0;
    s.alt = alt;
  };
  side(u.side[0], g.team_abbr, g.team_color, g.team_alt);
  side(u.side[1], g.opp_abbr, g.opp_color, g.opp_alt);
  snprintf(p.logo[0], sizeof(p.logo[0]), "%s", g.team_logo.c_str());
  snprintf(p.logo[1], sizeof(p.logo[1]), "%s", g.opp_logo.c_str());
  if (!this->catchup_canvas_())
    return;
  p.start_ms = ::espn::ms_stamp(millis());
  ESP_LOGI(TAG, "What did I miss: %u score(s) from %d-%d, %u ms", (unsigned) u.n, u.from_us, u.from_them,
           (unsigned) ::espn::catch_ms(u.n));
  this->catchup_frame_();
}

// The replay's picture, the whole screen, over everything on the board's
// page. False when there is no room for it, or another page is on the screen.
bool GamedayComponent::catchup_canvas_() {
  if (this->sport_.board_shown == nullptr)
    return true;  // no pages (the host build): the replay runs with nothing to draw on
  if (!this->sport_.board_shown()) {
    ESP_LOGI(TAG, "What did I miss: no replay, another page is on the screen");
    return false;
  }
  CatchPage &p = this->catch_;
  lv_display_t *disp = lv_display_get_default();
  const int32_t w = lv_display_get_horizontal_resolution(disp), h = lv_display_get_vertical_resolution(disp);
  p.px = (uint16_t *) heap_caps_calloc((size_t) w * h, sizeof(uint16_t), MALLOC_CAP_SPIRAM);
  if (p.px == nullptr) {
    ESP_LOGW(TAG, "What did I miss: no room for the picture");
    return false;
  }
  p.w = (int16_t) w;
  p.h = (int16_t) h;
  p.rows = ::espn::FrameRows{};
  p.canvas = lv_canvas_create(lv_screen_active());
  lv_canvas_set_buffer(p.canvas, p.px, w, h, LV_COLOR_FORMAT_RGB565);
  lv_obj_set_pos(p.canvas, 0, 0);
  return true;
}

void GamedayComponent::catchup_frame_() {
  CatchPage &p = this->catch_;
  const uint32_t now = millis();
  p.frame_ms = now;
  if (p.canvas == nullptr)
    return;
  ::espn::GamesCanvas c;
  c.px = p.px;
  c.w = c.stride = p.w;
  c.h = p.h;
  // Read before the draw returns, so the cache may drop a logo after it
  ::espn::SpotPic logo[2];
  for (int i = 0; i < 2; i++) {
    const image::Image *im = this->logos_.get(p.logo[i]);
    if (im != nullptr)
      logo[i] = ::espn::SpotPic{im->get_data_start(), im->get_width(), im->get_height()};
  }
  ::espn::catch_draw(c, p.up, now - p.start_ms, logo);
  const ::espn::FrameBand band = ::espn::frame_rows_changed(p.rows, c.px, c.stride, c.w, c.h);
  if (band.any()) {
    lv_area_t a;
    lv_obj_get_coords(p.canvas, &a);
    a.y2 = a.y1 + band.y1;
    a.y1 += band.y0;
    lv_obj_invalidate_area(p.canvas, &a);
  }
}

}  // namespace esphome::gameday

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif
