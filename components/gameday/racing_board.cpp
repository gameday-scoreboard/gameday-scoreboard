// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// NASCAR and IndyCar on the F1 page (racing_board.h): the driver followed, the
// points, whose turn it is and what the board says. Their races and rounds are
// read by F1's own code (gameday.cpp), and sport_up.cpp puts the page up.
#include "gameday.h"

#if RACING_BOARDS()

#include <algorithm>
#include <ctime>

#include "esphome/core/hal.h"
#include "esphome/core/helpers.h"
#include "esphome/core/log.h"
#include "esphome/core/preferences.h"
#include "racing_show.h"

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize("Os")
#endif

namespace esphome {
namespace gameday {

static const char *const TAG = "gameday.racing";

void GamedayComponent::load_boards_() {
  for (uint8_t i = 0; i < ::espn::kBoards; i++) {
    BoardData &d = this->boards_.of[i];
    d.week.series = ::espn::kBoardSeries[i];
    char pref[24];
    snprintf(pref, sizeof(pref), "gameday_%s_v1", d.series().key);
    d.driver_pref = global_preferences->make_preference<::espn::BoardDriver>(fnv1_hash(pref));
    if (!d.driver_pref.load(&d.driver))
      d.driver = ::espn::BoardDriver{};
    d.driver.name[sizeof(d.driver.name) - 1] = '\0';
  }
}

void GamedayComponent::set_board_driver_(BoardData &d, const ::espn::BoardDriver &driver) {
  if (driver.id == d.driver.id && strcmp(driver.name, d.driver.name) == 0)
    return;
  this->sport_unhold_();
  d.driver = driver;
  d.driver_pref.save(&d.driver);
  ESP_LOGI(TAG, "%s: following %s", d.week.series->title, driver.id != 0 ? driver.name : "nobody");
  this->sync_prefs_();
  this->rebuild_state_(&this->last_fields_);
}

bool GamedayComponent::board_follows_(const BoardData &d) const {
  return this->sport_live_() ? (this->live_sports() & d.series().chip) != 0 : d.driver.id != 0;
}

bool GamedayComponent::board_watch_(const BoardData &d) {
  return this->board_follows_(d) && (d.driver.id != 0 || this->sport_lit_()) && this->sport_look_();
}

const GamedayComponent::BoardData *GamedayComponent::board_on_() const {
  for (const BoardData &d : this->boards_.of)
    if (d.on)
      return &d;
  return nullptr;
}

static_assert(::espn::kBoardRunMs >= 4 * ::espn::kBoardViewMs, "a result needs time for its four screens");

::espn::SportUp GamedayComponent::board_up_next_(::espn::SportUp cur, int64_t tnow, bool golf) {
  ::espn::BoardOn on[::espn::kBoards];
  uint32_t away[::espn::kBoards], run[::espn::kBoards];
  const uint32_t now = millis();
  for (uint8_t i = 0; i < ::espn::kBoards; i++) {
    const BoardData &d = this->boards_.of[i];
    on[i] = ::espn::board_on_for(d.week, d.clock.shown, tnow, this->board_follows_(d), golf);
    // A press on the remote took this race down, or its reads have stopped
    if (!::espn::sport_free(this->sport_.held, ::espn::kHeldBoards + i,
                            ::espn::f1_session_id(d.week, tnow, this->board_follows_(d)), this->sport_.on,
                            d.series().chip, now))
      on[i] = ::espn::BoardOn::NO;
    away[i] = d.clock.drawn_ms == 0 ? UINT32_MAX : now - d.clock.drawn_ms;
    run[i] = d.clock.run_ms;
  }
  const int at = ::espn::board_at(cur);
  const int next = ::espn::board_turn(on, away, run, ::espn::kBoards, at);
  if (next < 0)
    return ::espn::SportUp::NONE;
  BoardData &d = this->boards_.of[next];
  if (next != at)
    d.clock.pick();
  return d.series().up;
}

// The boards' next read, when one is due: true once it has started.
bool GamedayComponent::start_board_job_() {
  for (BoardData &d : this->boards_.of) {
    const uint8_t due = d.on || this->board_watch_(d) ? this->f1_due_(d) : 0;
    if (due != 0) {
      this->start_f1_job_(d, due);
      return true;
    }
  }
  return false;
}

// The points once the race is over, for the page that takes turns with its
// result, and again now and then: ESPN adds the race to them later.
bool GamedayComponent::board_points_due_(const BoardData &d, int s) const {
  const uint32_t now = millis();
  if (!d.on || d.points_fail.waiting(now) || (s >= 0 && !::espn::f1_over(d.week, s, d.race, d.round_ok_ms)))
    return false;
  return d.points_ms == 0 || d.points_fail.ms != 0 || d.points_for != d.driver.id ||
         ::espn::board_points_old(d.week, d.points_race) ||
         now - d.points_ms >= ::espn::kBoardPointsMs;
}

void GamedayComponent::apply_board_points_(BoardData &d) {
  Job &j = this->job_;
  F1Data::Fail &f = d.points_fail;
  if (!j.board_points_ok) {
    f.ms = millis() == 0 ? 1 : millis();
    f.backoff_ms = f.b.fail(j.throttled, j.retry_after_ms, random_uint32());
    ESP_LOGW(TAG, "Points read failed, %u in a row (HTTP %d%s), next in %us", (unsigned) f.b.streak, j.f1_http,
             j.throttled ? ", ESPN is refusing" : "", (unsigned) (f.backoff_ms / 1000));
    this->rebuild_state_(&this->last_fields_);  // the state's nascar.fails
    return;
  }
  const bool failing = f.b.streak != 0;
  f.ms = 0;
  f.b.clear();
  d.points = j.board_points;
  d.points_race = ::espn::board_last_over(d.week);
  ESP_LOGI(TAG, "Points: %u, %s leads", (unsigned) d.points.season, d.points.row[0].name);
  if (failing)
    this->rebuild_state_(&this->last_fields_);
}

::espn::F1Screen GamedayComponent::board_draw_(BoardData &d, ::espn::F1Frame &f) {
  const uint32_t now = millis() == 0 ? 1 : millis();
  const int64_t tnow = this->clock_set_() ? (int64_t) this->time_->timestamp_now() : 0;
  const int s = this->f1_session_(d);
  const bool over = ::espn::f1_over(d.week, s, d.race, d.round_ok_ms);
  const bool fresh = ::espn::f1_fresh(over, d.round_ok_ms, now, *d.week.series);
  ::espn::F1PageIn in;
  ::espn::BoardIn b;
  b.series = &d.series();
  in.race = &d.race;
  in.weekend = &d.week;
  in.dir = &d.dir;
  in.follow = this->f1_follow_(d);
  in.now_ms = now;
  b.since_ms = d.since_ms;
  char when[24] = "";
  if (tnow == 0 || !d.week.valid) {
    in.msg_title = d.week.series->title;
    in.msg_sub = d.week_fail.ms != 0 ? "No race data right now, trying again" : "Loading the next race";
  } else if (s >= 0 && d.race.comp == d.week.s[s].comp && d.race.n > 0 && fresh &&
             !::espn::board_put_off(d.week.s[s], d.race)) {
    in.live = true;
    b.race = d.week.s[s].name;
  } else if (s >= 0 && d.week.s[s].start <= tnow) {
    in.msg_title = "RACE";
    in.msg_sub = d.fail.ms != 0 ? "No timing right now, trying again" : "Waiting for timing";
  }
  b.points = ::espn::board_points_shown(d.week, d.points_race, in.live, over) ? &d.points : nullptr;
  // The next race, for its own turn once this one is over
  const int k = s >= 0 && !in.live ? s : ::espn::f1_next_session(d.week, tnow);
  if (tnow != 0 && k >= 0) {
    const ::espn::F1Session &next = d.week.s[k];
    const bool timed = ::espn::f1_timed(next);
    const time_t at = (time_t) next.start;
    struct tm lt {};
    char raw[24];
    localtime_r(&at, &lt);
    strftime(raw, sizeof(raw), timed && next.start - tnow < 6 * 86400 ? "%a %l:%M %p" : "%a %b %e", &lt);
    ::espn::f1_when_text(when, sizeof(when), raw);
    in.next_title = next.name;
    in.next_what = d.series().next_what;
    in.next_when = when;
    in.next_in_s = timed ? next.start - tnow : -1;
  } else if (!in.live && (b.points == nullptr || b.points->n == 0) && in.msg_title[0] == '\0') {
    in.msg_title = d.week.series->title;
    in.msg_sub = "No race on the calendar";
  }
  if (d.show == nullptr)
    d.show = new (::espn::psram_alloc(sizeof(::espn::ShowState)))::espn::ShowState();
  const uint32_t turn_ms = d.clock.tick(now, in.live && d.race.n > 0, over && b.points != nullptr, d.race);
  const ::espn::F1Screen screen = ::espn::board_page_draw(f, in, b, d.driver.id, d.ps, *d.show, turn_ms);
  d.moving = screen == ::espn::F1Screen::SCENE;
  return screen;
}

}  // namespace gameday
}  // namespace esphome

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif

#endif  // RACING_BOARDS()
