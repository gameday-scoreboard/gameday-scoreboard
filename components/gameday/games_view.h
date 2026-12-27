// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// Two or four games on one screen: what one spot says (games_board.h draws
// it, game_tiles.h picks the games). A spot is filled from a read of the
// game itself, the away side always on the left.
//
// No ESPHome includes, so the host tests compile it directly
// (tests/test_games_view.cpp).
#pragma once

#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>

#include "espn_parse.h"
#include "game_tiles.h"

namespace espn {

// A logo as the logo cache decodes it: w x h RGB565, low byte first, then
// an alpha byte a pixel. px is null for one that isn't here yet.
struct SpotPic {
  const uint8_t *px{nullptr};
  int w{0}, h{0};
};

struct SpotSide {
  char abbr[6]{};
  int16_t score{0};
  uint32_t rgb{0}, alt{0};  // ESPN's two colors, 0 for none
  SpotPic pic;
};

struct Spot {
  uint32_t event{0};
  Sport sport{Sport::FOOTBALL};
  TileState state{TileState::LIVE};
  SpotSide side[2];   // away, home
  char when[6]{};     // "Q4", "TOP", "SUN", "END"
  char clock[9]{};    // "2:07", "5TH", "7:20", "HALF", "SUSP"
  char note[8]{};     // "3&7", "3&GOAL", "2 OUT", "0-2" (sets)
  int8_t poss{-1};    // the side with the ball or at bat
  int8_t ball{-1};    // football: yards from the left side's goal line
  int8_t first{-1};   // football: the line to gain, counted the same way
  bool threat{false};  // the red zone, or a runner in scoring position
  uint8_t bases{0};   // baseball: Baseball::FIRST and on
  int8_t outs{-1};
  uint8_t set{0};      // volleyball: the set the points are of, 0 for none
  int8_t pens{-1};    // a final decided on penalties: the side that won them
  int8_t hit{-1};     // the side that scored last
  uint32_t hit_ms{UINT32_MAX};  // since it did
  const char *word{""};         // "TOUCHDOWN", "" for a score with no show
#if SPORT_LACROSSE()
  bool two_point_goals{false};  // a PLL game
#endif
};

// An ESPN event id as a number, 0 for one that isn't.
inline uint32_t spot_event(const std::string &id) {
  char *end = nullptr;
  const unsigned long v = strtoul(id.c_str(), &end, 10);
  return id.empty() || *end != '\0' ? 0 : (uint32_t) v;
}

namespace detail {

inline void spot_upper(char *out, size_t n, const char *s) {
  size_t i = 0;
  for (; s[i] != '\0' && i + 1 < n; i++)
    out[i] = (char) toupper((unsigned char) s[i]);
  out[i] = '\0';
}

// "4th" in football, lacrosse and pro basketball is "Q4"; elsewhere it stays "4TH".
// Overtime is "OT" or "2OT", as on the one-game board, also where ESPN says
// "1st OT" and "2nd OT" (between two overtimes).
inline void spot_period(char *out, size_t n, const GameSnapshot &g, const char *s) {
  const std::string end = clock_detail(std::string("End of ") + s);
  if (end.compare(0, 7, "End of ") != 0) {  // "End 2OT"
    spot_upper(out, n, end.c_str() + 4);
    return;
  }
  const bool quarters = g.sport == Sport::FOOTBALL || is_lacrosse(g.sport) ||
                        (g.sport == Sport::BASKETBALL && g.nba.regulation == 4);
  if (quarters && s[0] >= '1' && s[0] <= '4' && isalpha((unsigned char) s[1]) && s[1] != 'O')
    snprintf(out, n, "Q%c", s[0]);
  else
    spot_upper(out, n, std::string(s, strcspn(s, " ")).c_str());
}

inline void spot_live_words(Spot &t, const GameSnapshot &g) {
  const char *d = g.short_detail.c_str();
  const char *dash = strstr(d, " - ");
  if (dash != nullptr) {  // "2:07 - 4th", "8:22 - 2nd Half"
    spot_upper(t.clock, sizeof(t.clock), std::string(d, (size_t) (dash - d)).c_str());
    spot_period(t.when, sizeof(t.when), g, dash + 3);
  } else if (strncmp(d, "End of ", 7) == 0) {
    // ESPN can say "End of 3rd" for seconds before the third set's first point
    snprintf(t.when, sizeof(t.when), "%s", g.sport == Sport::VOLLEYBALL && !volleyball_set_over(g) ? "SET" : "END");
    spot_period(t.clock, sizeof(t.clock), g, d + 7);
  } else if (strncmp(d, "Half", 4) == 0 || strcmp(d, "HT") == 0) {
    snprintf(t.clock, sizeof(t.clock), "HALF");
  } else if (const char *sp = strchr(d, ' ')) {  // "Bot 9th"
    spot_upper(t.when, sizeof(t.when), std::string(d, (size_t) (sp - d)).c_str());
    spot_upper(t.clock, sizeof(t.clock), sp + 1);
  } else {  // "67'", "3rd" (a volleyball set)
    if (g.sport == Sport::VOLLEYBALL)
      snprintf(t.when, sizeof(t.when), "SET");
    spot_upper(t.clock, sizeof(t.clock), d);
  }
}

inline void spot_final_words(Spot &t, const GameSnapshot &g) {
  const char *d = g.short_detail.c_str();
  if (!g.completed && strncmp(d, "Final", 5) != 0 && d[0] != '\0') {
    // The whole word is wider than the room between two scores: "PPD", and
    // four letters of the rest, "CANC", "SUSP".
    spot_upper(t.clock, sizeof(t.clock), strncmp(d, "Postponed", 9) == 0 ? "PPD" : std::string(d, strnlen(d, 4)).c_str());
    return;
  }
  snprintf(t.clock, sizeof(t.clock), "FINAL");
  const char *slash = strchr(d, '/');
  if (slash != nullptr)  // "Final/OT", "Final/12"
    spot_upper(t.when, sizeof(t.when), slash + 1);
  else if (strcmp(d, "AET") == 0 || strcmp(d, "FT-Pens") == 0)
    snprintf(t.when, sizeof(t.when), "%s", d[0] == 'A' ? "AET" : "PENS");
}

}  // namespace detail

// When a game starts: "7:20" under "SUN", or under "PM" on its own day;
// "12/26" for one a week or more away; "TBD" for one with no time yet.
inline void spot_start_words(Spot &t, const struct tm &kick, const struct tm &now, bool tbd) {
  static const char *const kDays[7] = {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};
  const int64_t days = local_day(kick) - local_day(now);
  if (days < 0 || days > 6) {
    snprintf(t.clock, sizeof(t.clock), "%d/%d", (kick.tm_mon % 12 + 12) % 12 + 1, kick.tm_mday % 100);
    return;
  }
  const char *day = kDays[(kick.tm_wday % 7 + 7) % 7];
  snprintf(t.when, sizeof(t.when), "%s", days > 0 ? day : tbd ? "" : kick.tm_hour < 12 ? "AM" : "PM");
  if (tbd)
    snprintf(t.clock, sizeof(t.clock), "TBD");
  else
    snprintf(t.clock, sizeof(t.clock), "%d:%02d", kick.tm_hour % 12 == 0 ? 12 : kick.tm_hour % 12, kick.tm_min % 60);
}

// One spot from a read of its game. kick is the start in the panel's time
// zone. The pictures and the last score are the caller's (spot_scored).
inline Spot spot_from(const GameSnapshot &g, const struct tm &kick, const struct tm &now) {
  Spot t;
  t.event = spot_event(g.event_id);
  t.sport = g.sport;
  t.state = g.state == GameState::IN ? TileState::LIVE : g.state == GameState::PRE ? TileState::PRE : TileState::FINAL;
  const int us = g.team_home ? 1 : 0;
  auto side = [](SpotSide &s, const std::string &abbr, int score, const std::string &color, uint32_t alt) {
    snprintf(s.abbr, sizeof(s.abbr), "%s", abbr.c_str());
    s.score = (int16_t) score;
    s.rgb = color.size() == 6 ? (uint32_t) strtoul(color.c_str(), nullptr, 16) : 0;
    s.alt = alt;
  };
  // The one-game board's numbers: in volleyball the points of the set on now
  side(t.side[us], g.team_abbr, board_team_score(g), g.team_color, g.team_alt);
  side(t.side[1 - us], g.opp_abbr, board_opp_score(g), g.opp_color, g.opp_alt);
  if (t.state == TileState::PRE) {
    spot_start_words(t, kick, now, g.time_tbd);
    return t;
  }
  if (t.state == TileState::FINAL) {
    detail::spot_final_words(t, g);
    if (shootout_decides(g))
      t.pens = (int8_t) (g.soc.team_shootout > g.soc.opp_shootout ? us : 1 - us);
    return t;
  }
  detail::spot_live_words(t, g);
#if SPORT_LACROSSE()
  t.two_point_goals = g.two_point_goals;
#endif
  if (g.possession == 1 || g.possession == 2)
    t.poss = (int8_t) (g.possession == 1 ? us : 1 - us);
  if (g.sport == Sport::FOOTBALL) {
    if (g.down >= 1 && t.poss >= 0) {
      const bool goal = g.short_down_distance.find("oal") != std::string::npos;
      if (goal)
        snprintf(t.note, sizeof(t.note), "%u&GOAL", (unsigned) (g.down % 10));
      else
        snprintf(t.note, sizeof(t.note), "%u&%u", (unsigned) (g.down % 10), (unsigned) (g.distance % 100));
      if (g.yard_line <= 100) {
        t.ball = (int8_t) (100 - g.yard_line);  // ESPN counts from the home side's goal line
        const int to = t.ball + (t.poss == 0 ? g.distance : -g.distance);
        if (!goal && to > 0 && to < 100)
          t.first = (int8_t) to;
      }
      t.threat = g.is_red_zone;
    }
  } else if (g.sport == Sport::BASEBALL && (g.mlb.half == Half::TOP || g.mlb.half == Half::BOTTOM)) {
    t.bases = g.mlb.bases;
    t.outs = g.mlb.outs;
    t.threat = (g.mlb.bases & (Baseball::SECOND | Baseball::THIRD)) != 0;
    if (g.mlb.outs >= 0)
      snprintf(t.note, sizeof(t.note), "%d OUT", g.mlb.outs % 10);
  } else if (g.sport == Sport::VOLLEYBALL) {  // the sets won, in the sides' order
    t.set = (uint8_t) (g.period > 0 ? g.period : 0);
    snprintf(t.note, sizeof(t.note), "%u-%u", (unsigned) (g.team_home ? g.opp_score : g.team_score) % 10,
             (unsigned) (g.team_home ? g.team_score : g.opp_score) % 10);
  }
  return t;
}

// What a score of `points` is called where it gets a show, "" where scores
// come too often for one (basketball, volleyball, an extra point). Two points
// in football are 2-POINT, as on the one-game board: the score alone doesn't
// tell a conversion from a safety, and conversions are far more common.
inline const char *spot_score_word(Sport sport, int points) {
  switch (sport) {
    case Sport::FOOTBALL:
      return points >= 6 ? "TOUCHDOWN" : points == 3 ? "FIELD GOAL" : points == 2 ? "2-POINT" : "";
    case Sport::HOCKEY:
    case Sport::SOCCER:
#if SPORT_LACROSSE()
    case Sport::LACROSSE:
#endif
      return "GOAL";
    case Sport::BASEBALL:
      return points >= 4 ? "4 RUNS" : points == 3 ? "3 RUNS" : points == 2 ? "2 RUNS" : "RUN";
    default:
      return "";
  }
}

// The side whose score went up from one read of a game to the next, -1 for
// none. Only while both reads have the game on, so a game that comes in with
// a score, or a correction down, is no score.
inline int spot_scored(const Spot &before, const Spot &now) {
  if (before.event == 0 || before.event != now.event || before.state != TileState::LIVE || now.state == TileState::PRE)
    return -1;
  const int away = now.side[0].score - before.side[0].score, home = now.side[1].score - before.side[1].score;
  if (away <= 0 && home <= 0)
    return -1;
  return away >= home ? 0 : 1;
}

}  // namespace espn
