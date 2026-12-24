// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// Lacrosse's ticker and splashes. Pure, no ESPHome includes. ESPN sends the
// score, the clock and the goals by quarter, and nothing about a goal: no
// scorer, no plays.
#include "espn_parse.h"
#include "lacrosse.h"

#if SPORT_LACROSSE()

namespace espn {

using detail::add_odds;
using detail::add_part;
using detail::pregame_records;
using detail::records_line;

std::string lacrosse_status_text(const GameSnapshot &s, const TickerOptions &o, const std::string &kickoff_local) {
  std::string out;
  switch (s.state) {
    case GameState::NOT_FOUND:
      return "No upcoming game";
    case GameState::PRE:
      add_part(out, s.game_name.empty() && o.league != nullptr ? o.league : s.game_name);
      add_part(out, kickoff_local.empty() ? s.short_detail : kickoff_local);
      add_part(out, pregame_records(s, o.records));
      add_odds(out, s, o);
      add_part(out, detail::venue_line(s, o));
      return out;
    case GameState::POST:
      // Postponed, Canceled or Suspended: ESPN's post state without a result.
      if (!s.completed && !s.short_detail.empty())
        return s.short_detail;
      // "Final/OT", "Final/2OT"
      out = s.short_detail.rfind("Final", 0) == 0 ? s.short_detail : "Final";
      add_part(out, s.game_name);
      add_part(out, records_line(s));
      return out;
    case GameState::IN:
      break;
  }
  if (o.clock)
    add_part(out, s.short_detail);
  add_part(out, s.game_name.empty() && o.league != nullptr ? o.league : s.game_name);
  // Ten goals in a quarter don't fit a 64 wide board's box score.
  if (!o.row_sets && !lacrosse_grid_fits(lacrosse_quarters(s))) {
    char forms[3][kLacrosseRowMax];
    lacrosse_row_forms(s, forms);
    add_part(out, forms[0]);
  }
  add_part(out, records_line(s));
  if (o.odds)
    add_part(out, s.tv);
  if (out.empty())
    out = s.short_detail.empty() ? "In Progress" : s.short_detail;
  return out;
}

// The PLL's two-point goal, in football's word for its two-point try. ESPN
// sends only the score, so two goals between two reads 10 seconds apart would
// say it too; they are far rarer.
static bool two_pointer(const GameSnapshot &g, int points) { return g.two_point_goals && points == 2; }

// "GOAL!" for us, "HFX GOAL" for them or for either side in the live modes.
Splash lacrosse_splash(const GameSnapshot &prev, const GameSnapshot &cur, bool opponent_splashes, bool neutral) {
  Splash none;
  if (!prev.valid || !cur.valid || prev.event_id != cur.event_id)
    return none;
  if (prev.state == GameState::IN && cur.state == GameState::POST) {
    if (!cur.completed)
      return none;
    if (cur.team_score > cur.opp_score)
      return Splash{cur.team_abbr + " WINS!", parse_color(cur.team_color)};
    if (neutral && cur.opp_score > cur.team_score)
      return Splash{cur.opp_abbr + " WINS!", parse_color(cur.opp_color)};
    return none;
  }
  if (prev.state != GameState::IN || cur.state != GameState::IN)
    return none;
  const int ours = cur.team_score - prev.team_score, theirs = cur.opp_score - prev.opp_score;
  if (ours > 0) {
    const char *word = two_pointer(cur, ours) ? "2-POINT" : "GOAL";
    return Splash{neutral ? cur.team_abbr + " " + word : std::string(word) + "!", parse_color(cur.team_color)};
  }
  if (theirs > 0 && opponent_splashes)
    return Splash{cur.opp_abbr + (two_pointer(cur, theirs) ? " 2-POINT" : " GOAL"), parse_color(cur.opp_color)};
  return none;
}

}  // namespace espn

#endif  // SPORT_LACROSSE()
