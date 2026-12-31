// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// Two or four games on one screen, in the board's turn while two are on:
// lists the games there are for the feed (games_feed.h), hands it the reads
// and draws its board (games_board.h) into the UFC page's canvas, since both
// are never up at once. sport_up.cpp puts the page up, and gameday.cpp starts
// the reads in the gaps between the board's own.
#include "best_game.h"
#include "card_size.h"
#include "gameday.h"
#include "games_column.h"
#include "games_field.h"
#include "games_list.h"
#include "in_place.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "esphome/core/hal.h"
#include "esphome/core/helpers.h"
#include "esphome/core/log.h"

// Built for size, as games_board.h is.
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize("Os")
#endif

namespace esphome {
namespace gameday {

static const char *const TAG = "gameday.games";

namespace {

// Finals and next games further off than this aren't worth a place.
constexpr int64_t kGamesPastS = 24 * 3600, kGamesAheadS = 7 * 24 * 3600;
// A favorite the playing playlist leaves out comes after the ones in it.
constexpr uint8_t kGamesOutside = 16;

struct tm games_local(int64_t epoch) {
  return ESPTime::from_epoch_local((time_t) epoch).to_c_tm();
}

}  // namespace

// A 64 wide screen has no room for a second game: the setting is kept, and
// the board shows its one.
uint8_t GamedayComponent::games_spots_() const { return card_w() >= 128 ? this->games_at_once() : 1; }

// The owner's place for a game, 0 for the first favorite playing in it.
int GamedayComponent::games_fav_(uint8_t league, uint32_t away_id, uint32_t home_id) const {
  int best = ::espn::kTileNotFav;
  for (uint8_t i = 0; i < FAV_MAX; i++) {
    const uint32_t id = this->fav_id_(i);
    if (!this->fav_counts_(i) || !::espn::same_clubs(this->fav_league_(i), league) || (id != away_id && id != home_id))
      continue;
    const int at = this->fav_in_list_(i) ? i : i + kGamesOutside;
    best = at < best ? at : best;
  }
  return best;
}

// Every game that could take a place. Favorite teams: the board's own, the
// favorites' and the day's others in their leagues. Live games: what its last
// look found, and the ones on the screen that ended since. A playlist on Only
// this list's games, or a remote button's team, plays its own teams alone here
// too.
void GamedayComponent::games_list_(uint32_t now) {
  SportPick::Games &p = this->sport_.games;
  p.feed.clear();
  const int64_t tnow = (int64_t) this->time_->timestamp_now();
  auto add = [&](::espn::GamesCand &c, int interest) {
    const int64_t off = c.t.start - tnow;
    if ((c.t.state == ::espn::TileState::FINAL && off < -kGamesPastS) ||
        (c.t.state == ::espn::TileState::PRE && off > kGamesAheadS))
      return;
    c.t.fav = (uint8_t) this->games_fav_(c.league, c.away_id, c.home_id);
    c.t.interest = interest;
    p.feed.add(c);
  };
  auto from_board = [&](const GameSnapshot &g, uint8_t league, const char *comp) {
    ::espn::GamesCand c;
    c.t.event = ::espn::spot_event(g.event_id);
    c.t.state = g.state == GameState::IN    ? ::espn::TileState::LIVE
                : g.state == GameState::PRE ? ::espn::TileState::PRE
                                            : ::espn::TileState::FINAL;
    c.t.start = g.kickoff_epoch;
    c.league = league;
    c.away_id = g.team_home ? g.opp_id : g.team_id;
    c.home_id = g.team_home ? g.team_id : g.opp_id;
    c.comp = comp;
    add(c, 0);
  };
  if (this->live_mode_()) {
    for (const ::espn::LiveGame &g : p.live) {
      ::espn::GamesCand c;
      c.t.event = ::espn::spot_event(g.event_id);
      c.t.start = tnow;  // it is on: the look doesn't say since when
      c.league = g.league;
      c.away_id = g.away_id;
      c.home_id = g.home_id;
      add(c, ::espn::live_interest(g));
    }
    p.feed.add_left(now);
    return;
  }
  const bool only = this->fav_rules_().only_list;
  for (const FavEntry &e : this->fav_) {
    if (e.team == nullptr || this->fav_off_(e) || (only && !this->fav_in_list_(e.slot - 1)))
      continue;
    if (e.game.valid && e.game.state != GameState::NOT_FOUND) {
      from_board(e.game, (uint8_t) e.team->league, e.sched.comp_slug);
    } else if (e.sched.valid) {
      ::espn::GamesCand c;
      c.t.event = ::espn::spot_event(e.sched.event_id);
      c.t.state = e.sched.next_final ? ::espn::TileState::FINAL : ::espn::TileState::PRE;
      c.t.start = e.sched.kickoff_epoch;
      c.league = (uint8_t) e.team->league;
      c.away_id = e.team->espn_id;
      c.home_id = e.sched.opp_id;
      c.comp = e.sched.comp_slug;
      add(c, 0);
    }
  }
  ::espn::LeagueMask followed = 0;
  if (!only) {
    followed = ::espn::league_bit((uint8_t) this->board_league_());
    for (uint8_t i = 0; i < FAV_MAX; i++)
      if (this->fav_counts_(i))
        followed |= ::espn::league_bit((uint8_t) this->fav_league_(i));
    ::espn::games_from_days(this->strip_.games, followed, add);
  }
  p.feed.drop_unfollowed(now, [&](const ::espn::GamesCand &c) {
    return (followed & ::espn::league_bit(c.league)) != 0 ||
           this->games_fav_(c.league, c.away_id, c.home_id) < (only ? (int) kGamesOutside : (int) ::espn::kTileNotFav);
  });
}

// The board reads its own game more often than this would: that read counts
// as the feed's.
void GamedayComponent::games_take_board_(uint32_t now) {
  SportPick::Games &p = this->sport_.games;
  // When the game on the board was read. Each favorite keeps its own time: the
  // board can have switched to one whose reads fail while another's work.
  const uint32_t read_ms = this->favorites_mode_() && this->fav_shown_ >= 0
                               ? this->fav_[this->fav_shown_].read_ms
                               : this->last_good_ms_;
  const uint32_t age_ms = now - read_ms;
  if (!this->game_.valid || !::espn::games_board_read_counts(this->game_.state == GameState::IN, age_ms))
    return;
  ::espn::GamesRead *r = p.feed.find(::espn::spot_event(this->game_.event_id));
  if (r == nullptr || (r->ok && read_ms == p.board_ms))
    return;
  p.board_ms = read_ms;
  this->games_took_(*r, this->game_, now, age_ms);
}

// A read of a game on the screen, or about to be.
void GamedayComponent::games_took_(::espn::GamesRead &r, const GameSnapshot &g, uint32_t now, uint32_t age_ms) {
  const int us = g.team_home ? 1 : 0;
  snprintf(r.logo[us], sizeof(r.logo[us]), "%s", g.team_logo.c_str());
  snprintf(r.logo[1 - us], sizeof(r.logo[1 - us]), "%s", g.opp_logo.c_str());
  const int64_t tnow = (int64_t) this->time_->timestamp_now();
  SportPick::Games &p = this->sport_.games;
  const bool ended = p.feed.read_ok(
      r.c.t.event, ::espn::spot_from(g, games_local(g.kickoff_epoch), games_local(tnow)), now, age_ms);
  if (!ended || r.won || !p.page || !p.feed.shown(r.c.t.event))
    return;
  // A favorite's win in one of the games up takes the whole screen (win_turn.h)
  r.won = true;
  const uint32_t winner = ::espn::celeb_team_won(g) ? g.team_id : g.opp_id;
  if (this->games_fav_(r.c.league, winner, winner) != ::espn::kTileNotFav) {
    this->sport_.wins.add(::espn::win_celebration(g, this->celebrations()), now);
#ifdef USE_STORAGE_AREA
    // After your team wins: one of the games up, not only the board's own (emit_)
    if (::espn::celeb_margin(g) != 0)
      this->library_won_(g.event_id, true);
#endif
  }
}

// Twice a second, from sport_tick_: which games are up. True when the page
// goes up or comes down.
bool GamedayComponent::games_step_(uint32_t now) {
  SportPick::Games &p = this->sport_.games;
  const uint8_t spots = this->games_spots_();
  // Asked every time, so it ends when the board moves on with the games away too
  const bool alone = this->press_alone_();
  if (spots < 2 || !this->sport_board_() || alone) {
    // Off, another page is up, or a press on the remote picked one game: what
    // was read is old by the next time
    if (p.feed.n != 0 || p.feed.cands != 0)
      ::espn::reset_in_place(p.feed);
    const bool was = p.page;
    p.page = false;
    return was;
  }
  this->games_list_(now);
  this->games_take_board_(now);
  lv_display_t *disp = lv_display_get_default();
  const bool equal = this->games_look() != ::espn::GamesLook::HOT_SEAT ||
                     (spots == 2 && ::espn::games_both_big(lv_display_get_horizontal_resolution(disp),
                                                           lv_display_get_vertical_resolution(disp)));
  p.feed.step(spots, equal, now);
  if (p.feed.up == p.page)
    return false;
  p.page = p.feed.up;
  return true;
}

// From loop(): a frame while the page is on a lit screen, four a second and
// more often while something moves.
void GamedayComponent::games_frame_() {
  SportPick::Games &p = this->sport_.games;
  if (!p.page)
    return;
  const uint32_t now = millis();
  if (now - p.frame_ms < (p.feed.moving(now) ? 66u : 250u))
    return;
  p.frame_ms = now;
  if (!this->sport_up_(::espn::SportUp::GAMES) || !this->power_on_ || !this->display_on() ||
      this->guard_brightness(255) == 0)
    return;
  lv_display_t *disp = lv_display_get_default();
  const int dw = (int) lv_display_get_horizontal_resolution(disp), dh = (int) lv_display_get_vertical_resolution(disp);
  const bool fills = ::espn::games_both_big(dw, dh), column = ::espn::games_column(dw, dh);
  lv_draw_buf_t *buf = this->ufc_canvas_(fills || column);
  if (buf == nullptr)
    return;
  ::espn::GamesCanvas c;
  c.px = (uint16_t *) buf->data;
  c.stride = (int) (buf->header.stride / 2);
  c.w = std::min(fills ? dw : (int) card_w(), (int) buf->header.w);
  c.h = std::min(fills ? dh : (int) kCardH, (int) buf->header.h);
  const ::espn::GamesIn in = p.feed.board(p.spots, now);
  // The pixels are read before the draw returns, so the cache may drop a
  // logo after it
  for (size_t i = 0; i < in.n; i++) {
    const ::espn::GamesRead *r = p.feed.find(p.spots[i].event);
    for (int s = 0; r != nullptr && s < 2; s++) {
      const image::Image *im = this->logos_.get(r->logo[s]);
      if (im != nullptr)
        p.spots[i].side[s].pic = ::espn::SpotPic{im->get_data_start(), im->get_width(), im->get_height()};
    }
  }
  switch (this->games_look()) {
    case ::espn::GamesLook::COLOR_WALL:
      ::espn::games_wall_draw(c, in);
      break;
    case ::espn::GamesLook::EVERY_FIELD:
      ::espn::games_field_draw(c, in);
      break;
    default:
      ::espn::games_board_draw(c, in);
      break;
  }
  // With no memory for the wider picture the third module stays black
  const int full = (int) buf->header.w;
  if (column && full >= c.w + ::espn::kGamesColumnW) {
    ::espn::OtherView v;
    this->other_scores_view(v, true);
    ::espn::OtherClock clock;
    ESPTime t = this->time_->now();  // to_c_tm() is not const
    if (t.is_valid())
      ::espn::other_clock(clock, t.to_c_tm(), true);
    c.w = full;
    ::espn::games_column_draw(c.tile(full - ::espn::kGamesColumnW, 0, ::espn::kGamesColumnW, c.h), v,
                              t.is_valid() ? &clock : nullptr);
  }
  this->ufc_send_(buf, full, c.h);
}

void GamedayComponent::start_games_job_(const ::espn::GamesRead &r) {
  ::espn::reset_in_place(this->job_);
  Job &j = this->job_;
  j.generation = this->generation_;
  j.need_games = true;
  j.games_event = r.c.t.event;
  j.games_away = r.c.away_id;
  j.games_league = r.c.league;
  j.games_comp = r.c.comp;
  this->start_worker_();
}

// Main loop.
void GamedayComponent::apply_games_job_() {
  Job &j = this->job_;
  SportPick::Games &p = this->sport_.games;
  const uint32_t now = millis();
  if (j.throttled) {
    p.refused.ms = now == 0 ? 1 : now;
    p.refused.backoff_ms = p.refused.b.fail(true, j.retry_after_ms, random_uint32());
    ESP_LOGW(TAG, "ESPN is refusing: the other games are read again in %u s", (unsigned) (p.refused.backoff_ms / 1000));
  }
  ::espn::GamesRead *r = p.feed.find(j.games_event);
  if (r == nullptr)
    return;  // no longer on the screen
  if (!j.game_ok) {
    // Stopped for the board's own read is no failure: due again in the next gap
    if (!this->job_moot_)
      p.feed.read_failed(j.games_event, now);
    return;
  }
  p.refused.ms = 0;
  p.refused.b.clear();
  this->games_took_(*r, j.game, now);
}

}  // namespace gameday
}  // namespace esphome

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif
