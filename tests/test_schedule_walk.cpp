// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// Host tests for a playlist's schedule (playlists.h), walked one minute at a
// time from before its hours start to after they end, with the owner doing
// things in between: renaming or deleting a playlist, pressing a remote
// button, turning the panel off. Each minute runs the schedule tick the way
// the component does (schedule_tick_ in gameday.cpp) and checks what the
// panel plays and whether it is lit against a timeline written by hand. A
// power cut can stop a tick after any of its flash writes.
// Build with `make` in tests/.
#include <cstdint>
#include <cstdio>
#include <functional>
#include <utility>
#include <string>
#include <vector>

#include "playlists.h"

using namespace espn;

static int failures = 0;
static int checks = 0;

#define CHECK(cond, ...)                                                       \
  do {                                                                         \
    checks++;                                                                  \
    if (!(cond)) {                                                             \
      failures++;                                                              \
      printf("FAIL %s:%d: ", __FILE__, __LINE__);                              \
      printf(__VA_ARGS__);                                                     \
      printf("\n");                                                            \
    }                                                                          \
  } while (0)

static const uint8_t kFav = (uint8_t) Mode::FAVORITES;
static const uint8_t kLive = (uint8_t) Mode::LIVE;

// "8:00 PM", and "2:00 AM +1" for the next day.
static std::string clock_text(int m) {
  const int day = m / 1440, h = (m % 1440) / 60, mm = m % 60;
  char buf[32];
  snprintf(buf, sizeof(buf), "%d:%02d %s", h % 12 == 0 ? 12 : h % 12, mm, h < 12 ? "AM" : "PM");
  std::string s = buf;
  if (day > 0)
    s += " +" + std::to_string(day);
  return s;
}

// Every day, from start to end (minutes after midnight).
static ListOpt hours(int start, int end) {
  ListOpt o;
  o.days = 0x7F;
  o.start = (uint16_t) start;
  o.end = (uint16_t) end;
  return o;
}

static const ListOpt kNoHours{};

// The parts of the component the schedule reads and changes, and what the
// owner does to them.
struct Panel {
  std::vector<std::string> names;
  std::vector<ListOpt> opts;
  int active{0};        // the playlist Favorite teams plays, 1 up, 0 every favorite
  uint8_t sport{0};     // a sport row, 1 + Sport
  uint8_t tourney{0};   // a tournament row, 1 up
  uint8_t mode{kFav};
  bool held{false};     // a remote button's team is up
  bool lit{true};
  bool locked{false};   // Favorite teams is locked on a game
  uint8_t sport_rows{0}, tourney_rows{0};
  SchedSaved sched;
  // The next tick that writes stops after this many flash writes: the power
  // cuts, and the panel starts again with what was saved. -1: no cut.
  int cut_after{-1};

  int find(const std::string &name) const {
    for (size_t n = 0; n < names.size(); n++)
      if (names[n] == name)
        return (int) n + 1;
    return 0;
  }

  // What the board follows, in the owner's words.
  std::string playing() const {
    if (mode == kLive)
      return "Live games";
    if (held)
      return "remote: its team";
    if (tourney != 0)
      return "tournament row " + std::to_string(tourney);
    if (sport != 0)
      return "sport row " + std::to_string(sport);
    if (active != 0)
      return names[active - 1];
    return "every favorite";
  }

  // play_list_: Favorite teams plays a playlist or a row, from the start,
  // and a held button lets go. An owner's pick turns the panel on.
  void play(int n, uint8_t row, uint8_t t, bool owner_pick) {
    active = n;
    sport = n != 0 ? 0 : row;
    tourney = n != 0 || row != 0 ? 0 : t;
    held = false;
    mode = kFav;
    if (owner_pick)
      lit = true;
  }

  // ---- The owner -------------------------------------------------------
  void pick(const std::string &name) { play(find(name), 0, 0, true); }
  void press_team() {  // a remote button set to a team
    mode = kFav;
    held = true;
    lit = true;
  }
  void press_live() {  // a remote button set to Live games
    mode = kLive;
    held = false;
    lit = true;
  }
  void turn_off() { lit = false; }
  // The playlists posted again from the page (set_lists_): a rename keeps
  // what plays, a deleted playlist that played gives way to every favorite.
  void post_lists(const std::vector<std::string> &now, const std::vector<ListOpt> &now_opts) {
    const int was = active;
    const std::vector<ListName> posted(now.begin(), now.end());
    active = list_place_after(names, posted, active);
    sched = sched_after_lists(names, posted, sched);
    names = now;
    opts = now_opts;
    if ((active != 0) != (was != 0))
      play(active, 0, 0, true);
  }

  // ---- The schedule tick, as schedule_tick_ in gameday.cpp ---------------
  SchedDo tick(int minute_of_walk) {
    const int dow = (6 + minute_of_walk / 1440) % 7;  // the walks start on a Saturday
    const int want = scheduled_list(opts.data(), (int) opts.size(), dow, minute_of_walk % 1440);
    SchedPanel p;
    p.active = active;
    p.sport = sport_row_has(sport_rows, sport) ? sport : 0;
    p.tourney = tourney;
    p.mode = mode;
    p.locked = mode == kFav && locked;
    p.other = mode != kFav || held;
    p.sport_rows = sport_rows;
    p.tourney_rows = tourney_rows;
    const SchedTick t = schedule_tick(want, sched, p);
    if (t.what == SchedDo::NOTHING)
      return t.what;
    CHECK(!t.owner_pick, "%s: the schedule counted as the owner's pick", clock_text(minute_of_walk).c_str());
    // Its flash writes, in schedule_tick_'s order, each run when it lands:
    // play_list_ saves what plays, then set_mode_ the mode, each on its own.
    std::vector<std::function<void()>> writes;
    auto play_writes = [&](int n, uint8_t row, uint8_t t_row) {
      const uint8_t mode_was = mode;
      writes.push_back([=] {
        play(n, row, t_row, t.owner_pick);
        mode = mode_was;
      });
      if (mode_was != kFav)
        writes.push_back([&] { mode = kFav; });
    };
    if (t.what == SchedDo::LET_GO) {
      if (t.settle)  // save_playing_: what Favorite teams plays next, the mode stays
        writes.push_back([&] {
          active = t.back.list;
          sport = t.back.sport;
          tourney = t.back.tourney;
        });
    } else {
      writes.push_back([&] { sched = t.mark; });
      if (t.what == SchedDo::START)
        play_writes(t.list, 0, 0);
      else
        play_writes(t.back.list, t.back.sport, t.back.tourney);
      if (t.what == SchedDo::GO_BACK && t.mode >= 0)
        writes.push_back([&] { mode = (uint8_t) t.mode; });
    }
    writes.push_back([&] { sched = t.saved; });
    for (size_t w = 0; w < writes.size(); w++) {
      if (cut_after >= 0 && (int) w == cut_after) {
        held = false;  // the power came back: a remote button's hold is gone
        break;
      }
      writes[w]();
    }
    cut_after = -1;
    return t.what;
  }
};

// From the walk's start until `until`, the board follows `playing` and the
// panel is lit or not.
struct Stretch {
  int until;
  std::string playing;
  bool lit;
};

struct Event {
  int at;  // minute of the walk; it happens before that minute's tick
  std::function<void(Panel &)> act;
};

static const int kDay = 1440;
static int at(int day, int hour, int minute = 0) { return day * kDay + hour * 60 + minute; }

// Walks start at noon on a Saturday, between one night's hours and the next.
static const int kStart = 12 * 60;

// Walks the panel from noon to the last stretch's end. Every minute: the
// owner's events, then the tick, then the check. At the end, the hours have
// started want_starts times and ended (let go or gone back) want_ends times,
// so a tick that starts the same hours again, saving to flash each time,
// fails even when what plays doesn't change.
static void walk(const char *name, int want_starts, int want_ends, Panel p, const std::vector<Event> &events, const std::vector<Stretch> &want) {
  const int before = failures;
  size_t s = 0, e = 0;
  for (; e < events.size() && events[e].at < kStart; e++)
    events[e].act(p);
  int starts = 0, ends = 0;
  for (int m = kStart; m < want.back().until; m++) {
    for (; e < events.size() && events[e].at == m; e++)
      events[e].act(p);
    const bool was_lit = p.lit;
    const SchedDo did = p.tick(m);
    starts += did == SchedDo::START;
    ends += did == SchedDo::LET_GO || did == SchedDo::GO_BACK;
    CHECK(was_lit || !p.lit, "%s, %s: the schedule turned on a panel that was off", name, clock_text(m).c_str());
    while (m >= want[s].until)
      s++;
    CHECK(p.playing() == want[s].playing && p.lit == want[s].lit, "%s, %s: %s, %s; want %s, %s", name,
          clock_text(m).c_str(), p.playing().c_str(), p.lit ? "lit" : "off", want[s].playing.c_str(),
          want[s].lit ? "lit" : "off");
  }
  CHECK(e == events.size(), "%s: %zu events never happened", name, events.size() - e);
  CHECK(starts == want_starts && ends == want_ends, "%s: the hours started %d times and ended %d, want %d and %d", name,
        starts, ends, want_starts, want_ends);
  printf("%s %s: %d starts, %d ends\n", failures == before ? "ok  " : "FAIL", name, starts, ends);
}

// Football, Late (8:00 PM to 2:00 AM every day) and Hoops, with Football on.
static Panel three_lists() {
  Panel p;
  p.names = {"Football", "Late", "Hoops"};
  p.opts = {kNoHours, hours(20 * 60, 2 * 60), kNoHours};
  p.active = 1;
  return p;
}

// Renamed, then turned off during the hours: they end on Football, dark.
// Later the next hours start on a dark panel and leave it dark, and a game
// the board is locked on holds the end until it is over.
static void walk_rename_and_off() {
  walk("rename, then off", 2, 2, three_lists(),
       {
           {at(0, 21), [](Panel &p) { p.post_lists({"Football", "Night owls", "Hoops"}, p.opts); }},
           {at(0, 23), [](Panel &p) { p.turn_off(); }},
           {at(1, 7), [](Panel &p) { p.pick("Hoops"); }},  // a remote button set to Hoops
           {at(1, 18), [](Panel &p) { p.turn_off(); }},
           {at(2, 1, 30), [](Panel &p) { p.locked = true; }},
           {at(2, 2, 40), [](Panel &p) { p.locked = false; }},
       },
       {
           {at(0, 20), "Football", true},
           {at(0, 21), "Late", true},
           {at(0, 23), "Night owls", true},
           {at(1, 2), "Night owls", false},
           {at(1, 7), "Football", false},  // 2:00 AM: back, and still off
           {at(1, 18), "Hoops", true},
           {at(1, 20), "Hoops", false},
           {at(2, 2, 40), "Night owls", false},  // 8:00 PM: on, but off; 2:00 AM: held by the locked game
           {at(2, 6), "Hoops", false},
       });
}

// A remote button pressed during the hours stays when they end, and Favorite
// teams goes back to what it played before. The next evening the
// hours start again over the button, as they do over Live games.
static Event next_is(int at_minute, int active) {
  return {at_minute, [active, at_minute](Panel &p) {
            CHECK(p.active == active && p.sched.applied == 0,
                  "%s: Favorite teams plays %d next (want %d), the schedule's playlist %d",
                  clock_text(at_minute).c_str(), p.active, active, p.sched.applied);
          }};
}

static void walk_remote_presses() {
  walk("remote: a team", 2, 2, three_lists(), {{at(0, 21, 30), [](Panel &p) { p.press_team(); }}, next_is(at(1, 3), 1)},
       {{at(0, 20), "Football", true},
        {at(0, 21, 30), "Late", true},
        {at(1, 20), "remote: its team", true},
        {at(2, 2), "Late", true},
        {at(2, 3), "Football", true}});
  walk("remote: Live games", 2, 2, three_lists(), {{at(0, 21, 30), [](Panel &p) { p.press_live(); }}, next_is(at(1, 3), 1)},
       {{at(0, 20), "Football", true},
        {at(0, 21, 30), "Late", true},
        {at(1, 20), "Live games", true},
        {at(2, 2), "Late", true},
        {at(2, 3), "Live games", true}});
  walk("remote: a playlist", 1, 1, three_lists(), {{at(0, 21, 30), [](Panel &p) { p.pick("Hoops"); }}},
       {{at(0, 20), "Football", true}, {at(0, 21, 30), "Late", true}, {at(1, 3), "Hoops", true}});
}

// What played before the hours comes back: a tournament row, a sport row,
// Live games, a renamed playlist. A tournament row that is over by then, or
// a playlist deleted, gives way to every favorite.
static void walk_what_comes_back() {
  Panel p = three_lists();
  p.active = 0;
  p.tourney = 1;
  p.tourney_rows = 1;
  walk("a tournament row", 1, 1, p, {},
       {{at(0, 20), "tournament row 1", true}, {at(1, 2), "Late", true}, {at(1, 3), "tournament row 1", true}});
  walk("a tournament row over at midnight", 1, 1, p, {{at(1, 0), [](Panel &p) { p.tourney_rows = 0; }}},
       {{at(0, 20), "tournament row 1", true}, {at(1, 2), "Late", true}, {at(1, 3), "every favorite", true}});

  p = three_lists();
  p.active = 0;
  p.sport = 1;
  p.sport_rows = 0x3;
  walk("a sport row", 1, 1, p, {}, {{at(0, 20), "sport row 1", true}, {at(1, 2), "Late", true}, {at(1, 3), "sport row 1", true}});

  p = three_lists();
  p.mode = kLive;
  walk("Live games, turned off during the hours", 1, 1, p, {{at(0, 23), [](Panel &p) { p.turn_off(); }}},
       {{at(0, 20), "Live games", true},
        {at(0, 23), "Late", true},
        {at(1, 2), "Late", false},
        {at(1, 3), "Live games", false}});

  walk("the playlist before renamed", 1, 1, three_lists(),
       {{at(0, 21), [](Panel &p) { p.post_lists({"Gridiron", "Late", "Hoops"}, p.opts); }}},
       {{at(0, 20), "Football", true}, {at(1, 2), "Late", true}, {at(1, 3), "Gridiron", true}});

  // Deleted during its hours: the schedule lets go, what plays stays, and
  // its end changes nothing.
  walk("the scheduled playlist deleted", 1, 0, three_lists(),
       {{at(0, 21), [](Panel &p) { p.post_lists({"Football", "Hoops"}, {kNoHours, kNoHours}); }}},
       {{at(0, 20), "Football", true}, {at(0, 21), "Late", true}, {at(1, 3), "every favorite", true}});

  // Two sets of hours back to back go back to what played before the first.
  Panel b = three_lists();
  b.opts[2] = hours(2 * 60, 3 * 60);  // Hoops, 2:00 to 3:00 AM
  walk("one set of hours into another", 2, 1, b, {},
       {{at(0, 20), "Football", true}, {at(1, 2), "Late", true}, {at(1, 3), "Hoops", true}, {at(1, 4), "Football", true}});
}

// The power cuts in the middle of the tick that starts or ends the hours,
// after each of its flash writes in turn, and the panel is back a moment
// later. The next tick finishes what the cut stopped: the hours still play
// that night and still go back to what played before, the next night too.
static Event cut(int at_minute, int after) {
  return {at_minute, [after](Panel &p) { p.cut_after = after; }};
}

static void walk_power_cuts() {
  char name[64];
  // Football, Favorite teams: the start writes the mark, what plays, then
  // the schedule's fields again; the end the same.
  for (int k = 1; k <= 2; k++) {
    snprintf(name, sizeof(name), "a cut as the hours start, after write %d", k);
    walk(name, 3, 2, three_lists(), {cut(at(0, 20), k)},
         {{at(0, 20), "Football", true},
          {at(0, 20, 1), k == 1 ? "Football" : "Late", true},
          {at(1, 2), "Late", true},
          {at(1, 20), "Football", true},
          {at(2, 2), "Late", true},
          {at(2, 3), "Football", true}});
    snprintf(name, sizeof(name), "a cut as the hours end, after write %d", k);
    walk(name, 2, 3, three_lists(), {cut(at(1, 2), k)},
         {{at(0, 20), "Football", true},
          {at(1, 2), "Late", true},
          {at(1, 2, 1), k == 1 ? "Late" : "Football", true},
          {at(1, 20), "Football", true},
          {at(2, 2), "Late", true},
          {at(2, 3), "Football", true}});
  }
  // Live games before the hours: the start saves Favorite teams' mode too,
  // and the end goes back to Live games with its own write.
  Panel live = three_lists();
  live.mode = kLive;
  static const char *const kStartCut[] = {"Live games", "Live games", "Late"};
  static const char *const kEndCut[] = {"Late", "Football", "Live games"};
  for (int k = 1; k <= 3; k++) {
    snprintf(name, sizeof(name), "Live games, a cut as the hours start, after write %d", k);
    walk(name, 3, 2, live, {cut(at(0, 20), k)},
         {{at(0, 20), "Live games", true},
          {at(0, 20, 1), kStartCut[k - 1], true},
          {at(1, 2), "Late", true},
          {at(1, 20), "Live games", true},
          {at(2, 2), "Late", true},
          {at(2, 3), "Live games", true}});
    snprintf(name, sizeof(name), "Live games, a cut as the hours end, after write %d", k);
    walk(name, 2, 3, live, {cut(at(1, 2), k)},
         {{at(0, 20), "Live games", true},
          {at(1, 2), "Late", true},
          {at(1, 2, 1), kEndCut[k - 1], true},
          {at(1, 20), "Live games", true},
          {at(2, 2), "Late", true},
          {at(2, 3), "Live games", true}});
  }
  // A remote button pressed during the hours: the end lets go and Favorite
  // teams goes back to Football with one write, before the schedule's
  // fields. A cut between them leaves it on Football, and the schedule lets go.
  walk("remote: a team, a cut as the hours end", 2, 3, three_lists(),
       {{at(0, 21, 30), [](Panel &p) { p.press_team(); }}, cut(at(1, 2), 1), next_is(at(1, 3), 1)},
       {{at(0, 20), "Football", true},
        {at(0, 21, 30), "Late", true},
        {at(1, 2), "remote: its team", true},
        {at(1, 20), "Football", true},
        {at(2, 2), "Late", true},
        {at(2, 3), "Football", true}});
  // Back after the hours are over: the start the cut stopped plays Late for
  // a minute, then the end goes back to Football.
  walk("a cut as the hours start, back after them", 2, 1, three_lists(),
       {cut(at(0, 20), 1), {at(0, 20, 1), [](Panel &p) { p.opts[1] = hours(20 * 60, 20 * 60 + 1); }}},
       {{at(0, 20, 1), "Football", true}, {at(0, 20, 2), "Late", true}, {at(1, 3), "Football", true}});
}

int main() {
  walk_rename_and_off();
  walk_remote_presses();
  walk_what_comes_back();
  walk_power_cuts();
  printf("test_schedule_walk: %d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
