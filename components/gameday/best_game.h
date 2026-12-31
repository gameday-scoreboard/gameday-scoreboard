// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// Live games' "Pick the best game": which game in progress a fan would flip
// to, from what the day's scan already reads (score, period, clock, AP
// rank), and the upset alert when a ranked side trails late. Pure, no
// ESPHome includes, so the host tests compile it directly.
#pragma once

#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

#include "espn_parse.h"
#include "leagues.h"

namespace espn {

// The game counts as late from here (per mille of regulation): the fourth
// quarter, the last ten minutes of a college basketball game, the 7th inning
// (softball's 6th).
constexpr int kLateProgress = 750;
// What a game already on the board gets on top of its own interest, so the
// pick moves only for a clearly better game, not a field goal's worth.
constexpr int kBestStickBonus = 25;
constexpr uint32_t kUpsetColor = 0xC8102E;

namespace detail {

struct Regulation {
  uint8_t periods;
  int16_t period_s;  // 0: no clock (baseball, volleyball)
};

inline Regulation regulation(League league) {
  if (league == League::WNBA || league == League::WCBB)
    return {4, 600};
  if (league == League::MCBB)
    return {2, 1200};
  if (league == League::PLL)
    return {4, 720};
#if LEAGUE_CSOFT()
  if (league == League::CSOFT)
    return {7, 0};
#endif
  switch (league_sport(league)) {
    case Sport::BASKETBALL:
      return {4, 720};
    case Sport::HOCKEY:
      return {3, 1200};
    case Sport::BASEBALL:
      return {9, 0};
    case Sport::SOCCER:
      return {2, 2700};
    case Sport::VOLLEYBALL:
      return {5, 0};
    case Sport::FOOTBALL:
    case Sport::LACROSSE:
    case Sport::GOLF:  // no head to head games
      break;
  }
  return {4, 900};
}

}  // namespace detail

// ESPN's display clock in seconds: "8:27", "12.3" (basketball's last
// minute) and soccer's elapsed "65'" or "90'+3'". -1 when there is none.
inline int clock_seconds(const std::string &c) {
  if (c.empty() || c[0] < '0' || c[0] > '9')
    return -1;
  // Held to four digits a part, so nonsense from the feed can't overflow.
  long a = strtol(c.c_str(), nullptr, 10);
  if (a > 9999)
    return -1;
  size_t colon = c.find(':');
  if (colon != std::string::npos) {
    long b = strtol(c.c_str() + colon + 1, nullptr, 10);
    return b < 0 || b > 9999 ? -1 : (int) (a * 60 + b);
  }
  if (c.find('\'') != std::string::npos)
    return (int) a * 60;
  return (int) a;
}

// How far through regulation the game is, 0 to 1000. A clock that runs down
// (football, basketball, hockey) is the time left in the period; soccer's
// counts up from kickoff.
inline int game_progress(League league, int period, int clock_s) {
  detail::Regulation r = detail::regulation(league);
  if (period <= 0)
    return 0;
  if (period > r.periods)
    return 1000;
  int p;
  if (r.period_s == 0) {
    p = period * 1000 / r.periods;  // an inning under way counts as played
  } else if (league_sport(league) == Sport::SOCCER) {
    p = clock_s < 0 ? (period - 1) * 500 : clock_s * 1000 / (r.periods * r.period_s);
  } else {
    int left = clock_s < 0 || clock_s > r.period_s ? r.period_s : clock_s;
    p = ((period - 1) * r.period_s + r.period_s - left) * 1000 / (r.periods * r.period_s);
  }
  return p < 0 ? 0 : p > 1000 ? 1000 : p;
}

inline bool in_overtime(League league, int period) { return period > detail::regulation(league).periods; }

// Late in the game: past kLateProgress, or overtime. In volleyball a side
// with two sets is one from the match, whichever set it is.
inline bool late_in_game(const LiveGame &g) {
  League league = (League) g.league;
  if (league_sport(league) == Sport::VOLLEYBALL && (g.away_score >= 2 || g.home_score >= 2))
    return true;
  return in_overtime(league, g.period) || game_progress(league, g.period, g.clock_s) >= kLateProgress;
}

// The better-ranked side trails late, or in overtime. Only college games
// carry an AP rank, so the pro leagues never alert.
inline bool upset_alert(const LiveGame &g) {
  if (g.away_rank == g.home_rank)
    return false;  // neither ranked, or (never in practice) the same rank
  if (!late_in_game(g))
    return false;
  return g.away_rank < g.home_rank ? g.away_score < g.home_score : g.home_score < g.away_score;
}

// How much a fan would want to watch this game now: close beats lopsided,
// more so the later it is; overtime, an AP rank and an upset alert add on.
inline int live_interest(const LiveGame &g) {
  League league = (League) g.league;
  int margin = abs(g.away_score - g.home_score);
  int units;  // the margin in scores the trailing side needs
  switch (league_sport(league)) {
    case Sport::FOOTBALL:
      units = (margin + 7) / 8;
#if LEAGUE_UFL()
      if (league == League::UFL)
        units = (margin + 8) / 9;  // a touchdown and its try from the 8
#endif
      break;
    case Sport::BASKETBALL:
      units = (margin + 2) / 3;
      break;
    case Sport::VOLLEYBALL:
      units = margin * 2;  // sets: two behind is nearly over
      break;
#if SPORT_LACROSSE()
    case Sport::LACROSSE:
      units = (margin + 1) / 2;
      break;
#endif
    default:
      units = margin;
      break;
  }
  int close = units >= 4 ? 0 : (4 - units) * 25;
  int score = close * (1000 + 2 * game_progress(league, g.period, g.clock_s)) / 1000;
  if (in_overtime(league, g.period))
    score += 300;
  uint8_t best = g.away_rank < g.home_rank ? g.away_rank : g.home_rank;
  uint8_t other = g.away_rank < g.home_rank ? g.home_rank : g.away_rank;
  if (best >= 1 && best <= 25)
    score += (26 - best) * 2;
  if (other >= 1 && other <= 25)
    score += 25;
  if (upset_alert(g))
    score += 200;
  return score;
}

// The index of the game to follow, the one on the board (current) winning
// near-ties. current_over: the board's poll saw it end, though the scan may
// still list it; any other game goes first. 0 for an empty list.
inline size_t best_live_game(const LiveList &games, const std::string &current,
                             bool current_over = false) {
  size_t best = 0;
  int top = -1;
  for (size_t i = 0; i < games.size(); i++) {
    bool cur = !current.empty() && games[i].event_id == current;
    if (cur && current_over && games.size() > 1)
      continue;
    int s = live_interest(games[i]) + (cur ? kBestStickBonus : 0);
    if (s > top) {
      top = s;
      best = i;
    }
  }
  return best;
}

// The game on the board is between plays long enough to leave it: the end
// of a quarter, period or half inning, halftime, a hockey intermission to the
// faceoff, or not in progress at all. Never in the middle of a drive.
inline bool at_break(const GameSnapshot &g) {
  if (!g.valid || g.state != GameState::IN)
    return true;
  const std::string &d = g.short_detail;
  return d.rfind("End", 0) == 0 || d.rfind("Mid", 0) == 0 || d.rfind("Halftime", 0) == 0 || d == "HT" ||
         hockey_late_intermission(g) || volleyball_set_over(g);
}

// When Pick the best game may leave the game on the board: at a break, and
// for soccer, whose clock never stops, once a match reaches 45' (the first
// half's last minute and its stoppage time, "45'+2'") and from 90' on; the
// second half starts at 46'. Play is still on then, so at_break stays false
// for Jump to the action (in_action).
inline bool pick_break(const GameSnapshot &g) {
  if (at_break(g))
    return true;
  const std::string &d = g.short_detail;
  if (g.sport != Sport::SOCCER || d.empty() || d[0] < '0' || d[0] > '9')
    return false;
  int minute = 0;
  for (size_t i = 0; i < d.size() && i < 3 && d[i] >= '0' && d[i] <= '9'; i++)
    minute = minute * 10 + (d[i] - '0');
  return minute == 45 || minute >= 90;
}

// Live games following a game: whether this cycle looks for another one.
// elapsed_ms since the last look, switch_ms the owner's Switch every.
// - Stick with a favorite's game up (held): a slow look, Switch every but at
//   least 5 minutes, so a higher favorite that went live without a kickoff
//   time (TBD) still takes the board.
// - Alternate with a favorite's game up (on_fav), or a random pick (not
//   best): the plain timer.
// - Pick the best game: only at a break in the game, and once per break
//   (break_looked: a look at this break kept the game), so a long
//   intermission doesn't scan every minute.
inline bool rotate_due(uint32_t elapsed_ms, uint32_t switch_ms, bool held, bool on_fav, bool best, bool at_brk,
                       bool break_looked) {
  if (held)
    return elapsed_ms >= (switch_ms > 5u * 60 * 1000 ? switch_ms : 5u * 60 * 1000);
  if (elapsed_ms < switch_ms)
    return false;
  if (on_fav || !best)
    return true;
  return at_brk && !break_looked;
}

// Whether the next switch comes on the plain timer. Stick with a favorite up
// (held) and Pick the best game wait on more than the timer.
inline bool rotate_on_timer(bool held, bool on_fav, bool best) { return !held && (on_fav || !best); }

// Whether Live games gives the board to another game by itself when this one's
// turn is up. fresh: the last scan is new enough to say (rotate_list_fresh).
// It isn't after minutes away from the board, until the next switch scans.
// games: how many that scan found, or for a favorite's how many favorites'
// (live_fav_games). With one, the switch keeps it.
enum class LiveTurn : uint8_t { STAYS, ENDS, UNKNOWN };
inline LiveTurn live_turn(bool held, bool on_fav, bool best, bool fresh, int games) {
  if (!rotate_on_timer(held, on_fav, best))
    return LiveTurn::STAYS;
  if (!fresh)
    return LiveTurn::UNKNOWN;
  return games < 2 ? LiveTurn::STAYS : LiveTurn::ENDS;
}

// How long the next read may wait so a Switch every that runs on the plain
// timer (rotate_due) is looked at on time: what's left of switch_ms, or
// interval_ms when that comes first. A game's read every 10 s (IN_INTERVAL)
// otherwise rounds the switch up to the next read: 5 s came every 10.6 s and
// 15 s every 21 s on a MoonHub75 bench, 2026-12-06. Off the plain timer
// (rotate_on_timer) it is the plain interval.
inline uint32_t rotate_wait_ms(uint32_t interval_ms, uint32_t elapsed_ms, uint32_t switch_ms, bool held,
                               bool on_fav, bool best) {
  if (!rotate_on_timer(held, on_fav, best))
    return interval_ms;
  uint32_t left = elapsed_ms >= switch_ms ? 0 : switch_ms - elapsed_ms;
  return left < interval_ms ? left : interval_ms;
}

// Live games with Switch every under a minute: whether a switch picks from
// the games the last full scan found instead of reading every league again.
// A scan reads each league's scoreboard, about a second apiece, so at 5 s the
// panel would scan without a break and a switch would come long after its
// time. The list is used while it is younger than a minute, the shortest
// switch before seconds came in, so the panel reads the leagues no more often
// than a 1 minute switch did, and only when the owner hasn't changed what the
// panel follows since (same_follow). A fresh list with no other game in it
// means stay: nothing else was on a moment ago.
constexpr uint32_t kRotateListMaxAgeMs = 60u * 1000;
inline bool rotate_list_fresh(uint32_t now, uint32_t list_ms, int switch_s, bool same_follow) {
  return switch_s < 60 && list_ms != 0 && now - list_ms < kRotateListMaxAgeMs && same_follow;
}

// How much sooner than Switch every a switch under a minute starts when it
// will read every league: the time the last such scan took, at most half the
// switch. The timer starts when a scan is applied, so without this a switch
// that scans lands that much late: 30 s came every 31.6 s and 45 s every
// 46.7 s on a MoonHub75 bench, 2026-12-07, every second switch about 4 s
// late. due_at is when the switch is due on the plain timer; a list still
// fresh then means a switch from the list, which starts on time.
inline uint32_t rotate_lead_ms(uint32_t due_at, uint32_t list_ms, int switch_s, bool same_follow,
                               uint32_t scan_ms) {
  if (switch_s >= 60 || rotate_list_fresh(due_at, list_ms, switch_s, same_follow))
    return 0;
  uint32_t half = (uint32_t) switch_s * 500u;
  return scan_ms < half ? scan_ms : half;
}

// Two or four games on one screen in Live games are picked from the last look
// at the leagues. The board looks when it may leave its own game, which with
// Pick the best game can be a quarter away, and after a restart it goes back
// to its game with no look at all. So with a list this old, or none, the
// leagues are read for that list alone and the board keeps its game. list_ms
// is when the list came in and look_ms when such a look last started or failed,
// 0 for neither. own_first: such a look was given up on and the board hasn't
// read its own game since. That read goes next, or looks that hang one after
// another would leave the board's score where it was.
constexpr uint32_t kGamesLookMs = 3u * 60 * 1000, kGamesLookRetryMs = 60u * 1000;
inline bool games_look_due(uint32_t now, uint32_t list_ms, uint32_t look_ms, bool own_first) {
  if (own_first)
    return false;
  if (look_ms != 0 && now - look_ms < kGamesLookRetryMs)
    return false;
  return list_ms == 0 || now - list_ms >= kGamesLookMs;
}
// Such a look is over. The wait after one that failed counts from here: counted
// from its start, one that took a minute to fail made the next due at once, and
// the board's own game was never read.
inline void games_look_over(bool ok, uint32_t now, uint32_t &list_ms, uint32_t &look_ms) {
  (ok ? list_ms : look_ms) = now == 0 ? 1 : now;
}

// Switch every while two or four games can be on the screen, which hides the
// game it switches: never under 10 s. Their own reads need 6 s before the
// board's next one (score_strip.h kStripGapMs), and at 5 s that never comes.
constexpr int kGamesSwitchS = 10;
inline int games_switch_s(int switch_s, bool games) {
  return games && switch_s < kGamesSwitchS ? kGamesSwitchS : switch_s;
}

// Live games between a switch and the new game's first read: the pick is
// made and the board's game emptied until that read lands, which at Switch
// every 5 s is every 5 s. The game was live when the scan listed it, so it
// still counts as a live game for the update and the night (update_nudge.h,
// auto_update.h, night.h): without this, "Update ready" could take the
// ticker, or an update install, in the gap. picked: Live games follows a
// pick (not the fallback team or nothing live). A read that never lands lets
// go after kPickFirstReadMs.
constexpr uint32_t kPickFirstReadMs = 30u * 1000;
inline bool pick_awaits_read(bool picked, bool board_valid, uint32_t picked_ms, uint32_t now) {
  return picked && !board_valid && picked_ms != 0 && now - picked_ms < kPickFirstReadMs;
}

// Whether the game leaders read (game_leaders.h) fits before a switch on
// Switch every's plain timer: the read and then the card's 10 s turn. At 5
// and 10 s neither fits, and the read only made the switch late. 146 reads
// logged on bench panels in December 2026 took 0.25 to 10 s, 0.9 s at the
// median and under 4.8 s for 9 in 10, so the read gets 5 s. Off the plain
// timer the switch waits for a break, and the read goes as before
// (live_turn).
constexpr uint32_t kLeadersRoomMs = 15u * 1000;
inline bool leaders_fit(uint32_t elapsed_ms, uint32_t switch_ms) {
  uint32_t left = elapsed_ms >= switch_ms ? 0 : switch_ms - elapsed_ms;
  return left >= kLeadersRoomMs;
}

// A Live games scan picked the game already on the board, read from the same
// side: keep it as it is, its last read included, so a score on the next
// read is still compared against the one before and gets its splash. That
// holds however the game was picked (Pick the best game on or off, or a
// favorite's game). A different game or side, a game the board saw end, or a
// board that isn't following a live game (nothing live, or the owner's own
// team filling in: following false) starts fresh.
inline bool keep_on_rescan(const GameSnapshot &board, const std::string &board_event, uint32_t board_side,
                           bool following, const std::string &picked_event, uint32_t picked_side) {
  return following && board.valid && board.state == GameState::IN && !board_event.empty() &&
         picked_event == board_event && picked_side == board_side;
}

// The followed game as the scan would list it, from a poll of it, for the
// upset check between scans. Live games put the away side in team.
inline LiveGame live_view(const GameSnapshot &g, uint8_t league, uint8_t away_rank, uint8_t home_rank) {
  LiveGame v;
  v.league = league;
  v.event_id = g.event_id;
  v.away_score = (int16_t) g.team_score;
  v.home_score = (int16_t) g.opp_score;
  v.period = (uint8_t) (g.period < 0 ? 0 : g.period > 255 ? 255 : g.period);
  v.clock_s = clock_seconds(g.display_clock);
  v.away_rank = away_rank;
  v.home_rank = home_rank;
  return v;
}

// The switch's bits in the saved live byte (Prefs8::live). It started on
// with kLiveRandom set meaning off, so a saved 0 was on. It is off by
// default now, for every panel: on takes kLiveBest, which every byte saved
// before has clear, so each panel comes up off once and keeps what its
// owner sets after that. kLiveRandom still follows the switch, so firmware
// from before reads the same choice after a rollback, and a panel turned
// off there stays off here.
constexpr uint8_t kLiveRandom = 1;
constexpr uint8_t kLiveBest = 2;

inline bool best_game_on(uint8_t live) { return (live & kLiveBest) != 0 && (live & kLiveRandom) == 0; }

inline uint8_t best_game_set(uint8_t live, bool on) {
  return on ? (uint8_t) ((live | kLiveBest) & ~kLiveRandom) : (uint8_t) ((live & ~kLiveBest) | kLiveRandom);
}

}  // namespace espn
