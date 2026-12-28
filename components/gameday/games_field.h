// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// Every field, a look for two or four games on one screen (games_board.h has
// Hot seat, the first): every game the same size, each over the ground it is
// played on (games_ground.h), so where the ball is reads at a glance.
// More than two games on 128x64 are a plain line each: a quarter of that screen
// was too small for a field.
//
// Pure, as games_board.h is (tests/test_games_board.cpp).
#pragma once

#include "games_wall.h"

// Built for size, as games_board.h is.
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize("Os")
#endif

namespace espn {

namespace detail {

inline void games_field_note(GamesCanvas &c, int cx, int y, const Spot &g) {
  if (g.state != TileState::LIVE || g.note[0] == '\0')
    return;
  const int w = games_text_w(g.note, GamesFont::F8) + 5;
  c.fill(cx - w / 2, y, w, 9, g.threat ? kGamesRed : 0);
  games_text(c, cx, y + 1, g.note, g.threat ? kGamesWhite : kGamesGold, GamesFont::F8);
}

// 128x64: the scores over a crowd and the ground
inline void games_field_card(GamesCanvas &c, const Spot &g, const GamesColors &col, uint32_t t) {
  const int m = c.w / 2, ground = c.h * 5 / 8;
  char s[20];
  games_line(s, sizeof(s), g);
  games_crowd(c, ground - 10, ground + 1, col, t);
  games_ground(c, ground, c.h - 1, g, col, t, 16);
  c.fill(0, 0, c.w, ground - 12, 0);
  c.fill(0, ground - 12, m, 1, col.side[0]);
  c.fill(m, ground - 12, c.w - m, 1, col.side[1]);
  games_logo(c, -3, -3, g.side[0], 42, games_lost(g, 0) ? 110 : 256);
  games_logo(c, c.w - 39, -3, g.side[1], 42, games_lost(g, 1) ? 110 : 256);
  if (g.state == TileState::PRE) {
    games_text(c, m, 2, g.when, kGamesSoft, GamesFont::F12);
    games_text(c, m, 12, g.clock, kGamesWhite, GamesFont::F16);
    return;
  }
  games_wall_scores(c, g, m - 14, m + 14, 2, {10, 15, 3, 3, 0}, {7, 15, 3, 3, 0}, t);
  games_text(c, m, 19, s, kGamesWhite, GamesFont::F8);
  games_field_note(c, m, ground - 10, g);
}

// 128x32: a bar across
inline void games_field_bar(GamesCanvas &c, const Spot &g, const GamesColors &col, uint32_t t) {
  const int m = c.w / 2;
  char s[20];
  games_line(s, sizeof(s), g);
  games_ground(c, 17, c.h - 1, g, col, t, 12);
  c.fill(0, 0, c.w, 16, 0);
  games_logo(c, 0, -1, g.side[0], 26, games_lost(g, 0) ? 110 : 256);
  games_logo(c, c.w - 26, -1, g.side[1], 26, games_lost(g, 1) ? 110 : 256);
  if (g.state == TileState::PRE) {
    games_text(c, m, 3, s, kGamesWhite, GamesFont::F12);
    return;
  }
  games_wall_scores(c, g, 37, c.w - 37, 1, {8, 13, 2, 2, 0}, {6, 13, 2, 2, 0}, t);
  const bool note = g.state == TileState::LIVE && g.note[0] != '\0';
  // Between the scores, two clear columns each side
  const int room = 2 * (m - 37 - 10 - (g.side[0].score > 99 || g.side[1].score > 99 ? 3 : 0));
  const bool wide = games_text_w(s, GamesFont::F8) > room;
  if (!note && wide) {  // on two lines
    const bool final = g.state == TileState::FINAL;
    games_text(c, m, 0, final ? g.clock : g.when, kGamesSoft, GamesFont::F8);
    games_text(c, m, 8, final ? g.when : g.clock, kGamesWhite, GamesFont::F8);
    return;
  }
  // The note has the second line: the clock and the period in turn
  const char *line = !wide || !note ? s : g.when[0] != '\0' && (g.clock[0] == '\0' || t / 3000 % 2 != 0) ? g.when : g.clock;
  games_text(c, m, note ? 0 : 4, line, kGamesWhite, GamesFont::F8);
  if (note)
    games_text(c, m, 8, g.note, g.threat ? kGamesNear : kGamesGold, GamesFont::F8);
}

// A line, 15 tall and a black row that only a Q's tail reaches: each side's
// letters on its color at its end, the scores inside them, and the quarter over
// the clock in the middle, with who has the ball or is at bat beside it.
inline void games_line_one(GamesCanvas c, const Spot &g, uint32_t t) {
  const GamesColors col = games_colors(g, 205);
  const int m = c.w / 2, block = 27, at[2] = {38, c.w - 39};
  const GamesFont small = GamesFont::F8;
  const bool live = g.state == TileState::LIVE;
  if (g.hit >= 0 && g.word[0] != '\0' && g.hit_ms < kGamesRowShowMs) {
    // The scoring side takes its line
    const SpotSide &s = g.side[g.hit];
    GamesCanvas u = c.tile(0, 0, c.w, c.h - 1);
    games_flood(u, g, games_lift(s.rgb, s.alt, 235), 350, 0);
    if (g.hit_ms <= 300)
      return;
    char said[20];
    snprintf(said, sizeof(said), "%.4s %s", s.abbr, g.word);
    games_text(c, m, 2, said, kGamesWhite, GamesFont::F12, GAMES_BOLD | GAMES_SHADOW);
    return;
  }
  for (int i = 0; i < 2; i++) {
    const uint32_t back = games_dim(col.side[i], games_lost(g, i) ? 120 : 256);
    char abbr[5];  // four letters fit
    snprintf(abbr, sizeof(abbr), "%.4s", g.side[i].abbr);
    c.fill(i == 0 ? 0 : c.w - block, 0, block, c.h - 1, back);
    games_text(c, i == 0 ? block / 2 : c.w - 1 - block / 2, 2, abbr, games_dark_ink(back) ? 0 : kGamesWhite, GamesFont::F12);
    if (g.state != TileState::PRE)
      games_number(c, at[i], 1, g.side[i].score, {8, 13, 2, 2, 0}, games_score_rgb(g, i, t), false);
  }
  char clock[sizeof(g.clock)];
  snprintf(clock, sizeof(clock), "%s", g.clock);
  if (char *more = strchr(clock, '+'))  // "90'+12'" is too wide
    more[1] = '\0';
  if (games_text_w(clock, small) > 30)  // a game that stopped: "SUSP", "DELAY", "CANC"
    clock[clock[0] == 'D' ? 5 : 4] = '\0';
  const uint32_t lit = live && g.threat ? kGamesNear : live ? kGamesGold : kGamesSoft;
  if (g.state == TileState::FINAL) {
    games_text(c, m, g.when[0] != '\0' ? 0 : 4, clock, kGamesSoft, small);
    games_text(c, m, 8, g.when, kGamesSoft, small);
    return;
  }
  games_text(c, m, 0, g.when, lit, small);
  games_text(c, m, g.when[0] != '\0' ? 8 : 4, clock, kGamesWhite, small);
  if (live && g.poss >= 0) {
    const int off = games_text_w(g.when[0] != '\0' ? g.when : clock, small) / 2 + 3;
    games_arrow(c, m + (g.poss == 0 ? -off : off), g.when[0] != '\0' ? 3 : 7, g.poss == 0 ? -1 : 1, 4, lit);
  }
}

inline void games_lines(GamesCanvas &c, const GamesIn &in) {
  c.fill(0, 0, c.w, c.h, 0);
  const int top = (c.h - in.n * 16) / 2;
  for (int i = 0; i < in.n; i++)
    games_line_one(c.tile(0, top + i * 16, c.w, 16), in.spot[in.order[i]], in.t);
}

inline void games_field_tile(GamesCanvas c, const Spot &g, uint32_t t) {
  const GamesColors col = games_colors(g, 215);
  if (c.h < 50)
    games_field_bar(c, g, col, t);
  else
    games_field_card(c, g, col, t);
  games_takeover(c, g);
}

}  // namespace detail

inline void games_field_draw(GamesCanvas &c, const GamesIn &in) {
  if (in.n > 2 && !games_both_big(c.w, c.h))
    detail::games_lines(c, in);
  else
    games_grid(c, in, detail::games_field_tile);
}

}  // namespace espn

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif
