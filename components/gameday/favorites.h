// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// Favorite Teams mode: which of the four favorites the panel shows right now.
// Pure logic on epoch seconds, no ESPHome includes, so the host tests cover
// the timing rules (lock-on, release, collisions, the idle playlist).
#pragma once

#include <cstdint>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

#include "best_game.h"
#include "espn_parse.h"
#include "poll_timing.h"

namespace espn {

// What the decision needs to know about one favorite's next game.
struct FavGame {
  bool valid{false};  // a card has been fetched for this slot
  GameState state{GameState::NOT_FOUND};
  int64_t kickoff_epoch{0};
  bool time_tbd{false};    // no kickoff time yet: kickoff_epoch is a midnight Eastern placeholder
  // When the panel first saw it go final, 0 = fetched already final. A final
  // seen while another favorite had the board counts again from its turn.
  int64_t final_epoch{0};
  bool final_new{false};  // that final hasn't had the board yet
  // How far ahead (or back, for a final) a card may be and still cycle while
  // idle; 0 = no limit. Football has none, so a bye week never hides a team;
  // other leagues use it to drop a team that is out of season.
  int64_t horizon_s{0};
  bool countdown{false};  // its countdown card takes a turn after it (countdown.h)
  // A recent poll found the game at its action (in_action), for Jump to the action.
  bool action{false};
  // The team is in the playlist being played (playlists.h). One that isn't
  // still locks on near its kickoff, but stays out of the idle playlist.
  bool in_list{true};
  // The game's league (club_group) and ESPN id in one number, 0 for none: two favorites
  // playing each other have the same.
  uint64_t event{0};
};

// Two favorites playing each other are one game with a card for each side.
inline bool same_fav_game(const FavGame &a, const FavGame &b) { return a.event != 0 && a.event == b.event; }

// Whether a favorite's team read is due. A favorite with no game yet (never
// read, or its read failed) tries again after retry_ms; one with its game
// re-reads every refresh_ms. fetched_ms is stamped when a read starts, 0 for
// never.
inline bool fav_read_due(bool missing, uint32_t fetched_ms, uint32_t now, uint32_t retry_ms, uint32_t refresh_ms) {
  uint32_t age = now - fetched_ms;
  return missing ? (fetched_ms == 0 || age >= retry_ms) : age >= refresh_ms;
}

// The retry on a dark screen: a football final can stay the team's "next"
// game for days, and every read of it would be one the owner never sees.
static const uint32_t kFavDarkRetryMs = 15u * 60u * 1000u;

// How long after a try a favorite with no next game is read again: lit_ms on
// the Scoreboard. A picked page waits as long as a dark screen, there and in
// watch_owed_: due sooner, a team ESPN won't answer for took every read that
// another favorite's start, which may have moved, was owed. A read or two that
// failed (fails, in a row) may be the Wi-Fi's doing: those are tried again
// after lit_ms there too.
inline uint32_t fav_retry_ms(bool dark, bool picked, uint32_t lit_ms, uint8_t fails) {
  const bool quick = fails != 0 && fails <= 2;
  return dark || (picked && !quick) ? kFavDarkRetryMs : lit_ms;
}

// Of two favorites with a team read due, whether the one tried at a goes
// before the one tried at b (fetched_ms, 0 for never). A picked page reads
// one a minute, so in list order a team whose read is always due again (no
// answer, or a football final ESPN keeps as its next game) would keep the
// others from ever having theirs.
inline bool fav_tried_before(uint32_t a, uint32_t b, uint32_t now) {
  return b != 0 && (a == 0 || now - a > now - b);
}

// On a picked page, whether a soccer favorite's waiting cup read goes before
// the team read that is due (fetched_ms, its last try): a team that is always
// due again would take every turn. One never tried still goes first.
inline bool fav_cup_first(bool picked, bool cup, uint32_t fetched_ms, uint32_t now) {
  return picked && cup && fetched_ms != 0 && now - fetched_ms < kFavDarkRetryMs;
}

// How long after its kickoff a game with no start time can still start. That
// kickoff is midnight Eastern on its day (tbd_day_epoch), and a late one can
// start after the next midnight.
static const int64_t kFavTbdLateS = 30 * 3600;

// What the panel has read about a favorite's game.
struct FavRead {
  bool answered{false};  // a team read has worked
  bool over{false};      // its game is done and gone
  bool same_final{false};  // and a team read since then named that final again
  bool no_game{false};   // the team read named a game whose own read hasn't worked
  bool part{false};      // a read for a sooner game is still to come, or failed (a cup, the coming days)
  bool tbd{false};       // the game has no start time yet
  int64_t kickoff{0};
  uint32_t answered_ms{0};  // the last team read that worked
};

// Whether the panel can say if the favorite is playing now or soon: not
// before its team read, with half an hour for a late one, and not on the day
// of a game whose start isn't set. ESPN keeps a football final as the team's
// next game for days: a read that names it again says nothing is on.
inline bool fav_known(const FavRead &r, uint32_t now_ms, int64_t now, uint32_t refresh_ms) {
  if (!r.answered || r.no_game || r.part || (r.over && !r.same_final) ||
      now_ms - r.answered_ms >= refresh_ms + 30u * 60u * 1000u)
    return false;
  return !r.tbd || r.kickoff - now > 24 * 3600 || now - r.kickoff >= kFavTbdLateS;
}

// How long until the team is read again when its page still names the final it
// had. lookahead is the look at the coming days (Job::lookahead): 2 found no
// game, so with the six-hour refresh. Otherwise (it failed, or the league has
// none, which season_list in leagues.h says) every 15 minutes, since ESPN can
// name the next game any time. Football plays once a week, so every hour from
// 12 hours after its kickoff, as after a team's last game of the season.
inline uint32_t fav_same_final_ms(bool football, int lookahead, int64_t since_kickoff_s, uint32_t refresh_ms) {
  if (lookahead == 2)
    return refresh_ms;
  return (football && lookahead == 0 && since_kickoff_s >= 12 * 3600 ? 60u : 15u) * 60u * 1000u;
}

// The stamp a favorite keeps when the answer to its read is thrown away,
// because the owner changed the favorites or the mode while it ran. That read
// never landed, so it doesn't count as a try: without this, adding a team and
// removing another a moment later left the new team on the retry wait, a
// full minute before its game showed.
inline uint32_t fav_stamp_after_drop(uint32_t stamp, bool stamped_by_dropped_read) {
  return stamped_by_dropped_read ? 0 : stamp;
}

// A favorite's live game is read again: is what changed since its last read
// (read_ms) too old to be news? Nobody reads it while another mode or a
// playlist without it is up, so a win can turn up days later: the board takes
// it with no splash, and Home Assistant gets no events for it. An hour, as
// showing.h's kAwayResumeMs: a short outage's win still counts, and so does
// one from the other game's turn (Switch every goes to 30 minutes). A game
// that hadn't started has nothing to celebrate, and its start is still sent.
static const uint32_t kFavNewsMs = 60u * 60u * 1000u;
inline bool fav_old_news(const GameSnapshot &last, uint32_t read_ms, uint32_t now) {
  return last.valid && last.state == GameState::IN && now - read_ms > kFavNewsMs;
}

// The stamp after a favorite's refresh failed, its team read or the read of
// the game that named. One with no game of its own (missing) is due after
// fav_read_due's retry already. One with its game would wait the whole
// refresh_ms, so its stamp moves back to make it due retry_ms after `now`: an
// outage doesn't use up the read.
inline uint32_t fav_stamp_after_fail(uint32_t stamp, bool missing, uint32_t now, uint32_t retry_ms,
                                     uint32_t refresh_ms) {
  return missing ? stamp : now - (refresh_ms - retry_ms);
}

// After a favorite's game poll failed: read its team again now? As
// reread_team_after_poll (poll_timing.h), once per game (again). A game under
// way takes two failed polls in a row (fails, this one included): a single
// 404 can be a hiccup, and the team read in the middle of a game is the one
// that can lose it. A final stays up for the time the owner set, then the
// team is read anyway.
inline bool reread_fav_after_poll(bool gone, bool throttled, bool again, GameState state, uint8_t fails) {
  if (state != GameState::PRE && (state != GameState::IN || fails < 2))
    return false;
  return reread_team_after_poll(false, gone, throttled, again);
}

struct FavRules {
  int64_t lockon_s{15 * 60};  // a game takes the panel this long before kickoff
  int64_t release_s{30};      // and keeps it this long after the final
  bool alternate{false};      // two locked games: flip between them (else the higher slot wins)
  int64_t rotate_s{5 * 60};   // flip interval when alternating
  int64_t dwell_s{10};        // seconds per card in the idle playlist
  int64_t countdown_s{0};     // and after a card with a countdown, the countdown's
  bool today_only{false};     // idle playlist: only games today (local time) or live
  int64_t day_start{0};       // today's local midnight, epoch seconds
  int64_t day_end{0};         // the next one
  // Only this list's games (playlists.h): a favorite outside the playlist
  // no longer locks on near its kickoff while the playlist plays.
  bool only_list{false};
};

struct FavChoice {
  int index{-1};  // slot to show, -1 when no favorite has a card
  bool locked{false};
  bool again{false};  // the playlist moved on and came back to the card already up (a playlist of one)
};

// A final seen while another favorite had the board waits this long for its
// turn (Stick with the higher team can keep it waiting). Later it is old news.
constexpr int64_t kFinalWaitS = 5 * 60;
// A final keeps the board this long before another favorite's game takes it,
// so a win is celebrated to its end (kCelebWinMs) and the score can be read.
constexpr int64_t kFinalFirstS = 15;

// The final has had its time on the board (After the final), or waited too
// long for a turn. A game fetched already final never had one coming.
inline bool fav_final_over(int64_t final_epoch, bool final_new, int64_t now, int64_t release_s) {
  return now - final_epoch >= (final_new && release_s < kFinalWaitS ? kFinalWaitS : release_s);
}

// On Stick with Score banner and Jump to the action both off, nothing reads the
// other favorites' games until the one on the board is over, hours later.
constexpr int64_t kFinalLateS = 5 * 60;

// There, when a game just found over went final, for After the final: now, or
// the last read of it when that is longer ago. It ended some time since, and a
// game that ended long ago doesn't keep a live one off the board. on_board: the
// board has had it since before last_read, or it was picked with the remote,
// so it gets its whole time however long ago that read was.
inline int64_t fav_final_epoch(int64_t now, int64_t last_read, bool on_board) {
  return on_board || last_read == 0 || now - last_read <= kFinalLateS ? now : last_read;
}

// When the turn of Take turns' game began, after a read. ended: the read saw
// that game end, which starts the turn again, so the final has one of its own
// and not what was left of the game's.
inline int64_t fav_turn_after_read(int64_t since, bool ended, int64_t now) { return ended ? now : since; }

inline bool fav_locked(const FavGame &g, int64_t now, const FavRules &r) {
  if (!g.valid)
    return false;
  switch (g.state) {
    case GameState::IN:
      return true;
    case GameState::PRE:
      // Includes kickoffs already past: ESPN can report PRE a poll or two late.
      // A TBD game has no kickoff to count down to; it locks once it starts.
      return !g.time_tbd && g.kickoff_epoch - now <= r.lockon_s;
    case GameState::POST:
      return g.final_epoch != 0 && !fav_final_over(g.final_epoch, g.final_new, now, r.release_s);
    default:
      return false;
  }
}

// A start held up, by weather say: ESPN still has the game before its start
// this long after it. A poll or two late is ESPN, not a delay.
constexpr int64_t kLateStartS = 15 * 60;
// Reads a FavGame or a GameSnapshot.
template<typename G> inline bool fav_start_late(const G &g, int64_t now) {
  return g.state == GameState::PRE && !g.time_tbd && now - g.kickoff_epoch > kLateStartS;
}

// Does a favorite's game that is off the board get polls of its own? While it
// is under way, or due to be (ESPN can say PRE a poll or two past kickoff):
// for Jump to the action and the score banner (extras), or for what Stick
// needs for a delayed start (pick_favorite), which is the delayed game itself,
// to see it begin, and with its countdown on the board the others, to see one
// that is on. Two favorites playing each other are covered by the board's own
// poll. What fills the gaps between reads (the ticker's other games, two or
// four games on screen) waits for these polls and no others, or it would wait
// for one that never comes. Reads GameSnapshots.
template<typename G> inline bool fav_side_polled(const G &g, const G &board, bool extras, bool stick, int64_t now) {
  if (!g.valid || g.event_id == board.event_id)
    return false;
  if (!extras && !(stick && (fav_start_late(board, now) || fav_start_late(g, now))))
    return false;
  return g.state == GameState::IN || (g.state == GameState::PRE && !g.time_tbd && g.kickoff_epoch <= now);
}

// A final nothing but the remote moves off the board yet: it waits for its
// turn, or its turn just began.
inline bool fav_final_first(const FavGame &g, int64_t now) {
  return g.valid && g.state == GameState::POST && g.final_epoch != 0 &&
         (g.final_new || now - g.final_epoch < kFinalFirstS);
}

// The final on the board has its first seconds, and then another favorite's
// game takes turns with it: a card between games put up now would be cut off
// by that game. other: another favorite's game is locked.
inline bool fav_final_then_game(const FavGame &board, bool other, int64_t now, const FavRules &r) {
  return r.alternate && other && fav_final_first(board, now);
}

// May the idle playlist show this card? `today` applies the today-only filter.
inline bool fav_idle_ok(const FavGame &g, int64_t now, const FavRules &r, bool today) {
  if (!g.valid)
    return false;
  if (g.state == GameState::IN)
    return true;
  if (g.horizon_s > 0) {
    if (g.state == GameState::PRE && g.kickoff_epoch - now > g.horizon_s)
      return false;
    if (g.state == GameState::POST && now - g.kickoff_epoch > g.horizon_s)
      return false;
  }
  if (!today)
    return true;
  int64_t day = g.time_tbd ? tbd_day_epoch(g.kickoff_epoch) : g.kickoff_epoch;
  return day >= r.day_start && day < r.day_end;
}

// How often Favorite teams reads a favorite's game that hasn't started, away
// from the board's own polls, so a start that is set, moved up or missing is
// seen: every hour in the day before the listed start, every 15 minutes on the
// day of a game with no start time yet, which nothing else tells apart from
// one under way. 0 is never: the team's six-hour read is enough.
inline uint32_t fav_look_every_ms(GameState state, int64_t kickoff, bool time_tbd, int64_t now) {
  if (state != GameState::PRE || kickoff <= 0)
    return 0;
  if (time_tbd)
    return now >= kickoff && now - kickoff < kFavTbdLateS ? 15u * 60u * 1000u : 0;
  return kickoff - now < 24 * 3600 ? 60u * 60u * 1000u : 0;
}

// Next entry after `from` that satisfies `ok`, wrapping; -1 if none.
template<typename F> static int fav_next_(const std::vector<FavGame> &games, int from, F ok) {
  int n = (int) games.size();
  for (int step = 1; step <= n; step++) {
    int i = ((from < 0 ? -1 : from) + step) % n;
    if (i < 0)
      i += n;
    if (ok(i))
      return i;
  }
  return -1;
}

// games: slot order = priority. current/shown_since: what is up now and since
// when. pinned: a slot picked with the remote, -1 for none. Two favorites
// playing each other take one turn, on the side of the one in the playlist,
// else the higher one, so the teams keep their places on the board.
inline FavChoice pick_favorite(const std::vector<FavGame> &games, int64_t now, const FavRules &r, int current,
                               int64_t shown_since, int pinned) {
  FavChoice c;
  if (games.empty())
    return c;
  auto plays = [&](int i) {
    return i >= 0 && i < (int) games.size() && (!r.only_list || games[i].in_list) && fav_locked(games[i], now, r);
  };
  auto locked = [&](int i) {
    if (!plays(i))
      return false;
    for (int j = 0; j < (int) games.size(); j++) {
      const bool ahead = games[j].in_list != games[i].in_list ? games[j].in_list : j < i;
      if (ahead && same_fav_game(games[i], games[j]) && plays(j))
        return false;  // the same game, shown from the other side
    }
    return true;
  };
  auto valid = [&](int i) { return i >= 0 && i < (int) games.size() && games[i].valid; };
  bool any_locked = false;
  for (int i = 0; i < (int) games.size(); i++)
    any_locked = any_locked || locked(i);

  if (any_locked) {
    c.locked = true;
    if (plays(pinned)) {
      c.index = pinned;
    } else if (!r.alternate) {
      // The higher slot, but its countdown doesn't hold the board through a
      // delay while another favorite's game is on, or its final still up.
      bool under_way = false;
      for (int i = 0; i < (int) games.size(); i++)
        under_way = under_way || (locked(i) && games[i].state != GameState::PRE);
      for (int i = 0; i < (int) games.size(); i++)
        if (locked(i) && !(under_way && fav_start_late(games[i], now))) {
          c.index = i;
          break;
        }
    } else {
      // A final seen while another game had the board takes it now, not at the
      // next flip. Two together go one after the other.
      const int fin = fav_next_(games, current, [&](int i) { return locked(i) && games[i].final_new; });
      if (locked(current) && (fav_final_first(games[current], now) || (fin < 0 && now - shown_since < r.rotate_s)))
        c.index = current;
      else
        c.index = fin >= 0 ? fin : fav_next_(games, current, locked);
    }
    return c;
  }

  // Idle playlist. A pinned card seeds it; dwell then moves on like any other.
  // Cards that pass the filters cycle. With none passing, the filters relax
  // one at a time (today only, then the season horizon) so the panel never
  // goes blank while it has cards.
  int level = 0;
  auto ok_at = [&](int i, int lv) {
    if (!valid(i) || !games[i].in_list)
      return false;
    if (lv >= 2)
      return true;
    return fav_idle_ok(games[i], now, r, lv == 0 && r.today_only);
  };
  for (; level < 2; level++) {
    bool any = false;
    for (int i = 0; i < (int) games.size() && !any; i++)
      any = ok_at(i, level);
    if (any)
      break;
  }
  auto ok = [&](int i) { return ok_at(i, level); };
  int64_t dwell = r.dwell_s + (valid(current) && games[current].countdown ? r.countdown_s : 0);
  // A remote press shows its card for the dwell even when a filter would skip it.
  if ((ok(current) || (current == pinned && valid(current))) && now - shown_since < dwell)
    c.index = current;
  else {
    c.index = fav_next_(games, current, ok);
    c.again = c.index >= 0 && c.index == current;
  }
  return c;
}

// Alternate's next flip in pick_favorite, in ms from now: 0 when it is due,
// UINT32_MAX when none is coming (Stick with the higher team, a locked game
// picked with the remote, or no other locked game to flip to). current and
// shown_since are pick_favorite's. The flip runs in the main loop's next
// job, which a ticker day read holds up (score_strip.h strip_stop).
inline uint32_t alternate_flip_in_ms(const FavRules &r, bool pinned_locked, bool other_locked,
                                     int64_t shown_since, int64_t now) {
  if (!r.alternate || pinned_locked || !other_locked)
    return UINT32_MAX;
  int64_t left = shown_since + r.rotate_s - now;
  if (left <= 0)
    return 0;
  return left >= (int64_t) (UINT32_MAX / 1000u) ? UINT32_MAX : (uint32_t) left * 1000u;
}

// The idle playlist's turn is in its last two seconds. It ends on the main
// loop's next job, a second or two late, so it still counts until three
// seconds past; by then no switch is coming.
inline bool fav_dwell_ending(int64_t shown_since, int64_t dwell_s, int64_t now) {
  const int64_t left = shown_since + dwell_s - now;
  return left <= 2 && left > -3;
}

// How long a game counts as at its action after the last poll that saw it
// there, so the touchdown that ends a red zone trip, or the run that clears
// the bases, still shows before the board goes back.
constexpr int64_t kActionHoldS = 60;
// Whether a game last seen at its action at action_epoch (0 = never) still
// counts as there. jumped_at is when the board jumped to it, 0 for every other
// game. The read behind a jump and the first one after it skip the owner's TV
// delay (tv_delay.h). Later ones wait, so none is up until the delay has
// passed since the jump, and the delay is added until one has shown the action.
inline bool action_holds(int64_t action_epoch, int64_t now, int64_t jumped_at, int delay_s) {
  const int wait_s = action_epoch < jumped_at + delay_s ? delay_s : 0;
  return action_epoch != 0 && now - action_epoch < kActionHoldS + wait_s;
}
// How far behind a side can be for the last two minutes to count, in
// points: one score in football, two possessions in basketball, a goal in
// hockey and soccer, two in lacrosse, which has four times as many.
inline int action_margin(Sport sport) {
  switch (sport) {
    case Sport::FOOTBALL:
      return 8;
    case Sport::BASKETBALL:
      return 6;
#if SPORT_LACROSSE()
    case Sport::LACROSSE:
      return 2;
#endif
    default:
      return 1;
  }
}

// The moment a fan would want to see: football in the red zone, the bases
// loaded, a volleyball match's fifth set or match point, or a close game in
// its last two minutes (or overtime). Baseball and volleyball have no clock,
// so nothing else counts there.
inline bool in_action(const GameSnapshot &g, League league) {
  if (!g.valid || g.state != GameState::IN || at_break(g))
    return false;
  Sport sport = league_sport(league);
  if (sport == Sport::BASEBALL) {
    const uint8_t loaded = Baseball::FIRST | Baseball::SECOND | Baseball::THIRD;
    return (g.mlb.half == Half::TOP || g.mlb.half == Half::BOTTOM) && (g.mlb.bases & loaded) == loaded;
  }
  if (sport == Sport::VOLLEYBALL)
    return g.period >= 5 || volleyball_match_point(g);
  if (sport == Sport::FOOTBALL && (g.is_red_zone || football_shootout(g)))
    return true;
#if LEAGUE_UFL()
  if (league == League::UFL && abs(g.team_score - g.opp_score) == 9)
    return g.period >= 4 && clock_seconds(g.display_clock) >= 0 && clock_seconds(g.display_clock) <= 120;
#endif
  if (abs(g.team_score - g.opp_score) > action_margin(sport))
    return false;
#if LEAGUE_GLEAGUE()
  if (g.nba.ot_played >= 0)
    return true;  // an overtime with no clock
#endif
  int clock = clock_seconds(g.display_clock);
  if (clock < 0)
    return false;
  if (sport == Sport::SOCCER)
    return g.period >= 2 && clock >= 88 * 60;  // soccer's clock counts up; extra time counts too
  uint8_t last = sport == Sport::BASKETBALL ? g.nba.regulation : detail::regulation(league).periods;
  return g.period >= last && clock <= 120;
}

// Jump to the action: the favorite to put up in place of `base` (the slot
// pick_favorite chose) for its action, -1 to leave the board on base.
// `current` is on the board now: a game already up for its action keeps the
// board while the action lasts, and when no game is at its action the board
// goes back to base.
inline int action_favorite(const std::vector<FavGame> &games, int base, int current) {
  auto act = [&](int i) {
    return i >= 0 && i < (int) games.size() && games[i].valid && games[i].state == GameState::IN && games[i].action;
  };
  if (act(base))
    return -1;
  if (act(current))
    return current;
  for (int i = 0; i < (int) games.size(); i++) {
    if (!act(i))
      continue;
    // Two favorites playing each other: the side pick_favorite shows.
    for (int j = i + 1; j < (int) games.size() && !games[i].in_list; j++)
      if (games[j].in_list && act(j) && same_fav_game(games[i], games[j]))
        return j;
    return i;
  }
  return -1;
}

// What a read of a game says to the card of the other favorite in it, read
// from the other side: where the game stands, so that card isn't left on an
// old score to celebrate again, nor on a live game after the final. Its other
// details wait for its own read.
inline void read_other_side(const GameSnapshot &read, GameSnapshot &card) {
  card.read_no = read.read_no;
  card.state = read.state;
  card.completed = read.completed;
  card.kickoff_epoch = read.kickoff_epoch;
  card.time_tbd = read.time_tbd;
  card.period = read.period;
  card.display_clock = read.display_clock;
  card.short_detail = read.short_detail;
  card.mlb.outs = read.mlb.outs;
  card.team_score = read.opp_score;
  card.opp_score = read.team_score;
  card.soc.team_shootout = read.soc.opp_shootout;
  card.soc.opp_shootout = read.soc.team_shootout;
#if SOCCER_TWO_LEGS()
  card.soc.leg = read.soc.leg;
  card.soc.team_total = read.soc.opp_total;
  card.soc.opp_total = read.soc.team_total;
  card.soc.through = (int8_t) -read.soc.through;
#endif
}

// The banner when another favorite scores: "KC TD, 21-17", the favorite's
// score first. Football leaves out the extra point and other one or two
// point plays, which follow the touchdown a poll later. Basketball has none:
// it scores every trip down the floor. "" when there is nothing to say.
// opp_too: the other side is a favorite as well, so its score counts when
// ours didn't move.
inline std::string fav_score_banner(const GameSnapshot &prev, const GameSnapshot &cur, bool opp_too = false) {
  if (!prev.valid || !cur.valid || prev.event_id != cur.event_id || prev.state != GameState::IN ||
      cur.state != GameState::IN)
    return "";
  int delta = cur.team_score - prev.team_score;
  const bool theirs = delta <= 0 && opp_too;
  if (theirs)
    delta = cur.opp_score - prev.opp_score;
  if (delta <= 0)
    return "";
  std::string word;
  switch (cur.sport) {
    case Sport::FOOTBALL:
#if LEAGUE_UFL()
      if (cur.three_try)
        break;
#endif
      if (delta >= 6)
        word = "TD";
      else if (delta >= 3)
        word = "FG";
      break;
    case Sport::BASEBALL:
      word = baseball_home_run(cur) ? "HR" : delta == 1 ? "RUN" : std::to_string(delta) + " RUNS";
      break;
    case Sport::HOCKEY:
    case Sport::SOCCER:
      word = "GOAL";
      break;
    case Sport::LACROSSE:
      if (is_lacrosse(cur.sport))  // no bytes in a build without it
        word = "GOAL";
      break;
    case Sport::VOLLEYBALL:
      word = "SET";
      break;
    case Sport::BASKETBALL:
    case Sport::GOLF:
      break;
  }
  if (word.empty())
    return "";
  if (theirs)
    return cur.opp_abbr + " " + word + ", " + std::to_string(cur.opp_score) + "-" + std::to_string(cur.team_score);
  return cur.team_abbr + " " + word + ", " + std::to_string(cur.team_score) + "-" + std::to_string(cur.opp_score);
}

// The favorite Home Assistant reports while the idle playlist rotates, so its
// sensors don't change with every card: the next kickoff, else the first slot
// with a card, among the playlist being played. -1 when none has one.
inline int followed_favorite(const std::vector<FavGame> &games) {
  int best = -1;
  for (int i = 0; i < (int) games.size(); i++) {
    const FavGame &g = games[i];
    if (!g.valid || !g.in_list)
      continue;
    if (best < 0) {
      best = i;
      continue;
    }
    const FavGame &b = games[best];
    if (g.state == GameState::PRE && (b.state != GameState::PRE || g.kickoff_epoch < b.kickoff_epoch))
      best = i;
  }
  return best;
}

// ---- Favorites take over (Live games) ----------------------------------------
// Live games keeps its rotation, but a game a favorite plays in takes the
// board while it is live. Two favorites live at once follow Favorites' own
// rule: stick with the one higher in the list, or alternate on the rotate timer.

// One favorite team. ESPN team ids are per league, soccer's for them all (same_clubs).
struct FavRef {
  uint8_t league{0};
  uint32_t id{0};
};

// The ids of the favorites that can play in one league (same_clubs), for a
// read of its games.
inline std::vector<uint32_t> watched_ids(const std::vector<FavRef> &favs, uint8_t league) {
  std::vector<uint32_t> ids;
  for (const auto &f : favs)
    if (same_clubs(f.league, league))
      ids.push_back(f.id);
  return ids;
}

// The list position (the priority) of the best favorite playing in g, -1
// when no favorite is.
inline int live_fav_rank(const LiveGame &g, const std::vector<FavRef> &favs) {
  for (int i = 0; i < (int) favs.size(); i++)
    if (same_clubs(favs[i].league, g.league) && favs[i].id != 0 && (favs[i].id == g.away_id || favs[i].id == g.home_id))
      return i;
  return -1;
}

// The favorite that is the board's own side, for a game back after a restart;
// -1 when it is no favorite.
inline int live_fav_side(uint8_t league, uint32_t team, const std::vector<FavRef> &favs) {
  LiveGame g;
  g.league = league;
  g.away_id = team;
  return live_fav_rank(g, favs);
}

// How many of the games are a favorite's: with fewer than two, Alternate has
// no other to move to and a favorite's game stays (take_over_pick).
inline int live_fav_games(const LiveList &live, const std::vector<FavRef> &favs) {
  int n = 0;
  for (const LiveGame &g : live)
    n += live_fav_rank(g, favs) >= 0;
  return n;
}

// The live game to lock onto, as an index into live, or -1 to leave the pick
// to the rotation. current is the game on the board; skip_current leaves it
// out (it ended, though the scan may still list it as in progress). With
// alternate, a rotate scan (Switch every) with the board on one favorite's
// game moves to the next favorite's, in list order, wrapping; a lone
// favorite's game stays. Any other scan with alternate (a kickoff) keeps the
// favorite's game on the board while it is still on.
inline int take_over_pick(const LiveList &live, const std::vector<FavRef> &favs,
                          const std::string &current, bool skip_current, bool alternate, bool rotate = true) {
  // Candidates by priority: (rank, index), insertion-sorted, a few at most.
  std::vector<std::pair<int, int>> cand;
  for (int i = 0; i < (int) live.size(); i++) {
    if (skip_current && !current.empty() && live[i].event_id == current)
      continue;
    int r = live_fav_rank(live[i], favs);
    if (r < 0)
      continue;
    auto at = cand.begin();
    while (at != cand.end() && at->first <= r)
      ++at;
    cand.insert(at, {r, i});
  }
  if (cand.empty())
    return -1;
  if (!alternate)
    return cand[0].second;
  for (size_t k = 0; k < cand.size(); k++)
    if (!current.empty() && live[cand[k].second].event_id == current)
      return cand[rotate ? (k + 1) % cand.size() : k].second;
  return cand[0].second;
}

// When to scan again for a favorite's kickoff: at the earliest kickoff the
// last scan saw for one (0 for none). A kickoff already past means ESPN still
// says "pre": look again in two minutes, and after twenty, every ten, so a
// delayed start doesn't keep the panel reading scoreboards.
inline int64_t take_over_rescan_at(int64_t now, int64_t fav_kickoff) {
  if (fav_kickoff <= 0)
    return 0;
  if (fav_kickoff > now)
    return fav_kickoff;
  return now + (now - fav_kickoff < 20 * 60 ? 2 * 60 : 10 * 60);
}

// The same for Live games back, after a restart, on the game it followed
// before (startup.h, LiveCache): it got there with no scan, so nothing has
// said when another favorite's game starts. With a favorite's game up
// (live_fav, its place in the list) the scan is due now: it stays on that game
// unless take_over_pick has another. Any other game keeps what was set: a scan
// can move a random pick to another game, and a restart shouldn't.
inline int64_t take_over_rescan_back(int live_fav, int64_t scan_at) { return live_fav >= 0 ? 1 : scan_at; }

// What Live games knows of its favorites once that game is back: whose it is
// (live_fav, -1 for nobody's) and when the next scan for another favorite's
// kickoff is due. team is the board's own side. Without Take over neither
// changes.
struct LiveBack {
  int live_fav;
  int64_t scan_at;
};
inline LiveBack live_back(bool take_over, uint8_t league, uint32_t team, const std::vector<FavRef> &favs,
                          const LiveBack &was) {
  if (!take_over)
    return was;
  const int fav = live_fav_side(league, team, favs);
  return {fav, take_over_rescan_back(fav, was.scan_at)};
}

// The same after a scan where a league's read failed: that league's favorite
// kickoff can be missing from `next`, so the rescan already set stays when it
// comes sooner. One already due moves two minutes out, so a league that keeps
// failing is retried without a scan on every poll.
inline int64_t take_over_rescan_keep(int64_t now, int64_t next, int64_t prev) {
  if (prev == 0)
    return next;
  int64_t kept = prev > now ? prev : now + 2 * 60;
  return next == 0 || kept < next ? kept : next;
}

}  // namespace espn
