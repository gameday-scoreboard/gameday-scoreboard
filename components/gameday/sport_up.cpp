// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
//
// F1, Golf and UFC on the Scoreboard (sport_turn.h): while a driver, golfer
// or fighter the owner follows is on, the Scoreboard puts that sport's page
// up itself, Showing staying on Scoreboard, and takes turns with a live game
// of the owner's teams. The pages draw as they do picked under Showing
// (f1_tick_, golf_page_tick_, ufc_tick_ count this as up). In its own file as
// the golf and UFC pages' parts are.
#include "gameday.h"

#include "esphome/core/hal.h"
#include "esphome/core/log.h"

namespace esphome {
namespace gameday {

static const char *const TAG = "gameday.sport";

// The Scoreboard is on a lit screen in Favorite teams, with the clock set and
// no demo playing: the only time it puts a sport up, or reads to find one.
// Live games' leagues don't take part yet.
bool GamedayComponent::sport_board_() const {
  return this->favorites_mode_() && this->showing_now_() == ::espn::Showing::BOARD && !this->standby_ &&
         this->power_on_ && this->display_on() && this->guard_brightness(255) != 0 && this->clock_set_() &&
         !this->demo_playing_();
}

bool GamedayComponent::sport_up_(::espn::SportUp s) const {
  return this->sport_.turn.up == s && this->showing_now_() == ::espn::Showing::BOARD;
}

bool GamedayComponent::f1_watch_() const {
  return this->f1_data_.prefs.driver[0] != '\0' && this->sport_board_();
}

bool GamedayComponent::ufc_watch_() const {
  return this->ufc_.follow.fighter[0].id != 0 && this->sport_board_();
}

uint8_t GamedayComponent::golf_fav_slots_() const {
  uint8_t slots = 0;
  for (uint8_t i = 0; i < FAV_MAX; i++) {
    if (!this->fav_counts_(i))
      continue;
    const int s = ::espn::golf_slot((League) this->fav_league_(i));
    if (s >= 0)
      slots |= (uint8_t) (1u << s);
  }
  return slots;
}

// Twice a second: which of the three is on for the owner, and whose turn it
// is against a live game of theirs (Switch every). A change puts the page up
// or the board's page back, unless Showing has another page on the screen.
void GamedayComponent::sport_tick_() {
  SportPick &p = this->sport_;
  const uint32_t now = millis();
  if (now - p.tick_ms < 500)
    return;
  p.tick_ms = now;
  ::espn::SportUp want = ::espn::SportUp::NONE;
  if (this->sport_board_()) {
    const int64_t t = (int64_t) this->time_->timestamp_now();
    const bool f1 = ::espn::f1_on_for(this->f1_data_.week, t, this->f1_data_.prefs.driver[0] != '\0');
    bool golf = false;
    if (this->golf_ != nullptr) {
      const uint8_t slots = this->golf_fav_slots_();
      for (uint8_t s = 0; s < ::espn::kGolfSlots && !golf; s++)
        golf = (slots & (1u << s)) != 0 && ::espn::golf_on_for(this->golf_->board[s]);
    }
    const bool ufc =
        this->ufc_.follow.fighter[0].id != 0 && ::espn::ufc_on_for(this->ufc_.card, this->ufc_.follow, this->ufc_held_());
    want = ::espn::sport_want(p.turn.up, f1, golf, ufc);
  }
  const ::espn::SportUp was = p.turn.up;
  if (!::espn::sport_step(p.turn, want, this->board_live_(), now, ::espn::sport_turn_ms(this->rotate_s())))
    return;
  ESP_LOGI(TAG, "Scoreboard: %s up, in place of %s", ::espn::sport_up_word(p.turn.up), ::espn::sport_up_word(was));
  if (p.show != nullptr && this->showing_now_() == ::espn::Showing::BOARD)
    p.show((uint8_t) p.turn.up);
}

}  // namespace gameday
}  // namespace esphome
