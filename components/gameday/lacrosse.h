// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// Lacrosse's goals by quarter: the row under a wide board's clock, and the
// little box score between a 64 wide board's two scores. Every league plays
// four quarters (NLL and college 15 minutes, PLL 12), then overtime. Pure, no
// ESPHome includes.
#pragma once

#include "leagues.h"

#if SPORT_LACROSSE()

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>

#include "espn_parse.h"

namespace espn {

// The goals of each quarter and of all the overtimes together.
struct LacrosseQuarters {
  static constexpr uint8_t kRegulation = 4;
  uint8_t n{0};  // columns to show, 0 for none: with one quarter in, it is the score
  uint8_t team[kRegulation + 1]{}, opp[kRegulation + 1]{};
};

inline LacrosseQuarters lacrosse_quarters(const GameSnapshot &g) {
  LacrosseQuarters q;
  if (!g.valid || g.sport != Sport::LACROSSE || (g.state != GameState::IN && g.state != GameState::POST))
    return q;
  int team = 0, opp = 0;
  for (uint8_t i = 0; i < GameSnapshot::kLinesMax; i++) {
    const uint8_t at = std::min(i, LacrosseQuarters::kRegulation);
    if (i < g.team_line_count) {
      q.team[at] = (uint8_t) (q.team[at] + g.team_lines[i]);
      team += g.team_lines[i];
    }
    if (i < g.opp_line_count) {
      q.opp[at] = (uint8_t) (q.opp[at] + g.opp_lines[i]);
      opp += g.opp_lines[i];
    }
  }
  const bool over = g.state == GameState::POST;
  // ESPN has finals whose quarters are all 0 (ARC 16, OUT 11, 7/24/2026).
  if (over && (team != g.team_score || opp != g.opp_score))
    return q;
  int n = std::min<int>(std::max(g.team_line_count, g.opp_line_count), LacrosseQuarters::kRegulation + 1);
  // The quarter under way joins with its first goal.
  const bool ended = g.short_detail.rfind("End of", 0) == 0 || g.short_detail.find("Halftime") != std::string::npos;
  if (!over && !ended)
    while (n > 0 && n >= std::min<int>(g.period, LacrosseQuarters::kRegulation + 1) && q.team[n - 1] == 0 &&
           q.opp[n - 1] == 0)
      n--;
  q.n = n >= 2 ? (uint8_t) n : 0;
  return q;
}

// The row's three forms, longest first: "BUF 3 2 3 | HFX 1 2 2", the same
// with a closer bar, and "3-1 2-2 3-2". "" for all three with nothing to show.
constexpr size_t kLacrosseRowMax = 64;
inline void lacrosse_row_forms(const GameSnapshot &g, char (&forms)[3][kLacrosseRowMax]) {
  forms[0][0] = forms[1][0] = forms[2][0] = '\0';
  const LacrosseQuarters q = lacrosse_quarters(g);
  if (q.n == 0)
    return;
  char team[2 + 5 * 4]{}, opp[2 + 5 * 4]{};
  size_t t = 0, o = 0, p = 0;
  for (uint8_t i = 0; i < q.n; i++) {
    t += (size_t) snprintf(team + t, sizeof(team) - t, " %u", (unsigned) q.team[i]);
    o += (size_t) snprintf(opp + o, sizeof(opp) - o, " %u", (unsigned) q.opp[i]);
    p += (size_t) snprintf(forms[2] + p, sizeof(forms[2]) - p, "%s%u-%u", i == 0 ? "" : " ", (unsigned) q.team[i],
                           (unsigned) q.opp[i]);
  }
  snprintf(forms[0], sizeof(forms[0]), "%.6s%s | %.6s%s", g.team_abbr.c_str(), team, g.opp_abbr.c_str(), opp);
  snprintf(forms[1], sizeof(forms[1]), "%.6s%s|%.6s%s", g.team_abbr.c_str(), team, g.opp_abbr.c_str(), opp);
}

// The box score between the two scores of a 64 wide board: a column a
// quarter, ours over theirs, in digits 3 pixels wide.
constexpr int kLacrosseGridW = 20, kLacrosseGridH = 11;

// False, and px untouched, when it doesn't fit: ten goals in one quarter.
inline bool lacrosse_grid_fits(const LacrosseQuarters &q) {
  if (q.n == 0)
    return false;
  for (uint8_t i = 0; i < q.n; i++)
    if (q.team[i] > 9 || q.opp[i] > 9)
      return false;
  return true;
}

// Where it starts on a board w wide: the middle, a pixel away from a score of
// two digits, which all but touches it.
inline int lacrosse_grid_x(int w, int team_score, int opp_score) {
  return (w - kLacrosseGridW) / 2 + (team_score > 9 ? 1 : 0) - (opp_score > 9 ? 1 : 0);
}

// The color of their row: their own, their second one when that looks like
// ours (half of college wears navy), and white when both do, or gray when ours
// is white.
inline uint32_t lacrosse_grid_opp_rgb(uint32_t ours, uint32_t theirs, uint32_t second) {
  const auto alike = [ours](uint32_t c) {
    int apart = 0;
    for (int s = 16; s >= 0; s -= 8)
      apart += std::abs((int) (ours >> s & 255) - (int) (c >> s & 255));
    return apart < 120;
  };
  if (!alike(theirs))
    return theirs;
  if (!alike(second))
    return second;
  return alike(0xFFFFFF) ? 0x909090 : 0xFFFFFF;
}

inline void lacrosse_grid_draw(uint16_t *px, const LacrosseQuarters &q, uint16_t team_rgb, uint16_t opp_rgb) {
  // Five rows a digit, three bits a row, the top row first.
  static constexpr uint16_t kDigits[10] = {0b111'101'101'101'111, 0b010'110'010'010'111, 0b111'001'111'100'111,
                                           0b111'001'011'001'111, 0b101'101'111'001'001, 0b111'100'111'001'111,
                                           0b111'100'111'101'111, 0b111'001'010'010'010, 0b111'101'111'101'111,
                                           0b111'101'111'001'111};
  std::fill(px, px + kLacrosseGridW * kLacrosseGridH, (uint16_t) 0);
  const int pitch = q.n > LacrosseQuarters::kRegulation ? 4 : 5;
  const int x0 = (kLacrosseGridW - (pitch * q.n - (pitch - 3))) / 2;
  for (uint8_t i = 0; i < q.n; i++)
    for (int side = 0; side < 2; side++) {
      const uint16_t bits = kDigits[side == 0 ? q.team[i] : q.opp[i]];
      const uint16_t rgb = side == 0 ? team_rgb : opp_rgb;
      for (int b = 0; b < 15; b++)
        if ((bits >> (14 - b)) & 1u)
          px[(side * 6 + b / 3) * kLacrosseGridW + x0 + pitch * i + b % 3] = rgb;
    }
}

}  // namespace espn

#endif  // SPORT_LACROSSE()
