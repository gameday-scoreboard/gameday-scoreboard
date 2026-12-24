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
#include "in_place.h"

#include "esphome/core/hal.h"
#include "esphome/core/helpers.h"
#include "esphome/core/log.h"
#include "esphome/core/preferences.h"

namespace esphome {
namespace gameday {

static const char *const TAG = "gameday.sport";

void GamedayComponent::load_sport_() {
  SportPick &p = this->sport_;
  p.live_pref = global_preferences->make_preference<::espn::PrefsLiveSports>(fnv1_hash("gameday_livesp_v1"));
  if (!p.live_pref.load(&p.live))
    p.live = ::espn::PrefsLiveSports{};
  p.live.mask &= ::espn::kLiveSportsAll;
}

void GamedayComponent::set_games_at_once(int games) {
  SportPick &p = this->sport_;
  const uint8_t n = ::espn::games_at_once(games);
  if (n == this->games_at_once())
    return;
  p.live.games = n;
  if (n == 1 && !this->ticker_scores()) {
    // Nothing reads the day's games now (set_ticker_scores)
    ::espn::reset_in_place(this->strip_.games);
    this->strip_.reads = {};
  }
  p.live_pref.save(&p.live);
  ESP_LOGI(TAG, "Games at once: %u", (unsigned) n);
  this->sync_prefs_();
  this->rebuild_state_(&this->last_fields_);
}

void GamedayComponent::set_games_look(int look) {
  SportPick &p = this->sport_;
  const ::espn::GamesLook l = ::espn::games_look(look);
  if (l == this->games_look())
    return;
  p.live.look = (uint8_t) l;
  p.live_pref.save(&p.live);
  p.games.frame_ms = millis() - 250;  // drawn the new way at once
  ESP_LOGI(TAG, "Games look: %u", (unsigned) l);
  this->sync_prefs_();
  this->rebuild_state_(&this->last_fields_);
}

void GamedayComponent::set_live_sports(uint8_t mask) {
  mask &= ::espn::kLiveSportsAll;
  SportPick &p = this->sport_;
  if (mask == p.live.mask)
    return;
  p.live.mask = mask;
  p.live_pref.save(&p.live);
  char keys[16];
  ::espn::live_sports_keys(mask, keys);
  ESP_LOGI(TAG, "Live games: F1, Golf and UFC chips %s", keys[0] != '\0' ? keys : "off");
  this->sync_prefs_();
  this->rebuild_state_(&this->last_fields_);
}

// In Favorite teams it follows the owner's driver, golfers and fighters; in
// Live games the F1, Golf and UFC chips (live_sports.h), whoever is on.
// Favorite teams with no team picked (no_team_default) stays on the picks
// (sport_by_chips).
bool GamedayComponent::sport_live_() const {
  return ::espn::sport_by_chips(this->live_mode_(), this->no_team_default(), this->sport_list_() != 0);
}

// The Scoreboard is on a lit screen in Favorite teams or Live games, with the
// clock set and no demo playing: the only time it puts a sport up, or reads
// to find one.
bool GamedayComponent::sport_board_() {
  return (this->favorites_mode_() || this->live_mode_()) && this->showing_now_() == ::espn::Showing::BOARD && !this->standby_ &&
         this->power_on_ && this->display_on() && this->guard_brightness(255) != 0 && this->clock_set_() &&
         !this->demo_playing_();
}

bool GamedayComponent::sport_up_(::espn::SportUp s) const {
  return this->sport_page_() == s && this->showing_now_() == ::espn::Showing::BOARD;
}

bool GamedayComponent::f1_follows_() const {
  return this->sport_live_() ? (this->live_sports() & ::espn::kLiveF1) != 0 : this->f1_data_.prefs.driver[0] != '\0';
}

bool GamedayComponent::ufc_follows_() const {
  return this->sport_live_() ? (this->live_sports() & ::espn::kLiveUfc) != 0 : this->ufc_.follow.fighter[0].id != 0;
}

bool GamedayComponent::f1_watch_() { return this->f1_follows_() && this->sport_board_(); }

bool GamedayComponent::ufc_watch_() { return this->ufc_follows_() && this->sport_board_(); }

// The tours read to find a round on: the followed golfers' in Favorite
// teams, the Golf page's own tours with the Golf chip in Live games.
uint8_t GamedayComponent::golf_watch_slots_() const {
  if (this->sport_live_())
    return (this->live_sports() & ::espn::kLiveGolf) != 0 ? this->golf_page_slots_() : 0;
  return this->golf_fav_slots_();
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

// The page up now: a sport's, else two or four games, else the board's.
::espn::SportUp GamedayComponent::sport_page_() const {
  const SportPick &p = this->sport_;
  return p.turn.up == ::espn::SportUp::NONE && p.games.page ? ::espn::SportUp::GAMES : p.turn.up;
}

void GamedayComponent::sport_put_(::espn::SportUp was) {
  const ::espn::SportUp up = this->sport_page_();
  if (up == was)
    return;
  ESP_LOGI(TAG, "Scoreboard: %s up, in place of %s", ::espn::sport_up_word(up), ::espn::sport_up_word(was));
  // The UFC page and two or four games share a canvas: a frame at once, so
  // neither comes up on the other's last one
  if (up == ::espn::SportUp::GAMES)
    this->sport_.games.frame_ms = millis() - 250;
  if (up == ::espn::SportUp::UFC)
    this->ufc_.frame_ms = this->ufc_.tick_ms = millis() - 250;
  if (this->sport_.show != nullptr && this->showing_now_() == ::espn::Showing::BOARD)
    this->sport_.show((uint8_t) up);
}

// Favorite teams: when the turn of the favorite on the board began, less the
// time a sport hid it. The idle playlist goes on as it was: a sport never
// takes turns with it.
int64_t GamedayComponent::fav_turn_since_(int64_t now_epoch) const {
  if (!this->fav_locked_)
    return this->fav_base_since_;
  return ::espn::turn_since<int64_t>(this->fav_base_since_, ::espn::sport_hid_ms(this->sport_.turn, millis()) / 1000,
                                     now_epoch);
}

// The same for the game Live games follows. Only while its next switch comes
// on the plain timer: Pick the best game waits for a break in the game, and
// Stick with a favorite up looks slowly, whatever the screen shows.
uint32_t GamedayComponent::live_turn_since_(uint32_t now) const {
  const bool on_fav = this->take_over_() && this->live_fav_ >= 0;
  if (this->live_fallback_ || this->live_none_ || this->live_started_ms_ == 0 ||
      !::espn::rotate_on_timer(on_fav && this->prefs4_.collide == 0, on_fav, this->best_game()))
    return this->live_started_ms_;
  const uint32_t since = ::espn::turn_since(this->live_started_ms_, ::espn::sport_hid_ms(this->sport_.turn, now), now);
  return since == 0 ? 1 : since;  // 0 is no game picked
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
    const bool live = this->sport_live_();
    const bool f1 = ::espn::f1_on_for(this->f1_data_.week, t, this->f1_follows_());
    bool golf = false;
    if (this->golf_ != nullptr) {
      const uint8_t slots = this->golf_watch_slots_();
      for (uint8_t s = 0; s < ::espn::kGolfSlots && !golf; s++)
        golf = (slots & (1u << s)) != 0 && (live ? ::espn::golf_round_on(this->golf_->board[s])
                                                 : ::espn::golf_on_for(this->golf_->board[s]));
    }
    const uint32_t held = this->ufc_held_();
    const bool ufc = this->ufc_follows_() && (live ? ::espn::ufc_any_on(this->ufc_.card, held)
                                                   : ::espn::ufc_on_for(this->ufc_.card, this->ufc_.follow, held));
    want = ::espn::sport_want(p.turn.up, f1, golf, ufc);
  }
  const ::espn::SportUp was = this->sport_page_();
  const bool games = this->games_step_(now);
  // Turns are with a live game of the owner's teams or sport playlist. With
  // no team picked and no playlist the board follows anyone's game, so the
  // followed driver, golfer or fighter keeps the screen.
  const bool game = this->board_live_() && (!this->no_team_default() || this->sport_list_() != 0);
  const bool hid = p.turn.up != ::espn::SportUp::NONE;
  const int64_t fav_since = hid ? this->fav_turn_since_((int64_t) this->time_->timestamp_now()) : 0;
  const uint32_t live_since = this->live_turn_since_(now);
  const bool turned = ::espn::sport_step(p.turn, want, game, now, ::espn::sport_turn_ms(this->rotate_s()));
  if (hid && p.turn.up == ::espn::SportUp::NONE) {
    // The board is back: its game's turn goes on from where it stood
    this->fav_base_since_ = fav_since;
    this->live_started_ms_ = live_since;
    if (this->live_mode_() && this->schedule_.valid && !this->live_none_ && !this->live_fallback_ &&
        !this->backing_off_()) {
      const uint32_t wait = this->interval_for_phase_();
      if ((int32_t) (this->next_fetch_ms_ - (now + wait)) > 0)
        this->schedule_next_(wait);  // the read waited as if no switch were coming
    }
  }
  if (!turned && !games) {
    const bool on_board = this->showing_now_() == ::espn::Showing::BOARD;
    if (p.show != nullptr && p.board_shown != nullptr &&
        ::espn::sport_reshow(was, on_board, on_board && p.board_shown())) {
      ESP_LOGI(TAG, "Scoreboard picked again: %s back up", ::espn::sport_up_word(was));
      p.show((uint8_t) was);
    }
    return;
  }
  this->sport_put_(was);
}

}  // namespace gameday
}  // namespace esphome
