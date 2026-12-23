// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// NASCAR on the F1 page (racing_board.h): the driver followed, the points and
// what the board says. Its races and rounds are read by F1's own code
// (gameday.cpp), and sport_up.cpp puts the page up for it.
#include "gameday.h"

#if LEAGUE_NASCAR()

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

static const char *const TAG = "gameday.nascar";

void GamedayComponent::load_nascar_() {
  BoardData &d = this->nascar_;
  d.week.series = &::espn::kNascarSeries;
  d.driver_pref = global_preferences->make_preference<::espn::BoardDriver>(fnv1_hash("gameday_nascar_v1"));
  if (!d.driver_pref.load(&d.driver))
    d.driver = ::espn::BoardDriver{};
  d.driver.name[sizeof(d.driver.name) - 1] = '\0';
}

void GamedayComponent::set_nascar_driver_(const ::espn::BoardDriver &driver) {
  BoardData &d = this->nascar_;
  if (driver.id == d.driver.id && strcmp(driver.name, d.driver.name) == 0)
    return;
  d.driver = driver;
  d.driver_pref.save(&d.driver);
  ESP_LOGI(TAG, "Following %s", driver.id != 0 ? driver.name : "nobody");
  this->sync_prefs_();
  this->rebuild_state_(&this->last_fields_);
}

bool GamedayComponent::nascar_follows_() const {
  return this->sport_live_() ? (this->live_sports() & ::espn::kLiveNascar) != 0 : this->nascar_.driver.id != 0;
}

bool GamedayComponent::nascar_watch_() { return this->nascar_follows_() && this->sport_board_(); }

// The points once the race is over, for the page that takes turns with its
// result, and again now and then: ESPN adds the race to them later.
bool GamedayComponent::board_points_due_(const BoardData &d, int s, int64_t tnow) const {
  const uint32_t now = millis();
  if (!d.on || d.points_fail.waiting(now) || (s >= 0 && !::espn::f1_over(d.week, s, d.race, d.round_ok_ms)))
    return false;
  return d.points_ms == 0 || d.points_fail.ms != 0 || d.points_for != d.driver.id ||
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
    return;
  }
  f.ms = 0;
  f.b.clear();
  d.points = j.board_points;
  ESP_LOGI(TAG, "Points: %u, %s leads", (unsigned) d.points.season, d.points.row[0].name);
}

::espn::F1Screen GamedayComponent::board_draw_(BoardData &d, ::espn::F1Frame &f) {
  const uint32_t now = millis() == 0 ? 1 : millis();
  const int64_t tnow = this->clock_set_() ? (int64_t) this->time_->timestamp_now() : 0;
  const int s = this->f1_session_(d);
  const bool fresh =
      ::espn::f1_fresh(::espn::f1_over(d.week, s, d.race, d.round_ok_ms), d.round_ok_ms, now, *d.week.series);
  ::espn::F1PageIn in;
  ::espn::BoardIn b;
  in.race = &d.race;
  in.weekend = &d.week;
  in.dir = &d.dir;
  in.follow = this->f1_follow_(d);
  in.now_ms = now;
  b.points = &d.points;
  b.since_ms = d.since_ms;
  char when[24] = "";
  if (tnow == 0 || !d.week.valid) {
    in.msg_title = d.week.series->title;
    in.msg_sub = d.week_fail.ms != 0 ? "No race data right now, trying again" : "Loading the next race";
  } else if (s >= 0 && d.race.comp == d.week.s[s].comp && d.race.n > 0 && fresh) {
    in.live = true;
    b.race = d.week.s[s].name;
  } else if (s >= 0 && d.week.s[s].start <= tnow) {
    in.msg_title = "RACE";
    in.msg_sub = d.fail.ms != 0 ? "No timing right now, trying again" : "Waiting for timing";
  }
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
    in.next_what = "NASCAR CUP";
    in.next_when = when;
    in.next_in_s = timed ? next.start - tnow : -1;
  } else if (!in.live && d.points.n == 0 && in.msg_title[0] == '\0') {
    in.msg_title = d.week.series->title;
    in.msg_sub = "No race on the calendar";
  }
  // The turns start with the page: it is drawn every 200 ms or sooner
  if (d.drawn_ms == 0 || now - d.drawn_ms > 1000)
    d.up_ms = now;
  d.drawn_ms = now;
  if (d.show == nullptr)
    d.show = new (::espn::psram_alloc(sizeof(::espn::ShowState)))::espn::ShowState();
  const ::espn::F1Screen screen = ::espn::board_page_draw(f, in, b, d.driver.id, d.ps, *d.show, now - d.up_ms);
  d.moving = screen == ::espn::F1Screen::SCENE;
  return screen;
}

// nascardriver, "4480:Chris Buescher" or "" for none; and nascar, what the
// page is doing, as f1 says it. race: the race followed now, or the next one.
// moved_s: how long ago the order can last have moved, -1 for not known.
// drivers: the cars entered, "4480:BUESCHER", for picking the one to follow.
void GamedayComponent::nascar_state_(JsonDocument &doc) const {
  const BoardData &d = this->nascar_;
  char text[40];
  ::espn::board_driver_text(d.driver, text, sizeof(text));
  doc["nascardriver"] = text;
  const int s = this->f1_session_(d);
  const bool followed = s >= 0 && d.race.comp == d.week.s[s].comp;
  JsonObject o = doc["nascar"].to<JsonObject>();
  o["on"] = d.on;
  o["race"] = d.week.valid ? (const char *) d.week.name : "";
  o["racing"] = s >= 0;
  o["lap"] = followed ? d.race.lap : 0;
  o["cars"] = followed ? d.race.n : 0;
  o["read_s"] = d.round_ok_ms != 0 ? (int32_t) ((millis() - d.round_ok_ms) / 1000) : -1;
  o["moved_s"] = followed && d.since_ms != 0 ? (int32_t) ((millis() - d.since_ms) / 1000) : -1;
  o["over"] = ::espn::f1_over(d.week, s, d.race, d.round_ok_ms);
  o["fails"] = std::max(d.fail.b.streak, d.week_fail.b.streak);
  JsonArray drivers = o["drivers"].to<JsonArray>();
  for (uint8_t i = 0; i < d.week.nn; i++) {
    snprintf(text, sizeof(text), "%u:%s", (unsigned) d.week.names[i].id, d.week.names[i].code);
    drivers.add(text);
  }
}

}  // namespace gameday
}  // namespace esphome

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif

#endif  // LEAGUE_NASCAR()
