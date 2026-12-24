// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// Baseball's ticker, clock row and splashes. Pure, no ESPHome includes.
#include "espn_parse.h"

namespace espn {

using detail::add_last_play;
using detail::add_odds;
using detail::add_part;
using detail::pregame_records;
using detail::records_line;

#if LEAGUE_CBASE() || LEAGUE_CSOFT()
// The 2026 season's notes, as ESPN wrote them: "NCAA Baseball Championship -
// Athens Regional - Georgia advances to Super Regional", "... - Atlanta
// Regional Rescheduled from 5/29", "Women's College World Series -  Texas
// advances to Championship Finals" (two spaces). A result or a new date is no
// part of the name.
std::string diamond_game_name(const std::string &headline) {
  std::string s = short_game_name(headline);
  size_t at = s.find(" Rescheduled");
  if (at != std::string::npos)
    s.resize(at);
  at = s.find(" advances to ");
  if (at != std::string::npos)
    at = s.rfind(" - ", at);
  if (at != std::string::npos)
    s.resize(at);
  static const char kTitle[] = " Championship - ";  // "NCAA Softball Championship - "
  at = s.find(kTitle);
  if (at != std::string::npos && s.compare(0, 5, "NCAA ") == 0)
    s.erase(5, at + sizeof(kTitle) - 1 - 5);
  while ((at = s.find("  ")) != std::string::npos)
    s.erase(at, 1);
  return s;
}

// Cut to fit: without the game's number, then the World Series without its
// final, then a regional without its town.
std::string diamond_round(const std::string &headline) {
  std::string s = diamond_game_name(headline);
  auto cut = [&s](size_t at) {
    if (s.size() > kTourneyRoundMax && at != std::string::npos)
      s.resize(at);
  };
  cut(s.rfind(" - "));
  cut(s.find(" Championship Final"));
  if (s.size() > kTourneyRoundMax && s.compare(0, 5, "NCAA ") == 0)
    s = s.find(" Super ") != std::string::npos ? "NCAA Super Regional" : "NCAA Regional";
  cut(s.rfind(' ', kTourneyRoundMax));
  return s;
}

namespace detail {

// ESPN's uid names the league: "s:1~l:14~..." is college baseball and
// "s:1~l:102~..." softball. MLB's is l:10.
void college_diamond(JsonObjectConst ev, GameSnapshot &s) {
  const char *uid = ev["uid"].as<const char *>();
  const bool softball = uid != nullptr && strstr(uid, "~l:102~") != nullptr;
  if (!softball && (uid == nullptr || strstr(uid, "~l:14~") == nullptr))
    return;
  Baseball &b = s.mlb;
  b.college = true;
  // Baseball plays nine but for some doubleheaders' seven, and ESPN marks
  // those nowhere: a final after seven or eight was one, or the run rule.
  if (softball || (s.completed && (s.period == 7 || s.period == 8)))
    b.innings = 7;
  s.game_name = diamond_game_name(s.game_name);
  for (JsonObjectConst c : ev["competitions"][0]["competitors"].as<JsonArrayConst>()) {
    const bool ours = (uint32_t) atol(str_or_empty(c["id"]).c_str()) == s.team_id;
    std::string &logo = ours ? s.team_logo : s.opp_logo, &abbr = ours ? s.team_abbr : s.opp_abbr;
    // The event's logo is the same picture 500 px wide under a name of its
    // own: a school in the table takes the file its cards use, and any other
    // school's goes through ESPN's resizer.
    std::string url = team_logo_url(softball ? League::CSOFT : League::CBASE, ours ? s.team_id : s.opp_id, "");
    if (url.empty()) {
      const size_t guid = logo.find("/guid/"), file = logo.rfind("/default.png");
      if (guid != std::string::npos && file != std::string::npos)
        url = "https://a.espncdn.com/combiner/i?img=" + logo.substr(guid, file - guid) + "/default-dark.png&w=64&h=64";
    }
    if (!url.empty())
      logo = url;
    // A few schools outside Division I come with no letters: "CHAM" for
    // Chaminade, and "KENS" for Kentucky State, as KENT is Kent State.
    if (abbr.empty()) {
      abbr = str_or_empty(c["team"]["location"]);
      const size_t last = abbr.rfind(' ');
      if (last != std::string::npos && last > 3 && last + 1 < abbr.size())
        abbr[3] = abbr[last + 1];
      abbr.resize(std::min<size_t>(abbr.size(), 4));
      for (char &ch : abbr)
        ch = (char) toupper((unsigned char) ch);
    }
  }
}

}  // namespace detail
#endif

static std::string hits_line(const GameSnapshot &s) {
  const Baseball &b = s.mlb;
  return s.team_abbr + " " + std::to_string(b.team_hits) + " H " + std::to_string(b.team_errors) + " E, " +
         s.opp_abbr + " " + std::to_string(b.opp_hits) + " H " + std::to_string(b.opp_errors) + " E";
}

std::string baseball_count(const GameSnapshot &s) {
  const Baseball &b = s.mlb;
  if (s.state != GameState::IN || b.balls < 0 || b.strikes < 0)
    return "";
  return std::to_string(b.balls) + "-" + std::to_string(b.strikes);
}

std::string baseball_status_text(const GameSnapshot &s, const TickerOptions &o, const std::string &kickoff_local) {
  const Baseball &b = s.mlb;
  std::string out;
  switch (s.state) {
    case GameState::NOT_FOUND:
      return "No upcoming game";
    case GameState::PRE:
      add_part(out, s.game_name);  // a playoff round, like "NLCS - Game 2"
      add_part(out, kickoff_local.empty() ? s.short_detail : kickoff_local);
      add_part(out, b.series);
      add_part(out, pregame_records(s, o.records));
      if (!b.team_probable.empty() && !b.opp_probable.empty())
        add_part(out, s.team_abbr + " " + b.team_probable + " vs " + s.opp_abbr + " " + b.opp_probable);
      add_odds(out, s, o);
      detail::add_leaders(out, s, o);
      add_part(out, detail::venue_line(s, o));
      return out;
    case GameState::POST:
      // Postponed, Canceled or Suspended: ESPN's post state without a result.
      if (!s.completed && !s.short_detail.empty())
        return s.short_detail;
      // "Final/10" after extra innings
      out = s.short_detail.rfind("Final", 0) == 0 ? s.short_detail : "Final";
      if (b.college)
        add_part(out, s.game_name);  // "Women's College World Series - Elimination Game"
      add_part(out, hits_line(s));
      add_part(out, b.series.empty() ? records_line(s) : b.series);
      return out;
    case GameState::IN:
      break;
  }
  if (b.half != Half::TOP && b.half != Half::BOTTOM) {
    // Between half innings, or a delay: the clock row says which.
    out = hits_line(s);
    if (b.college)
      add_part(out, s.game_name);
    add_part(out, b.series);
    return out;
  }
  if (o.baseball_count) {
    std::string count = baseball_count(s);
    if (b.outs >= 0)
      count += (count.empty() ? "" : ", ") + std::to_string(b.outs) + (b.outs == 1 ? " out" : " outs");
    add_part(out, count);
    if (!b.pitcher.empty() && !b.batter.empty())
      add_part(out, "P " + b.pitcher + ", AB " + b.batter);
  }
  if (o.clock)
    add_part(out, s.short_detail);
  if (o.last_play)
    add_last_play(out, s.last_play);
  if (out.empty())
    out = s.short_detail.empty() ? "In Progress" : s.short_detail;
  return out;
}

// "Top 5th", "Mid 5th", "Rain Delay": ESPN's own words, there is no clock.
std::string baseball_clock_text(const GameSnapshot &s) { return s.short_detail; }

bool baseball_home_run(const GameSnapshot &s) {
  return s.mlb.play_type == "Home Run" || s.last_play.find(" homered") != std::string::npos;
}

static std::string runs_word(int runs, bool hr, bool ours, const std::string &abbr) {
  if (ours) {
    if (hr)
      return "HOME RUN!";
    return runs == 1 ? "RUN!" : std::to_string(runs) + " RUNS!";
  }
  if (hr)
    return abbr + " HOME RUN";
  return runs == 1 ? abbr + " SCORES" : abbr + " " + std::to_string(runs) + " RUNS";
}

Splash baseball_splash(const GameSnapshot &prev, const GameSnapshot &cur, bool opponent_splashes, bool neutral) {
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
  bool hr = baseball_home_run(cur);
  int delta = cur.team_score - prev.team_score;
  if (delta > 0)
    return Splash{runs_word(delta, hr, !neutral, cur.team_abbr), parse_color(cur.team_color)};
  int odelta = cur.opp_score - prev.opp_score;
  if (odelta > 0 && opponent_splashes)
    return Splash{runs_word(odelta, hr, false, cur.opp_abbr), parse_color(cur.opp_color)};
  return none;
}

}  // namespace espn
