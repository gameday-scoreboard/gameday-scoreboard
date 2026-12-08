// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The setup screen: while a phone's setup walkthrough is open (/gameday/set
// walk=1 when it opens, walk=0 when it ends), the panel answers each choice
// on a screen of its own (walk_screen.cpp). Each team added joins a
// row of logos; the brightness slider shows the level as a number and a bar
// and goes back 3 s after the last move; Nothing, dark until a game, says so
// and when the panel wakes; each Celebrations tap plays a sample. A phone put
// down leaves nothing stuck: the screen gives up 2 minutes after the last
// setup post.
//
// You're all set (walk=2) is the payoff: ALL SET with every team's logo,
// then the next game (or, dark until a game, that again), then the screen
// goes by itself and the panel shows its own screen, or fades out.
//
// Only the walk key opens it. A brightness or team change from Home
// Assistant, the app's settings or the device page's tabs with no
// walkthrough open changes the panel and shows nothing.
//
// Pure, no ESPHome includes, so the host tests cover it with a clock they set.
#pragma once

#include <cstdint>

namespace espn {

constexpr uint32_t kWalkGiveUpMs = 120000;  // after the last setup post
constexpr uint32_t kWalkBrightMs = 3000;    // the brightness screen, after the last move
constexpr uint32_t kWalkSampleMs = 4000;    // a Celebrations tap's sample, at most
constexpr uint32_t kWalkNoCelebMs = 2000;   // Nothing: "No celebrations"
constexpr uint32_t kWalkAllSetMs = 4000;    // You're all set: ALL SET and the logos
constexpr uint32_t kWalkThenMs = 3000;      // then the next game, or dark until one

// What the setup screen shows. ASIDE: nothing, the real screen under it.
// What's this panel for goes straight to the real screen, so a pick of what
// the panel runs steps the setup screen aside until the next choice it
// answers; Nothing, dark until a game is the one pick it answers itself
// (DARK), since its real screen is the same as before until the panel goes
// dark. BRIGHT and SAMPLE last a while and go back to what was under them.
// ALLSET and NEXT are You're all set's.
enum class WalkView : uint8_t { START, TEAMS, BRIGHT, ASIDE, DARK, SAMPLE, ALLSET, NEXT };

struct Walk {
  bool open{false};
  // You're all set: ALLSET, then `then` (NEXT, DARK, or ALLSET for nothing
  // more), then the screen goes by itself.
  bool ending{false};
  WalkView view{WalkView::START};
  WalkView under{WalkView::START};  // what BRIGHT or SAMPLE goes back to
  WalkView then{WalkView::ALLSET};
  uint32_t last_ms{0};              // the last setup post
  uint32_t view_ms{0};              // the view up now went up (BRIGHT: the last move)
  uint32_t len_ms{0};               // how long SAMPLE lasts
};

// The views that last a while and then give the screen back.
inline bool walk_timed(WalkView v) { return v == WalkView::BRIGHT || v == WalkView::SAMPLE; }

// walk=1. Again while open, it only counts as a post: the screen stays on
// its latest answer as the walkthrough moves from step to step. During You're
// all set (Back from it, or Make it yours) it starts over.
inline void walk_open(Walk &w, uint32_t now) {
  if (!w.open || w.ending)
    w = Walk{};
  w.open = true;
  w.last_ms = now;
}

inline void walk_close(Walk &w) { w = Walk{}; }

// walk=2, You're all set: open or not, the payoff plays and then the screen
// goes. then: NEXT for the next game, DARK when the panel goes dark after,
// ALLSET for nothing more (no next game known).
inline void walk_end(Walk &w, uint32_t now, WalkView then) {
  w = Walk{};
  w.open = true;
  w.ending = true;
  w.view = WalkView::ALLSET;
  w.then = then;
  w.last_ms = w.view_ms = now;
}

// Any other setup post while open keeps the screen up for 2 more minutes.
inline void walk_post(Walk &w, uint32_t now) {
  if (w.open && !w.ending)
    w.last_ms = now;
}

// A choice the setup screen answers: it shows that answer. len_ms is how
// long a SAMPLE lasts. Nothing changes it while You're all set plays.
inline void walk_show(Walk &w, WalkView v, uint32_t now, uint32_t len_ms = 0) {
  if (!w.open || w.ending)
    return;
  w.last_ms = now;
  if (walk_timed(v)) {
    if (!walk_timed(w.view))
      w.under = w.view;
    w.view_ms = now;
    w.len_ms = v == WalkView::BRIGHT ? kWalkBrightMs : len_ms;
  }
  w.view = v;
}

// Called every loop. True when what the screen shows changed: a timed view
// went back, You're all set moved on or ended, or the screen gave up.
inline bool walk_tick(Walk &w, uint32_t now) {
  if (!w.open)
    return false;
  if (w.ending) {
    const uint32_t t = now - w.view_ms;
    if (w.view == WalkView::ALLSET && t >= kWalkAllSetMs) {
      if (w.then == WalkView::ALLSET) {
        walk_close(w);
      } else {
        w.view = w.then;
        w.view_ms = now;
      }
      return true;
    }
    if (w.view != WalkView::ALLSET && t >= kWalkThenMs) {
      walk_close(w);
      return true;
    }
    return false;
  }
  if (now - w.last_ms >= kWalkGiveUpMs) {
    walk_close(w);
    return true;
  }
  if (walk_timed(w.view) && now - w.view_ms >= w.len_ms) {
    w.view = w.under;
    return true;
  }
  return false;
}

// Whether the setup screen covers the panel now.
inline bool walk_shown(const Walk &w) { return w.open && w.view != WalkView::ASIDE; }

// The light's 1 to 255 as the device page's slider says it: 1 is 0%, 255 is 100%.
inline int walk_bright_pct(int level) {
  if (level <= 1)
    return 0;
  if (level >= 255)
    return 100;
  return ((level - 1) * 100 + 127) / 254;
}

// The row of logos: how big, how many rows, and which teams fit. The teams
// share the area under the heading at the biggest size one, two or three
// rows allow, up to the 32 px the logos are drawn at. Under kWalkLogoMin the
// oldest drop out, so the newest is always there.
constexpr int kWalkLogo = 32;
constexpr int kWalkLogoMin = 12;
constexpr int kWalkLogoGap = 2;

struct WalkGrid {
  int size{0};     // px a side
  int rows{0};
  int per_row{0};
  int first{0};    // the first team shown; the ones before it don't fit
};

inline WalkGrid walk_grid_fit_(int n, int w, int h) {
  WalkGrid best;
  for (int rows = 1; rows <= 3 && rows <= n; rows++) {
    const int per = (n + rows - 1) / rows;
    int s = (w - (per - 1) * kWalkLogoGap) / per;
    const int sh = (h - (rows - 1) * kWalkLogoGap) / rows;
    if (sh < s)
      s = sh;
    if (s > kWalkLogo)
      s = kWalkLogo;
    if (s > best.size) {
      best.size = s;
      best.rows = rows;
      best.per_row = per;
    }
  }
  return best;
}

// n teams in an area w by h px.
inline WalkGrid walk_grid(int n, int w, int h) {
  for (int first = 0; first < n; first++) {
    WalkGrid g = walk_grid_fit_(n - first, w, h);
    if (g.size >= kWalkLogoMin || first == n - 1) {
      g.first = first;
      return g;
    }
  }
  return WalkGrid{};
}

}  // namespace espn
