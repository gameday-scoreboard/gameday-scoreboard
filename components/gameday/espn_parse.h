// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// Pure ESPN parsing and game logic. No ESPHome includes so the host test
// binary can compile this file directly.
#pragma once

#include <cstdint>
#include <ctime>
#include <string>
#include <vector>

#include "byte_source.h"
#include "golf.h"
#include "psram.h"
#include "rankings.h"
#include "season.h"
#include "teams.h"
#include "tourney.h"
#include "trouble.h"

namespace espn {

enum class GameState : uint8_t { NOT_FOUND, PRE, IN, POST };

// What the team endpoint tells us about the next game.
struct Schedule {
  bool valid{false};
  uint8_t league{0};  // League as uint8_t; set for live-mode games
  std::string event_id;
  int64_t kickoff_epoch{0};
  bool time_tbd{false};  // no kickoff time yet: kickoff_epoch is ESPN's midnight Eastern placeholder
  uint32_t group{0};
  std::string team_color;
  std::string team_record;
  const char *comp_slug{nullptr};  // a kCups slug when the game is in that cup, nullptr for the league
  bool next_final{false};          // the team endpoint's next event is already over (ESPN lags)
  // The other side of event_id, so its logo can download early. 0 when the
  // team endpoint did not say.
  uint32_t opp_id{0};
  std::string opp_abbr;
  int8_t home{-1};  // the team at home 1, away 0, -1 when the team endpoint did not say
  bool neutral{false};  // ESPN's neutralSite: a bowl, a tournament game, neither side at home
};

enum class Half : uint8_t { NONE, TOP, MID, BOTTOM, END };

// Baseball's live state. Zero or -1 when the document has none (pre-game,
// finals, between half innings).
struct Baseball {
  static constexpr uint8_t FIRST = 1, SECOND = 2, THIRD = 4;
  int8_t balls{-1}, strikes{-1}, outs{-1};
  uint8_t bases{0};  // FIRST | SECOND | THIRD
  Half half{Half::NONE};
  int team_hits{0}, opp_hits{0}, team_errors{0}, opp_errors{0};
  std::string batter, pitcher;               // "A. Riley", while a half inning is on
  std::string team_probable, opp_probable;   // starting pitchers, pre-game
  std::string series;                        // "LAD lead series 2-1", postseason
  std::string play_type;                     // last play's type: "Home Run", "Ball"
#if LEAGUE_CBASE() || LEAGUE_CSOFT()
  bool college{false};
  uint8_t innings{9};  // a full game's: 7 in softball and in college baseball's short games
#else
  static constexpr bool college = false;
  static constexpr uint8_t innings = 9;
#endif
};

// One goal from a soccer event's details. Names are plain ASCII (the panel
// fonts have no accents) with the initial dropped: "Saka", "Alan Patrick".
struct SoccerGoal {
  std::string clock;  // "52'", "45'+3'"
  std::string name;
  uint32_t player{0};  // ESPN's athlete id, 0 when the goal came without one
  bool ours{false};  // counts for our side; an own goal counts for the side it helped
  bool own_goal{false}, penalty{false};
};

// Soccer's goals and cards (the event's details), form, shootout, match
// stats and three-way odds. Empty, zero or -1 when the document has none.
struct Soccer {
  std::string status;             // ESPN's status name: "STATUS_HALFTIME", "STATUS_FINAL_PEN"
  std::vector<SoccerGoal> goals;  // in match order
  int team_reds{0}, opp_reds{0}, team_yellows{0}, opp_yellows{0};
  std::string last_event;                      // newest goal or card: "85' Yellow Card: R. Garro (COR)"
  std::string team_form, opp_form;             // last five results, oldest first: "WWWWL"
  int team_shootout{-1}, opp_shootout{-1};     // penalty shootout goals
  std::string team_line, draw_line, opp_line;  // moneyline before kickoff: "-275", "+425", "+700"
  std::string team_possession, opp_possession;  // percent: "58.1"
  int team_shots{-1}, opp_shots{-1}, team_on_target{-1}, opp_on_target{-1};
  std::string note;  // "UEFA Champions League, League Phase"
#if SOCCER_TWO_LEGS()
  uint8_t leg{0};                         // 1 or 2 in a two-leg tie, 0 in any other game
  int8_t team_total{-1}, opp_total{-1};   // in a second leg, the goals over both, live too
  int8_t through{0};                      // after a second leg: 1 we go through, -1 they do, 0 not known
#endif
};

// Where a basketball game is, from ESPN's status name.
enum class Phase : uint8_t { OTHER, PLAY, END_PERIOD, HALFTIME };

// Basketball (NBA, WNBA, men's college). The series fields are set only for
// a playoff game.
struct Basketball {
  uint8_t regulation{4};  // periods before overtime: 4 quarters, or 2 halves in college
  Phase phase{Phase::OTHER};
  std::string series;                  // ESPN's line: "ATL leads series 1-0"
  int8_t team_wins{-1}, opp_wins{-1};  // series wins so far, -1 outside a series
  // Each side's points leader in this game, "Edwards 24", while it is on;
  // "" before anyone scores or when ESPN lists none.
  std::string team_scorer, opp_scorer;
  // Each side's team stats in this game; `has` only when ESPN sent them all.
  struct Box {
    bool has{false};
    bool has_ft{false};  // the free throws too
    uint8_t fg_made{0}, fg_tried{0}, three_made{0}, three_tried{0}, rebounds{0}, ft_made{0}, ft_tried{0};
  };
  Box team_box, opp_box;
  // Each side's rebounds or assists leader, whichever is more of a night,
  // "Roman 9 reb"; "" under 3 of each. Arrays, not strings, as hockey's goal
  // is.
  char team_extra[24]{}, opp_extra[24]{};
#if LEAGUE_GLEAGUE()
  // Seconds played of a G League overtime, which has no clock
  // (target_overtime, sport_basketball.cpp); -1 anywhere else.
  int16_t ot_played{-1};
#endif
};

// Hockey's extras. ESPN's period 5 is the shootout in an NHL regular-season
// or preseason game and 2OT in the playoffs. College is another game: a
// regular-season game can end tied after a 5-minute overtime ("Final/OT",
// period 4; ESPN never shows a conference's shootout), a conference
// tournament (still season type 2) plays 20-minute overtimes, and the NCAA
// tournament can go to "Final/2OT", so its period 5 is always 2OT. ESPN does
// show a women's conference shootout ("Final/SO", the score still level), so
// there its words tell the two apart. The PWHL plays by the NHL's rules.
struct Hockey {
  bool playoffs{false};  // season type 3
  bool college{false};   // college hockey (the event's uid names ESPN's league, 91 or the women's 92)
#if LEAGUE_WCHK()
  bool college_so{false};  // a women's college shootout
#endif
#if LEAGUE_PWHL()
  bool pwhl{false};  // the event's uid names ESPN's league 24531
#endif
  std::string series;    // "CAR leads series 2-0", playoffs
  // Shots on goal: the other goalie's saves plus the side's goals, so a
  // shootout's attempts stay out. -1 when ESPN sends no stats.
  int16_t team_shots{-1}, opp_shots{-1};
  // The goal in this read's last play, if it is one. ESPN keeps only the
  // newest play, so GoalHolds keeps it past this read. goal_score is both
  // sides' goals with it in, 0 for none. Plain arrays, not strings: the
  // snapshot is copied in many places, and a string adds code to every copy.
  uint8_t goal_period{0};
  uint16_t goal_score{0};
  char goal_clock[6]{};  // "12:04"
  char goal_name[24]{};  // "McDavid", cut to fit
  // For the big plays (celeb_hockey.h), while the game is on. ESPN's goal
  // leaders for this game list every scorer with the id and the count;
  // these keep each side's players on two goals or more, enough to see a
  // third. Most games have none.
  struct Scorer {
    uint32_t id{0};
    uint8_t goals{0};
  };
  static constexpr uint8_t kScorersMax = 3;
  Scorer team_scorers[kScorersMax]{}, opp_scorers[kScorersMax]{};
  uint8_t team_scorer_count{0}, opp_scorer_count{0};
};

// The latest goal of a hockey game, kept from read to read until the next
// one. Outside the snapshot, so it outlasts a board that switches games and
// back, or a reread that starts the board's snapshot over.
struct GoalHold {
  uint64_t event{0};  // ESPN's event id, 0 for an empty slot
  uint16_t score{0};  // both sides' goals with it in
  uint8_t period{0};
  char clock[6]{};
  char name[24]{};
};

struct GameSnapshot;

// The latest goals of the last few hockey games read (a Live games board
// that moves between games, or several hockey favorites).
struct GoalHolds {
  static constexpr size_t kGames = 4;
  GoalHold slot[kGames];
  uint8_t next{0};  // the slot a new game takes, oldest first
  // Folds in one read: a new goal replaces the held one, the same goal read
  // again keeps its first clock and takes its scorer once ESPN has one, and
  // a score that moves without a goal play (a goal taken back, or one ESPN
  // never showed as the last play) drops it.
  void update(const GameSnapshot &g);
  const GoalHold *find(const std::string &event_id) const;
};

// One scoreboard event, resolved to "us" and "them".
constexpr int16_t kNoWeatherF = INT16_MIN;

struct GameSnapshot {
  bool valid{false};
  // Which read of ESPN this came from, 0 when not known. A redraw, or a copy
  // held back by the owner's delay, keeps it.
  uint32_t read_no{0};
  GameState state{GameState::NOT_FOUND};
  std::string event_id;
  int64_t kickoff_epoch{0};
  bool time_tbd{false};  // no kickoff time yet (see Schedule::time_tbd)
  bool completed{false};
  std::string short_detail;
  std::string display_clock;
  int period{0};
  std::string team_abbr, opp_abbr;
  uint32_t team_id{0}, opp_id{0};
  int team_score{0}, opp_score{0};
  std::string team_record, opp_record;
  uint8_t team_rank{99}, opp_rank{99};  // AP rank (college), 99 when unranked
  std::string team_color, opp_color;
  // ESPN's second color (alternateColor) as RGB, 0 when it has none: the
  // letters of a side with no logo when its color is too dark (badge.h).
  uint32_t team_alt{0}, opp_alt{0};
  std::string team_logo, opp_logo;
  bool team_winner{false};
  int possession{0};
  int team_timeouts{0}, opp_timeouts{0};
  std::string last_play, down_distance;
  // ESPN's id for the last play, 0 when it gives none. It stays the same
  // when ESPN rewrites the play's words ("... Touchback.", then
  // "** Injury Update"), so a big play is celebrated once (celebrate.h).
  int64_t play_id{0};
  std::string short_down_distance;  // "3rd & 10"
  bool is_red_zone{false};
  // Football, for the field strip (game_viz.h): where the ball is as ESPN
  // gives it, yards from the HOME team's goal line (home at its own 35 is 35,
  // away at its own 31 is 69), 255 when the document has none; the down and
  // the yards to go, 0 when none.
  uint8_t yard_line{255};
  uint8_t down{0};
  uint8_t distance{0};
  // Football: how the drive went ("4 plays, 58 yards, 1:36"), only while the
  // last play is a touchdown or field goal, and our side's chance to win
  // after the last play (1 to 99), -1 when ESPN gives none.
  std::string drive;
  int8_t team_win_pct{-1};
  std::string odds, over_under, tv, venue;
  // The last play's details, for the scoring log (score_log.h): ESPN's play
  // type ("Rushing Touchdown", "Field Goal Good"), its points, its yards, the
  // side's team id and the first player named ("J. Grier").
  std::string play_type, play_athlete;
  int8_t play_value{0};
  int16_t play_yards{0};
  uint32_t play_team{0};
  // Each side's points by period, quarter or inning, for the line score
  // (line_score.h). A period past kLinesMax adds into the last one.
  static constexpr uint8_t kLinesMax = 16;
  uint8_t team_lines[kLinesMax]{}, opp_lines[kLinesMax]{};
  uint8_t team_line_count{0}, opp_line_count{0};
  std::string headline;  // ESPN's story line on a final, "" when it has none
  // Each side's season leader before the start, ready for the pre-game
  // ticker: "Prescott 1,381 yds 9 TD", "Machado 30 HR 91 RBI", "Allen 21.0
  // PPG", "McDavid 9 pts". "" when ESPN lists none, and once the game starts.
  std::string team_leader, opp_leader;
  // Before the start: the regular-season week (football, 0 when ESPN gives
  // none) and the forecast at an outdoor venue ("76F Cloudy", "" indoors or
  // when the event has none).
  uint8_t week{0};
  std::string weather;
  // The same forecast for the board (weather.h): its temperature in whole
  // degrees F (kNoWeatherF without one) and AccuWeather's icon number (0
  // for none). Before the start of a sport played outside, the venue's place
  // for a forecast of the panel's own when ESPN has none ("Evanston, IL"),
  // and whether it is indoors: 1, 0, or -1 when ESPN doesn't say.
  int16_t weather_f{kNoWeatherF};
  uint8_t weather_accu{0};
  int8_t venue_indoor{-1};
  std::string venue_place;
  // Other sports. Football leaves these at their defaults.
  Sport sport{Sport::FOOTBALL};
  bool team_home{false};
  // ESPN's neutralSite: a bowl, a tournament game. Neither side is at home,
  // whatever homeAway says.
  bool neutral_site{false};
  // ESPN's season type 2. The NFL's overtime is 10 minutes in it, 15 after it.
  bool regular_season{false};
#if LEAGUE_UFL()
  // The UFL's scoring (football_points), and its points after a touchdown
  // (read_try): one is still to come, and this read brought three of them,
  // which are no field goal.
  bool ufl{false}, try_due{false}, three_try{false};
#endif
  Baseball mlb;
  Soccer soc;
  Basketball nba;  // every basketball league
  Hockey nhl;
#if SPORT_LACROSSE()
  bool two_point_goals{false};  // a PLL game: a goal from behind its arc counts 2
#endif
  std::string game_name;  // "Rose Bowl", "Super Bowl LX"; empty for most games
};

// The UFL's points as the same score's in the NFL. Its try after a touchdown
// is worth 1 kicked, 2 from the 2-yard line or 3 from the 8, so a touchdown
// is up to 9, and a field goal from 60 yards or more is worth 4 (its rules
// page, 2026).
#if LEAGUE_UFL()
inline int football_points(const GameSnapshot &g, int points) {
  return !g.ufl ? points : points == 4 ? 3 : points == 9 ? 8 : points;
}
// The most points one try is worth.
inline int try_most(const GameSnapshot &g) { return g.ufl ? 3 : 2; }

// Three points are a field goal or a try, and the score alone doesn't say.
// They are the try when the touchdown came just before them, with the clock
// still where it left it. Call it with each new read of a game and the one
// before it.
inline void read_try(const GameSnapshot &prev, GameSnapshot &cur) {
  const bool same = cur.ufl && prev.valid && cur.valid && prev.event_id == cur.event_id &&
                    prev.state == GameState::IN && prev.period == cur.period;
  const int ours = cur.team_score - prev.team_score, theirs = cur.opp_score - prev.opp_score;
  const bool still = same && prev.try_due && prev.display_clock == cur.display_clock;
  cur.try_due = (same && (ours == 6 || theirs == 6)) || (still && ours == 0 && theirs == 0);
  cur.three_try = still && (ours == 3 || theirs == 3);
}

// Its overtime has no clock: the sides take tries from the 5-yard line, three
// each, worth 2 points apiece (football_from_event).
inline bool football_shootout(const GameSnapshot &g) {
  return g.ufl && g.state == GameState::IN && g.period > 4;
}

// ESPN can send its games without timeouts, and the board's dim marks would
// say both sides have none left.
inline bool timeouts_known(const GameSnapshot &g) { return !g.ufl || g.team_timeouts + g.opp_timeouts > 0; }
#else
constexpr int football_points(const GameSnapshot &, int points) { return points; }
constexpr int try_most(const GameSnapshot &) { return 2; }
inline void read_try(const GameSnapshot &, GameSnapshot &) {}
constexpr bool football_shootout(const GameSnapshot &) { return false; }
constexpr bool timeouts_known(const GameSnapshot &) { return true; }
#endif

// A soccer shootout that was played and has a winner decides the match,
// whatever the score says. In the second leg of a two-legged cup tie ESPN's
// score is that leg's alone (Lille 2-1 Aston Villa, 3-3 on aggregate, Villa
// won 4-3 on penalties), so a level score is not the test.
inline bool shootout_decides(const GameSnapshot &g) {
  return g.sport == Sport::SOCCER && g.soc.team_shootout >= 0 && g.soc.opp_shootout >= 0 &&
         g.soc.team_shootout != g.soc.opp_shootout;
}

#if SOCCER_TWO_LEGS()
// A second leg with ESPN's total: the tie decides who won, not this game's
// score. A club can lose the second leg 3-2 and go through 7-5.
inline bool tie_decides(const GameSnapshot &g) {
  return g.sport == Sport::SOCCER && g.soc.leg == 2 && g.soc.team_total >= 0 && g.soc.opp_total >= 0;
}
#endif

// Whether every overtime is a period of its own, so period 5 is 2OT and
// never a shootout: the NHL playoffs, and college hockey always, but for a
// women's game ESPN says is in one.
inline bool hockey_overtimes(const Hockey &h) {
#if LEAGUE_WCHK()
  if (h.college_so)
    return false;
#endif
  return h.playoffs || h.college;
}

#if LEAGUE_PWHL()
// No PWHL game ends level, but ESPN calls one final before the last goal is
// in its score: "Final/OT" at 3-3, then 3-4 up to a quarter hour later (DET
// at OTT, 12/23/26). The game stays on until that goal lands, so its winner
// is announced and the board keeps its live pace. A game that never gets
// its goal is let go 4 hours after its start, later in the playoffs, whose
// overtimes are 20 minutes with a break before each.
constexpr int64_t kPwhlLevelWait = 4 * 3600, kPwhlOvertimeWait = 40 * 60;
inline int64_t pwhl_level_until(int64_t kickoff, int period) {
  return kickoff + kPwhlLevelWait + (period > 4 ? period - 4 : 0) * kPwhlOvertimeWait;
}
inline void pwhl_hold_level(GameSnapshot &g, int64_t now) {
  if (g.sport != Sport::HOCKEY || !g.nhl.pwhl || g.state != GameState::POST || !g.completed ||
      g.team_score != g.opp_score)
    return;
  if (now < pwhl_level_until(g.kickoff_epoch, g.period)) {
    g.state = GameState::IN;
    g.completed = false;
  }
}
#endif

// Late in a hockey intermission ESPN moves the game on to the next period
// before the puck drops: "20:00 - 3rd", the clock full, and the last play
// still "End of 2nd Period" until the faceoff replaces it. The clock has to
// be full too, since ESPN's last play can trail a clock that is running.
// Overtime is 5 minutes in the NHL regular season, whose period 5 is the
// shootout; every period is 20 in the playoffs. ESPN's college games have
// no last play and stay on "End of 1st" until the faceoff (MSU at OSU,
// 12/3/26), so a college intermission is never a late one.
inline bool hockey_late_intermission(const GameSnapshot &g) {
  if (g.sport != Sport::HOCKEY || g.state != GameState::IN || g.period < 2 || g.last_play.rfind("End of", 0) != 0)
    return false;
  if (hockey_overtimes(g.nhl) || g.period <= 3)
    return g.display_clock == "20:00";
  return g.period == 4 && g.display_clock == "5:00";
}

// What a hockey intermission is called on the board and in Home Assistant:
// ESPN's own "End of 1st", and the same words for its late part, when ESPN
// has moved on to the next period ("End of 2nd", "End of OT", "End of 2OT").
// "" when the game isn't between periods.
inline std::string hockey_intermission_text(const GameSnapshot &g) {
  if (g.sport != Sport::HOCKEY || g.state != GameState::IN)
    return "";
  if (g.short_detail.rfind("End of", 0) == 0)
    return g.short_detail;
  if (!hockey_late_intermission(g))
    return "";
  static const char *const kEnded[] = {"", "1st", "2nd", "3rd", "OT"};
  int ended = g.period - 1;
  return std::string("End of ") + (ended <= 4 ? kEnded[ended] : std::to_string(ended - 3) + "OT");
}

// One future game from the team's schedule endpoint, for the "Up next" list.
struct Upcoming {
  std::string event_id;
  int64_t kickoff_epoch{0};
  bool time_tbd{false};  // no kickoff time yet (see Schedule::time_tbd)
  uint32_t opp_id{0};
  std::string opp_abbr, opp_name;
  bool home{false};     // we are the home side
  bool neutral{false};  // neutral site
  std::string tv;
};

// A game found by scanning a day's scoreboard (live-game modes).
struct LiveGame {
  uint8_t league{0};
  std::string event_id;
  uint32_t group{0};        // home team's conference, for the follow-up polls
  uint32_t away_id{0};      // shown on the left, like a broadcast
  uint32_t home_id{0};      // for its logo, fetched as soon as the game is picked
  std::string away_abbr, home_abbr;
  // Where the game stands, for the best-game pick (best_game.h).
  int16_t away_score{0}, home_score{0};
  uint8_t period{0};
  int32_t clock_s{-1};  // ESPN's status clock: left in the period, or soccer's elapsed
  uint8_t away_rank{99}, home_rank{99};  // AP rank, 99 when unranked
};

// A finished game from a day's scoreboard, for the finals rotation (recap.h).
// Kept small, since a few dozen of them stay in RAM: short strings only,
// and the logos are worked out from the ids when the card goes up.
struct Final {
  uint8_t league{0};
  uint8_t rank{99};  // the better AP rank of the two sides, 99 when neither is ranked
  uint8_t away_rank{99}, home_rank{99};  // each side's AP rank for its logo, 99 when unranked
  int8_t away_shootout{-1}, home_shootout{-1};  // soccer: the penalties each side scored, -1 for no shootout
  int64_t kickoff_epoch{0};
  std::string detail;  // "Final", "Final/OT"
  uint32_t away_id{0}, home_id{0};
  int away_score{0}, home_score{0};
  std::string away_abbr, home_abbr;
  std::string away_color, home_color;
  std::string away_record, home_record;
  // A tournament row playing (tourney.h): the round or bowl, "Rose Bowl";
  // "" otherwise. A char array, so it never takes internal RAM.
  char round[kTourneyRoundMax + 1]{};
};

// The scoreboard card for a final, the away side as "team" like a broadcast.
GameSnapshot final_snapshot(const Final &f);

// A game later today from a day's scoreboard, for the rotation's "Later
// today" cards (recap.h). As small as a Final: short strings and ids, the
// logos worked out from the ids when the card goes up.
struct Pending {
  uint8_t league{0};
  uint8_t rank{99};  // the better AP rank of the two sides, 99 when neither is ranked
  uint8_t away_rank{99}, home_rank{99};  // each side's AP rank for its logo, 99 when unranked
  bool neutral{false};                   // ESPN's neutralSite: a bowl, a tournament game
  int64_t kickoff_epoch{0};
  std::string event_id;
  uint32_t away_id{0}, home_id{0};
  std::string away_abbr, home_abbr;
  std::string away_color, home_color;
  std::string away_record, home_record;
  std::string tv;  // the first network ESPN lists, "" when it lists none
  char round[kTourneyRoundMax + 1]{};  // as Final's
};

// One scan keeps at most this many of a league's games later today: the
// most a loop of the rotation shows.
static const size_t kPendingKeep = 8;

// A scan's lists live in PSRAM on the panel. With no team picked it reads
// every league, and a college Saturday ends with 80 or more finals at about
// 200 bytes each: one 25 KB block, more than internal RAM has in one piece.
using LiveList = PsVector<LiveGame>;
using FinalList = PsVector<Final>;
using PendingList = PsVector<Pending>;

// Ranked games first (best rank on either side), then by kickoff.
inline bool pending_before(const Pending &a, const Pending &b) {
  if (a.rank != b.rank)
    return a.rank < b.rank;
  return a.kickoff_epoch < b.kickoff_epoch;
}

// The pregame scoreboard card for a game later today, away side as "team".
GameSnapshot pending_snapshot(const Pending &p);

namespace detail {
// ESPN's college hockey events and day lists can spell a school out where its
// team list has a short form ("STONEHILL", "STO" in the list, Dec 2026). Five
// letters is the most the label under a logo holds, so a longer one takes the
// team table's.
void college_abbr(uint32_t id, std::string &abbr);
}  // namespace detail

struct TickerOptions {
  bool clock{true};
  bool down_distance{true};   // football
  bool baseball_count{true};  // count, outs, pitcher and batter
  bool soccer_stats{true};    // goals, cards, possession and shots
  bool last_play{true};
  bool odds{true};
  bool leaders{true};  // each side's season leader before the start
  // A wide board's row under the clock already says these (row_text.h), so
  // the ticker leaves them out rather than say them twice: the win chance
  // and the down and distance (football; the field strip, or the row's text
  // with the strip off). row_timeout: a wide board shows no timeout line at
  // all in basketball, the stopped clock says it, so the ticker leaves a
  // timeout as the last play out too.
  bool row_win{false};
  // The win chance is news right now (row_text.h WinSwing): after a score,
  // a turnover or a big move. Off, the ticker leaves it out too.
  bool win_due{true};
  bool row_down{false};
  bool row_timeout{false};
  bool row_sets{false};  // volleyball's finished sets
#if SPORT_LACROSSE()
  const char *league{nullptr};  // "NLL", for lacrosse's ticker
#endif
  // The last play worth reading, shown while ESPN's last play is a
  // substitution (row_text.h RowHold); nullptr for none. Basketball.
  const char *held_play{nullptr};
  // The held play came before a timeout that goes on through it. Basketball.
  bool held_break{false};
  // Both records before the start, for a board too narrow to show them
  // under the logos (one 64-wide panel, pages/gameday-live.yaml).
  bool records{false};
  // The forecast as the panel says it before the start ("12C Clear" for an
  // owner on Celsius, or the panel's own forecast when the event has none,
  // weather.h). "" says the event's own.
  std::string weather;
};

struct Splash {
  std::string text;
  uint32_t color{0};
};

const char *league_path(League league);  // the last part of the ESPN path: "nfl"
std::string team_option(const Team &t);  // "NFL: Dallas Cowboys", the Home Assistant option
std::string team_url(League league, uint32_t espn_id);
std::string schedule_url(League league, uint32_t espn_id);  // the season's games, ~200KB
// The season read's (season.h): schedule_url, but a soccer team's results
// rather than its fixtures with results, for the recap between seasons.
std::string season_url(League league, uint32_t espn_id, bool results);
// The same team's postseason (season type 3) alone: its bowl or playoff games.
std::string season_post_url(League league, uint32_t espn_id);
// time_tbd: kickoff_epoch is a TBD game's midnight Eastern placeholder.
std::string scoreboard_url(League league, uint32_t group, int64_t kickoff_epoch, bool time_tbd = false);
// Every game of the day for one league. top25: college basketball
// (top25_slate_league) reads only ESPN's Top 25 slate (the no-team panel),
// not all of Division I.
// group: college football's group in place of every FBS game (80), 81 for
// the FCS; 0 for the usual read.
std::string scan_url(League league, int64_t now_epoch, bool top25 = false, uint32_t group = 0);
// How far behind UTC the day scan_url() reads turns over: 4 AM Eastern, for
// every league. ESPN lists a game under the Eastern date it started on, keeps
// it off the next date while it is on, and rejects date ranges. West Coast
// games run past midnight Eastern (a 10:30 PM college kickoff ends near
// 2 AM), and only a college game in Hawaii starts between midnight and 6 AM
// Eastern (late_start_day).
inline int64_t scan_day_shift(League) { return 9 * 3600; }
// The day after the one scan_url() reads, as an epoch to give it, while a game
// that started after midnight Eastern can be on: 04:00Z (midnight Eastern in
// summer) to 09:00Z, for the leagues Hawaii plays home games in. A 7 PM tip in
// Honolulu is midnight Eastern in winter and 1 AM in summer, and ESPN lists it
// under the new day. 0 the rest of the time and for every other league.
inline bool late_start_league(League league) {
  return league == League::NCAA || league == League::MCBB || league == League::WCBB || league == League::WCVB ||
         league == League::CBASE || league == League::CSOFT;
}
inline int64_t late_start_day(League league, int64_t now_epoch) {
  if (!late_start_league(league))
    return 0;
  const int64_t into_day = now_epoch % 86400;
  return now_epoch >= 1000000000 && into_day >= 4 * 3600 && into_day < 9 * 3600 ? now_epoch + scan_day_shift(league) : 0;
}
// When Live games reads that day again after a read that found nothing on: at
// its next kickoff (next_kickoff, 0 for none), or not before the hours above
// are over. A college Saturday is up to 750 KB, too much for every look.
// With a game on it is read at every look, like the day before it.
inline int64_t late_start_again(int64_t now_epoch, bool on, int64_t next_kickoff) {
  if (on)
    return 0;
  const int64_t over = now_epoch - now_epoch % 86400 + 9 * 3600;
  return next_kickoff != 0 && next_kickoff < over ? next_kickoff : over;
}
// What one league's last read of that day found, so a look that doesn't read
// it again still knows the kickoffs in those hours.
struct LateDay {
  int64_t again{0};    // when it is read next (late_start_again)
  int64_t next{0};     // its first kickoff in those hours, 0 for none
  int64_t watched{0};  // the same for the favorites Live games watches
  uint32_t key{0};     // what the read was for: a tournament's games, whose favorites
  bool done{false};    // read at all in these hours
  // Is a read due at this look? One for something else doesn't count, nor one
  // from before the clock was set right.
  bool due(int64_t now_epoch, uint32_t for_key) {
    if (this->key != for_key || this->again > now_epoch + 5 * 3600)
      *this = LateDay{};
    this->key = for_key;
    return now_epoch >= this->again;
  }
  void read(int64_t now_epoch, bool on, int64_t next_kickoff, int64_t watched_kickoff) {
    this->done = true;
    // The new day's other games are left to the read of that day itself.
    const int64_t over = late_start_again(now_epoch, false, 0);
    this->next = next_kickoff < over ? next_kickoff : 0;
    this->watched = watched_kickoff < over ? watched_kickoff : 0;
    const int64_t first =
        this->next == 0 || (this->watched != 0 && this->watched < this->next) ? this->watched : this->next;
    this->again = late_start_again(now_epoch, on, first);
  }
};
// What such a read is for (LateDay::key): a playlist's teams alone (teams_only)
// and the whole league are different reads.
inline uint32_t late_day_key(uint8_t tourney, bool top25, bool teams_only, const std::vector<uint32_t> &watch) {
  uint32_t key = tourney * 4u + (top25 ? 2u : 0u) + (teams_only ? 1u : 0u);
  for (uint32_t id : watch)
    key = key * 31u + id;
  return key;
}
// A wait after a look that found nothing on (no_live_rescan_ms), cut short so
// the next look comes when those hours start, since that look didn't have
// their games, or at the kickoff the last read of them found (late.next). A
// look that began before those hours and ended in them read none: min_ms.
inline uint32_t wait_for_late_starts(League league, int64_t now_epoch, const LateDay &late, uint32_t min_ms,
                                     uint32_t wait_ms) {
  if (!late_start_league(league) || now_epoch < 1000000000)
    return wait_ms;
  const int64_t into_day = now_epoch % 86400;
  int64_t ms = wait_ms;
  if (into_day < 4 * 3600)
    ms = (4 * 3600 - into_day + 1) * 1000;  // a second into them: now_epoch is whole seconds
  else if (into_day < 9 * 3600 && !late.done)
    ms = min_ms;
  else if (into_day < 9 * 3600 && late.next != 0)
    ms = late.next - now_epoch > (int64_t) min_ms / 1000 ? (late.next - now_epoch) * 1000 : min_ms;
  return ms < (int64_t) wait_ms ? (uint32_t) ms : wait_ms;
}
// One game on its own, 8 to 20 KB, where the day's scoreboard it sits in is
// up to 260 KB (NFL) or 750 KB (college). Every league polls this.
std::string event_url(League league, const std::string &event_id);
// One day's scoreboard for finding a team's next game (Eastern date of
// day_epoch). College football and men's college basketball read the team's
// conference only (130 KB for the SEC's Saturday, 835 KB for every FBS game).
std::string team_day_url(League league, uint32_t group, int64_t day_epoch);
// The same in a cup of the league (kCups): soccer/uefa.champions/... A null
// slug gives the league's own URL.
std::string team_url(League league, uint32_t espn_id, const char *comp_slug);
std::string event_url(League league, const std::string &event_id, const char *comp_slug);
std::string team_day_url(League league, uint32_t group, int64_t day_epoch, const char *comp_slug);
std::string dark_logo(const char *url);
std::string team_logo_url(League league, uint32_t espn_id, const char *abbr);  // for a team with no game loaded yet
// The news feed's latest headlines (news.h): the team's with an id, else the
// league's. 15 to 170 KB.
std::string news_url(League league, uint32_t team_id);

// The league is the team's, as parse_team's; the tests of other leagues leave it out.
bool parse_team_str(const std::string &json, Schedule &out, League league = League::NFL);
// Up to `max` games not yet started, in date order, from the schedule endpoint.
bool parse_upcoming_str(const std::string &json, uint32_t our_team_id, size_t max, std::vector<Upcoming> &out,
                        League league = League::NFL);
// Compiled in espn_parse.cpp: a big parse template instantiated in gameday.cpp
// can overflow that file's literal pool and fail the link ("l32r: literal
// target out of range").
// parse_season (season.h) from a stream, and from a string for the host tests.
bool parse_season_from(ByteSource &in, League league, uint32_t our_team_id, SeasonRead &out);
struct Champ;  // champ_card.h
// The road to a title: the winner's postseason schedule (season_post_url)
// into c, a row for each playoff game won in the weeks before the title game.
// False when the document doesn't parse.
bool parse_champ_road(ByteSource &in, Champ &c);
bool parse_season_str(const std::string &json, uint32_t our_team_id, SeasonRead &out, League league = League::NFL);
// parse_golf (espn_parse_impl.h) from a stream, the same way. keep_field:
// every golfer also goes into out.all, for the golf moments.
bool parse_golf_from(ByteSource &in, League league, const uint32_t *fav_ids, size_t fav_count, GolfBoard &out,
                     bool keep_field = false);
// The event's leaderboard (golf_leaderboard_url), read for its courses and
// its cut only (golf_course.h): the host course's ESPN id, 0 with none, how
// many courses there are and the cut (tries left as it was). False when the
// document doesn't parse or has no event.
bool parse_golf_courses_from(ByteSource &in, uint32_t &host_id, uint8_t &courses, GolfBoardCut &cut);
bool parse_scoreboard_str(const std::string &json, const std::string &event_id, uint32_t our_team_id,
                          GameSnapshot &out);
// The team's next game that is not over yet in a day's scoreboard
// (team_day_url), into out.event_id, out.kickoff_epoch and out.time_tbd.
bool parse_team_game_str(const std::string &json, uint32_t our_team_id, Schedule &out,
                         const std::string &skip_event = "");
// The single-event document from event_url(). With event_id, a document for
// some other game reads as a failure. parsed: as parse_event's.
bool parse_event_str(const std::string &json, Sport sport, uint32_t our_team_id, GameSnapshot &out,
                     const std::string &event_id = "", bool *parsed = nullptr);
// parse_news into a std::string, for the host tests.
int parse_news_str(const std::string &json, std::string &list);

// neutral = nobody is "our" team (live-game modes): both sides splash with their abbreviation.
Splash decide_splash(const GameSnapshot &prev, const GameSnapshot &cur, bool opponent_splashes, bool neutral = false);
uint32_t parse_color(const std::string &hex);
std::string status_text(const GameSnapshot &s, const TickerOptions &o, const std::string &kickoff_local);
// "KC 72% to win" for the side ESPN's model favors, "" when it gives no
// number (football's last play only).
std::string win_chance(const GameSnapshot &s);
// ESPN's last play is a timeout ("Official TV Timeout", "Full timeout").
bool timeout_play(const std::string &text);
// Basketball: a last play that is no news: a player checking in or out, or
// ESPN's dead ball rebound.
bool basketball_junk_play(const GameSnapshot &s);
// ESPN's play text, tidied: single spaces, one full stop, and "team turnover"
// with the team's abbreviation in place of "team".
std::string basketball_tidy_play(const GameSnapshot &s, const std::string &play);
// Basketball's team stats while a game is on, "FG USA 47%, FAMU 29% | 3PT
// USA 3/14, FAMU 5/25 | Rebounds USA 38, FAMU 22". "" when ESPN has none.
std::string basketball_box_line(const GameSnapshot &s);
// ESPN's play text, tidied: single spaces, one full stop, and "team turnover"
// with the team's abbreviation in place of "team".
std::string basketball_tidy_play(const GameSnapshot &s, const std::string &play);
// Whether ESPN has said the board has no game, for no_game_text. In Favorites
// (favs > 0) only once every favorite's team read has answered (`read` of
// them): one answered favorite says nothing of the others.
inline bool no_game_said(size_t favs, size_t read, bool team_said) { return favs > 0 ? read == favs : team_said; }
// The first moment of 2019, UTC. The clock starts at 1970 with the panel, so
// a time before this one means nothing has set it: the year ESPTime's
// is_valid() asks for too.
constexpr int64_t kClockSetEpoch = 1546300800;
// How long after joining Wi-Fi a panel with no clock says "Getting ready".
// A time server answers in a second or two, and ESPN's Date header is read
// 5 s after joining; past this, neither has answered.
constexpr uint32_t kClockGraceMs = 30 * 1000;
// No clock kClockGraceMs after joining Wi-Fi: neither the time server nor
// ESPN answered. since_join_ms is 0 off Wi-Fi.
inline bool clock_late(bool clock_set, uint32_t since_join_ms) {
  return !clock_set && since_join_ms >= kClockGraceMs;
}
// On a network that blocks the time server, the clock is ESPN's Date header,
// or the time a restart kept, and only the crystal keeps it after that:
// about a second a day off by Espressif's 10 ppm, and a restart can add a
// step. So while no time server has answered this boot, the header is read
// again kClockRereadMs after the last read that set the clock, and
// kClockKeptMs into a boot that kept the clock without reading it (a time
// server that works answers well before then). A failed read is tried
// again after kClockRereadRetryMs.
constexpr uint32_t kClockRereadMs = 24u * 3600u * 1000u;
constexpr uint32_t kClockKeptMs = 5u * 60u * 1000u;
constexpr uint32_t kClockRereadRetryMs = 10u * 60u * 1000u;
struct ClockReread {
  bool clock_set{false};
  bool server_answered{false};  // a time server answered this boot
  uint32_t up_ms{0};            // millis() since boot
  bool read{false};             // the Date header set the clock this boot
  uint32_t since_read_ms{0};    // since it last did
  bool tried{false};            // the header was asked for once the clock was set
  uint32_t since_try_ms{0};     // since the last ask
};
inline bool clock_reread_due(const ClockReread &c) {
  if (!c.clock_set || c.server_answered)
    return false;
  if (c.tried && c.since_try_ms < kClockRereadRetryMs)
    return false;
  return c.read ? c.since_read_ms >= kClockRereadMs : c.up_ms >= kClockKeptMs;
}
// A millis() time stamp where 0 means never: the one millisecond every
// 49.7 days when millis() reads 0 is stored as 1, so it isn't taken for never.
inline uint32_t ms_stamp(uint32_t now) { return now == 0 ? 1 : now; }
// The board and ticker with no game on the board, in place of the page's
// "No upcoming game": "Getting ready" until the clock is set (nothing can
// be read from ESPN before it), then trouble.h's headline once that has taken
// kClockGraceMs since joining Wi-Fi, or while reads fail and ESPN has never
// said this team has no game. A live mode has its own words until a scan
// fails; once one has said nothing is on (no_game_confirmed), they stay for
// kLiveMisses. Empty for the default. captive (captive.h: the Wi-Fi answered
// with a sign-in page and ESPN has not answered since) wins over all of it,
// live modes included, since nothing can be read until it ends.
std::string no_game_text(bool clock_set, bool live_mode, bool no_game_confirmed, uint32_t misses,
                         bool captive = false, uint32_t since_join_ms = 0, Net net = Net::UNKNOWN);
constexpr uint32_t kLiveMisses = 3;  // as the ticker's "no update"
// Bench only. Every ESPN URL starts with this root; a bench build points
// it at a host that does not exist to make ESPN unreachable without
// touching the network. Pass a string literal: only the pointer is kept,
// and the worker task reads it while the main loop may set it.
void set_site_root(const char *root);
// The same for the core API, which the Top 25 card (rankings.h) and the F1
// page (racing.h) read.
void set_core_root(const char *root);
// The roots in use, each ending in a slash.
const char *current_site_root();
const char *current_core_root();
// The league's AP poll, this week's.
std::string rankings_url(League league);
// A golf tour's scoreboard: its current tournament's leaderboard (golf.h).
std::string golf_url(League league);
// One event's leaderboard, which has its courses: ".../golf/leaderboard?league=pga&event=401850982".
std::string golf_leaderboard_url(League league, uint32_t event_id);
// Home Assistant's Game Status: the matchup, the state and the score, and
// nothing that changes every play, so the recorder logs a line when the game
// starts, scores or ends rather than every poll.
std::string ha_status_text(const GameSnapshot &s, const std::string &kickoff_local);
// ESPN's game headline ("College Football Playoff Quarterfinal at the Rose
// Bowl Presented by Prudential") cut down to what people call the game
// ("Rose Bowl"). ESPN has no short form of it. Empty for a note that is a
// kickoff window, not a name.
std::string short_game_name(const std::string &headline);
#if LEAGUE_CBASE() || LEAGUE_CSOFT()
// College baseball and softball (sport_baseball.cpp): "NCAA Athens Regional -
// Elimination Game" from ESPN's note, and the same in a card's
// kTourneyRoundMax bytes.
std::string diamond_game_name(const std::string &headline);
std::string diamond_round(const std::string &headline);
#endif
// The local calendar day of a broken-down time, as a number that changes at
// local midnight and goes up by one a day across New Year too. kickoff_label
// counts "Today" and "Tomorrow" in these, so a board drawn on an earlier one
// has a stale label. tm_year * 366 + tm_yday was off by one or two from
// Dec 31 to Jan 1, so a New Year's Day game seen on Dec 31 read "Fri" rather
// than "Tomorrow".
inline int64_t local_day(const struct tm &t) {
  const int64_t y = (int64_t) t.tm_year + 1899;  // the full year before this one
  return (int64_t) t.tm_year * 365 + y / 4 - y / 100 + y / 400 + t.tm_yday;
}
// "Sat 3:30 PM", or "Sat TBD" with time_tbd, when ESPN has no kickoff time
// yet (then kick_local is from tbd_day_epoch).
std::string kickoff_label(const struct tm &kick_local, const struct tm &now_local, bool time_tbd = false);
// The same into the caller's buffer, for draw code that can't allocate
// ("Tomorrow 12:30 PM" is past std::string's 15 characters kept inline).
void kickoff_label(char *out, size_t n, const struct tm &kick_local, const struct tm &now_local, bool time_tbd);
// ESPN lists a game with no kickoff time yet (timeValid false: college games
// a week or two out, TBD playoff slots) at midnight Eastern of its day. That
// instant is the evening before in Central and Pacific time, so anything that
// needs the game's day uses noon Eastern instead: the same calendar day from
// Hawaii to central Europe.
inline int64_t tbd_day_epoch(int64_t placeholder) { return placeholder + 12 * 3600; }
// Reads the counts of a fixed layout into out: each run of digits is at most
// as long as its digit in widths, with seps between them ("422" and "--" read
// "2026-09-05"). Returns how many it read. Used in place of sscanf, whose
// engine took 3.6 KB of the 2026.12.2 build and six times as long a date.
int scan_counts(const char *s, const char *widths, const char *seps, int *out);
int64_t parse_iso8601_z(const char *s);  // 0 for nullptr
// An HTTP Date header, "Sat, 17 Oct 2026 23:39:29 GMT" (the only form a
// server may send), as a UTC epoch. 0 when it is anything else or outside
// 2020 to 2099.
int64_t parse_http_date(const std::string &s);
const char *state_name(GameState s);
// "0:42 2nd" from the raw clock and period. ESPN's pre-formatted shortDetail
// lags those fields by a poll or two, so it is only used for the states that
// have no clock (Halftime, End of 3rd, Delayed).
std::string clock_text(const GameSnapshot &s);
// ESPN's shortDetail as the clock row shows it: " - " made a space ("4:12 3rd"),
// and the end of an overtime in the board's own period names, "End 2OT" for
// "End of 2nd OT" or "End of 2OT". The row holds 10 characters between the
// records on a wide board and 12 on a single panel; "End of 2nd OT" is 13.
std::string clock_detail(const std::string &short_detail);

// The team endpoint does not say which league answered, so a freshly parsed
// Schedule carries league 0 (NFL). Favorites and the live modes choose the
// follow-up scoreboard endpoint from Schedule::league, so it must be stamped
// from the team the schedule was fetched for.
inline void adopt_league(Schedule &s, League league) { s.league = (uint8_t) league; }
// A cup's team endpoint does not name the cup either.
inline void adopt_comp(Schedule &s, const char *comp_slug) { s.comp_slug = comp_slug; }

// Per-sport text and splashes. status_text, clock_text and decide_splash hand
// any snapshot that is not football to these (sport_baseball.cpp).
std::string baseball_status_text(const GameSnapshot &s, const TickerOptions &o, const std::string &kickoff_local);
std::string baseball_clock_text(const GameSnapshot &s);
Splash baseball_splash(const GameSnapshot &prev, const GameSnapshot &cur, bool opponent_splashes, bool neutral);
// The count while a half inning is on ("2-1"), else "".
std::string baseball_count(const GameSnapshot &s);
// The latest play is a home run.
bool baseball_home_run(const GameSnapshot &s);
// Hockey (sport_hockey.cpp).
std::string hockey_status_text(const GameSnapshot &s, const TickerOptions &o, const std::string &kickoff_local);
std::string hockey_clock_text(const GameSnapshot &s);
Splash hockey_splash(const GameSnapshot &prev, const GameSnapshot &cur, bool opponent_splashes, bool neutral);
// The 128-wide row under the clock while the puck is in play, at most `max`
// characters: shots on goal, ours first, then the latest goal held for this
// game (`goal`, may be null): "Shots on goal 12-16" before the first goal,
// "Shots 12-16  12:04 Kane" after it. "" between periods, after the final,
// and when ESPN has neither.
std::string hockey_situation(const GameSnapshot &s, const GoalHold *goal, size_t max = 25);
// The same as two lines that can take turns on the row, each longest form
// first: the shots ("Shots on goal 12-16", "Shots 12-16", "SOG 12-16") and
// the held goal ("2nd 12:04 Kane", then "12:04 Kane" in the goal's own
// period or "2nd Kane" after it, then "Kane"). All empty between periods and
// after the final; the shots empty without ESPN's stats, the goal before one.
void hockey_row_forms(const GameSnapshot &s, const GoalHold *goal, std::string shots[3], std::string goal_line[3]);
// A W-L-OTL record for the label under a logo (7 characters wide): as is when
// it fits, else the NHL points, two a win and one an overtime loss ("70 pts").
std::string hockey_board_record(const std::string &wlo, bool college = false);
#if LEAGUE_PWHL()
// The PWHL's record is regulation wins, overtime wins, overtime losses and
// regulation losses ("4-1-2-3"), overtime counting shootouts. One too wide
// for the label becomes the points that rank its table: 3, 2, 1 and 0. So
// does any record in a live game, where "End of 2nd" sits between the labels.
std::string pwhl_board_record(const std::string &record, bool live = false);
#endif

// Soccer (sport_soccer.cpp).
std::string soccer_status_text(const GameSnapshot &s, const TickerOptions &o, const std::string &kickoff_local);
std::string soccer_clock_text(const GameSnapshot &s);
std::string soccer_final_text(const GameSnapshot &s);  // "Full time", "PSG win 4-3 on penalties"
Splash soccer_splash(const GameSnapshot &prev, const GameSnapshot &cur, bool opponent_splashes, bool neutral);
// The latest goal for the 128-wide situation row, at most `max` characters:
// "52' Saka", "55' Hany OG", "52' Saka (P)". A long name takes the added
// time's room, then the minute's: "45' Lescano", "Bellingham". "" before the
// first goal.
std::string soccer_situation(const GameSnapshot &s, size_t max = 12);
#if SOCCER_TWO_LEGS()
// A second leg's total once it is on: "ATM 7-5 agg", "2-2 agg". "" in any other game.
std::string soccer_total(const GameSnapshot &s);
#endif
// A W-D-L record for the label under a logo (7 characters wide): as is when
// it fits, else the league points ("38 pts").
std::string soccer_board_record(const std::string &wdl);
// Plain ASCII for the panel fonts: accents dropped ("Guimarães" -> "Guimaraes").
std::string ascii_fold(const std::string &utf8);
// One club's team reads, the league's first and then each cup's: the index of
// the one to follow, -1 when none names a game. The earliest kickoff wins. A
// game that kicked off over four hours ago, or done_event (a game the panel
// saw finish), only counts when no read names anything else.
int pick_schedule(const std::vector<Schedule> &comps, int64_t now_epoch, const std::string &done_event);
// Basketball (sport_basketball.cpp). The JSON filter and extras parse are
// declared in espn_parse_impl.h, next to ArduinoJson.
std::string basketball_status_text(const GameSnapshot &s, const TickerOptions &o, const std::string &kickoff_local);
std::string basketball_clock_text(const GameSnapshot &s);
Splash basketball_splash(const GameSnapshot &prev, const GameSnapshot &cur, bool opponent_splashes, bool neutral);
// The playoff series in at most 12 characters for the situation row
// ("NY lead 2-1", "Series 2-2"), else "".
std::string basketball_series(const GameSnapshot &s);

// Volleyball (sport_volleyball.cpp).
std::string volleyball_status_text(const GameSnapshot &s, const TickerOptions &o, const std::string &kickoff_local);
std::string volleyball_clock_text(const GameSnapshot &s);
Splash volleyball_splash(const GameSnapshot &prev, const GameSnapshot &cur, bool opponent_splashes, bool neutral);
// The board's two big numbers: each side's score, except while a volleyball
// match is on, when they are the points in the set under way (its score is
// sets won, which the clock row says).
int board_team_score(const GameSnapshot &s);
int board_opp_score(const GameSnapshot &s);
// Between sets: the set ESPN names is decided and the next hasn't started.
bool volleyball_set_over(const GameSnapshot &s);
// A side can win the match on the next point.
bool volleyball_match_point(const GameSnapshot &s);
// The finished sets' points, ours first: "25-19 17-25". "" before the first
// one ends, and before the match.
std::string volleyball_sets(const GameSnapshot &s, const char *sep = " ");

#if SPORT_LACROSSE()
// Lacrosse (sport_lacrosse.cpp; the goals by quarter are in lacrosse.h).
std::string lacrosse_status_text(const GameSnapshot &s, const TickerOptions &o, const std::string &kickoff_local);
Splash lacrosse_splash(const GameSnapshot &prev, const GameSnapshot &cur, bool opponent_splashes, bool neutral);
#endif

namespace detail {
// Ticker helpers shared by the sport files.
void add_part(std::string &out, const std::string &part);
// Both records as ticker parts, ours first: "DAL 2-3 | GB 3-2". A side in
// the AP Top 25 has its rank in front, "#19 ILL 7-0", and is named even with
// no record yet.
std::string records_line(const GameSnapshot &s);
// The ranked sides alone, for a ticker that has no records: "#8 ORE, #19
// ILL", "#19 ILL", or "" when neither is in the Top 25.
std::string ranked_teams(const GameSnapshot &s);
// The pre-game part about the two sides, ours first. records: both records,
// "DAL 2-3, GB 3-2", ranks as in records_line; a side with no record and no
// rank is left out. Without records (a wide board has them under the
// logos), ranked_teams(). "" when there is nothing to say.
std::string pregame_records(const GameSnapshot &s, bool records);
// A football leader for the ticker from ESPN's short name and stat line:
// "D. Prescott" + "129/192, 1381 YDS, 9 TD, 3 INT" gives "Prescott 1,381 yds
// 9 TD". "" when the line has no yards.
std::string leader_line(const std::string &short_name, const std::string &display_value);
// Another sport's leader from ESPN's short name, the stat ("35.0", "42") and
// its unit: "Antetokounmpo 35.0 PPG". "" when the stat isn't a number above 0.
std::string stat_leader(const std::string &short_name, const std::string &value, const char *unit);
// The pre-game ticker's first part: the game's name ("Rose Bowl", "NLCS -
// Game 2"), else the week ("Week 8"), else "".
std::string pregame_name(const GameSnapshot &s);
// The pre-game ticker's last part: the forecast and the venue, "76F Cloudy at
// Hard Rock Stadium". A venue that repeats the game's name ("Rose Bowl") is
// left out.
std::string venue_line(const GameSnapshot &s, const TickerOptions &o = TickerOptions());
// The pre-game betting parts when the ticker shows odds: the line, the
// over/under and the TV listing. Soccer builds its own line.
void add_odds(std::string &out, const GameSnapshot &s, const TickerOptions &o);
void add_odds(std::string &out, const GameSnapshot &s, const TickerOptions &o, const std::string &odds);
// Both sides' season leaders before the start, when the ticker shows them.
void add_leaders(std::string &out, const GameSnapshot &s, const TickerOptions &o);
// The last play, cut to 160 bytes at the end of a letter so one long
// description doesn't fill the ticker.
void add_last_play(std::string &out, std::string play);
}  // namespace detail

// Does this cycle need to re-read the team endpoint, or only re-poll the game
// it already knows about? `force` is the Refresh Now button. It has to be its
// own flag: clearing the fetch timestamp does not force anything, because a
// still valid schedule with a zero timestamp reads as "age = millis()", which
// is under the interval for the first six hours after a restart. Unsigned
// subtraction keeps the age right across the millis() wrap.
inline bool schedule_due(bool have_schedule, bool force, uint32_t now, uint32_t fetched_ms, uint32_t interval) {
  return force || !have_schedule || (now - fetched_ms) >= interval;
}

// What a one-team cycle reads: the team endpoint when it is due
// (schedule_due), else the game it named. A team out of season has no next
// game, so there is nothing to read until the team endpoint is due again:
// an event URL with no id is a 404.
enum class TeamStep : uint8_t { TEAM, GAME, WAIT };
inline TeamStep team_step(const Schedule &s, bool need_team) {
  if (need_team)
    return TeamStep::TEAM;
  return s.event_id.empty() ? TeamStep::WAIT : TeamStep::GAME;
}

// ESPN's team endpoint names a team's next game as soon as the current one
// starts (MIL and LAD on 2026-10-12), so a read during a game skips it.
// `today` is the team's first unfinished game on the day's scoreboard
// (parse_team_game). True when it comes before the team endpoint's game, or
// the team endpoint named none: it is the game on now.
inline bool today_game_first(const Schedule &team, const Schedule &today) {
  if (today.event_id.empty() || today.event_id == team.event_id)
    return false;
  return team.event_id.empty() || today.kickoff_epoch < team.kickoff_epoch;
}

// A team read's game once today's scoreboard was read for one on now.
// found is parse_team_game's answer for that day: 1 a game, 0 none, -1 the
// read failed or was cut short. A game on now replaces the team endpoint's
// and returns true. A failed day read returns false and leaves team as it
// is: the team read fails with it, so the board keeps the game it had (the
// one on now, perhaps) and the read is tried again, instead of taking the
// next game and not reading this one again until it is over.
inline bool take_today_game(Schedule &team, int found, const Schedule &today) {
  if (found < 0)
    return false;
  if (found > 0 && today_game_first(team, today)) {
    team.event_id = today.event_id;
    team.kickoff_epoch = today.kickoff_epoch;
    team.time_tbd = today.time_tbd;
    // The team endpoint's opponent belongs to the next game.
    team.opp_id = 0;
    team.opp_abbr.clear();
  }
  return true;
}

// The NFL's team endpoint keeps naming a game through its final (NE @ CHI on
// 2026-10-22, while a college team's had moved on from a game still in
// overtime), so an NFL read never needs the day's scoreboard to find the game
// on now. That read is the whole NFL day, ~256 KB on a Sunday.
inline bool team_names_game_on_now(League league) { return league == League::NFL; }

// How long a live mode waits after a scan that found nothing in progress:
// until the day's next kickoff, but at least min_ms (the game is due and
// not under way yet) and at most max_ms (kickoffs move). With no kickoff left
// (next_kickoff 0) it waits max_ms, and with no clock min_ms. It never waits
// more than a second past the change of the day scan_url() reads: the new
// day's games aren't in the scan it goes by, and a match in Europe can start
// less than max_ms after it (12:30 PM in London in summer is two and a half
// hours). scan_epoch is the time the scan's day was picked at: one that began
// before the change and ended after it read the old day, so it waits min_ms.
inline uint32_t no_live_rescan_ms(int64_t now_epoch, int64_t next_kickoff, uint32_t min_ms, uint32_t max_ms,
                                  int64_t scan_epoch) {
  if (now_epoch < 1000000000)
    return min_ms;
  const int64_t shift = scan_day_shift(League::EPL);
  if ((scan_epoch - shift) / 86400 != (now_epoch - shift) / 86400)
    return min_ms;
  int64_t ms = next_kickoff == 0 ? (int64_t) max_ms : (next_kickoff - now_epoch) * 1000;
  if (ms < (int64_t) min_ms)
    ms = min_ms;
  if (ms > (int64_t) max_ms)
    ms = max_ms;
  // The shift is the same for every league. A second into the new day, since
  // now_epoch is whole seconds and the wait is counted on another clock.
  const int64_t new_day_ms = (86400 - (now_epoch - shift) % 86400 + 1) * 1000;
  return (uint32_t) (ms < new_day_ms ? ms : new_day_ms);
}

}  // namespace espn

// Streaming entry points live in the header because they are templates on
// the reader type (a std::string on the host, an HTTP container on device).
#include "espn_parse_impl.h"
