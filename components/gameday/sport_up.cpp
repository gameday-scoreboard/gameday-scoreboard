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
  p.held.alone = 0;  // a new pick of what is up, over a team's button before it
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
  this->sport_unhold_();
  p.live.mask = mask;
  p.live_pref.save(&p.live);
  char keys[::espn::kLiveSportsText];
  ::espn::live_sports_keys(mask, keys);
  ESP_LOGI(TAG, "Live games: sport chips %s", keys[0] != '\0' ? keys : "off");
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

bool GamedayComponent::sport_lit_() {
  return !this->standby_ && this->power_on_ && this->display_on() && this->guard_brightness(255) != 0;
}

// Favorite teams or Live games on the Scoreboard, or on a page After the game
// put up over it, with the clock set and no demo playing: the only time it
// reads to find a sport. One that is on takes After the game's page down
// (wake.h wake_page_between). On a dark screen only with Game-day wake on,
// which turns the panel on for it, and not while the night schedule has the
// screen off: that night stays dark, and a race still on at its end wakes the
// panel then.
bool GamedayComponent::sport_look_() {
  return (this->favorites_mode_() || this->live_mode_()) && this->showing_now_() != ::espn::Showing::PICKED &&
         (this->sport_lit_() || (this->wake_.on && this->night_now_ != ::espn::Night::DARK)) && this->clock_set_() && !this->demo_playing_();
}

// On a lit screen with the Scoreboard itself up: the only time it puts a sport
// up. Not in the seconds an effect between games steps aside for a card's
// turn: the sport would cover the card, then go with it.
bool GamedayComponent::sport_board_() {
  if (this->showing_now_() == ::espn::Showing::BOARD && this->fx_has_screen_() && !this->msg_holds_())
    return false;
  return this->showing_now_() == ::espn::Showing::BOARD && this->sport_lit_() && this->sport_look_();
}

bool GamedayComponent::sport_up_(::espn::SportUp s) const {
  return this->sport_page_() == s && this->showing_now_() == ::espn::Showing::BOARD;
}

bool GamedayComponent::f1_follows_() const {
  return this->sport_live_() ? (this->live_sports() & ::espn::kLiveF1) != 0 : this->f1_data_.prefs.driver[0] != '\0';
}

bool GamedayComponent::ufc_chip_() const {
  return this->sport_live_() && (this->live_sports() & ::espn::kLiveUfc) != 0;
}

bool GamedayComponent::ufc_follows_() const {
  return this->sport_live_() ? this->ufc_chip_() : this->ufc_.follow.fighter[0].id != 0;
}

// Dark, only a driver, golfer or fighter somebody picked wakes the panel, so a
// Live games chip alone reads nothing there.
bool GamedayComponent::f1_watch_() {
  return this->f1_follows_() && (this->f1_data_.prefs.driver[0] != '\0' || this->sport_lit_()) && this->sport_look_();
}

bool GamedayComponent::ufc_watch_() {
  return this->ufc_follows_() && (this->ufc_.follow.fighter[0].id != 0 || this->sport_lit_()) && this->sport_look_();
}

// The tours read to find a round on: the followed golfers' in Favorite
// teams, the Golf page's own tours with the Golf chip in Live games.
uint8_t GamedayComponent::golf_watch_slots_() {
  if (!this->sport_live_())
    return this->golf_fav_slots_();
  if ((this->live_sports() & ::espn::kLiveGolf) == 0)
    return 0;
  return this->golf_page_slots_() & (this->sport_lit_() ? 0xFF : this->golf_fav_slots_());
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

// A button on the remote put the Scoreboard up for what it is set to: that
// stays, and a race, round or bout on now doesn't take the screen back
// (sport_turn.h, SportHeld). golf: it is set to a golfer. fav: the
// favorite it is set to, whose game has the board to itself, 0 for none.
void GamedayComponent::sport_press_(bool golf, uint8_t fav) {
  this->sport_.held.press(millis(), golf, fav);
  this->sport_.tick_ms = millis() - 500;  // now, not at the next look
}

// Somebody picked the Scoreboard, or what the panel follows, on the device
// page, in an app or in Home Assistant: what a press held off comes back.
void GamedayComponent::sport_unhold_() {
  if (!this->sport_.held.any())
    return;
  ESP_LOGI(TAG, "Scoreboard: a new pick, so what the remote took down can come back");
  this->sport_.held = {};
}

// The favorite a press picked still has the board, so its game is up alone
// and not one of two or four. It ends when the board moves on.
bool GamedayComponent::press_alone_() {
  uint8_t &slot = this->sport_.held.alone;
  // Another mode or a sport playlist ends it in restart_board_
  if (slot != 0 && !(this->fav_shown_ >= 0 && (size_t) this->fav_shown_ < this->fav_.size() &&
                     this->fav_[this->fav_shown_].slot == slot))
    slot = 0;
  return slot != 0;
}

// The page up now (win_turn.h).
::espn::SportUp GamedayComponent::sport_page_() const {
  const SportPick &p = this->sport_;
  return ::espn::page_up(p.turn.up, p.games.page, p.wins.on);
}

bool GamedayComponent::board_page_up_() const {
  return ::espn::board_page_up(this->showing_, this->sport_page_());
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
#if RACING_BOARDS()
  // One series handing the racing page to another: it is up already
  if (::espn::sport_page_of(up) == ::espn::sport_page_of(was))
    return;
#endif
  if (this->sport_.show != nullptr && this->showing_now_() == ::espn::Showing::BOARD)
    this->sport_.show(::espn::sport_page_of(up));
}

// Whether the page on the screen is in the middle of a celebration, a film or
// a result, which a switch waits for (sport_step), and a win (win_turn.h). With
// two or four games up a celebration plays under them, unseen, so nothing
// waits for it.
bool GamedayComponent::sport_busy_(uint32_t now) const {
  if (this->sport_.wins.on)
    return true;
  switch (this->sport_page_()) {
    case ::espn::SportUp::NONE:
      return this->sport_.wins.holds(now) || this->walk_off_win_ms_ != 0 ||
             (this->splash_ms_ != 0 && now - this->splash_ms_ < this->splash_play_ms_);
    case ::espn::SportUp::F1:
      return ::espn::f1_moment_on(this->f1_data_.dir, this->f1_data_.race, this->f1_data_.prefs.moments != 0, now);
    case ::espn::SportUp::GOLF:
      return ::espn::golf_film_on(this->golf_page_.ps, now, this->golf_page_pick_());
    case ::espn::SportUp::UFC:
      return this->ufc_busy_(now);
    default:
      return false;
  }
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
// or the board's page back, unless Showing has another page on the screen. A
// win of the owner's team takes the screen in between (win_turn.h).
void GamedayComponent::sport_tick_() {
  SportPick &p = this->sport_;
  const uint32_t now = millis();
  if (now - p.tick_ms < 500 && !p.wins.over(now))
    return;
  p.tick_ms = now;
  p.on = {};
  ::espn::SportUp want = ::espn::SportUp::NONE;
  const bool board = this->sport_board_();
  // A press on the remote waits for nothing, a golf film included
  const bool pressed = p.held.now;
  p.held.now = false;
  const bool golf_was_on = p.golf_on && !pressed;
  const bool golf_was_mine = p.golf_mine;
  p.golf_on = p.golf_mine = false;
  p.golf_held = 0;
  if (this->sport_look_()) {
    const int64_t t = (int64_t) this->time_->timestamp_now();
    const bool live = this->sport_live_();
    const bool dark = !this->sport_lit_();
    const uint8_t lead = this->wake_.lead;
    p.on.look = true;
    // After the game waits for what the Scoreboard puts up; the panel wakes
    // only for the driver, golfers and fighters somebody picked, in Live games
    // too (due), and only theirs brighten a dimmed night (mine).
    auto racing = [&](uint8_t bit, const F1Data &d, bool shown, bool picked) {
      const ::espn::F1Weekend &w = d.week;
      ::espn::sport_note(p.on, bit, shown, ::espn::sport_read_known(dark, w.valid, d.week_ok_ms, now),
                         ::espn::f1_holds(w, t, shown), ::espn::f1_due(w, t, lead, picked), picked,
                         ::espn::race_fresh(w, d.race, d.week_ok_ms, d.round_ok_ms, now, t));
    };
    racing(::espn::kLiveF1, this->f1_data_, this->f1_follows_(), this->f1_data_.prefs.driver[0] != '\0');
    const uint8_t slots = this->golf_watch_slots_();
    ::espn::GolfLook golf;
    golf.known = this->golf_ != nullptr;
    bool golf_free = false;  // a round may have the screen
    for (uint8_t s = 0; s < ::espn::kGolfSlots && this->golf_ != nullptr; s++) {
      if ((slots & (1u << s)) == 0)
        continue;
      const ::espn::GolfBoard &b = this->golf_->board[s];
      ::espn::GolfLook tour;
      ::espn::golf_look(tour, b, live, dark, this->golf_->read_ms[s], now, t);
      golf.add(tour);
      golf_free = ::espn::golf_free(p.held, s, b, tour, now, p.golf_held) || golf_free;
    }
#if LEAGUE_PFL()
    // Either card brings the page up; which one has it is fight_turn_'s
    const ::espn::UfcFollow &follow = this->ufc_.follow;
    const bool ufc_shown = this->ufc_follows_();
    bool ufc = false, all_known = true, mine = false, fresh = false;
    uint64_t due[2] = {0, 0}, hold[2] = {0, 0};
    for (const bool pfl : {false, true}) {
      const UfcFeed &d = this->ufc_feed_(pfl);
      if (!::espn::fight_card_read(pfl, follow))
        continue;
      if (!::espn::sport_read_known(dark, d.card.valid, d.ok_ms, now)) {
        all_known = false;
        continue;
      }
      const uint32_t held = this->ufc_held_(d);
      const bool on = ufc_shown && ::espn::fight_card_on(d.card, follow, held, this->ufc_any_(d));
      const bool recent = ::espn::sport_fresh(d.ok_ms, now);
      ufc = ufc || on;
      fresh = fresh || (on && recent);
      mine = mine || (recent && ::espn::ufc_on_for(d.card, follow, held));
      due[pfl] = ::espn::ufc_due(d.card, follow, held, t, lead);
      hold[pfl] = ::espn::ufc_held_id(d.card, follow, held, this->ufc_any_(d));
    }
    const uint64_t due_id = this->ufc_.due.step(due[0], due[1]);
    ::espn::sport_note(p.on, ::espn::kLiveUfc, ufc_shown, all_known || ufc || due_id != 0, ufc, due_id, mine, fresh);
    const uint64_t ufc_id = ::espn::fight_held_id(this->ufc_.pfl_up, hold[0], hold[1]);
#else
    const uint32_t held = this->ufc_held_(this->ufc_);
    const bool bout = ::espn::ufc_on_for(this->ufc_.card, this->ufc_.follow, held), ufc_shown = this->ufc_follows_();
    bool ufc = ufc_shown && (live ? ::espn::ufc_any_on(this->ufc_.card, held) : bout);
    ::espn::sport_note(p.on, ::espn::kLiveUfc, ufc_shown,
                       ::espn::sport_read_known(dark, this->ufc_.card.valid, this->ufc_.ok_ms, now), ufc,
                       ::espn::ufc_due(this->ufc_.card, this->ufc_.follow, held, t, lead),
                       bout, ::espn::sport_fresh(this->ufc_.ok_ms, now));
    const uint64_t ufc_id = ::espn::ufc_held_id(this->ufc_.card, this->ufc_.follow, held, live);
#endif
#if RACING_BOARDS()
    for (const BoardData &d : this->boards_.of)
      racing(d.series().chip, d, this->board_follows_(d), d.driver.id != 0);
#endif
    // What a press took down is still on for After the game, which waits for it,
    // and so is one whose reads have stopped (sport_shows)
    const uint64_t f1_id = ::espn::f1_session_id(this->f1_data_.week, t, this->f1_follows_());
    const bool f1_free = ::espn::sport_free(p.held, ::espn::kHeldF1, f1_id, p.on, ::espn::kLiveF1, now);
    ufc = ufc && ::espn::sport_free(p.held, ::espn::kHeldUfc, ufc_id, p.on, ::espn::kLiveUfc, now);
    if (board) {
      // The races noted as on above, less the ones the press took down: those
      // cut no film short
      const bool f1_race = f1_free && (p.on.on & ::espn::kLiveF1) != 0;
      bool race = f1_race;
#if RACING_BOARDS()
      for (uint8_t i = 0; i < ::espn::kBoards; i++) {
        const BoardData &d = this->boards_.of[i];
        race = race || ((p.on.on & d.series().chip) != 0 &&
                        ::espn::sport_free(p.held, ::espn::kHeldBoards + i,
                                           ::espn::f1_session_id(d.week, t, this->board_follows_(d)), p.on,
                                           d.series().chip, now));
      }
#endif
      const bool film = golf_was_on && slots != 0 &&
                        ::espn::golf_film_on(this->golf_page_.ps, now, this->golf_page_pick_());
      p.golf_on = ::espn::golf_stays(golf_free, golf_was_on, film, race || ufc);
      p.golf_mine = ::espn::golf_brightens(golf.mine, golf_was_mine, !live && film && p.golf_on);
#if RACING_BOARDS()
      const ::espn::SportUp next_race = this->board_up_next_(p.turn.up, t, p.golf_on);
#else
      constexpr ::espn::SportUp next_race = ::espn::SportUp::NONE;
#endif
      want = ::espn::sport_want(
          p.turn.up, p.golf_on ? f1_race : f1_free, p.golf_on, ufc, next_race);  // as f1_wants
    }
    // After the game waits for a round's last films too, and those of
    // a golfer seen on the course keep a dimmed night bright
    const bool films = p.golf_on && !golf.on;
    ::espn::golf_note(p.on, slots != 0, golf.known, golf.on || films, golf.due, golf.mine || p.golf_mine,
                      golf.fresh || films || p.golf_mine);
  }
  const ::espn::SportUp was = this->sport_page_();
  // Keep score covers the board, so a win would play behind it
  const bool seen = board && !this->keep_up();
  p.wins.board_game(::espn::spot_event(this->game_.event_id));
  ::espn::CelebPlan win;
  const bool won = p.wins.step(seen, seen && this->sport_busy_(now), now, win);
  const bool games = this->games_step_(now);
  // Turns are with a live game of the owner's teams or sport playlist. With
  // no team picked and no playlist the board follows anyone's game, so the
  // followed driver, golfer or fighter keeps the screen.
  const bool game = this->board_live_() && (!this->no_team_default() || this->sport_list_() != 0);
  const bool hid = p.turn.up != ::espn::SportUp::NONE;
  const int64_t fav_since = hid ? this->fav_turn_since_((int64_t) this->time_->timestamp_now()) : 0;
  const uint32_t live_since = this->live_turn_since_(now);
  const bool turned = ::espn::sport_step(p.turn, want, game, now, ::espn::sport_turn_ms(this->rotate_s()),
                                         board && !pressed && this->sport_busy_(now));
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
  if (!turned && !games && this->sport_page_() == was && !won) {
    const bool on_board = this->showing_now_() == ::espn::Showing::BOARD;
    if (p.show != nullptr && p.board_shown != nullptr &&
        ::espn::sport_reshow(was, on_board, on_board && p.board_shown())) {
      ESP_LOGI(TAG, "Scoreboard picked again: %s back up", ::espn::sport_up_word(was));
      p.show(::espn::sport_page_of(was));
    }
    return;
  }
  this->sport_put_(was);
  if (won) {
    const bool plain = win.kind == ::espn::CelebKind::NONE;
    ESP_LOGI(TAG, "Scoreboard: %s takes the screen for %u ms", plain ? "the final" : win.text.c_str(),
             (unsigned) win.duration_ms);
    if (!plain)
      this->play_plan_(win);
  }
}

}  // namespace gameday
}  // namespace esphome
