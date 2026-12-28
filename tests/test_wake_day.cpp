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

#include "auto_update.h"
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

static constexpr uint8_t kF1 = 1;  // a sport's bit (live_sports.h)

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
static const char *const kDim = "awake: at the night brightness";

struct Stretch {
  int until;  // the first minute after it
  const char *what;
};

struct Panel {
  WakePrefs wake = wake_defaults();
  NightPrefs night = night_defaults();
  WakeState state;
  SportEvents seen;
  NightLight light;     // what the night schedule did with the panel's light
  bool power_on{true};  // the light is on
  bool night_dark{false};
  bool has_team{true};  // a favorite team is picked
  std::vector<std::pair<int, NightLightDo>> turns;  // what the schedule did with the light, and when
  League last_live{League::NFL};  // the league of the owner's last live game, for its linger
  std::vector<std::pair<int, WakeStep>> steps;

  // One tick, as wake_tick_ and night_tick_ run it. kick_league is the
  // league of the game kick is for.
  const char *tick(int m, WakeFacts f, League kick_league, League live_league) {
    f.clock_valid = true;
    f.now = at_minute(m);
    f.minute = m % 1440;
    f.has_team = this->has_team;
    f.power_on = this->power_on || this->light.off;
    f.standby = !this->power_on;
    WakeInputs in = wake_inputs(f);
    if (in.owner_live)
      this->last_live = live_league;
    in.linger_s = linger_of(this->last_live);
    in.kick_linger_s = linger_of(kick_league);
    wake_next_event(this->state, this->seen, in.sport);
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
      {24 * 60 + 95, kDark},          // the night goes dark mid-game, through the final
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

// Live games through a dimmed night's hours, with favorite #1 an NHL team and
// Favorites take over knowing its next start from the scan. After the game
// on Turn off, the night schedule from 11 PM to 7 AM.
//  8 PM  somebody else's game on the board, to 9 PM, when the owner turns
//        the panel off
// 10:45  another game of somebody else's starts
// 11:15  the wake turns the panel on for the owner's 11:30 game: dimmed, since
//        nothing of the owner's is on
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

  Expect e{"Live games, dimmed night", {
      {21 * 60, kOther},
      {23 * 60 + 15, kOff},
      {23 * 60 + 30, kNear},       // woken in the night hours: dimmed until the game is on
      {25 * 60, kNightGame},       // the scan's game, then the board's, then the Clock picked
      {25 * 60 + 30, kFinal},      // the final with the Clock up: the night setting is back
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

// People keep score of their own game on a lit panel from before a 1 PM NFL
// kickoff until 45 minutes after its 4 PM final. After the game's Turn off
// waits for them, then for the time a final stays up. A game kept while no
// game of the owner's is on turns nothing off.
static void test_keep_score_over_a_game() {
  const int kick = 13 * 60, final = 16 * 60, kept_from = 12 * 60, kept_until = 16 * 60 + 45;
  for (bool game : {true, false}) {
    Panel p;
    p.wake.on = 1;
    p.wake.after = (uint8_t) After::OFF;
    for (int m = 11 * 60; m < 20 * 60; m++) {
      WakeFacts f;
      f.favorites = true;
      f.keep = m >= kept_from && m < kept_until;
      if (game) {
        f.board_in = f.board_owner = m >= kick && m < final;
        if (m < kick)
          f.kick = at_minute(kick);
      }
      p.tick(m, f, League::NFL, League::NFL);
      if (m < kept_until + 30)
        CHECK(p.power_on);
    }
    CHECK(p.power_on != game);
    if (game)
      CHECK(same_steps(p.steps, {{kept_until + 30, WakeStep::SLEEP}}));
    else
      CHECK(p.steps.empty());
  }
}

// People keep score of their own game from 10 PM to 12:30 AM, with a screen-off
// night from 11 PM to 7 AM: the panel stays lit until they are done, then goes
// dark for the rest of the night.
static void test_keep_score_dark_night() {
  Panel p;
  p.night.on = 1;
  p.night.screen_off = 1;
  for (int m = 21 * 60; m < 32 * 60; m++) {
    WakeFacts f;
    f.favorites = true;
    f.keep = p.power_on && m >= 22 * 60 && m < 24 * 60 + 30;
    p.tick(m, f, League::NFL, League::NFL);
    CHECK(p.power_on == (m < 24 * 60 + 30 || m >= 31 * 60));
  }
}

// Live games in a screen-off night, 11 PM to 7 AM, with After the game on Turn
// off: once dark, the panel reads only what showing.h allows. The board starts
// on `other` (somebody else's game, until minute other_final, 0 for none) or on
// the owner's game, 10:30 PM to 1:05 AM, which the last scan had on either way.
// Returns the minutes of the dark scans.
static std::vector<int> live_games_dark(int other_final, Expect e, bool &lit_at_8) {
  const int kick = 22 * 60 + 30, final = 25 * 60 + 5;
  Panel p;
  p.wake.after = (uint8_t) After::OFF;
  p.night.on = 1;
  p.night.screen_off = 1;
  std::vector<int> scans;
  bool on_other = other_final > 0, fallback = false, scan_owner = false;
  bool board_in = true;  // the board's game at its last read
  int read = 0;          // the last read that wasn't the live game's own
  for (int m = 22 * 60; m <= 32 * 60; m++) {
    const bool owner_on = m >= kick && m < final;
    const bool dark = !p.power_on;
    if (!dark)
      read = m;
    // The board's game, once a minute while it was live at the last read
    if (board_in)
      board_in = on_other ? m < other_final : owner_on || m < kick;
    else if (dark && night_dark_read_due(p.state.was_live, board_in, (uint32_t) (m - read) * 60000)) {
      read = m;
      if (!on_other && owner_on) {
        board_in = true;  // the game the scan moved to
      } else {
        scans.push_back(m);
        scan_owner = owner_on;
        fallback = !owner_on;
        on_other = false;
      }
    }
    if (m == kick)
      scan_owner = true;
    WakeFacts f;
    f.live = true;
    f.live_fallback = fallback;
    f.board_in = board_in;
    f.board_owner = !on_other;
    f.scan_board = scan_owner && !on_other;
    f.scan_other = scan_owner && on_other;
    e.check(m, p.tick(m, f, League::NHL, League::NHL));
  }
  lit_at_8 = p.power_on;
  return scans;
}

static void test_live_games_dark_night() {
  bool lit = true;
  // The owner's game on the board: one scan after its final is read, Turn off
  // half an hour later, and the panel stays off at 7 AM.
  std::vector<int> scans = live_games_dark(0, {"Live games, screen-off night", {
      {23 * 60, kGame},
      {25 * 60 + 36, kDark},
      {33 * 60, kAsleep},
  }}, lit);
  CHECK((scans == std::vector<int>{25 * 60 + 6}));
  CHECK(!lit);
  // Somebody else's on the board to 12:30 AM: that scan moves to the owner's
  // game, and one after its final finds nothing.
  scans = live_games_dark(24 * 60 + 30, {"Live games, screen-off night, another game first", {
      {22 * 60 + 30, kOther},
      {23 * 60, kGame},
      {25 * 60 + 36, kDark},
      {33 * 60, kAsleep},
  }}, lit);
  CHECK((scans == std::vector<int>{24 * 60 + 31, 25 * 60 + 6}));
  CHECK(!lit);
  // Somebody else's outlasts the owner's: the scan comes when it ends.
  scans = live_games_dark(26 * 60, {"Live games, screen-off night, another game last", {
      {22 * 60 + 30, kOther},
      {23 * 60, kGame},
      {26 * 60 + 31, kDark},
      {33 * 60, kAsleep},
  }}, lit);
  CHECK((scans == std::vector<int>{26 * 60 + 1}));
  CHECK(!lit);
}

// A 10:30 PM NHL game of a favorite's, read final at 1:05 AM, with the night
// schedule from 11 PM to 7 AM and After the game on Turn off. The panel starts
// off and the wake turns it on. clock_from: when the owner picks the Clock,
// on_at: when they turn the dark panel on, -1 for never.
static Panel late_game(bool screen_off, int clock_from, int on_at, Expect e) {
  const int kick = 22 * 60 + 30, final = 25 * 60 + 5;
  Panel p;
  p.wake.on = 1;
  p.wake.after = (uint8_t) After::OFF;
  p.night.on = 1;
  p.night.screen_off = screen_off;
  p.power(false);
  for (int m = 22 * 60; m < 27 * 60; m++) {
    if (m == on_at)
      p.power(true);
    WakeFacts f;
    f.favorites = true;
    f.showing = clock_from >= 0 && m >= clock_from ? Showing::PICKED : Showing::BOARD;
    if (m >= kick && m < final) {
      // The board's live favorite, read once a minute on the Clock and dark too
      f.fav_in = true;
      f.board_in = true;
    }
    if (m < kick)
      f.kick = at_minute(kick);
    e.check(m, p.tick(m, f, League::NHL, League::NHL));
  }
  return p;
}

static void test_late_game() {
  using Turns = std::vector<std::pair<int, NightLightDo>>;
  using Steps = std::vector<std::pair<int, WakeStep>>;
  const Steps steps{{22 * 60 + 15, WakeStep::WAKE}, {25 * 60 + 35, WakeStep::SLEEP}};
  // Dimmed: like Live games, the Clock picked at 12:15 AM keeps the normal
  // brightness until the final, and the night setting comes back with it up.
  Panel p = late_game(false, 24 * 60 + 15, -1, {"late game, dimmed night, Clock picked", {
      {22 * 60 + 15, kOff},
      {22 * 60 + 30, kNear},
      {23 * 60, kGame},
      {25 * 60 + 5, kNightGame},
      {25 * 60 + 35, kFinal},
      {27 * 60, kAsleep},
  }});
  CHECK(same_steps(p.steps, steps));
  CHECK(p.turns.empty());
  // Screen off: dark from 11 PM with the game on, and Turn off after the final
  // has the light, so the morning leaves it off.
  p = late_game(true, -1, -1, {"late game, screen-off night", {
      {22 * 60 + 15, kOff},
      {22 * 60 + 30, kNear},
      {23 * 60, kGame},
      {25 * 60 + 35, kDark},
      {27 * 60, kAsleep},
  }});
  CHECK(same_steps(p.steps, steps));
  CHECK((p.turns == Turns{{23 * 60, NightLightDo::BYE}, {23 * 60, NightLightDo::OFF}}));
  // Turned on at midnight: the rest of the game, then Turn off as in the day
  p = late_game(true, -1, 24 * 60, {"late game, screen-off night, turned on", {
      {22 * 60 + 15, kOff},
      {22 * 60 + 30, kNear},
      {23 * 60, kGame},
      {24 * 60, kDark},
      {25 * 60 + 5, kGame},
      {25 * 60 + 35, kFinal},
      {27 * 60, kAsleep},
  }});
  CHECK(same_steps(p.steps, steps));
}

// A screen-off night from 11 PM to 7 AM and a 2 h 30 min game of the owner's
// starting at any quarter hour from 8 PM to 8 AM: never lit inside the hours,
// and lit at 7 AM unless After the game turned it off. Both with the game read
// all night and with nothing read after the panel went dark.
static void test_dark_night_any_game() {
  for (bool wake : {false, true})
    for (After after : {After::SCOREBOARD, After::OFF})
      for (bool read : {false, true})
        for (int kick = 20 * 60; kick <= 32 * 60; kick += 15) {
          Panel p;
          p.wake.on = wake;
          p.wake.after = (uint8_t) after;
          p.night.on = 1;
          p.night.screen_off = 1;
          int lit = 0, dark = 0;
          for (int m = 19 * 60; m <= 31 * 60; m++) {
            WakeFacts f;
            f.favorites = true;
            const bool known = read || p.power_on || kick < 23 * 60;
            f.fav_in = f.board_in = known && m >= kick && m < kick + 150;
            if (m < kick || (!known && m < kick + 180))
              f.kick = at_minute(kick);
            p.tick(m, f, League::NHL, League::NHL);
            if (m >= 23 * 60 && m < 31 * 60)
              (p.power_on ? lit : dark)++;
          }
          CHECK(lit == 0);
          CHECK(dark == 8 * 60);
          CHECK(p.power_on != p.state.asleep);
          if (after == After::SCOREBOARD)
            CHECK(p.power_on);
        }
}

// What sport_up.cpp tells the wake about one sport the owner follows. It
// looks for it on a lit panel, and on a dark one only with Game-day wake on.
static SportsOn sport_at(const Panel &p, bool on, bool missed = false, bool picked = false) {
  SportsOn s;
  s.look = !picked && (p.power_on || (p.wake.on && !p.night_dark));
  if (!s.look || missed)
    return s;
  s.read = kF1;
  s.on = s.due = on ? kF1 : 0;
  return s;
}

// A Sunday with the owner's NFL game from noon to 3:10 PM, nothing else of
// theirs for a week, and a golfer, driver or fighter they follow on from
// sport_from to sport_to. The panel's page is walked with after_game_move, as
// pages/weather.yaml and the others do, and the sport goes up whenever the
// Scoreboard is up on a lit screen. A dark panel looks for one only with
// Game-day wake on (wake).
struct SundayLog {
  std::vector<std::pair<int, std::string>> screen;  // what came up, and when, from the final on
  std::vector<std::pair<int, WakeStep>> steps;
};
static SundayLog sunday(After after, int sport_from, int sport_to, int press_at = -1, int missed_at = -1,
                        int picked_at = -1, bool wake = false) {
  const int noon = 12 * 60, final = 15 * 60 + 10;
  Panel p;
  p.wake.on = wake;
  p.wake.after = (uint8_t) after;
  std::string page = "Scoreboard";
  SundayLog log;
  for (int m = noon; m < 21 * 60; m++) {
    WakeFacts f;
    f.clock_valid = true;
    f.favorites = true;
    f.fav_in = f.board_in = m < final;
    f.showing = page == "Scoreboard" ? Showing::BOARD : Showing::AUTO;
    f.kick = at_minute(noon + 7 * 1440);
    // The owner picks the Clock page: no sport is looked for from then on
    const bool picked = picked_at >= 0 && m >= picked_at;
    if (picked)
      f.showing = Showing::PICKED;
    // Four minutes of failed reads, during which the sport looks over
    const bool missed = missed_at >= 0 && m >= missed_at && m < missed_at + 4;
    f.sport = sport_at(p, m >= sport_from && m < sport_to, missed, picked);
    p.tick(m, f, League::NFL, League::NFL);
    f.now = at_minute(m);
    f.has_team = true;
    f.power_on = p.power_on;
    const WakeInputs in = wake_inputs(f);
    // A remote button for the Scoreboard (remote_show_)
    if (m == press_at && (page != "Scoreboard" || wake_page_waits(p.wake, p.state, in)))
      p.state.held = true;
    const bool between = wake_clock(p.wake, p.state, in) || wake_smart(p.wake, p.state, in) ||
                         wake_effects(p.wake, p.state, in) || wake_flights(p.wake, p.state, in) ||
                         wake_weather(p.wake, p.state, in);
    switch (after_game_move(between, page == "Scoreboard", page == "After", false)) {
      case AfterMove::UP:
        page = "After";
        break;
      case AfterMove::DOWN:
        page = "Scoreboard";
        break;
      case AfterMove::NONE:
        break;
    }
    const std::string up = !p.power_on ? "off" : page != "Scoreboard" ? page : f.sport.on != 0 ? "sport" : "board";
    if (m >= final && (log.screen.empty() || log.screen.back().second != up))
      log.screen.push_back({m, up});
  }
  log.steps = p.steps;
  return log;
}

static bool same_screen(const char *what, const std::vector<std::pair<int, std::string>> &got,
                        const std::vector<std::pair<int, std::string>> &want) {
  if (got == want)
    return true;
  printf("%s:\n", what);
  for (const auto &s : got)
    printf("  got  %s  %s\n", clock_text(s.first).c_str(), s.second.c_str());
  for (const auto &s : want)
    printf("  want %s  %s\n", clock_text(s.first).c_str(), s.second.c_str());
  return false;
}

// After the game waits for a race, golf round or bout that is on. The NFL's
// final lingers 30 minutes, to 3:40 PM.
static void test_after_game_sport() {
  const int final = 15 * 60 + 10, over = 15 * 60 + 40;
  const After pages[] = {After::CLOCK, After::SMART, After::EFFECTS, After::FLIGHTS, After::WEATHER};

  // On from 1 to 6 PM, past the final. Turn off waits, and five minutes more.
  // The walk goes a minute at a time and last sees it on at 5:59, so 6:04.
  SundayLog off = sunday(After::OFF, 13 * 60, 18 * 60);
  CHECK(same_screen("Turn off, a sport until 6 PM", off.screen,
                    {{final, "sport"}, {18 * 60, "board"}, {18 * 60 + 4, "off"}}));
  CHECK(same_steps(off.steps, {{18 * 60 + 4, WakeStep::SLEEP}}));
  // Each page waits too
  for (After a : pages)
    CHECK(same_screen(after_word((uint8_t) a), sunday(a, 13 * 60, 18 * 60).screen,
                      {{final, "sport"}, {18 * 60, "After"}}));
  // Over before the final has had its half hour: nothing changes
  CHECK(same_steps(sunday(After::OFF, 13 * 60, 15 * 60 + 20).steps, {{over, WakeStep::SLEEP}}));
  // Over 2 minutes before it has, last seen on at 3:37: the result still gets
  // its five
  CHECK(same_steps(sunday(After::OFF, 13 * 60, over - 2).steps, {{over + 2, WakeStep::SLEEP}}));
  // Reads that fail for four minutes in the middle don't turn it off
  CHECK(same_steps(sunday(After::OFF, 13 * 60, 18 * 60, -1, 17 * 60).steps, {{18 * 60 + 4, WakeStep::SLEEP}}));

  // Another page picked at 5 PM, mid-round: Turn off doesn't wait for a sport
  // nobody sees, as it doesn't wait for a page picked during the final
  CHECK(same_steps(sunday(After::OFF, 13 * 60, 18 * 60, -1, -1, 17 * 60).steps, {{17 * 60 + 4, WakeStep::SLEEP}}));

  // Starting at 5 PM: a page After the game put up gives the screen to it,
  // and comes back at 7, with Game-day wake on or off. A panel that went dark
  // stays dark with it off. With it on it comes on for the sport, and goes off
  // five minutes after it was last seen on, at 6:59.
  for (After a : pages)
    CHECK(same_screen(after_word((uint8_t) a), sunday(a, 17 * 60, 19 * 60).screen,
                      {{final, "board"}, {over, "After"}, {17 * 60, "sport"}, {19 * 60, "After"}}));
  CHECK(same_screen("Turn off, a sport from 5 PM", sunday(After::OFF, 17 * 60, 19 * 60).screen,
                    {{final, "board"}, {over, "off"}}));
  for (After a : pages)
    CHECK(same_screen(after_word((uint8_t) a), sunday(a, 17 * 60, 19 * 60, -1, -1, -1, true).screen,
                      {{final, "board"}, {over, "After"}, {17 * 60, "sport"}, {19 * 60, "After"}}));
  CHECK(same_screen("Turn off, wake on, a sport from 5 PM",
                    sunday(After::OFF, 17 * 60, 19 * 60, -1, -1, -1, true).screen,
                    {{final, "board"}, {over, "off"}, {17 * 60, "sport"}, {19 * 60, "board"}, {19 * 60 + 4, "off"}}));
  // Stay on the scoreboard: as before
  CHECK(same_screen("Stay on the scoreboard", sunday(After::SCOREBOARD, 17 * 60, 19 * 60).screen,
                    {{final, "board"}, {17 * 60, "sport"}, {19 * 60, "board"}}));

  // A remote button pressed during it: the page doesn't come up after it
  CHECK(same_screen("A remote press at 5:30 PM", sunday(After::WEATHER, 17 * 60, 19 * 60, 17 * 60 + 30).screen,
                    {{final, "board"}, {over, "After"}, {17 * 60, "sport"}, {19 * 60, "board"}}));

  // Games take over goes by the games alone: a Flights or Weather page it
  // took comes back once the final has been up a while, as before
  WakePrefs w = wake_defaults();
  w.after = (uint8_t) After::WEATHER;
  WakeState s;
  WakeInputs in;
  in.clock_valid = in.has_team = in.sport.look = true;
  in.sport.on = kF1;
  in.now = at_minute(over);
  CHECK(!take_game_time(w, s, in));
  CHECK(!wake_weather(w, s, in) && wake_page_waits(w, s, in));
  // Picking the Scoreboard while the owner's rotation plays ends that page
  // too, whether it waits for the race or would go up now
  CHECK(wake_page_due(w, s, in));
  in.sport.on = 0;
  CHECK(wake_page_due(w, s, in));
  s.held = true;
  CHECK(!wake_page_due(w, s, in) && !wake_weather(w, s, in));
  s.held = false;
  in.owner_live = true;
  CHECK(!wake_page_due(w, s, in));
  in.owner_live = false;
  for (After none : {After::SCOREBOARD, After::OFF}) {
    w.after = (uint8_t) none;
    CHECK(!wake_page_due(w, s, in));
  }
  w.after = (uint8_t) After::WEATHER;
  in.sport.on = kF1;
  // Somebody else's live game keeps that page away already
  in.others = true;
  CHECK(!wake_page_waits(w, s, in));
}

// A race, golf round or bout, 1 to 3 PM unless a test says otherwise, and no
// game of the owner's, on a panel that is dark or lit at noon.
struct RaceDay {
  bool team{true}, wake{true}, lit{false};
  After after{After::OFF};
  int off_at{-1};   // the owner turns the panel off by hand
  int page_at{-1};  // and has another page up for ten minutes
  int to{15 * 60};
  int keep_from{-1}, keep_to{-1};  // people keep score of a game of their own
  NightPrefs night = night_defaults();
};
static Panel race_day(const RaceDay &d) {
  Panel p;
  p.has_team = d.team;
  p.wake.on = d.wake;
  p.wake.after = (uint8_t) d.after;
  p.night = d.night;
  p.power_on = d.lit;
  for (int m = 12 * 60; m < 20 * 60; m++) {
    if (m == d.off_at)
      p.power_on = false;
    WakeFacts f;
    // With no team Favorite teams runs as Live games (no_team_default)
    f.favorites = d.team;
    f.live = !d.team;
    const bool picked = d.page_at >= 0 && m >= d.page_at && m < d.page_at + 10;
    if (picked)
      f.showing = Showing::PICKED;
    // Keep score lights a dark panel, and turns it off again after the game
    // (keep_tick_), which isn't somebody turning it off.
    if (m == d.keep_from)
      p.power_on = true;
    if (m == d.keep_to && !d.lit)
      p.power_on = false;
    f.keep = m >= d.keep_from && m < d.keep_to;
    f.sport = sport_at(p, m >= 13 * 60 && m < d.to, false, picked);
    p.tick(m, f, League::NFL, League::NFL);
  }
  return p;
}

static void test_sport_wake() {
  using Steps = std::vector<std::pair<int, WakeStep>>;
  const int on = 13 * 60, over = 15 * 60;
  // With a favorite team, or with only a driver, golfer or fighter followed
  for (bool team : {true, false}) {
    RaceDay d;
    d.team = team;
    CHECK(same_steps(race_day(d).steps, Steps{{on, WakeStep::WAKE}, {over + 4, WakeStep::SLEEP}}));
    // Game-day wake off: it stays dark
    d.wake = false;
    CHECK(race_day(d).steps.empty());
    CHECK(!race_day(d).power_on);
    d.wake = true;
    // Any other After the game choice leaves it on afterwards
    for (After a : {After::SCOREBOARD, After::CLOCK, After::SMART, After::EFFECTS, After::FLIGHTS, After::WEATHER}) {
      d.after = a;
      const Panel p = race_day(d);
      CHECK(same_steps(p.steps, Steps{{on, WakeStep::WAKE}}));
      CHECK(p.power_on && !p.state.lit);
    }
    d.after = After::OFF;
    // Turned off by hand in the middle: not turned on again for the same one
    d.off_at = 14 * 60;
    const Panel p = race_day(d);
    CHECK(same_steps(p.steps, Steps{{on, WakeStep::WAKE}}));
    CHECK(!p.power_on);
    // On already when it started, then turned off by hand: the same
    d.lit = true;
    CHECK(!race_day(d).power_on);
    // A lit panel isn't turned off after it: the wake didn't turn it on
    d.off_at = -1;
    CHECK(race_day(d).power_on);
    // Another page picked during it: the panel is the owner's, and stays on
    d.lit = false;
    d.page_at = 14 * 60;
    CHECK(race_day(d).power_on);
    d.page_at = -1;
    // Score kept from before it starts until 2 PM, on a panel that was off:
    // the race still wakes it then, and it goes off after the race
    d.keep_from = 12 * 60 + 30;
    d.keep_to = 14 * 60;
    CHECK(same_steps(race_day(d).steps, Steps{{14 * 60, WakeStep::WAKE}, {over + 4, WakeStep::SLEEP}}));
    // On a panel that was on, nothing to turn on or off
    d.lit = true;
    CHECK(race_day(d).steps.empty() && race_day(d).power_on);
    // Kept past the race's end: the panel stays as Keep score left it
    d.lit = false;
    d.keep_to = 16 * 60;
    CHECK(race_day(d).steps.empty() && !race_day(d).power_on);
  }

  // Turned off during one, on again for the next
  Panel p;
  p.wake.on = 1;
  p.has_team = false;
  p.power_on = false;
  for (int m = 12 * 60; m < 20 * 60; m++) {
    if (m == 13 * 60 + 30)
      p.power_on = false;
    WakeFacts f;
    f.live = true;
    f.sport = sport_at(p, (m >= 13 * 60 && m < 14 * 60) || (m >= 17 * 60 && m < 18 * 60));
    p.tick(m, f, League::NFL, League::NFL);
  }
  CHECK(same_steps(p.steps, {{13 * 60, WakeStep::WAKE}, {17 * 60, WakeStep::WAKE}}));

  // Reads that fail for a while don't make it a new one
  WakePrefs w = wake_defaults();
  w.on = 1;
  WakeState s;
  WakeInputs in;
  in.clock_valid = in.sport.look = true;
  in.now = at_minute(13 * 60);
  in.power_on = false;
  in.sport.due = in.sport.on = in.sport.read = kF1;
  CHECK(wake_step(w, s, in) == WakeStep::WAKE);
  in.sport.due = in.sport.on = in.sport.read = 0;
  CHECK(wake_step(w, s, in) == WakeStep::NONE);
  in.sport.due = in.sport.on = in.sport.read = kF1;
  CHECK(wake_step(w, s, in) == WakeStep::NONE);
  // and a second sport is one of its own
  in.sport.due = in.sport.read = kF1 | 2;
  CHECK(wake_step(w, s, in) == WakeStep::WAKE);

  // Turned off by hand in the seconds between a race becoming due and the
  // wake's next look: it stays off for that race, not for the next one
  s = WakeState{};
  SportEvents seen;
  in.sport = SportsOn{};
  in.sport.look = true;
  in.sport.due = in.sport.on = in.sport.read = kF1;
  in.sport.event[0] = 700;
  wake_sport_off(w, s, seen, in.sport);
  wake_next_event(s, seen, in.sport);
  CHECK(wake_step(w, s, in) == WakeStep::NONE);
  in.sport.event[0] = 701;
  wake_next_event(s, seen, in.sport);
  CHECK(wake_step(w, s, in) == WakeStep::WAKE);
  // With Game-day wake off nothing is kept, so turning it on later wakes the
  // panel for a race that is on
  s = WakeState{};
  w.on = 0;
  wake_sport_off(w, s, seen, in.sport);
  CHECK(s.sport_woke == 0);
  w.on = 1;

  // Screen off for the night until 2 PM, on a panel somebody turned off before
  // it: dark through a race over by then, on at 2 for one that isn't.
  RaceDay d;
  d.night.on = 1;
  d.night.start = 12 * 60 - 30;
  d.night.end = 14 * 60;
  d.night.screen_off = 1;
  d.to = 13 * 60 + 50;
  CHECK(race_day(d).steps.empty());
  d.to = 15 * 60;
  const Panel morning = race_day(d);
  CHECK(morning.steps.size() == 2 && morning.steps[0].first >= 14 * 60 && morning.steps[0].first <= 14 * 60 + 1);
  CHECK(same_steps({morning.steps.back()}, {{over + 4, WakeStep::SLEEP}}));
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
  // People keeping score on the panel hold the night off, inside its hours only
  n.keep = true;
  CHECK(night_now(night, n, false) == Night::GAME);
  n.minute = 12 * 60;
  CHECK(night_now(night, n, false) == Night::DAY);
  n.minute = 2 * 60;
  // A screen-off one too, unless somebody skipped it
  night.screen_off = 1;
  CHECK(night_now(night, n, false) == Night::GAME);
  CHECK(night_now(night, n, true) == Night::SKIPPED);
  night.screen_off = 0;
  n.keep = false;
  CHECK(night_now(night, n, false) == Night::DIM);
  // A game of the owner's lights a dimmed night, never a screen-off one
  WakeFacts g = n;
  g.favorites = g.fav_in = true;
  CHECK(night_now(night, g, false) == Night::GAME);
  night.screen_off = 1;
  CHECK(night_now(night, g, false) == Night::DARK);
  CHECK(night_now(night, g, true) == Night::SKIPPED);
  night.screen_off = 0;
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

// A rare plane takes over: 20 s over any page, and nothing the owner would
// rather see is ever under it.
constexpr uint64_t kMin = 60 * 1000, kHour = 60 * kMin;

static RareTakeInputs rare_in(const char *plane) {
  RareTakeInputs in;
  in.on = true;
  in.hold = RareHold::NONE;
  in.plane = plane;
  return in;
}

static void test_rare_take() {
  RareTake t;
  uint64_t now = 5 * kMin;
  // Nothing rare near home
  CHECK(rare_take_step(t, rare_in(nullptr), now) == RareStep::NONE);
  // One: up for 20 s, then the page is back
  CHECK(rare_take_step(t, rare_in("ae01ce"), now) == RareStep::TAKE);
  CHECK(t.up);
  CHECK(rare_take_step(t, rare_in(nullptr), now + 19999) == RareStep::NONE);
  CHECK(t.up);
  CHECK(rare_take_step(t, rare_in("ae01ce"), now + 20000) == RareStep::GIVE_BACK);
  CHECK(!t.up);
  // Off until somebody picks it: a new panel's inputs, and its setting
  CHECK(!RareTakeInputs{}.on);
  RareTake fresh;
  RareTakeInputs off = rare_in("ae01ce");
  off.on = false;
  CHECK(rare_take_step(fresh, off, now) == RareStep::NONE);
}

// Each thing it never goes over: it doesn't come up, a plane kept waiting
// goes up once that is over, and one that starts while it is up ends it.
static void test_rare_never() {
  const RareTakeInputs clear = rare_in("ae01ce");
  std::vector<RareTakeInputs> never;
  for (RareHold h : {RareHold::LIVE, RareHold::DARK, RareHold::GAME, RareHold::UNREAD}) {
    never.push_back(clear);
    never.back().hold = h;
  }
  for (auto over : {&RareTakeInputs::message, &RareTakeInputs::banner, &RareTakeInputs::wifi, &RareTakeInputs::busy}) {
    never.push_back(clear);
    never.back().*over = true;
  }
  for (const RareTakeInputs &in : never) {
    RareTake t;
    CHECK(rare_take_step(t, in, kMin) == RareStep::NONE);
    CHECK(!t.up);
    CHECK(rare_take_step(t, clear, 2 * kMin) == RareStep::TAKE);
    CHECK(rare_take_step(t, in, 2 * kMin + 1000) == RareStep::GIVE_BACK);
    // It had its turn, however short
    CHECK(rare_take_step(t, clear, 3 * kMin) == RareStep::NONE);
  }
}

// Why none takes over now. Live games, or a sport playlist, with a favorite
// team: never, and with the screen lit it's what the page says.
static void test_rare_hold() {
  RareHoldInputs in;
  in.known = true;
  CHECK(rare_hold(in) == RareHold::NONE);  // Favorite teams, nothing on
  in.team = true;
  CHECK(rare_hold(in) == RareHold::NONE);
  in.live = true;
  CHECK(rare_hold(in) == RareHold::LIVE);  // the off-season too
  in.game = true;
  in.known = false;
  CHECK(rare_hold(in) == RareHold::LIVE);  // not "a game of yours"
  in.dark = true;
  CHECK(rare_hold(in) == RareHold::DARK);
  // Live games with no favorite team, or only a golfer: nothing to wait for
  in = RareHoldInputs{};
  in.live = in.known = true;
  CHECK(rare_hold(in) == RareHold::NONE);
  in.dark = true;
  CHECK(rare_hold(in) == RareHold::DARK);
  // Favorite teams: a game, and until every favorite's is read
  in = RareHoldInputs{};
  in.team = true;
  CHECK(rare_hold(in) == RareHold::UNREAD);
  in.game = true;
  CHECK(rare_hold(in) == RareHold::GAME);  // one read is on, whatever the others do
  in.known = true;
  CHECK(rare_hold(in) == RareHold::GAME);
  // Nothing goes up before the panel has looked
  CHECK(RareTakeInputs{}.hold != RareHold::NONE);
  CHECK(strcmp(rare_hold_word(RareHold::NONE), "none") == 0);
  CHECK(strcmp(rare_hold_word(RareHold::LIVE), "live") == 0);
  CHECK(strcmp(rare_hold_word(RareHold::DARK), "dark") == 0);
  CHECK(strcmp(rare_hold_word(RareHold::GAME), "game") == 0);
  CHECK(strcmp(rare_hold_word(RareHold::UNREAD), "unread") == 0);
}

// Each plane once in 12 hours, and one the Flights page showed counts.
static void test_rare_once() {
  RareTake t;
  const uint64_t at = 10 * kMin;
  CHECK(rare_take_step(t, rare_in("ae01ce"), at) == RareStep::TAKE);
  CHECK(rare_take_step(t, rare_in(nullptr), at + 20000) == RareStep::GIVE_BACK);
  CHECK(rare_take_step(t, rare_in("ae01ce"), at + 12 * kHour - 1) == RareStep::NONE);
  CHECK(rare_take_step(t, rare_in("ae01ce"), at + 12 * kHour) == RareStep::TAKE);
  CHECK(rare_take_step(t, rare_in(nullptr), at + 12 * kHour + 20000) == RareStep::GIVE_BACK);
  rare_saw(t, "3c4b26", at + 13 * kHour);
  CHECK(rare_take_step(t, rare_in("3c4b26"), at + 13 * kHour + 1) == RareStep::NONE);
  CHECK(rare_take_step(t, rare_in("a4f1e2"), at + 13 * kHour + 1) == RareStep::TAKE);
  // Seen again before its time is up, the time isn't started over
  rare_saw(t, "3c4b26", at + 20 * kHour);
  CHECK(!rare_seen(t, "3c4b26", at + 25 * kHour));
  // A busy sky on Flights: the newest 48 are kept, the oldest goes
  RareTake many;
  char hex[16];
  for (int i = 0; i < 49; i++) {
    snprintf(hex, sizeof(hex), "%06x", 0xa00000 + i);
    rare_saw(many, hex, kMin + i);
  }
  CHECK(!rare_seen(many, "a00000", 2 * kMin));
  CHECK(rare_seen(many, "a00001", 2 * kMin));
  CHECK(rare_seen(many, "a00030", 2 * kMin));
  // One that took the panel stays its 12 hours through all of them
  RareTake busy;
  CHECK(rare_take_step(busy, rare_in("ae01ce"), at) == RareStep::TAKE);
  CHECK(rare_take_step(busy, rare_in(nullptr), at + 20000) == RareStep::GIVE_BACK);
  for (int i = 0; i < 100; i++) {
    snprintf(hex, sizeof(hex), "%06x", 0xa00000 + i);
    rare_saw(busy, hex, at + kHour + i);
  }
  CHECK(rare_take_step(busy, rare_in("ae01ce"), at + 12 * kHour - 1) == RareStep::NONE);
  CHECK(rare_take_step(busy, rare_in("ae01ce"), at + 12 * kHour) == RareStep::TAKE);
}

// The busiest 12 hours there can be: 3 an hour, a new plane each time. Every
// one of the 36 is still remembered at the end, and the first can come back.
static void test_rare_busiest() {
  RareTake t;
  char hex[16];
  int took = 0;
  for (int m = 0; m < 12 * 60; m++) {
    snprintf(hex, sizeof(hex), "%06x", 0xb00000 + took);
    const uint64_t now = kHour + m * kMin;
    if (rare_take_step(t, rare_in(hex), now) == RareStep::TAKE) {
      took++;
      CHECK(rare_take_step(t, rare_in(nullptr), now + 20000) == RareStep::GIVE_BACK);
    }
  }
  CHECK(took == 36);
  for (int i = 0; i < took; i++) {
    snprintf(hex, sizeof(hex), "%06x", 0xb00000 + i);
    CHECK(rare_seen(t, hex, 13 * kHour - 1));
  }
  CHECK(rare_take_step(t, rare_in("b00000"), 13 * kHour) == RareStep::TAKE);
}

// Three in any hour: a fourth plane waits until the first is an hour old.
static void test_rare_hour() {
  RareTake t;
  const uint64_t at = kHour;
  const char *const kPlanes[] = {"a00001", "a00002", "a00003"};
  for (int i = 0; i < 3; i++) {
    CHECK(rare_take_step(t, rare_in(kPlanes[i]), at + i * 10 * kMin) == RareStep::TAKE);
    CHECK(rare_take_step(t, rare_in(nullptr), at + i * 10 * kMin + 20000) == RareStep::GIVE_BACK);
  }
  CHECK(rare_take_step(t, rare_in("a00004"), at + 30 * kMin) == RareStep::NONE);
  CHECK(rare_take_step(t, rare_in("a00004"), at + kHour - 1) == RareStep::NONE);
  // It wasn't shown, so it hasn't had its turn
  CHECK(rare_take_step(t, rare_in("a00004"), at + kHour) == RareStep::TAKE);
  CHECK(rare_take_step(t, rare_in(nullptr), at + kHour + 20000) == RareStep::GIVE_BACK);
  CHECK(rare_take_step(t, rare_in("a00005"), at + kHour + 9 * kMin) == RareStep::NONE);
  CHECK(rare_take_step(t, rare_in("a00005"), at + kHour + 10 * kMin) == RareStep::TAKE);
}

// The owner's game, as the component asks: from 15 minutes before its start
// until its final has been up its league's half hour.
static void test_rare_game_time() {
  WakePrefs p = wake_defaults();
  WakeState s;
  WakeInputs in;
  in.clock_valid = in.has_team = true;
  in.kick = 100000;
  in.linger_s = 30 * 60;
  auto held = [&](int64_t now, bool live) {
    in.now = now;
    in.owner_live = live;
    wake_step(p, s, in);
    return take_game_time(p, s, in);
  };
  CHECK(!held(100000 - 16 * 60, false));
  CHECK(held(100000 - 14 * 60, false));
  CHECK(held(100000 + 60, true));
  in.kick = 0;
  CHECK(held(110000, false));  // the final
  CHECK(held(110000 + 29 * 60, false));
  CHECK(!held(110000 + 31 * 60, false));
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

// Keep score on a dark panel in the night hours (night_borrow): the game lights
// it, and it is left as it was, that night and in the morning.
static void test_night_borrow() {
  using Do = NightLightDo;
  const uint32_t t = 5000;
  // Off by hand, or by After the final, on a night that only dims: back off.
  NightLight dim;
  CHECK(night_borrow(dim, Night::DIM).theirs && night_borrow(dim, Night::DIM).skips);

  // The same on a night that goes dark. It is off again by the time the night
  // is back, so the schedule doesn't take it for its own in the morning.
  NightLight off;
  CHECK(night_light_step(off, Night::DARK, false, true, t) == Do::NONE);
  CHECK(night_borrow(off, Night::DARK).theirs && night_borrow(off, Night::DARK).skips);
  CHECK(night_light_step(off, Night::SKIPPED, true, true, t) == Do::NONE);  // the game
  CHECK(night_light_step(off, Night::DARK, false, true, t) == Do::NONE);    // it ended
  CHECK(night_light_step(off, Night::DAY, false, true, t) == Do::NONE);

  // Off by the schedule: the schedule turns it off again, and on in the morning.
  NightLight ours;
  CHECK(night_light_step(ours, Night::DARK, true, false, t) == Do::OFF);
  CHECK(!night_borrow(ours, Night::DARK).theirs && night_borrow(ours, Night::DARK).skips);
  CHECK(night_light_step(ours, Night::SKIPPED, true, true, t) == Do::NONE);
  CHECK(night_light_step(ours, Night::DARK, true, false, t) == Do::OFF);
  CHECK(night_light_step(ours, Night::DAY, false, true, t) == Do::ON);

  // Off in the day: back off, with no night to take back.
  CHECK(night_borrow(dim, Night::DAY).theirs && !night_borrow(dim, Night::DAY).skips);
}

// A panel turned off by hand, then lit for a kept game, as that one ends while
// a favorite's game is live: 11 PM on a 10 PM to 7 AM schedule.
static void test_keep_back_off() {
  using Do = NightLightDo;
  const uint32_t t = 5000;
  const int eleven = 23 * 60, noon = 12 * 60;
  NightPrefs n;
  n.on = 1;
  n.start = 22 * 60;
  n.end = 7 * 60;
  n.screen_off = 1;
  WakeInputs live;
  live.clock_valid = true;
  live.owner_live = true;

  // Go dark: off before the night is back, so the morning leaves it off.
  NightLight l;
  bool light = false;
  CHECK(night_borrow(l, Night::DARK).theirs);
  light = true;  // the kept game
  if (keep_back_off(n, live, eleven, false))
    light = false;
  CHECK(!light);
  CHECK(night_light_step(l, Night::DARK, light, false, t) == Do::NONE);
  CHECK(night_light_step(l, Night::DAY, light, true, t) == Do::NONE);

  // Where nothing else darkens it, the live game stays up: by day, on a night
  // that dims, on one the owner skipped, with the schedule off or no clock.
  CHECK(!keep_back_off(n, live, noon, false));
  CHECK(!keep_back_off(n, live, eleven, true));
  NightPrefs dims = n;
  dims.screen_off = 0;
  CHECK(!keep_back_off(dims, live, eleven, false));
  NightPrefs none = n;
  none.on = 0;
  CHECK(!keep_back_off(none, live, eleven, false));
  WakeInputs lost = live;
  lost.clock_valid = false;
  CHECK(!keep_back_off(n, lost, eleven, false));

  // No game of theirs: back off at any hour.
  WakeInputs quiet;
  quiet.clock_valid = true;
  CHECK(keep_back_off(n, quiet, eleven, false) && keep_back_off(n, quiet, noon, false));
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

// No team game anywhere, and a followed fighter's bout, driver's race or
// golfer's round on from 10:50 PM to 12:20 AM, over a night schedule of 11 PM
// to 7 AM. mine false: only a Live games chip has it up. wake: Game-day wake
// on, After the game on Turn off and the panel off before it.
static Panel sport_night(const char *walk, bool screen_off, bool mine, bool wake, const std::vector<Stretch> &plan) {
  Panel p;
  p.night.on = 1;
  p.night.screen_off = screen_off;
  p.has_team = false;
  if (wake) {
    p.wake.on = 1;
    p.wake.after = (uint8_t) After::OFF;
    p.power(false);
  }
  Expect e{walk, plan};
  for (int m = 21 * 60; m < 32 * 60; m++) {
    WakeFacts f;
    f.favorites = true;
    f.sport = sport_at(p, m >= 22 * 60 + 50 && m < 24 * 60 + 20);
    f.sport.mine = mine ? f.sport.on : 0;
    if (!mine)
      f.sport.due = 0;
    p.tick(m, f, League::NFL, League::NFL);
    f.clock_valid = true;
    f.minute = m % 1440;
    const Night n = night_now(p.night, f, false);
    e.check(m, !p.power_on ? p.light.off ? kDark : kOff : n == Night::GAME ? kNightGame : n == Night::DIM ? kDim : kBetween);
  }
  return p;
}

static void test_followed_sport_at_night() {
  using Turns = std::vector<std::pair<int, NightLightDo>>;
  const int on = 22 * 60 + 50, over = 24 * 60 + 20, start = 23 * 60, end = 31 * 60, noon = 32 * 60;
  // Dimmed: the normal brightness until it is over
  Panel p = sport_night("followed, dimmed night", false, true, false,
                        {{start, kBetween}, {over, kNightGame}, {end, kDim}, {noon, kBetween}});
  CHECK(p.turns.empty());
  sport_night("a chip alone, dimmed night", false, false, false, {{start, kBetween}, {end, kDim}, {noon, kBetween}});
  // Turned on by the wake: off again 5 minutes after the last one it was on, 12:19 AM
  sport_night("followed, woken, dimmed night", false, true, true,
              {{on, kOff}, {start, kBetween}, {over, kNightGame}, {over + 4, kDim}, {noon, kOff}});
  // Screen off: dark at 11 PM whatever is on
  p = sport_night("followed, screen-off night", true, true, false,
                  {{start, kBetween}, {end, kDark}, {noon, kBetween}});
  CHECK((p.turns == Turns{{start, NightLightDo::BYE}, {start, NightLightDo::OFF}, {end, NightLightDo::ON}}));

  // A skipped night stays skipped, and the day has nothing to brighten
  NightPrefs n = night_defaults();
  n.on = 1;
  WakeFacts f;
  f.clock_valid = true;
  f.minute = 15;
  f.favorites = true;
  CHECK(night_now(n, f, false) == Night::DIM);
  f.sport.on = f.sport.mine = kF1;
  CHECK(night_now(n, f, false) == Night::GAME);
  CHECK(night_now(n, f, true) == Night::SKIPPED);
  // The owner's list has no turn for the Scoreboard, so nobody sees the race
  f.off_board = true;
  CHECK(night_now(n, f, false) == Night::DIM);
  f.fav_in = true;  // a game of theirs does take the panel from it
  CHECK(night_now(n, f, false) == Night::GAME);
  f.off_board = f.fav_in = false;
  f.minute = 12 * 60;
  CHECK(night_now(n, f, false) == Night::DAY);
}

static void test_update_waits_for_sport() {
  // 3:59 AM, a release out since yesterday, its minute 10 past
  AutoUpdateInputs a;
  a.enabled = a.clock_valid = a.network = a.available = a.newer = true;
  a.hour = 3;
  a.minute = 59;
  a.slot = 10;
  a.today = 2027100;
  a.tried_day = 2027099;
  a.now = kMidnight;
  a.answered = a.checked = a.now - 60;
  WakeFacts f;
  f.favorites = true;
  a.live = update_waits(f);
  CHECK(auto_update_step(a) == AutoUpdateStep::INSTALL);
  // A race, round or bout on, followed or by its chip
  f.sport.on = kF1;
  a.live = update_waits(f);
  CHECK(auto_update_step(a) == AutoUpdateStep::WAIT_GAME);
  // but not one the owner's list of screens has no turn for
  f.off_board = true;
  a.live = update_waits(f);
  CHECK(auto_update_step(a) == AutoUpdateStep::INSTALL);
  f.off_board = false;
  // nor one on a panel that is off
  f.standby = true;
  a.live = update_waits(f);
  CHECK(auto_update_step(a) == AutoUpdateStep::INSTALL);
  // A game somebody keeps score of on the panel
  f.standby = false;
  f.sport.on = 0;
  f.keep = true;
  a.live = update_waits(f);
  CHECK(auto_update_step(a) == AutoUpdateStep::WAIT_GAME);
  f.keep = false;
  a.live = update_waits(f);
  CHECK(auto_update_step(a) == AutoUpdateStep::INSTALL);
  // A team's game, as before
  f.fav_in = true;
  a.live = update_waits(f);
  CHECK(auto_update_step(a) == AutoUpdateStep::WAIT_GAME);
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
  // on_boot, then setup(). off: the boot log says the panel was off when it
  // restarted itself.
  void start(int reason, bool off = false) {
    this->light = {};
    this->boot = {};
    this->state = {};
    rtc_after_start(this->night, this->wake, reason);
    this->dark = rtc_asleep(this->night, this->wake, off);
    rtc_after_start(this->night, this->wake, reason);
    this->skip = rtc_skip(this->night);
    rtc_load_light(this->night, this->light, this->boot, off);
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
  s.sport_woke = 2;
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
      CHECK(p.state.sport_woke == 2);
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

// Off when it restarted itself, whoever turned it off, is off at the next
// start. In the night hours the schedule still lights its own again, and
// somebody else's off is over with the restart: there is nothing to light if
// the hours ended meanwhile.
static void test_kept_off() {
  Kept day;
  day.start(kResetPowerOn);
  day.start(kResetSoftware, true);
  CHECK(day.dark && !day.light.off && day.boot.kept == NightKept::NONE && !day.wake_read);
  for (bool ours : {true, false}) {
    Kept night;
    night.start(kResetPowerOn);
    rtc_save_light(night.night, NightLight{0, ours}, NightBoot{}, true);
    night.start(kResetSoftware, true);
    CHECK(night.dark && night.light.off == ours && night.boot.kept == (ours ? NightKept::OURS : NightKept::NONE));
  }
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
  // bytes is not an answer. Up to "WAK3" the seconds took four bytes, the upper
  // two always 0, where "WAK4" has the sports the panel woke for. "WAK5" is a
  // version this one doesn't know.
  const Row rows[] = {{0x57414B31, true, false, false},
                      {0x57414B32, true, true, false},
                      {0x57414B33, true, true, true},
                      {0x57414B34, true, true, true},
                      {0x57414B35, false, false, false}};
  for (const Row &r : rows) {
    Kept p;
    p.start(kResetPowerOn);
    p.wake.mark = r.mark;
    memcpy(p.wake.state, bytes, sizeof(bytes));
    p.start(kResetSoftware);
    CHECK(p.wake_read == r.read && p.dark == r.read);
    CHECK(p.state.asleep == r.read && p.state.held == r.held && p.state.lit == r.lit);
    CHECK(p.state.woke_for == (r.read ? woke_for : 0) && p.state.linger_s == (r.read ? 1800u : 0u));
    CHECK(p.state.sport_woke == 0);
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
  test_kept_off();
  test_kept_night_light();
  test_kept_from_older_firmware();
  test_kept_forget_dark();
  test_followed_sport_at_night();
  test_update_waits_for_sport();
  test_night_light();
  test_night_borrow();
  test_keep_back_off();
  test_wake_light();
  test_night_wait_clock();
  test_night_late_clock();
  test_night_hand_before_clock();
  test_quiet_nights();
  test_take_over();
  test_rare_take();
  test_rare_never();
  test_rare_hold();
  test_rare_once();
  test_rare_busiest();
  test_rare_hour();
  test_rare_game_time();
  test_after_game_move();
  test_after_game_sport();
  test_sport_wake();
  test_take_over_after_game();
  test_facts();
  test_favorites_day();
  test_live_games_night();
  test_keep_score_over_a_game();
  test_keep_score_dark_night();
  test_live_games_dark_night();
  test_late_game();
  test_dark_night_any_game();
  test_reset_lights_setup();
  printf("%d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
