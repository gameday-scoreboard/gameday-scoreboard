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

void GamedayComponent::tv_sync() {
  this->tv_.hold.press(millis());
  if (this->tv_.hold.sync() == ::espn::TvSync::WAITING) {
    this->tv_.at = 0;
    ESP_LOGI(TAG, "My TV just showed it: no score in the last 90 s, waiting for one");
    this->rebuild_state_(&this->last_fields_);
  }
  this->tv_changed_();
}

// Saves and tells what the hold changed: the delay, a result of the sync.
void GamedayComponent::tv_changed_() {
  const bool result = this->tv_.results != this->tv_.hold.results();
  const uint8_t delay = (uint8_t) this->tv_delay();
  if (!result && delay == this->tv_.saved)
    return;
  if (result) {
    this->tv_.results = this->tv_.hold.results();
    this->tv_.at = this->clock_set_() ? (int64_t) this->time_->timestamp_now() : 0;
    ESP_LOGI(TAG, "My TV just showed it: %s", ::espn::tv_sync_word(this->tv_.hold.sync()));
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

void GamedayComponent::tv_tick_() {
  ::espn::TvHold &hold = this->tv_.hold;
  const uint32_t now = millis();
  hold.tick(this->game_, now);
  this->tv_changed_();  // a wait that ran out, or a read that ended one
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
  this->sport_.games.board_ms = 0;  // Games on screen takes the board's game again
}

}  // namespace gameday
}  // namespace esphome
