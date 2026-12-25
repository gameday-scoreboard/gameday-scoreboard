// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// Host tests for a whole day of Game-day wake, After the game and the night
// schedule (wake.h, night.h), walked one minute at a time. Each minute builds
// what the component would know (WakeFacts), runs the wake and the night
// schedule on it the way the panel does, and checks whether the panel is
// awake, dark or asleep, and why. Build with `make` in tests/.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "health.h"
#include "kept_rtc.h"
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
static int32_t no_offset(int64_t) { return 0; }
// The clocks go back an hour at 2 AM, 6 hours into the walked day's UTC
static int32_t fall_back(int64_t epoch) { return epoch < kMidnight + 6 * 3600 ? -4 * 3600 : -5 * 3600; }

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
  NightLight light;     // what the night schedule did with the panel's light
  bool power_on{true};  // the light is on
  bool night_dark{false};
  std::vector<std::pair<int, NightLightDo>> turns;  // what the schedule did with the light, and when
  League last_live{League::NFL};  // the league of the owner's last live game, for its linger
  std::vector<std::pair<int, WakeStep>> steps;

  // One tick, as wake_tick_ and night_tick_ run it. kick_league is the
  // league of the game kick is for.
  const char *tick(int m, WakeFacts f, League kick_league, League live_league) {
    f.clock_valid = true;
    f.now = at_minute(m);
    f.minute = m % 1440;
    f.has_team = true;
    f.power_on = this->power_on || this->light.off;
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
    const WakeLight turn = wake_light(step, this->state, this->light, this->power_on, this->night_dark);
    if (turn != WakeLight::NONE)
      this->power_on = turn == WakeLight::ON;
    f.power_on = this->power_on || this->light.off;
    f.standby = !this->power_on;
    const Night n = night_now(this->night, f, this->skipped);
    this->night_light(m, n);
    this->night_dark = n == Night::DARK;
    if (!this->power_on)
      return this->light.off ? kDark : this->state.asleep ? kAsleep : kOff;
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

  // night_tick_, again when the goodnight's 8 seconds are over.
  void night_light(int m, Night n) {
    const uint32_t ms = (uint32_t) m * 60000;
    for (uint32_t at : {ms, ms + kNightByeMs}) {
      const NightLightDo todo = night_light_step(this->light, n, this->power_on, true, at);
      if (todo == NightLightDo::NONE)
        continue;
      this->turns.push_back({m, todo});
      if (todo != NightLightDo::BYE)
        this->power_on = todo == NightLightDo::ON;
    }
  }

  // The owner turns the panel off or on. On in the night hours skips the
  // rest of that night (set_power).
  bool skipped{false};
  void power(bool on) {
    this->power_on = on;
    if (on && this->night_dark)
      this->skipped = true;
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

// Games take over and After the game at the same final, for each After the
// game choice and each picked page. The page select and its callbacks follow
// pages/*.yaml: a page change the panel makes sets that page's own flag,
// which keeps its pick, and the change clears the pick of any other page
// that isn't up. After the game's moves are the pages' actions
// (after_game_move), the Effects page goes up over the Scoreboard as
// fx_between_tick_ puts it, and a tick runs the take-over and After the
// game through wake_page_moves as wake_tick_ does.
enum class Pg : uint8_t { BOARD, FLIGHTS, WEATHER, SMART, EFFECTS };

static const char *pg_name(Pg p) {
  return p == Pg::BOARD     ? "Scoreboard"
         : p == Pg::FLIGHTS ? "Flights"
         : p == Pg::WEATHER ? "Weather"
         : p == Pg::SMART   ? "Smart board"
                            : "Effects";
}

struct TakePanel {
  WakePrefs wake = wake_defaults();
  WakeState state;
  bool power_on{true};
  Pg page{Pg::BOARD};
  bool fl_picked{false}, wx_picked{false}, sb_picked{false};
  uint8_t take_from{0};
  bool take_was_game{false};
  bool smart{false}, flights{false}, weather{false};  // wake_smart_, wake_fl_, wake_wxp_
  bool reversed{false};  // After the game before the take-over, the order before the fix

  // The page select's callbacks in pages/smart_board.yaml, flights.yaml and
  // weather.yaml. own is the page whose own flag was set for this change,
  // BOARD for none.
  void show(Pg to, Pg own) {
    this->page = to;
    if (own != Pg::FLIGHTS)
      this->fl_picked = to == Pg::FLIGHTS;
    if (own != Pg::WEATHER)
      this->wx_picked = to == Pg::WEATHER;
    if (own != Pg::SMART)
      this->sb_picked = to == Pg::SMART;
  }

  // The owner picks a page under Showing.
  void pick(Pg to) { this->show(to, Pg::BOARD); }

  // take_tick_: the take-over's page moves.
  void take_over(const WakeInputs &in) {
    TakeInputs t;
    t.on = this->wake.notake == 0;
    t.game_time = take_game_time(this->wake, this->state, in);
    t.picked = this->page == Pg::FLIGHTS && this->fl_picked   ? 1
               : this->page == Pg::WEATHER && this->wx_picked ? 2
                                                              : 0;
    t.on_board = this->page == Pg::BOARD;
    t.still_picked = this->take_from == 1 ? this->fl_picked : this->take_from == 2 ? this->wx_picked : false;
    uint8_t back = 0;
    switch (take_over_step(this->take_from, this->take_was_game, t, back)) {
      case TakeStep::TAKE:
        this->show(Pg::BOARD, this->take_from == 1 ? Pg::FLIGHTS : Pg::WEATHER);
        break;
      case TakeStep::GIVE_BACK:
        this->show(back == 1 ? Pg::FLIGHTS : Pg::WEATHER, back == 1 ? Pg::FLIGHTS : Pg::WEATHER);
        break;
      default:
        break;
    }
  }

  // One After the game page's action, fired when its flag changes.
  void after_one(bool now, bool &was, Pg own, bool own_picked) {
    if (now == was)
      return;
    was = now;
    switch (after_game_move(now, this->page == Pg::BOARD, this->page == own, own_picked)) {
      case AfterMove::UP:
        this->show(own, own);
        break;
      case AfterMove::DOWN:
        this->show(Pg::BOARD, own);
        break;
      case AfterMove::NONE:
        break;
    }
  }

  // wake_tick_'s After the game moves, in its order.
  void after_game(const WakeInputs &in) {
    this->after_one(wake_smart(this->wake, this->state, in), this->smart, Pg::SMART, this->sb_picked);
    this->after_one(wake_flights(this->wake, this->state, in), this->flights, Pg::FLIGHTS, this->fl_picked);
    this->after_one(wake_weather(this->wake, this->state, in), this->weather, Pg::WEATHER, this->wx_picked);
  }

  // A minute: the wake, its page moves, then fx_between_tick_.
  void tick(int m, bool in_game, int64_t kick) {
    WakeFacts f;
    f.clock_valid = true;
    f.now = at_minute(m);
    f.minute = m % 1440;
    f.has_team = true;
    f.favorites = true;
    f.power_on = this->power_on;
    f.standby = !this->power_on;
    f.showing = showing_now(pg_name(this->page), false, this->sb_picked, this->fl_picked, this->wx_picked);
    f.weather = this->page == Pg::WEATHER;
    f.fav_in = in_game;
    f.board_in = in_game;
    f.kick = kick;
    WakeInputs in = wake_inputs(f);
    in.linger_s = linger_of(League::NFL);
    in.kick_linger_s = linger_of(League::NFL);
    const WakeStep step = wake_step(this->wake, this->state, in);
    if (step == WakeStep::WAKE)
      this->power_on = true;
    if (step == WakeStep::SLEEP)
      this->power_on = false;
    auto take = [&]() { this->take_over(in); };
    auto after = [&]() { this->after_game(in); };
    if (this->reversed)
      wake_page_moves(after, take);
    else
      wake_page_moves(take, after);
    if (wake_effects(this->wake, this->state, in) && this->page == Pg::BOARD)
      this->show(Pg::EFFECTS, Pg::BOARD);
  }

  bool picked(Pg p) const {
    return p == Pg::FLIGHTS ? this->fl_picked : p == Pg::WEATHER ? this->wx_picked : false;
  }
};

// Two games of the owner's NFL team (a 30-minute linger): noon to 3:10 PM,
// so between games from 3:40 PM, and 6:05 PM to 9:00 PM. The owner picks
// Flights or Weather at 8 AM. Returns the page up at each checked minute.
struct TakeWalk {
  Pg at_1130, at_1300, at_1600, at_1800, at_2200;
  bool picked_1600, picked_2200;
};

static TakeWalk walk_take_over(After after, Pg pick, bool reversed) {
  const int k1 = 12 * 60, f1 = 15 * 60 + 10, k2 = 18 * 60 + 5, f2 = 21 * 60;
  TakePanel p;
  p.wake.on = 1;
  p.wake.after = (uint8_t) after;
  p.reversed = reversed;
  TakeWalk w{};
  for (int m = 0; m < 23 * 60; m++) {
    if (m == 8 * 60)
      p.pick(pick);
    const bool in_game = (m >= k1 && m < f1) || (m >= k2 && m < f2);
    const int64_t kick = m < k1 ? at_minute(k1) : m < k2 ? at_minute(k2) : 0;
    p.tick(m, in_game, kick);
    if (m == 11 * 60 + 30)
      w.at_1130 = p.page;
    if (m == 13 * 60)
      w.at_1300 = p.page;
    if (m == 16 * 60) {
      w.at_1600 = p.page;
      w.picked_1600 = p.picked(pick);
    }
    if (m == 18 * 60)
      w.at_1800 = p.page;
    if (m == 22 * 60) {
      w.at_2200 = p.page;
      w.picked_2200 = p.picked(pick);
    }
  }
  return w;
}

static void test_take_over_after_game() {
  const After afters[] = {After::SCOREBOARD, After::OFF,     After::CLOCK,  After::SMART,
                          After::EFFECTS,    After::FLIGHTS, After::WEATHER};
  for (Pg pick : {Pg::FLIGHTS, Pg::WEATHER}) {
    for (After a : afters) {
      const TakeWalk w = walk_take_over(a, pick, false);
      const bool ok = w.at_1130 == pick && w.at_1300 == Pg::BOARD && w.at_1600 == pick && w.picked_1600 &&
                      w.at_1800 == Pg::BOARD && w.at_2200 == pick && w.picked_2200;
      checks++;
      if (!ok) {
        failures++;
        printf("FAIL take over, %s picked, After the game %s: 11:30 %s, 1 PM %s, 4 PM %s%s, 6 PM %s, 10 PM %s%s\n",
               pg_name(pick), after_word((uint8_t) a), pg_name(w.at_1130), pg_name(w.at_1300), pg_name(w.at_1600),
               w.picked_1600 ? "" : " (not picked)", pg_name(w.at_1800), pg_name(w.at_2200),
               w.picked_2200 ? "" : " (not picked)");
      }
    }
  }
  // The order is what keeps the pick: After the game first puts the Smart
  // board, or the other page, over the Scoreboard and the pick is gone.
  for (Pg pick : {Pg::FLIGHTS, Pg::WEATHER}) {
    const TakeWalk sb = walk_take_over(After::SMART, pick, true);
    CHECK(sb.at_1600 == Pg::SMART && !sb.picked_1600);
    const TakeWalk other = walk_take_over(pick == Pg::FLIGHTS ? After::WEATHER : After::FLIGHTS, pick, true);
    CHECK(other.at_1600 == (pick == Pg::FLIGHTS ? Pg::WEATHER : Pg::FLIGHTS) && !other.picked_1600);
  }
}

// After the game's page moves: up only over the Scoreboard, down only from
// its own page and only when nobody picked it.
static void test_after_game_move() {
  CHECK(after_game_move(true, true, false, false) == AfterMove::UP);
  CHECK(after_game_move(true, false, false, false) == AfterMove::NONE);  // a page somebody picked stays
  CHECK(after_game_move(true, false, true, true) == AfterMove::NONE);    // already up
  CHECK(after_game_move(false, false, true, false) == AfterMove::DOWN);
  CHECK(after_game_move(false, false, true, true) == AfterMove::NONE);   // picked under Showing: stays
  CHECK(after_game_move(false, true, false, false) == AfterMove::NONE);
  CHECK(after_game_move(false, false, false, false) == AfterMove::NONE);  // another page up
}

// The night schedule's own turns of the light (night_light_step): the
// goodnight, off after its 8 seconds, and on again only what it turned off.
static void test_night_light() {
  using Do = NightLightDo;
  const uint32_t t = 5000;
  NightLight l;
  CHECK(night_light_step(l, Night::DAY, true, true, t) == Do::NONE);
  CHECK(night_light_step(l, Night::DARK, true, true, t) == Do::BYE);
  CHECK(l.bye_ms != 0 && !l.off);
  CHECK(night_light_step(l, Night::DARK, true, true, t + 7999) == Do::NONE);
  CHECK(l.bye_ms != 0);
  CHECK(night_light_step(l, Night::DARK, true, true, t + 8000) == Do::OFF);
  CHECK(l.bye_ms == 0 && l.off);
  CHECK(night_light_step(l, Night::DARK, false, true, t + 18000) == Do::NONE);
  CHECK(l.off);  // still the schedule's to switch back on
  CHECK(night_light_step(l, Night::DAY, false, true, t + 28000) == Do::ON);
  CHECK(!l.off);
  CHECK(night_light_step(l, Night::DAY, true, true, t + 38000) == Do::NONE);

  // The clock's millis at 0 or wrapping doesn't lose the goodnight.
  NightLight z;
  CHECK(night_light_step(z, Night::DARK, true, true, 0) == Do::BYE && z.bye_ms != 0);
  NightLight w;
  CHECK(night_light_step(w, Night::DARK, true, true, 0xFFFFFF00u) == Do::BYE);
  CHECK(night_light_step(w, Night::DARK, true, true, 0xFFFFFF00u + 7999u) == Do::NONE);
  CHECK(night_light_step(w, Night::DARK, true, true, 0xFFFFFF00u + 8000u) == Do::OFF);

  // A start inside the hours: no goodnight.
  NightLight b;
  CHECK(night_light_step(b, Night::DARK, true, false, t) == Do::OFF && b.off);

  // Turned off by somebody before the hours, or while the goodnight is up:
  // off in the morning too.
  NightLight o;
  CHECK(night_light_step(o, Night::DARK, false, true, t) == Do::NONE && !o.off);
  CHECK(night_light_step(o, Night::DAY, false, true, t) == Do::NONE);
  NightLight q;
  CHECK(night_light_step(q, Night::DARK, true, true, t) == Do::BYE);
  CHECK(night_light_step(q, Night::DARK, false, true, t + 3000) == Do::NONE && q.bye_ms == 0 && !q.off);
  CHECK(night_light_step(q, Night::DAY, false, true, t) == Do::NONE);

  // A press, or a game going live, while the goodnight is up: it stays on.
  NightLight g;
  CHECK(night_light_step(g, Night::DARK, true, true, t) == Do::BYE);
  CHECK(night_light_step(g, Night::SKIPPED, true, true, t + 3000) == Do::NONE && g.bye_ms == 0 && !g.off);

  // Screen at night switched to On in the night: lit again, at that level.
  NightLight d;
  d.off = true;
  CHECK(night_light_step(d, Night::DIM, false, true, t) == Do::ON && !d.off);

  // Somebody turned it on first (Home Assistant): nothing left to switch on.
  NightLight h;
  h.off = true;
  CHECK(night_light_step(h, Night::SKIPPED, true, true, t) == Do::NONE && !h.off);
}

// The wake and After the game on a panel the schedule has off.
// A restart in the night that lost the clock: the light stays as it was until
// the time is back, but not for good, and never in setup.
static void test_night_wait_clock() {
  CHECK(night_wait_clock(true, false, false, 3000));
  CHECK(night_wait_clock(true, false, false, 119999));
  CHECK(!night_wait_clock(true, false, false, 120000));
  CHECK(!night_wait_clock(true, true, false, 3000));
  CHECK(!night_wait_clock(true, false, true, 3000));
  CHECK(!night_wait_clock(false, false, false, 3000));
}

// A panel that restarted in a night from 10 PM to 7 AM, Screen at night off,
// looked at as night_tick_ does. kept: how RTC memory has the light.
struct LostClock {
  NightPrefs p = night_defaults();
  NightBoot boot;
  NightLight light;
  bool on{false};     // the panel's light
  bool seen{false};   // a look had the time
  bool skipped{false};
  bool asleep{false};
  bool in_setup{false};

  explicit LostClock(NightKept kept) {
    this->p.on = 1;
    this->p.start = 22 * 60;
    this->p.end = 7 * 60;
    this->p.screen_off = 1;
    this->boot.kept = kept;
    this->light.off = kept == NightKept::OURS;
  }
  // up_s: seconds since the start. minute: the time of day, -1 while it
  // isn't known. Returns the light.
  bool look(uint32_t up_s, int minute) {
    const bool valid = minute >= 0;
    const uint32_t ms = up_s * 1000;
    if (night_wait_clock(this->boot.kept != NightKept::NONE && !this->boot.moved, valid, this->in_setup, ms))
      return this->on;
    Night next = night_state(this->p, valid, minute, false, this->skipped);
    if (valid && this->boot.taken_ms != 0) {
      this->skipped = night_boot_skips(this->p, next, minute, at_minute(minute), (ms - this->boot.taken_ms) / 1000,
                                       no_offset);
      this->boot.taken_ms = 0;
      next = night_state(this->p, valid, minute, false, this->skipped);
    }
    const NightLightDo kept = night_boot_step(this->boot, next, valid, this->in_setup, this->asleep);
    if (kept != NightLightDo::NONE)
      this->on = kept == NightLightDo::ON;
    const bool say_bye = this->seen;
    this->seen = this->seen || valid;
    const NightLightDo todo = night_light_step(this->light, next, this->on, say_bye, ms);
    if (todo == NightLightDo::ON || todo == NightLightDo::OFF)
      this->on = todo == NightLightDo::ON;
    return this->on;
  }
  void hand(uint32_t up_s, bool turn_on) {
    this->on = turn_on;
    night_boot_hand(this->boot, turn_on, up_s * 1000);
    if (turn_on)
      this->light.off = false;
  }
};

static const int k2am = 2 * 60, k7am = 7 * 60, k9am = 9 * 60;

// The time takes three minutes: the panel lights after two, and once the time
// is back it is as it was, and so is the morning.
static void test_night_late_clock() {
  LostClock theirs(NightKept::THEIRS);
  CHECK(!theirs.look(1, -1) && !theirs.look(119, -1));
  CHECK(theirs.look(120, -1) && theirs.look(170, -1));
  CHECK(theirs.boot.kept == NightKept::THEIRS);  // another restart now still knows
  CHECK(!theirs.look(180, k2am));
  CHECK(!theirs.light.off);  // not the schedule's
  CHECK(!theirs.look(190, k2am) && !theirs.look(18000, k7am) && !theirs.look(18010, k7am));

  LostClock ours(NightKept::OURS);
  CHECK(!ours.look(119, -1) && ours.look(120, -1));
  CHECK(ours.boot.kept == NightKept::OURS);
  CHECK(!ours.look(180, k2am) && ours.light.off);
  CHECK(!ours.look(190, k2am) && ours.look(18000, k7am));

  // The night is over by the time it is known: lit, as after any restart
  LostClock morning(NightKept::THEIRS);
  CHECK(morning.look(120, -1) && morning.look(180, k9am) && morning.look(190, k9am));
  // Known within the two minutes: never lit, and the same morning
  LostClock soon(NightKept::THEIRS);
  CHECK(!soon.look(1, -1) && !soon.look(6, k2am) && !soon.look(18000, k7am));
  LostClock soon_ours(NightKept::OURS);
  CHECK(!soon_ours.look(1, -1) && !soon_ours.look(6, k2am) && soon_ours.look(18000, k7am));
  // A night that only dims: off by hand is off there too
  LostClock dim(NightKept::THEIRS);
  dim.p.screen_off = 0;
  CHECK(dim.look(120, -1) && !dim.look(180, k2am) && !dim.look(18000, k7am));
  // After the game turned it off: no time is no reason to light it
  LostClock asleep(NightKept::THEIRS);
  asleep.asleep = true;
  CHECK(!asleep.look(120, -1) && !asleep.look(180, k2am) && !asleep.look(18000, k7am));
  // Reset Wi-Fi in the night: setup lights it at once, and the schedule has
  // it from there, as at any start in the hours
  LostClock setup(NightKept::THEIRS);
  setup.in_setup = true;
  CHECK(setup.look(1, -1));
  setup.in_setup = false;
  CHECK(setup.look(170, -1) && !setup.look(180, k2am) && setup.look(18000, k7am));
}

// Somebody turns the light on or off before the time is back.
static void test_night_hand_before_clock() {
  for (NightKept kept : {NightKept::OURS, NightKept::THEIRS}) {
    LostClock early(kept);  // in the first seconds
    early.look(1, -1);
    early.hand(3, true);
    CHECK(early.boot.kept == NightKept::NONE);
    CHECK(early.look(4, -1) && early.look(6, k2am) && early.look(66, k2am + 1) && early.look(18000, k7am));
    CHECK(early.skipped);

    // Off by hand after the wait lit it: off, and not the schedule's
    LostClock off(kept);
    CHECK(off.look(120, -1));
    off.hand(130, false);
    CHECK(off.boot.kept == NightKept::THEIRS);
    CHECK(!off.look(140, -1) && !off.look(180, k2am) && !off.look(18000, k7am));

    // On, then off again: off
    LostClock both(kept);
    both.look(1, -1);
    both.hand(3, true);
    both.hand(4, false);
    CHECK(!both.look(125, -1) && !both.look(180, k2am) && !both.skipped && !both.look(18000, k7am));
    // and off when the night is over by then, since a hand did it
    LostClock day(kept);
    CHECK(day.look(120, -1));
    day.hand(130, false);
    CHECK(!day.look(180, k9am));
  }
  // On at 8 PM with the time back at 10:05 PM: that night had not begun
  LostClock evening(NightKept::NONE);
  evening.hand(60, true);
  CHECK(!evening.look(60 + 125 * 60, 22 * 60 + 5) && !evening.skipped);
  // On at 10:03, the time back at 10:05
  LostClock tonight(NightKept::NONE);
  tonight.hand(60, true);
  CHECK(tonight.look(60 + 2 * 60, 22 * 60 + 5) && tonight.skipped);
  // On at 11 PM, the time back at 1 AM, across midnight
  LostClock midnight(NightKept::NONE);
  midnight.hand(60, true);
  CHECK(midnight.look(60 + 120 * 60, 60) && midnight.skipped);
  // To the second: on at 9:59:50, the time back at 10:00:05
  NightPrefs p = evening.p;
  CHECK(!night_boot_skips(p, Night::DARK, 22 * 60, at_minute(22 * 60) + 5, 15, no_offset));
  CHECK(night_boot_skips(p, Night::DARK, 22 * 60, at_minute(22 * 60) + 5, 5, no_offset));
  // Nothing to skip in a game or in the day
  CHECK(!night_boot_skips(p, Night::GAME, k2am, at_minute(k2am), 5, no_offset));
  CHECK(!night_boot_skips(p, Night::DAY, k9am, at_minute(k9am), 5, no_offset));
  // Hours from 1 AM on the night the clocks go back, the time back at the
  // second 1:20: on at the first 1:30 counts, on at 12:59 doesn't.
  p.start = 60;
  const int64_t second_120 = kMidnight + 6 * 3600 + 20 * 60;
  CHECK(night_boot_skips(p, Night::DARK, 80, second_120, 50 * 60, fall_back));
  CHECK(!night_boot_skips(p, Night::DARK, 80, second_120, 81 * 60, fall_back));

  // An off sent to a panel that is dark already changes nothing
  LostClock again(NightKept::OURS);
  again.look(1, -1);
  again.hand(3, false);
  CHECK(!again.look(10, -1) && !again.look(119, -1) && !again.look(125, k2am) && again.look(18000, k7am));
  // In setup a light turned off by hand stays off
  LostClock setup(NightKept::NONE);
  setup.in_setup = true;
  setup.on = true;
  setup.look(1, -1);
  setup.hand(5, false);
  setup.hand(6, true);
  setup.hand(7, false);
  CHECK(!setup.look(10, -1) && !setup.look(20, -1));
  // A start at 0 ms still counts as a turn on
  NightBoot b;
  night_boot_hand(b, true, 0);
  CHECK(b.taken_ms != 0);
}

static void test_wake_light() {
  WakeState s;
  NightLight l;
  CHECK(wake_light(WakeStep::WAKE, s, l, false, false) == WakeLight::ON && !l.off);
  CHECK(wake_light(WakeStep::WAKE, s, l, true, false) == WakeLight::NONE && !l.off);
  // Off by hand in a dark night: the schedule has it from here, still dark
  CHECK(wake_light(WakeStep::WAKE, s, l, false, true) == WakeLight::NONE && l.off);
  // Already the schedule's
  CHECK(wake_light(WakeStep::WAKE, s, l, false, true) == WakeLight::NONE && l.off);
  // Turn off after the game takes it from the schedule: off in the morning
  s.asleep = true;
  CHECK(wake_light(WakeStep::SLEEP, s, l, false, true) == WakeLight::NONE && !l.off && s.asleep);
  // Off by hand: no sleep to undo later
  CHECK(wake_light(WakeStep::SLEEP, s, l, false, true) == WakeLight::NONE && !s.asleep);
  s.asleep = true;
  CHECK(wake_light(WakeStep::SLEEP, s, l, true, false) == WakeLight::OFF && s.asleep);
  CHECK(wake_light(WakeStep::NONE, s, l, true, false) == WakeLight::NONE);
}

// 8 PM to noon with nothing on, the night schedule dark from 10 PM to 7 AM.
// off_at and on_at: minutes somebody turns the panel off or on, -1 for never.
static Panel quiet_night(const char *walk, int off_at, int on_at, std::vector<Stretch> plan) {
  Panel p;
  p.wake.on = 0;
  p.night.on = 1;
  p.night.start = 22 * 60;
  p.night.screen_off = 1;
  Expect e{walk, std::move(plan)};
  for (int m = 20 * 60; m < 36 * 60; m++) {
    if (m == off_at)
      p.power(false);
    if (m == on_at)
      p.power(true);
    WakeFacts f;
    f.favorites = true;
    e.check(m, p.tick(m, f, League::NFL, League::NFL));
  }
  return p;
}

static void test_quiet_nights() {
  using Turns = std::vector<std::pair<int, NightLightDo>>;
  const int start = 22 * 60, end = 31 * 60;
  Panel p = quiet_night("a night", -1, -1, {{start, kBetween}, {end, kDark}, {36 * 60, kBetween}});
  CHECK((p.turns == Turns{{start, NightLightDo::BYE}, {start, NightLightDo::OFF}, {end, NightLightDo::ON}}));
  // Off by hand at 9 PM: no goodnight, and still off after 7 AM
  p = quiet_night("off by hand", 21 * 60, -1, {{21 * 60, kBetween}, {36 * 60, kOff}});
  CHECK(p.turns.empty());
  // On at 1 AM from Home Assistant: lit to the morning, and the schedule
  // does nothing more that night
  p = quiet_night("on mid-night", -1, 25 * 60, {{start, kBetween}, {25 * 60, kDark}, {36 * 60, kBetween}});
  CHECK(p.turns.size() == 2);
  // On at 1 AM and off again at 2: a plain off
  p = quiet_night("on, then off", 26 * 60, 25 * 60,
                  {{start, kBetween}, {25 * 60, kDark}, {26 * 60, kBetween}, {36 * 60, kOff}});
  CHECK(p.turns.size() == 2);
}

// Whether a reset button's press (firmware/gameday-common.yaml) forgets that
// the panel was dark in the same step as its restart: the checks every 10
// seconds would save it again in between.
static bool press_forgets_dark(const std::string &yaml, const char *id, const char *restart) {
  const size_t button = yaml.find(std::string("\n    id: ") + id + "\n");
  CHECK(button != std::string::npos);
  if (button == std::string::npos)
    return false;
  const size_t at = yaml.find(restart, button);
  CHECK(at != std::string::npos);
  if (at == std::string::npos)
    return false;
  const size_t step = yaml.rfind("- lambda:", at);
  return step > button && yaml.find("gameday::GamedayComponent::forget_dark();", step) < at;
}

// Reset Wi-Fi or Factory Reset from the app, the device page or Home
// Assistant (all three press these buttons) with After the game on Turn off,
// 20 and 40 minutes after a final that stays up for 30: the panel is about to
// go off, or is off. Both restart it into setup, where it knows the time but
// reads no games, and its screen has to be lit all along.
static void test_reset_lights_setup() {
  std::stringstream yaml;
  yaml << std::ifstream("../firmware/gameday-common.yaml", std::ios::binary).rdbuf();
  const struct {
    const char *what, *id, *restart;
    bool keeps_settings;
  } resets[] = {{"Reset Wi-Fi", "reset_wifi", "App.safe_reboot();", true},
                {"Factory Reset", "factory_reset_btn", "id(gd_panels).factory_reset();", false}};
  const int kick = 12 * 60, final = 15 * 60;
  for (const auto &r : resets) {
    const bool forgets = press_forgets_dark(yaml.str(), r.id, r.restart);
    CHECK(forgets);
    for (int after : {20, 40}) {
      Panel p;
      p.wake.on = 1;
      p.wake.after = (uint8_t) After::OFF;
      const int reset = final + after;
      for (int m = kick; m < reset; m++) {
        WakeFacts f;
        f.favorites = true;
        f.fav_in = f.board_in = m < final;
        p.tick(m, f, League::NFL, League::NFL);
      }
      CHECK(p.power_on == (after < 30));
      // The restart keeps what the panel was doing unless the press forgot it
      Panel setup;
      if (r.keeps_settings)
        setup.wake = p.wake;
      if (!forgets)
        setup.state = p.state;
      setup.power_on = !setup.state.asleep;  // asleep_at_boot()
      int dark = 0;
      for (int m = reset; m < reset + 25; m++) {  // the longest setup stays open
        WakeFacts f;
        f.favorites = true;
        setup.tick(m, f, League::NFL, League::NFL);
        dark += setup.power_on ? 0 : 1;
      }
      if (dark != 0)
        printf("%s %d minutes after the final: the setup screen is dark for %d of 25 minutes\n", r.what, after, dark);
      CHECK(dark == 0);
    }
  }
}

// ---- Over the panel's own restart (kept_rtc.h) ----------------------------------

// The RTC memory and what setup() reads out of it. The memory starts as a
// power cut leaves it: random.
struct Kept {
  NightRtc night;
  WakeRtc wake;
  int64_t skip{0};
  NightLight light;
  NightBoot boot;
  WakeState state;
  bool wake_read{false};
  bool dark{false};  // asleep_at_boot(): the light stays off

  Kept() {
    memset(&this->night, 0xA5, sizeof(this->night));
    memset(&this->wake, 0xA5, sizeof(this->wake));
  }
  // on_boot, then setup()
  void start(int reason) {
    this->light = {};
    this->boot = {};
    this->state = {};
    rtc_after_start(this->night, this->wake, reason);
    this->dark = rtc_asleep(this->night, this->wake);
    rtc_after_start(this->night, this->wake, reason);
    this->skip = rtc_skip(this->night);
    rtc_load_light(this->night, this->light, this->boot);
    this->wake_read = rtc_load_wake(this->wake, this->state);
  }
};

static void test_kept_over_restart() {
  Kept k;
  k.start(kResetPowerOn);
  CHECK(!k.dark && k.skip == 0 && !k.light.off && k.boot.kept == NightKept::NONE && k.boot.taken_ms == 0 && !k.wake_read);
  // Random memory with no power cut seen: the marks catch it
  Kept noise;
  noise.start(kResetSoftware);
  CHECK(!noise.dark && noise.skip == 0 && !noise.light.off && noise.boot.kept == NightKept::NONE && !noise.wake_read);

  // A night skipped until 7 AM, and a panel After the game turned off
  const int64_t seven = 1798203600;
  WakeState s;
  s.woke_for = 1798160400;
  s.ended_at = 1798171200;
  s.linger_s = 1800;
  s.was_live = false;
  s.asleep = true;
  s.held = true;
  s.lit = true;
  auto fill = [&](Kept &p) {
    p.start(kResetPowerOn);
    rtc_save_skip(p.night, seven);
    rtc_save_wake(p.wake, s);
  };
  // The update, a crash, a watchdog, a brownout, a USB flash
  for (int reason : {kResetSoftware, kResetPanic, kResetTaskWdt, kResetBrownout, kResetUsb}) {
    Kept p;
    fill(p);
    for (int again = 0; again < 2; again++) {
      p.start(reason);
      CHECK(p.dark && p.skip == seven && p.wake_read);
      CHECK(p.state.woke_for == s.woke_for && p.state.ended_at == s.ended_at && p.state.linger_s == 1800);
      CHECK(!p.state.was_live && p.state.asleep && p.state.held && p.state.lit);
    }
  }
  // A power cut too short to scramble the memory, and the reset button
  for (int reason : {kResetPowerOn, kResetExternal}) {
    Kept p;
    fill(p);
    rtc_save_light(p.night, NightLight{0, true}, NightBoot{}, true);
    p.start(reason);
    CHECK(!p.dark && p.skip == 0 && !p.light.off && p.boot.kept == NightKept::NONE && !p.wake_read && !p.state.asleep);
    p.start(kResetSoftware);  // and nothing comes back at the restart after it
    CHECK(!p.dark && p.skip == 0 && !p.wake_read);
  }
  // The night schedule is back on: no skip is kept
  Kept back;
  fill(back);
  rtc_save_skip(back.night, 0);
  back.start(kResetSoftware);
  CHECK(back.skip == 0 && back.wake_read);
}

static void test_kept_night_light() {
  struct Row {
    const char *what;
    NightLight light;
    NightBoot boot;
    bool night_off;
    bool dark;       // at the next start
    bool ours;       // the schedule lights it again
    NightKept kept;
    bool taken;
  };
  const Row rows[] = {
      {"lit, by day or by night", {0, false}, {}, false, false, false, NightKept::NONE, false},
      {"the schedule's", {0, true}, {}, true, true, true, NightKept::OURS, false},
      {"switched off by hand in the night", {0, false}, {}, true, true, false, NightKept::THEIRS, false},
      {"two restarts before the time is known", {0, false}, {NightKept::OURS, false, 0}, false, true, true,
       NightKept::OURS, false},
      {"and off by hand", {0, false}, {NightKept::THEIRS, false, 0}, false, true, false, NightKept::THEIRS, false},
      {"switched on before the time is known", {0, false}, {NightKept::NONE, false, 5000}, false, false, false,
       NightKept::NONE, true},
  };
  for (const Row &r : rows) {
    Kept p;
    p.start(kResetPowerOn);
    rtc_save_light(p.night, r.light, r.boot, r.night_off);
    p.start(kResetSoftware);
    if (p.dark != r.dark || p.light.off != r.ours || p.boot.kept != r.kept || (p.boot.taken_ms != 0) != r.taken)
      printf("%s: dark %d, ours %d, kept %d, taken %u\n", r.what, p.dark, p.light.off, (int) p.boot.kept,
             (unsigned) p.boot.taken_ms);
    CHECK(p.dark == r.dark);
    CHECK(p.light.off == r.ours);
    CHECK(p.boot.kept == r.kept);
    CHECK((p.boot.taken_ms != 0) == r.taken);
  }
}

// An update reads what the version before it left: the bytes as releases
// wrote them, by hand.
static void test_kept_from_older_firmware() {
  uint8_t bytes[24] = {};
  const int64_t woke_for = 1798160400;
  memcpy(bytes, &woke_for, 8);
  bytes[16] = 0x08, bytes[17] = 0x07;  // 1800 s
  bytes[21] = bytes[22] = bytes[23] = 1;
  struct Row {
    uint32_t mark;
    bool read, held, lit;
  };
  // "WAK1" had neither held nor lit, "WAK2" no lit: whatever was in those
  // bytes is not an answer. "WAK4" is a version this one doesn't know.
  const Row rows[] = {{0x57414B31, true, false, false},
                      {0x57414B32, true, true, false},
                      {0x57414B33, true, true, true},
                      {0x57414B34, false, false, false}};
  for (const Row &r : rows) {
    Kept p;
    p.start(kResetPowerOn);
    p.wake.mark = r.mark;
    memcpy(p.wake.state, bytes, sizeof(bytes));
    p.start(kResetSoftware);
    CHECK(p.wake_read == r.read && p.dark == r.read);
    CHECK(p.state.asleep == r.read && p.state.held == r.held && p.state.lit == r.lit);
    CHECK(p.state.woke_for == (r.read ? woke_for : 0) && p.state.linger_s == (r.read ? 1800u : 0u));
  }
  CHECK(sizeof(bytes) == sizeof(WakeState));

  // The night's record: the mark, the light, when the skip ends
  const int64_t seven = 1798203600;
  for (uint32_t light : {0x4E4C5431u, 0x4E4C5432u, 0x4E4C5433u}) {
    uint8_t night[16] = {};
    const uint32_t mark = 0x4E534B31;
    memcpy(night, &mark, 4);
    memcpy(night + 4, &light, 4);
    memcpy(night + 8, &seven, 8);
    Kept p;
    p.start(kResetPowerOn);
    memcpy(&p.night, night, sizeof(night));
    p.start(kResetSoftware);
    CHECK(p.skip == seven);
    CHECK(p.dark == (light != 0x4E4C5433u) && p.light.off == (light == 0x4E4C5431u));
    CHECK((p.boot.kept == NightKept::THEIRS) == (light == 0x4E4C5432u) && (p.boot.taken_ms != 0) == (light == 0x4E4C5433u));
  }
}

// Reset Wi-Fi and a factory reset light the panel for setup, and leave a
// skipped night and a panel somebody switched on as they are.
static void test_kept_forget_dark() {
  Kept p;
  p.start(kResetPowerOn);
  WakeState s;
  s.asleep = true;
  rtc_save_wake(p.wake, s);
  rtc_save_light(p.night, NightLight{0, true}, NightBoot{}, true);
  rtc_save_skip(p.night, 1798203600);
  rtc_forget_dark(p.night, p.wake);
  p.start(kResetSoftware);
  CHECK(!p.dark && !p.light.off && !p.state.asleep && p.skip == 1798203600);
  rtc_save_light(p.night, NightLight{}, NightBoot{NightKept::NONE, false, 1}, false);
  rtc_forget_dark(p.night, p.wake);
  p.start(kResetSoftware);
  CHECK(!p.dark && p.boot.taken_ms != 0);
}

int main() {
  test_kept_over_restart();
  test_kept_night_light();
  test_kept_from_older_firmware();
  test_kept_forget_dark();
  test_night_light();
  test_wake_light();
  test_night_wait_clock();
  test_night_late_clock();
  test_night_hand_before_clock();
  test_quiet_nights();
  test_take_over();
  test_after_game_move();
  test_take_over_after_game();
  test_facts();
  test_favorites_day();
  test_live_games_night();
  test_favorites_night_clock();
  test_reset_lights_setup();
  printf("%d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
