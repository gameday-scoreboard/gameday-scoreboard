// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// Host tests for a whole day of Game-day wake, After the game and the night
// schedule (wake.h, night.h), walked one minute at a time. Each minute builds
// what the component would know (WakeFacts), runs the wake and the night
// schedule on it the way the panel does, and checks whether the panel is
// awake, dark or asleep, and why. Build with `make` in tests/.
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "leagues.h"
#include "night.h"
#include "showing.h"
#include "wake.h"

using namespace espn;

static int failures = 0;
static int checks = 0;

#define CHECK(cond)                                                            \
  do {                                                                         \
    checks++;                                                                  \
    if (!(cond)) {                                                             \
      failures++;                                                              \
      printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                   \
    }                                                                          \
  } while (0)

// Midnight at the start of the walked day. The night schedule goes by the
// minute of the day, the wake by the time, so any midnight will do.
static const int64_t kMidnight = 1797638400;

static int64_t at_minute(int m) { return kMidnight + (int64_t) m * 60; }

// "11:45 AM", and "1:05 AM +1" for the next day.
static std::string clock_text(int m) {
  std::string s = night_clock12((uint16_t) (m % 1440));
  if (m >= 1440)
    s += " +1";
  return s;
}

static uint32_t linger_of(League l) { return (uint32_t) league_info(l)->linger_min * 60; }

// What the panel is doing at a minute, and why.
static const char *const kOff = "off: turned off";
static const char *const kAsleep = "off: After the game turned it off";
static const char *const kDark = "dark: night schedule";
static const char *const kNear = "awake: a game of yours starts soon";
static const char *const kGame = "awake: a game of yours is on";
static const char *const kNightGame = "awake: a game of yours is on in night hours";
static const char *const kFinal = "awake: the final is up";
static const char *const kOther = "awake: somebody else's game";
static const char *const kBetween = "awake: between games";

struct Stretch {
  int until;  // the first minute after it
  const char *what;
};

struct Panel {
  WakePrefs wake = wake_defaults();
  NightPrefs night = night_defaults();
  WakeState state;
  bool power_on{true};
  League last_live{League::NFL};  // the league of the owner's last live game, for its linger
  std::vector<std::pair<int, WakeStep>> steps;

  // One tick, as wake_tick_ and night_tick_ run it. kick_league is the
  // league of the game kick is for.
  const char *tick(int m, WakeFacts f, League kick_league, League live_league) {
    f.clock_valid = true;
    f.now = at_minute(m);
    f.minute = m % 1440;
    f.has_team = true;
    f.power_on = this->power_on;
    f.standby = !this->power_on;
    WakeInputs in = wake_inputs(f);
    if (in.owner_live)
      this->last_live = live_league;
    in.linger_s = linger_of(this->last_live);
    in.kick_linger_s = linger_of(kick_league);
    const WakeStep step = wake_step(this->wake, this->state, in);
    if (step != WakeStep::NONE)
      this->steps.push_back({m, step});
    // The component's wake_on and wake_off, then set_power.
    if (step == WakeStep::WAKE && !this->power_on)
      this->power_on = true;
    if (step == WakeStep::SLEEP) {
      if (this->power_on)
        this->power_on = false;
      else
        this->state.asleep = false;
    }
    if (!this->power_on)
      return this->state.asleep ? kAsleep : kOff;
    f.power_on = true;
    f.standby = false;
    const Night n = night_now(this->night, f, false);
    if (n == Night::DARK)
      return kDark;
    if (in.owner_live)
      return n == Night::GAME ? kNightGame : kGame;
    if (this->state.ended_at != 0)
      return kFinal;
    if (wake_window(in.kick, in.now, this->wake.lead))
      return kNear;
    if (in.others && f.board_in)
      return kOther;
    return kBetween;
  }

  // The owner turns the panel off or on.
  void power(bool on) {
    this->power_on = on;
    if (!on)
      wake_unlit(this->state);
    else
      this->state.asleep = false;
  }
};

// Checks one minute against the stretch it falls in, and says the first
// minute of a stretch that went wrong.
struct Expect {
  const char *walk;
  std::vector<Stretch> plan;
  size_t at{0};
  bool failed_here{false};

  void check(int m, const char *got) {
    while (this->at < this->plan.size() && m >= this->plan[this->at].until) {
      this->at++;
      this->failed_here = false;
    }
    checks++;
    if (this->at >= this->plan.size()) {
      failures++;
      printf("FAIL %s: %s is past the plan\n", this->walk, clock_text(m).c_str());
      return;
    }
    const char *want = this->plan[this->at].what;
    if (std::string(got) == want || this->failed_here)
      return;
    failures++;
    this->failed_here = true;  // one line per stretch
    printf("FAIL %s at %s: %s, want %s\n", this->walk, clock_text(m).c_str(), got, want);
  }
};

static bool same_steps(const std::vector<std::pair<int, WakeStep>> &got,
                       const std::vector<std::pair<int, WakeStep>> &want) {
  if (got == want)
    return true;
  for (const auto &s : got)
    printf("  step at %s: %s\n", clock_text(s.first).c_str(), s.second == WakeStep::WAKE ? "wake" : "sleep");
  return false;
}

// Favorite teams with three favorites in three leagues, After the game on
// Turn off, the night schedule dark from 11 PM to 7 AM. The panel starts the
// day off, and the owner picks the Clock during the first game.
static void test_favorites_day() {
  struct Fav {
    League league;
    int kick;   // minute of the start
    int final;  // minute the final is read
  };
  const Fav favs[] = {
      {League::NFL, 12 * 60, 15 * 60 + 10},           // noon to 3:10 PM
      {League::MLB, 18 * 60 + 5, 21 * 60},            // 6:05 PM to 9:00 PM, a 10-minute linger
      {League::NHL, 22 * 60 + 30, 24 * 60 + 65},      // 10:30 PM to 1:05 AM, into the night hours
  };
  const int clock_from = 13 * 60, clock_to = 14 * 60 + 30;  // the Clock picked from 1 PM to 2:30 PM

  Panel p;
  p.wake.on = 1;
  p.wake.after = (uint8_t) After::OFF;
  p.night.on = 1;
  p.night.screen_off = 1;
  p.power(false);  // turned off last night

  Expect e{"Favorite teams day", {
      {11 * 60 + 45, kOff},           // through the night hours and the morning
      {12 * 60, kNear},               // woken 15 minutes before the first start
      {15 * 60 + 10, kGame},          // the Clock picked at 1 PM: still the game, not its end
      {15 * 60 + 40, kFinal},         // the NFL final up 30 minutes
      {17 * 60 + 50, kAsleep},
      {18 * 60 + 5, kNear},
      {21 * 60, kGame},
      {21 * 60 + 10, kFinal},         // baseball's 10 minutes
      {22 * 60 + 15, kAsleep},
      {22 * 60 + 30, kNear},
      {23 * 60, kGame},
      {24 * 60 + 65, kNightGame},     // a game of yours keeps the night hours lit
      {24 * 60 + 95, kDark},          // the final is up, but the night setting is back
      {26 * 60, kAsleep},             // then Turn off, and nothing until the end of the walk
  }};

  for (int m = 0; m < 26 * 60; m++) {
    WakeFacts f;
    f.favorites = true;
    f.showing = m >= clock_from && m < clock_to ? Showing::PICKED : Showing::BOARD;
    League kick_league = League::NFL, live_league = League::NFL;
    for (const Fav &g : favs) {
      if (m >= g.kick && m < g.final) {
        // The board shows the live favorite, read once a minute on the
        // Clock too, since it was live when the Clock was picked.
        f.fav_in = true;
        f.board_in = true;
        live_league = g.league;
      }
      // owner_next_kick_: the soonest start still "pre"
      if (m < g.kick && (f.kick == 0 || at_minute(g.kick) < f.kick)) {
        f.kick = at_minute(g.kick);
        kick_league = g.league;
      }
    }
    e.check(m, p.tick(m, f, kick_league, live_league));
  }
  CHECK(same_steps(p.steps, {{11 * 60 + 45, WakeStep::WAKE},
                             {15 * 60 + 40, WakeStep::SLEEP},
                             {17 * 60 + 50, WakeStep::WAKE},
                             {21 * 60 + 10, WakeStep::SLEEP},
                             {22 * 60 + 15, WakeStep::WAKE},
                             {24 * 60 + 95, WakeStep::SLEEP}}));
}

// Live games through the night hours, with favorite #1 an NHL team and
// Favorites take over knowing its next start from the scan. After the game
// on Turn off, the night schedule dark from 11 PM to 7 AM.
//  8 PM  somebody else's game on the board, to 9 PM, when the owner turns
//        the panel off
// 10:45  another game of somebody else's starts
// 11:15  the wake turns the panel on for the owner's 11:30 game: dark, since
//        the night hours have it and nothing of the owner's is on
// 11:30  the owner's game starts; the scan has it while the board stays on
//        the other game
// 11:50  the other game ends and Live games moves to the owner's
// 12:15  the owner picks the Clock
//  1:00  the owner's final
static void test_live_games_night() {
  const int start = 20 * 60;
  const int other_a_end = 21 * 60;
  const int off_at = 21 * 60;
  const int other_b_from = 22 * 60 + 45, other_b_end = 23 * 60 + 50;
  const int kick = 23 * 60 + 30, final = 25 * 60;
  const int clock_from = 24 * 60 + 15;

  Panel p;
  p.wake.on = 1;
  p.wake.after = (uint8_t) After::OFF;
  p.night.on = 1;
  p.night.screen_off = 1;

  Expect e{"Live games night", {
      {21 * 60, kOther},
      {23 * 60 + 15, kOff},
      {23 * 60 + 30, kDark},       // woken in the night hours: dark until the game is on
      {25 * 60, kNightGame},       // the scan's game, then the board's, then the Clock picked
      {25 * 60 + 30, kDark},       // the final with the Clock up: the night setting is back
      {27 * 60, kAsleep},
  }};

  for (int m = start; m < 27 * 60; m++) {
    if (m == off_at)
      p.power(false);
    WakeFacts f;
    f.live = true;
    f.showing = m >= clock_from ? Showing::PICKED : Showing::BOARD;
    const bool owner_on = m >= kick && m < final;
    const bool other_a = m < other_a_end;
    // A dark panel scans for nothing but the owner's next game.
    const bool other_b = p.power_on && m >= other_b_from && m < other_b_end;
    if (other_a || other_b) {
      f.board_in = true;
      f.scan_other = owner_on;
    } else if (m >= kick && m < final + 30) {
      // The board moved to the owner's game, and keeps its final up
      f.board_in = owner_on;
      f.board_owner = true;
      // The Clock scans nothing, so the last scan still has the game on
      f.scan_board = owner_on || m >= clock_from;
    } else {
      f.live_fallback = true;  // nothing on: favorite #1's card
    }
    if (m < kick)
      f.kick = at_minute(kick);
    e.check(m, p.tick(m, f, League::NHL, League::NHL));
  }
  CHECK(same_steps(p.steps, {{23 * 60 + 15, WakeStep::WAKE}, {25 * 60 + 30, WakeStep::SLEEP}}));
}

// Favorite teams through the night hours, the night schedule dark from 11 PM
// to 7 AM and After the game on Turn off. The panel starts off and the wake
// turns it on for a 10:30 PM NHL game; the owner picks the Clock at 12:15 AM,
// and the final is read at 1:05 AM. Like Live games, the Clock keeps the panel
// lit until the final, and the night setting comes back with the Clock up.
static void test_favorites_night_clock() {
  const int start = 22 * 60;
  const int kick = 22 * 60 + 30, final = 25 * 60 + 5;
  const int clock_from = 24 * 60 + 15;

  Panel p;
  p.wake.on = 1;
  p.wake.after = (uint8_t) After::OFF;
  p.night.on = 1;
  p.night.screen_off = 1;
  p.power(false);

  Expect e{"Favorite teams night, Clock picked", {
      {22 * 60 + 15, kOff},
      {22 * 60 + 30, kNear},
      {23 * 60, kGame},
      {25 * 60 + 5, kNightGame},   // the Clock picked at 12:15 AM: still the game
      {25 * 60 + 35, kDark},       // the final with the Clock up: the night setting is back
      {27 * 60, kAsleep},
  }};

  for (int m = start; m < 27 * 60; m++) {
    WakeFacts f;
    f.favorites = true;
    f.showing = m >= clock_from ? Showing::PICKED : Showing::BOARD;
    if (m >= kick && m < final) {
      // The board shows the live favorite, read once a minute on the Clock
      f.fav_in = true;
      f.board_in = true;
    }
    if (m < kick)
      f.kick = at_minute(kick);
    e.check(m, p.tick(m, f, League::NHL, League::NHL));
  }
  CHECK(same_steps(p.steps, {{22 * 60 + 15, WakeStep::WAKE}, {25 * 60 + 35, WakeStep::SLEEP}}));
}

// The rules the walks build their inputs with, one at a time.
static void test_facts() {
  WakeFacts f;
  f.favorites = true;
  f.fav_in = true;
  CHECK(followed_live(f));
  CHECK(!owner_games(f).others);
  CHECK(owner_games(f).board);
  // A picked page reads nothing, but the Weather page reads the owner's games
  f.showing = Showing::PICKED;
  CHECK(!followed_live(f));
  CHECK(owner_games(f).away);
  // but the game on the board, read once a minute there, still counts for
  // the night schedule and the wake until its final
  CHECK(owner_live_night(owner_games(f)));
  CHECK(owner_live_wake(owner_games(f)));
  f.fav_in = false;
  CHECK(!owner_live_night(owner_games(f)));
  CHECK(!owner_live_wake(owner_games(f)));
  f.fav_in = true;
  f.weather = true;
  CHECK(followed_live(f));
  CHECK(!owner_games(f).away);
  // and only while its last read is under 5 minutes old, like a dark panel
  f.read_age_ms = 5 * 60 * 1000 + 1;
  CHECK(!followed_live(f));
  f.showing = Showing::BOARD;
  CHECK(followed_live(f));
  f.standby = true;
  CHECK(!followed_live(f));

  // Live games between a switch and the new game's first read
  WakeFacts l;
  l.live = true;
  CHECK(!followed_live(l));
  l.awaits_read = true;
  CHECK(followed_live(l));
  // Somebody else's game on the board isn't the owner's
  l.awaits_read = false;
  l.board_in = true;
  OwnerGames o = owner_games(l);
  CHECK(o.others && o.followed && !o.board);
  l.board_owner = true;
  CHECK(owner_games(l).board);
  // The scan's answers count only off the fallback
  l.scan_other = true;
  CHECK(owner_games(l).scan_other);
  l.live_fallback = true;
  CHECK(!owner_games(l).scan_other);
  CHECK(!owner_games(l).others);

  // No clock: the wake does nothing, and the night schedule stays off
  WakeFacts n;
  n.has_team = true;
  n.kick = at_minute(60);
  WakeInputs in = wake_inputs(n);
  CHECK(!in.clock_valid);
  CHECK(in.kick == 0);
  NightPrefs night = night_defaults();
  night.on = 1;
  n.minute = 2 * 60;
  CHECK(night_now(night, n, false) == Night::DAY);
  n.clock_valid = true;
  CHECK(night_now(night, n, false) == Night::DIM);
  // Any page picked counts as away for the wake, the Weather page too
  n.showing = Showing::PICKED;
  n.weather = true;
  n.favorites = true;
  CHECK(wake_inputs(n).away);
  n.showing = Showing::BOARD;
  CHECK(!wake_inputs(n).away);
  n.favorites = false;  // a mode that isn't about the owner's teams
  CHECK(wake_inputs(n).away);
}

// Games take over: a picked Flights or Weather page gives way to the owner's
// game as its time starts and comes back after; a pick made in game time stays.
static void test_take_over() {
  uint8_t from = 0, back = 0;
  bool was = false;
  TakeInputs t;
  t.picked = 1;
  // Between games on a picked Flights page: nothing
  CHECK(take_over_step(from, was, t, back) == TakeStep::NONE);
  // The start is near: the Scoreboard, Flights remembered
  t.game_time = true;
  CHECK(take_over_step(from, was, t, back) == TakeStep::TAKE);
  CHECK(from == 1);
  t.picked = 0;
  t.on_board = true;
  t.still_picked = true;
  CHECK(take_over_step(from, was, t, back) == TakeStep::NONE);
  // The final has lingered: Flights back
  t.game_time = false;
  CHECK(take_over_step(from, was, t, back) == TakeStep::GIVE_BACK);
  CHECK(back == 1 && from == 0);
  // Weather picked during a game: stays for that game
  t = TakeInputs{};
  t.game_time = true;
  t.on_board = true;
  CHECK(take_over_step(from, was, t, back) == TakeStep::NONE);  // the game on the Scoreboard
  t.picked = 2;
  t.on_board = false;
  CHECK(take_over_step(from, was, t, back) == TakeStep::NONE);
  CHECK(take_over_step(from, was, t, back) == TakeStep::NONE);
  // ...and is taken for the next one
  t.game_time = false;
  CHECK(take_over_step(from, was, t, back) == TakeStep::NONE);
  t.game_time = true;
  CHECK(take_over_step(from, was, t, back) == TakeStep::TAKE);
  CHECK(from == 2);
  // Somebody picks another page meanwhile: it stays, nothing comes back
  t.picked = 0;
  t.on_board = false;
  t.still_picked = false;
  CHECK(take_over_step(from, was, t, back) == TakeStep::DROP);
  CHECK(from == 0);
  t.game_time = false;
  CHECK(take_over_step(from, was, t, back) == TakeStep::NONE);
  // Somebody picks the Scoreboard itself: Flights no longer picked, stays
  t.picked = 1;
  t.game_time = true;
  CHECK(take_over_step(from, was, t, back) == TakeStep::TAKE);
  t.picked = 0;
  t.on_board = true;
  t.still_picked = false;
  CHECK(take_over_step(from, was, t, back) == TakeStep::DROP);
  // Off: no takeover, and turning it off mid-game gives the page back
  from = 0;
  was = false;
  t = TakeInputs{};
  t.on = false;
  t.picked = 1;
  t.game_time = true;
  CHECK(take_over_step(from, was, t, back) == TakeStep::NONE);
  from = 0;
  was = false;
  t.on = true;
  CHECK(take_over_step(from, was, t, back) == TakeStep::TAKE);
  t.picked = 0;
  t.on_board = true;
  t.still_picked = true;
  t.on = false;
  CHECK(take_over_step(from, was, t, back) == TakeStep::GIVE_BACK);
  CHECK(back == 1);
  // Defaults: on
  CHECK(wake_defaults().notake == 0);
}

int main() {
  test_take_over();
  test_facts();
  test_favorites_day();
  test_live_games_night();
  test_favorites_night_clock();
  printf("%d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
