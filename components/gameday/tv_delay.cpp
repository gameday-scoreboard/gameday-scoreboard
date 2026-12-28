// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
//
// Sync with my TV on the panel (tv_delay.h has the rules): the saved delay,
// and the reads it held going on to the board when they are old enough.
// Everything here runs on the main loop.
#include "gameday.h"

#include "esphome/core/hal.h"
#include "esphome/core/log.h"
#include "esphome/core/preferences.h"

namespace esphome {
namespace gameday {

static const char *const TAG = "gameday.tv";

static_assert(::espn::kTvPickMax == (int) ::espn::kTvPlayMax, "tv_pick reaches every play listed");

void GamedayComponent::load_tv_() {
  this->tv_.pref = global_preferences->make_preference<::espn::PrefsTv>(fnv1_hash("gameday_tv_v1"));
  ::espn::PrefsTv p{};
  if (this->tv_.pref.load(&p) && p.delay <= ::espn::kTvDelayMaxSeconds)
    this->tv_.hold.set_delay(this->tv_.saved = p.delay);
  this->fire_action_("tv_delay");  // Home Assistant's number (gameday-common.yaml)
}

void GamedayComponent::set_tv_delay(int seconds) {
  this->tv_.hold.set_delay((uint8_t) ::espn::clamp_tv_delay(seconds));
  this->tv_changed_();
}

void GamedayComponent::tv_sync(bool on) {
  if (on) {
    this->tv_.hold.press(millis());
    this->tv_.tap = this->clock_set_() ? (int64_t) this->time_->timestamp_now() : 0;
  } else {
    this->tv_.hold.cancel();
  }
  this->tv_changed_();
}

void GamedayComponent::tv_pick(int which) {
  this->tv_.hold.pick(which, millis());
  this->tv_changed_();
}

void GamedayComponent::tv_reject() {
  this->tv_.hold.reject(millis());
  this->tv_changed_();
}

// Saves and tells what the hold changed: the delay, a step of the sync.
void GamedayComponent::tv_changed_() {
  const ::espn::TvHold &hold = this->tv_.hold;
  const bool step = this->tv_.steps != hold.steps();
  const uint8_t delay = (uint8_t) this->tv_delay();
  if (!step && delay == this->tv_.saved)
    return;
  if (step) {
    const ::espn::TvSync now = hold.sync();
    const bool matched = now == ::espn::TvSync::SET || now == ::espn::TvSync::AHEAD;
    this->tv_.steps = hold.steps();
    this->tv_.at = (matched || now == ::espn::TvSync::NONE) && this->clock_set_()
                       ? (int64_t) this->time_->timestamp_now()
                       : 0;
    const ::espn::TvPlay &m = hold.matched();
    if (matched)
      ESP_LOGI(TAG, "My TV just showed it: %s, \"%s\" (%s %d at %s %d) read %d s before", ::espn::tv_sync_word(now),
               m.text, hold.away(), m.away, hold.home(), m.home, hold.ago(m));
    else
      ESP_LOGI(TAG, "My TV just showed it: %s, %u plays to pick from", ::espn::tv_sync_word(now),
               (unsigned) hold.picks());
  }
  if (delay != this->tv_.saved) {
    ESP_LOGI(TAG, "TV delay: %u s", (unsigned) delay);
    ::espn::PrefsTv p{};
    p.delay = this->tv_.saved = delay;
    this->tv_.pref.save(&p);
    this->sync_prefs_();
  }
  this->fire_action_("tv_delay");
  this->rebuild_state_(&this->last_fields_);
}

// A change of the favorites takes every game off the board until the next
// pick. The one that waits is still a favorite's, so it isn't gone.
bool GamedayComponent::tv_between_picks_() const {
  if (this->favorites_mode_() && this->fav_shown_ < 0)
    for (const auto &e : this->fav_)
      if (this->tv_.hold.follows(e.game))
        return true;
  return false;
}

// A read that waits is good all the same. "no update for" leaves the ticker
// and Home Assistant now, not when this read goes up.
void GamedayComponent::tv_read_good_() {
  const bool warned = this->misses_ >= kMissesShown;
  this->mark_good_poll_();
  if (warned)
    this->emit_({});
}

void GamedayComponent::tv_tick_() {
  ::espn::TvHold &hold = this->tv_.hold;
  const uint32_t now = millis();
  if (this->tv_between_picks_())
    return;
  const bool was_on = this->game_.valid && this->game_.state == GameState::IN;
  hold.tick(this->game_, now);
  this->tv_changed_();  // a wait that ran out, or a play to pick from
  ::espn::HeldRead *h = hold.due(now);
  if (h == nullptr)
    return;
  ESP_LOGD(TAG, "Up now, read %u ms ago: %s %d - %s %d [%s], %u waiting", (unsigned) (now - h->read_ms),
           h->game.team_abbr.c_str(), h->game.team_score, h->game.opp_abbr.c_str(), h->game.opp_score,
           h->game.short_detail.c_str(), (unsigned) hold.held() - 1);
  // The board's game is the favorite's entry in Favorite teams, and the only
  // copy in the other modes.
  if (this->favorites_mode_()) {
    if (this->fav_shown_ >= 0)
      this->take_fav_read_(this->fav_shown_, h->game, h->team_read, h->lookahead, ::espn::FavPollEffect{});
  } else {
    this->take_board_read_(h->game, false);
  }
  hold.pop();
  this->catch_.board_ms = ::espn::ms_stamp(now);  // What did I miss goes by what the board shows
  // A final that waited stays up as long as one shown as it was read: Live
  // games' next look for a game counts from now. The read after it can be due
  // this moment, at a delay of a minute.
  if (was_on && this->live_mode_() && this->game_.state == GameState::POST) {
    this->live_started_ms_ = now == 0 ? 1 : now;
    this->schedule_next_(this->interval_for_phase_());
  }
  this->sport_.games.board_ms = 0;  // Games on screen takes the board's game again
}

}  // namespace gameday
}  // namespace esphome
