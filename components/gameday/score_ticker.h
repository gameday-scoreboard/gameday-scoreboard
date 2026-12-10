// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The Score ticker page (Showing > Score ticker): every game of the day as a
// card, crawling right to left across the whole screen. The games are the
// ones the ticker's other games come from (score_strip.h): the same day
// reads, the same list in the same order. Pure, with no ESPHome includes, so
// the host tests compile it directly (tests/test_score_ticker.cpp).
//
// A lap is the list drawn once, at least a screen wide. The next lap's list
// is taken as its first card comes in on the right, so games that start, end
// or change places move while they are off the screen. New scores go into
// the cards where they are (tkr_update).
#pragma once

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "pixel_font.h"
#include "playlists.h"
#include "score_strip.h"

namespace espn {

// A league's scores come off the page this long after its last good read,
// sooner with a game live: an old clock never stays up as if current. Reads
// that work come well inside both (kStripLiveMs, kStripIdleMs).
constexpr uint32_t kTkrStaleLiveMs = 3u * kStripLiveMs;
constexpr uint32_t kTkrStaleMs = 20u * 60u * 1000u;
// The crawl waits out a busy main loop instead of jumping ahead after it.
constexpr uint32_t kTkrMaxStepMs = 200;
constexpr int kTkrGap = 12;  // between two cards, with the bar in the middle
constexpr int kTkrScoreGap = 6;
constexpr uint32_t kTkrBarRgb = 0x303030;

// RGB565 pixels, the size of the screen.
struct TkrCanvas {
  uint16_t *px{nullptr};
  int w{0}, h{0}, stride{0};
};

// How cards are laid out: two panels or more across, one panel, and on a
// square of four the one-panel card at twice its size.
struct TkrLook {
  bool wide{false};
  int scale{1};
  // The ticker's own character (Scroll Speed is a time per character)
  int cell() const { return (this->wide ? 6 : 5) * this->scale; }
};
inline TkrLook tkr_look(int w, int h) {
  TkrLook k;
  k.scale = h >= 128 ? 2 : 1;
  k.wide = w / k.scale >= 128;
  return k;
}

enum class TkrFont : uint8_t { F8, F12, F16 };
inline int tkr_cell(TkrFont f) { return f == TkrFont::F8 ? 5 : f == TkrFont::F12 ? 6 : 8; }
inline int tkr_text_w(const char *s, TkrFont f) { return (int) strlen(s) * tkr_cell(f); }

inline void tkr_box(TkrCanvas &c, int x, int y, int w, int h, uint32_t rgb) {
  const uint16_t v = (uint16_t) (((rgb >> 8) & 0xF800) | ((rgb >> 5) & 0x07E0) | ((rgb >> 3) & 0x001F));
  for (int r = std::max(y, 0); r < std::min(y + h, c.h); r++)
    for (int k = std::max(x, 0); k < std::min(x + w, c.w); k++)
      c.px[r * c.stride + k] = v;
}

// Text with its top left at (x, y) on the screen, each font pixel scale wide.
inline void tkr_text(TkrCanvas &c, int x, int y, const char *s, uint32_t rgb, TkrFont f, int scale) {
  const int h = f == TkrFont::F8 ? 8 : f == TkrFont::F12 ? 12 : 16;
  for (; *s != '\0'; s++, x += tkr_cell(f) * scale) {
    if (x >= c.w || x + 8 * scale <= 0)
      continue;
    const int i = (*s < kPixelFontFirst || *s > kPixelFontLast ? '?' : *s) - kPixelFontFirst;
    const uint8_t *rows = f == TkrFont::F8 ? kSpleen5x8[i] : f == TkrFont::F12 ? kSpleen6x12[i] : kSpleen8x16[i];
    for (int r = 0; r < h; r++)
      for (int k = 0; k < 8; k++)
        if (rows[r] & (0x80 >> k))
          tkr_box(c, x + k * scale, y + r * scale, scale, scale, rgb);
  }
}

// ---- One card ----------------------------------------------------------------

// Characters in a score. Every card of the lap is measured on every frame, so
// this doesn't print it to find out.
inline int tkr_digits(int v) {
  int n = v < 0 ? 2 : 1;
  while ((v /= 10) != 0)
    n++;
  return n;
}

// Its width before scaling, without the gap after it.
inline int tkr_body_w(const StripGame &g, bool wide) {
  int row = std::max(tkr_text_w(g.away, TkrFont::F16), tkr_text_w(g.home, TkrFont::F16));
  if (g.state != StripState::LATER)
    row += kTkrScoreGap + std::max(tkr_digits(g.away_score), tkr_digits(g.home_score)) * tkr_cell(TkrFont::F16);
  return std::max(row, tkr_text_w(g.status, wide ? TkrFont::F12 : TkrFont::F8));
}
inline int tkr_card_w(const StripGame &g, const TkrLook &k) { return (tkr_body_w(g, k.wide) + kTkrGap) * k.scale; }

// The status on top, the away team over the home team in their colors, and
// the scores down the right, the loser of a final dimmed.
inline void tkr_card(TkrCanvas &c, int x, const StripGame &g, const TkrLook &k) {
  const int s = k.scale, body = tkr_body_w(g, k.wide);
  const int y_away = (k.wide ? 19 : 16) * s, y_home = (k.wide ? 40 : 38) * s;
  const bool fin = g.state == StripState::FINAL;
  tkr_text(c, x, (k.wide ? 3 : 4) * s, g.status,
           g.state == StripState::LIVE ? kStripLiveRgb : fin ? kStripFinalRgb : kStripLaterRgb,
           k.wide ? TkrFont::F12 : TkrFont::F8, s);
  tkr_text(c, x, y_away, g.away, g.away_rgb, TkrFont::F16, s);
  tkr_text(c, x, y_home, g.home, g.home_rgb, TkrFont::F16, s);
  if (g.state != StripState::LATER) {
    auto score = [&](int y, int mine, int theirs) {
      char num[12];
      snprintf(num, sizeof num, "%d", mine);
      tkr_text(c, x + (body - tkr_text_w(num, TkrFont::F16)) * s, y, num,
               fin && mine < theirs ? kStripLoserRgb : kStripScoreRgb, TkrFont::F16, s);
    };
    score(y_away, g.away_score, g.home_score);
    score(y_home, g.home_score, g.away_score);
  }
  tkr_box(c, x + (body + kTkrGap / 2) * s, 6 * s, s, 52 * s, kTkrBarRgb);
}

// ---- The crawl ---------------------------------------------------------------

struct TkrCrawl {
  StripList cur, next;  // this lap's games, and the next's once it shows
  bool has_next{false};
  int x{0};         // pixels of this lap off the left edge
  uint32_t acc{0};  // the part of a pixel not moved yet (tkr_step)
};

inline int tkr_lap_w(const StripList &v, const TkrLook &k, int w) {
  int sum = 0;
  for (const auto &g : v)
    sum += tkr_card_w(g, k);
  return std::max(sum, w);
}

// Whole pixels to move after dt ms, at one ticker character every
// ms_per_char; the rest stays in acc, so every speed keeps its exact pace.
inline int tkr_step(uint32_t &acc, uint32_t dt, int cell, uint32_t ms_per_char) {
  acc += std::min(dt, kTkrMaxStepMs) * (uint32_t) cell;
  const int px = (int) (acc / ms_per_char);
  acc %= ms_per_char;
  return px;
}

// Moves the crawl on by px. take(list) fills a lap's list from the games as
// they are now.
template<typename Take> void tkr_advance(TkrCrawl &c, int px, const TkrLook &k, int w, Take take) {
  c.x += px;
  const auto peek = [&](int lap) {
    if (c.has_next || c.x + w <= lap)
      return;
    take(c.next);
    c.has_next = true;
  };
  const int lap = tkr_lap_w(c.cur, k, w);
  peek(lap);
  if (c.x < lap)
    return;
  c.x -= lap;
  c.cur.swap(c.next);
  c.has_next = false;
  peek(tkr_lap_w(c.cur, k, w));
}

// A league's new day is in `src`: its games on the page take their new
// scores and status in place. One already off the left edge that got wider
// or narrower moves nothing on the screen.
inline void tkr_update(TkrCrawl &c, const StripList &src, uint8_t league, const TkrLook &k) {
  const auto renew = [&](StripGame &g) {
    if (g.league != league)
      return;
    // A doubleheader is the same two teams twice: the start tells them apart
    const auto n = std::find_if(src.begin(), src.end(), [&](const StripGame &s) {
      return s.league == league && s.away_id == g.away_id && s.home_id == g.home_id && s.kickoff == g.kickoff;
    });
    if (n != src.end())
      g = *n;
  };
  int left = 0;
  for (auto &g : c.cur) {
    const int was = tkr_card_w(g, k);
    const bool gone = left + was <= c.x;
    renew(g);
    const int now = tkr_card_w(g, k);
    if (gone)
      c.x += now - was;
    left += now;
  }
  for (auto &g : c.next)
    renew(g);
}

inline void tkr_draw(TkrCanvas &c, const TkrCrawl &crawl, const TkrLook &k) {
  tkr_box(c, 0, 0, c.w, c.h, 0);
  const auto lap = [&](const StripList &v, int x) {
    for (const auto &g : v) {
      if (x >= c.w)
        return;
      const int cw = tkr_card_w(g, k);
      if (x + cw > 0)
        tkr_card(c, x, g, k);
      x += cw;
    }
  };
  lap(crawl.cur, -crawl.x);
  if (crawl.has_next)
    lap(crawl.next, tkr_lap_w(crawl.cur, k, c.w) - crawl.x);
}

// ---- What the page shows -----------------------------------------------------

// The leagues the page reads: the favorites' and Live games' (`live`, 0 in
// Favorite teams), and with neither, every league. Bits are 1 << League;
// leaderboards (golf) have no games to show.
inline uint16_t tkr_leagues(uint16_t favs, uint16_t live) {
  const uint16_t mask = list_leagues_known((uint16_t) (favs | live));
  return mask != 0 ? mask : list_leagues_known(0xFFFF);
}
// The same as a list in the order they are read, the favorites' first.
inline size_t tkr_league_list(uint16_t mask, uint16_t favs, uint8_t out[kStripKept]) {
  size_t n = 0;
  for (const uint16_t part : {(uint16_t) (mask & favs), (uint16_t) (mask & ~favs)})
    for (uint8_t i = 0; i < 16 && n < kStripKept; i++)
      if (part & (1u << i))
        out[n++] = i;
  return n;
}

enum class TkrSays : uint8_t { CARDS, LOADING, NONE, FAILED };

// No day of this league to show: none read yet, or the last one is too old.
inline bool tkr_stale(const StripReads &reads, const StripList &games, uint8_t league, uint32_t now) {
  const auto r = std::find_if(reads.begin(), reads.end(), [&](const StripRead &e) { return e.league == league; });
  if (r == reads.end() || r->read_ms == 0)
    return true;
  const bool live = std::any_of(games.begin(), games.end(), [&](const StripGame &g) {
    return g.league == league && g.state == StripState::LIVE;
  });
  return now - r->read_ms >= (live ? kTkrStaleLiveMs : kTkrStaleMs);
}

// Of the `n` leagues in `lg`, the ones with a day to show. Bits are 1 << League.
inline uint16_t tkr_fresh(const StripReads &reads, const StripList &games, const uint8_t *lg, size_t n, uint32_t now) {
  uint16_t fresh = 0;
  for (size_t i = 0; i < n; i++)
    if (!tkr_stale(reads, games, lg[i], now))
      fresh |= (uint16_t) (1u << lg[i]);
  return fresh;
}

// The page just came up: a league whose last day is too old to show counts as
// not read yet, so the page says it is loading and not that reads fail. One
// that failed within its retry wait still has. cut: the leagues (1 << League)
// waiting only because Alternate's flip stopped their read; no flip comes with
// the page up, so they are due now.
inline void tkr_start_over(StripReads &reads, const StripList &games, const uint8_t *lg, size_t n, uint32_t now,
                           uint16_t cut = 0) {
  for (auto &r : reads) {
    if (!strip_listed(lg, n, r.league))
      continue;
    if (cut & (1u << r.league))
      r.fail_ms = 0;
    if (!tkr_stale(reads, games, r.league, now))
      continue;
    r.read_ms = 0;
    if (now - r.fail_ms >= kStripRetryMs)
      r.fail_ms = 0;
  }
}

// A lap's list: the fresh leagues' games, in the shared list's order (strip_sort).
inline void tkr_take(StripList &out, const StripList &games, uint16_t fresh) {
  out.clear();
  out.reserve(games.size());
  for (const auto &g : games)
    if (fresh & (1u << g.league))
      out.push_back(g);
}

// Cards if there is one to show. Else ESPN isn't answering for a league, or
// its first read is still to come, or every league's day is in: none today.
// held: no read can start now (no internet, or a wait after failed reads), so
// one still to come is not on its way.
inline TkrSays tkr_says(const StripReads &reads, const StripList &games, const uint8_t *lg, size_t n, uint16_t fresh,
                        bool held) {
  if (std::any_of(games.begin(), games.end(), [&](const StripGame &g) { return (fresh & (1u << g.league)) != 0; }))
    return TkrSays::CARDS;
  TkrSays says = TkrSays::NONE;
  for (size_t i = 0; i < n; i++) {
    if (fresh & (1u << lg[i]))
      continue;
    const auto r = std::find_if(reads.begin(), reads.end(), [&](const StripRead &e) { return e.league == lg[i]; });
    if (held || (r != reads.end() && (r->fail_ms != 0 || r->read_ms != 0)))
      return TkrSays::FAILED;
    says = TkrSays::LOADING;
  }
  return says;
}

// The message in the middle of the screen.
inline void tkr_message(TkrCanvas &c, TkrSays says, const TkrLook &k) {
  static const char *const kWide[][3] = {
      {"Loading scores"}, {"No games today"}, {"No scores right now,", "trying again"}};
  static const char *const kOne[][3] = {
      {"Loading", "scores"}, {"No games", "today"}, {"No scores", "right now,", "trying again"}};
  tkr_box(c, 0, 0, c.w, c.h, 0);
  if (says == TkrSays::CARDS)
    return;
  const auto &lines = (k.wide ? kWide : kOne)[(size_t) says - 1];
  const TkrFont f = k.wide ? TkrFont::F12 : TkrFont::F8;
  const int step = (k.wide ? 14 : 10) * k.scale;
  int n = 0;
  while (n < 3 && lines[n] != nullptr)
    n++;
  int y = (c.h - n * step) / 2;
  for (int i = 0; i < n; i++, y += step)
    tkr_text(c, (c.w - tkr_text_w(lines[i], f) * k.scale) / 2, y, lines[i], kStripFinalRgb, f, k.scale);
}

}  // namespace espn
