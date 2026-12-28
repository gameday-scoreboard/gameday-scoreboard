// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The other scores list: what the second area of a screen bigger than one
// card shows (card_size.h, firmware/pages/gameday-live.yaml). One row a game,
// away side first, the game on the board left out: live games, then the ones
// to come by start time, then finals with the latest first.
//
// No ESPHome includes, so the host tests compile it directly
// (tests/test_other_scores.cpp). Nothing here allocates: the draw script
// calls it every second.
#pragma once

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <ctime>

#include "espn_parse.h"
#include "story_rows.h"

namespace espn {

constexpr size_t kOtherRows = 6;        // 10 px a row in the area's 64
constexpr size_t kOtherGames = 16;      // the most games one list is built from
constexpr size_t kOtherSideMax = 8;     // "MICH 101"
constexpr size_t kOtherStatusMax = 10;  // "Sat 12:30P"
constexpr int kOtherDayNames = 6;       // a start within this many days is "Sat 7:20P", a later one "12/20"

struct OtherRow {
  char away[kOtherSideMax + 1];
  char home[kOtherSideMax + 1];
  char status[kOtherStatusMax + 1];
  uint32_t away_rgb, home_rgb, status_rgb;
};

struct OtherView {
  OtherRow rows[kOtherRows];
  uint8_t n{0};
};

// One game for the list, and its start in the panel's time zone.
struct OtherGame {
  const GameSnapshot *game{nullptr};
  struct tm kick {};
};

// ESPN's status short enough for the row: "4:12 - 3rd" is "4:12 3rd",
// "End of 3rd" is "End 3rd", "8:22 - 2nd Half" is "8:22 2nd".
inline void other_live_status(char *out, size_t n, const char *detail) {
  size_t o = 0;
  for (const char *p = detail; *p != '\0' && o + 1 < n;) {
    if (strncmp(p, " - ", 3) == 0) {
      out[o++] = ' ';
      p += 3;
    } else if (strncmp(p, "of ", 3) == 0 && (p == detail || p[-1] == ' ')) {
      p += 3;
    } else if (strcmp(p, " Half") == 0) {
      break;
    } else {
      out[o++] = *p++;
    }
  }
  out[o] = '\0';
}

// When a game starts: "7:20 PM" today, "Sat 7:20P" in the next days, "12/20"
// past that, and "TBD" in place of a time ESPN doesn't have yet.
inline void other_start_text(char *out, size_t n, const struct tm &kick, const struct tm &now, bool tbd) {
  static const char *const kDays[7] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
  const int64_t days = local_day(kick) - local_day(now);
  if (days > kOtherDayNames || days < 0) {
    snprintf(out, n, "%d/%d", kick.tm_mon + 1, kick.tm_mday);
    return;
  }
  const int h12 = kick.tm_hour % 12 == 0 ? 12 : kick.tm_hour % 12;
  const bool pm = kick.tm_hour >= 12;
  if (days == 0) {
    if (tbd)
      snprintf(out, n, "TBD");
    else
      snprintf(out, n, "%d:%02d %s", h12, kick.tm_min, pm ? "PM" : "AM");
    return;
  }
  const char *day = kDays[kick.tm_wday >= 0 && kick.tm_wday < 7 ? kick.tm_wday : 0];
  if (tbd)
    snprintf(out, n, "%s TBD", day);
  else
    snprintf(out, n, "%s %d:%02d%c", day, h12, kick.tm_min, pm ? 'P' : 'A');
}

// The clock the area shows when the list has no game in it: "9:43" with
// "PM" beside it in smaller letters, and "Wednesday, Dec 16" under them.
// The date line is 17 characters at most, 102 px in the 6 px letters, so it
// fits the area's 128. The 64 px column of three panels in a row (`narrow`)
// has the day and the date on two lines, "Wednesday" the longest at 54 px.
struct OtherClock {
  char time[6];   // "12:59"
  char ampm[3];   // "AM" or "PM"
  char date[20];  // "Wednesday, Sep 30"
};

inline void other_clock(OtherClock &c, const struct tm &now, bool narrow = false) {
  static const char *const kDays[7] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
  static const char *const kMonths[12] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                          "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
  const int h12 = now.tm_hour % 12 == 0 ? 12 : now.tm_hour % 12;
  snprintf(c.time, sizeof(c.time), "%d:%02d", h12 % 100, now.tm_min % 100);
  snprintf(c.ampm, sizeof(c.ampm), "%s", now.tm_hour < 12 ? "AM" : "PM");
  snprintf(c.date, sizeof(c.date), "%s%s%s %d", kDays[(now.tm_wday % 7 + 7) % 7], narrow ? "\n" : ", ",
           kMonths[(now.tm_mon % 12 + 12) % 12], now.tm_mday % 100);
}

// Where a game sorts in the list: live, then to come, then final.
inline int other_group(const GameSnapshot &g) {
  return g.state == GameState::IN ? 0 : g.state == GameState::PRE ? 1 : 2;
}

inline void other_row(OtherRow &r, const OtherGame &in, const struct tm &now) {
  const GameSnapshot &g = *in.game;
  const bool home = g.team_home;
  const char *away_abbr = (home ? g.opp_abbr : g.team_abbr).c_str();
  const char *home_abbr = (home ? g.team_abbr : g.opp_abbr).c_str();
  const int away_score = home ? g.opp_score : g.team_score;
  const int home_score = home ? g.team_score : g.opp_score;
  r.away_rgb = row_name_rgb(parse_color(home ? g.opp_color : g.team_color));
  r.home_rgb = row_name_rgb(parse_color(home ? g.team_color : g.opp_color));
  if (g.state == GameState::PRE) {
    snprintf(r.away, sizeof(r.away), "%.6s", away_abbr);
    snprintf(r.home, sizeof(r.home), "%.6s", home_abbr);
    other_start_text(r.status, sizeof(r.status), in.kick, now, g.time_tbd);
    r.status_rgb = 0xA0A0A0;
    return;
  }
  // The score keeps its digits; a long abbreviation gives up letters for them
  snprintf(r.away, sizeof(r.away), "%.*s %d", away_score > 99 ? 4 : 5, away_abbr, away_score);
  snprintf(r.home, sizeof(r.home), "%.*s %d", home_score > 99 ? 4 : 5, home_abbr, home_score);
  if (g.state == GameState::IN) {
    other_live_status(r.status, sizeof(r.status), g.short_detail.c_str());
    r.status_rgb = 0xFFFFFF;
  } else {
    // "Final/OT", "Final/10" and "Postponed" as ESPN has them
    other_live_status(r.status, sizeof(r.status), g.short_detail.empty() ? "Final" : g.short_detail.c_str());
    r.status_rgb = 0x808080;
  }
}

// The list from the games in `in`: the ones with no game or no state, and the
// board's own (board_event, empty for none), are left out.
inline void other_scores(OtherView &v, const OtherGame *in, size_t n, const char *board_event, const struct tm &now) {
  uint8_t order[kOtherGames];
  size_t m = 0;
  for (size_t i = 0; i < n && m < kOtherGames; i++) {
    const GameSnapshot *g = in[i].game;
    if (g == nullptr || !g->valid || g->state == GameState::NOT_FOUND)
      continue;
    if (board_event[0] != '\0' && g->event_id == board_event)
      continue;
    // Two of the owner's teams playing each other are one game
    bool twice = false;
    for (size_t k = 0; k < m && !twice; k++)
      twice = !g->event_id.empty() && in[order[k]].game->event_id == g->event_id;
    if (twice)
      continue;
    // Insertion sort: live, then to come soonest first, then finals latest first
    size_t at = m;
    while (at > 0) {
      const GameSnapshot &p = *in[order[at - 1]].game;
      const int gp = other_group(p), gg = other_group(*g);
      const bool before = gg != gp ? gg < gp
                                   : gg == 2 ? g->kickoff_epoch > p.kickoff_epoch : g->kickoff_epoch < p.kickoff_epoch;
      if (!before)
        break;
      order[at] = order[at - 1];
      at--;
    }
    order[at] = (uint8_t) i;
    m++;
  }
  v.n = (uint8_t) (m < kOtherRows ? m : kOtherRows);
  for (size_t r = 0; r < v.n; r++)
    other_row(v.rows[r], in[order[r]], now);
}

}  // namespace espn
