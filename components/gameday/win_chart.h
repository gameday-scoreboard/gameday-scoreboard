// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#pragma once

// The win chance chart: the whole game as one line, our side's chance to
// win across game time, drawn at halftime and at the final in turns with the
// line score and the leaders (pages/gameday-live.yaml). Each poll's chance
// (ESPN's lastPlay.probability, GameSnapshot::team_win_pct) is kept against
// the game clock, for the last few games the board showed. Pure, so the
// host tests check the recording and the plot.

#include <cstdint>
#include <cstring>
#include <string>

#include "best_game.h"
#include "espn_parse.h"
#include "line_score.h"

namespace espn {

// How long each period and each overtime runs, in seconds of game clock.
struct WinClock {
  uint8_t periods{4};
  uint16_t period_s{900};
  uint16_t ot_s{900};
};

// Football and basketball only: the sports ESPN sends a win chance for that
// the board draws. College basketball's halves come from the game itself
// (regulation 2), the rest from the league. Overtime gets a fixed slot,
// 15 minutes in football (NFL playoffs; a 10-minute regular-season one
// starts a third of the way in) and 5 in basketball. periods 0 for any other
// sport.
inline WinClock win_clock(League league, const GameSnapshot &g) {
  WinClock c;
  if (g.sport == Sport::FOOTBALL) {
    c.periods = 4;
    c.period_s = 900;
    c.ot_s = 900;
    return c;
  }
  if (g.sport == Sport::BASKETBALL) {
    detail::Regulation r = detail::regulation(league);
    c.periods = g.nba.regulation == 2 ? 2 : 4;
    c.period_s = c.periods == 2 ? 1200 : (r.period_s > 0 && r.period_s <= 900 ? r.period_s : 720);
    c.ot_s = 300;
    return c;
  }
  c.periods = 0;
  return c;
}

// Seconds of game time gone, from the period and ESPN's clock (time left in
// it); -1 before the start, without a clock, or for a sport with none.
inline int win_game_secs(const GameSnapshot &g, const WinClock &c) {
  if (c.periods == 0 || g.period < 1)
    return -1;
  int left = clock_seconds(g.display_clock);
  if (left < 0)
    return -1;
  if (g.period <= c.periods) {
    int l = left > c.period_s ? c.period_s : left;
    return (g.period - 1) * c.period_s + (c.period_s - l);
  }
  int l = left > c.ot_s ? c.ot_s : left;
  return c.periods * c.period_s + (g.period - c.periods - 1) * c.ot_s + (c.ot_s - l);
}

// Where in its whole length the chart is: regulation, plus each overtime
// the game reached.
inline int win_span(const WinClock &c, int last_period) {
  int span = c.periods * c.period_s;
  if (last_period > c.periods)
    span += (last_period - c.periods) * c.ot_s;
  return span;
}

// One game's chance over time: a point each time the chance or the clock
// moved. When it is full, every other point goes, so a long game keeps its
// whole shape at half the detail.
struct WinChart {
  static constexpr uint16_t kPoints = 256;
  char event[24]{};
  WinClock clock;
  uint8_t last_period{0};
  // The side pct is for: the side the board followed when the game was
  // first read. Two favorites in one game can follow it from either side,
  // so a reading from the other side is kept as 100 minus it.
  bool home{false};
  uint16_t n{0};
  uint16_t secs[kPoints]{};
  uint8_t pct[kPoints]{};  // home's side if home, else away's, 1 to 99
  uint32_t used{0};        // WinCharts' counter when last read, for which goes
};

// The last kGames games read, least recently read replaced first. version
// moves on every change, so the page draws again only then.
struct WinCharts {
  static constexpr int kGames = 4;
  WinChart games[kGames];
  uint32_t version{0};
  uint32_t tick{0};

  const WinChart *find(const std::string &event) const {
    if (event.empty() || event.size() >= sizeof(WinChart::event))
      return nullptr;
    for (const WinChart &c : this->games)
      if (c.event[0] != 0 && event == c.event)
        return &c;
    return nullptr;
  }

  // One poll of a game: keeps its chance against the clock while it is on.
  void read(const GameSnapshot &g, const WinClock &clk) {
    if (!g.valid || g.state != GameState::IN || g.team_win_pct < 1 || g.team_win_pct > 99)
      return;
    if (g.event_id.empty() || g.event_id.size() >= sizeof(WinChart::event))
      return;
    const int secs = win_game_secs(g, clk);
    if (secs < 0 || secs > 0xFFFF)
      return;
    WinChart *c = const_cast<WinChart *>(this->find(g.event_id));
    if (c == nullptr) {
      c = &this->games[0];
      for (WinChart &w : this->games)
        if (w.used < c->used)
          c = &w;
      // Reset in place: a whole WinChart is too big to build on the stack.
      memset(c->event, 0, sizeof(c->event));
      memcpy(c->event, g.event_id.c_str(), g.event_id.size());
      c->last_period = 0;
      c->home = g.team_home;
      c->n = 0;
    }
    c->clock = clk;
    c->used = ++this->tick;
    const uint8_t pct = (uint8_t) (g.team_home == c->home ? g.team_win_pct : 100 - g.team_win_pct);
    if (g.period > c->last_period && g.period < 256) {
      c->last_period = (uint8_t) g.period;
      this->version++;
    }
    if (c->n > 0) {
      const uint16_t last = c->secs[c->n - 1];
      // ESPN sometimes puts the clock back a few seconds; the point stays
      // where the game had got to.
      if (secs <= last) {
        if (c->pct[c->n - 1] != pct) {
          c->pct[c->n - 1] = pct;
          this->version++;
        }
        return;
      }
      if (c->pct[c->n - 1] == pct && c->n >= 2 && c->pct[c->n - 2] == pct) {
        // A flat stretch: move its end along instead of adding a point.
        c->secs[c->n - 1] = (uint16_t) secs;
        this->version++;
        return;
      }
    }
    if (c->n == WinChart::kPoints) {
      uint16_t k = 0;
      for (uint16_t i = 0; i < c->n; i += 2, k++) {
        c->secs[k] = c->secs[i];
        c->pct[k] = c->pct[i];
      }
      // The newest point is always kept.
      c->secs[k - 1] = c->secs[c->n - 1];
      c->pct[k - 1] = c->pct[c->n - 1];
      c->n = k;
    }
    c->secs[c->n] = (uint16_t) secs;
    c->pct[c->n] = pct;
    c->n++;
    this->version++;
  }
};

// The row for a chance, 0 at the top (our side sure to win) to h - 1.
inline int win_row(int pct, int h) { return ((100 - pct) * (h - 1) + 50) / 100; }

// The chart laid out w by h: a row per column (-1 where the game has no
// point yet), the middle row (50%), and a tick at each period's start.
struct WinPlot {
  static constexpr int kW = 128;
  static constexpr int kTicks = 8;
  bool ok{false};
  uint8_t w{0}, h{0};
  int8_t y[kW];
  uint8_t mid{0};
  uint8_t ticks[kTicks]{};
  uint8_t nticks{0};
};

// The columns with a point of their own needed before the chart is worth a
// turn: fewer is a game the panel joined at the half.
constexpr int kWinPlotMinCols = 4;

// At the final the line runs on to the right edge only when the panel read
// the game this close to the end of the clock (game seconds). A live game is
// read every 10 s, so this allows for a few missed reads; a longer gap is
// play the panel never saw (Wi-Fi down, another game on the board), and the
// line stops where it last saw the game instead of drawing a flat guess.
constexpr int kWinPlotEndSlack = 90;

// Lays the chart out for the side the board follows now (home): our side
// above the middle. A column takes the last point in it; the line carries
// on between points, and to the right edge once the game is over (final)
// if the panel saw its end: within kWinPlotEndSlack of the clock running
// out, or in an overtime, which can end on a score before its clock does.
inline WinPlot win_plot(const WinChart &c, bool home, int w, int h, bool final) {
  WinPlot p;
  for (int8_t &v : p.y)
    v = -1;
  if (w < 8 || w > WinPlot::kW || h < 8 || h > 127 || c.n == 0 || c.clock.periods == 0)
    return p;
  p.w = (uint8_t) w;
  p.h = (uint8_t) h;
  p.mid = (uint8_t) win_row(50, h);
  const int span = win_span(c.clock, c.last_period);
  if (span <= 0)
    return p;
  int filled = 0, first = -1, last = -1;
  for (uint16_t i = 0; i < c.n; i++) {
    int x = (int) ((int64_t) c.secs[i] * w / span);
    if (x >= w)
      x = w - 1;
    if (p.y[x] < 0)
      filled++;
    p.y[x] = (int8_t) win_row(home == c.home ? c.pct[i] : 100 - c.pct[i], h);
    if (first < 0)
      first = x;
    last = x;
  }
  if (filled < kWinPlotMinCols)
    return p;
  const int last_secs = c.secs[c.n - 1];
  const bool saw_end = last_secs + kWinPlotEndSlack >= span || last_secs >= c.clock.periods * c.clock.period_s;
  int8_t carry = -1;
  const int end = final && saw_end ? w - 1 : last;
  for (int x = first; x <= end; x++) {
    if (p.y[x] >= 0)
      carry = p.y[x];
    else
      p.y[x] = carry;
  }
  int periods = c.last_period > c.clock.periods ? c.last_period : c.clock.periods;
  for (int k = 1; k < periods && p.nticks < WinPlot::kTicks; k++) {
    int at = k <= c.clock.periods ? k * c.clock.period_s
                                  : c.clock.periods * c.clock.period_s + (k - c.clock.periods) * c.clock.ot_s;
    int x = at * w / span;
    if (x > 0 && x < w)
      p.ticks[p.nticks++] = (uint8_t) x;
  }
  p.ok = true;
  return p;
}

// The chart takes a turn at football and basketball halftime and at a
// completed final, as the line score does.
inline bool win_chart_due(const GameSnapshot &g) {
  if (!g.valid || (g.sport != Sport::FOOTBALL && g.sport != Sport::BASKETBALL))
    return false;
  return (g.state == GameState::POST && g.completed) || at_halftime(g);
}

}  // namespace espn
