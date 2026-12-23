// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The setup screen: while a phone's setup walkthrough is open (/gameday/set
// walk=1 when it opens, walk=0 when it ends), the panel answers each choice
// on a screen of its own (walk_screen.cpp). The name the panel is given
// shows under "This panel is"; Where's home shows the town, its weather and
// how many home teams setup offers; each team added joins a row of logos; the
// brightness slider shows the level as a number and a bar and goes back
// 3 s after the last move; Nothing, dark until a game, says so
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
#include <cstdio>

namespace espn {

constexpr uint32_t kWalkGiveUpMs = 120000;  // after the last setup post
constexpr uint32_t kWalkBrightMs = 3000;    // the brightness screen, after the last move
constexpr uint32_t kWalkSampleMs = 4000;    // a Celebrations tap's sample, at most
constexpr uint32_t kWalkNoCelebMs = 2000;   // Nothing: "No celebrations"
constexpr uint32_t kWalkAllSetMs = 4000;    // You're all set: ALL SET and the logos
constexpr uint32_t kWalkThenMs = 3000;      // then the next game, or dark until one
constexpr uint32_t kWalkSlideMs = 500;      // offered home teams sliding into the row once added

// What the setup screen shows. ASIDE: nothing, the real screen under it.
// What's this panel for goes straight to the real screen, so a pick of what
// the panel runs steps the setup screen aside until the next choice it
// answers; Nothing, dark until a game is the one pick it answers itself
// (DARK), since its real screen is the same as before until the panel goes
// dark. BRIGHT and SAMPLE last a while and go back to what was under them.
// ALLSET and NEXT are You're all set's. NAME answers Where is this
// scoreboard?: the name the panel was just given. HOME answers Where's home:
// the town, its weather and the home teams count.
enum class WalkView : uint8_t { START, TEAMS, BRIGHT, ASIDE, DARK, SAMPLE, ALLSET, NEXT, NAME, HOME };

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

// Where's home's offer (the home teams a phone's Use my location found,
// shown dim until they're added) is Where's home's alone. Once the setup
// screen shows anything else, even for a moment (a brightness move, a
// sample, the panel's name, a pick), the owner has gone on without adding
// them, so the offer goes, and a later Where's home (hometeams=) shows the
// town and the count without the old logos. Adding them is the one way out
// that keeps it, while they slide into the row (sliding).
inline bool walk_offer_stays(const Walk &w, bool sliding) {
  return sliding || (w.open && w.view == WalkView::HOME);
}

// The light's 1 to 255 as the device page's slider says it: 1 is 0%, 255 is 100%.
inline int walk_bright_pct(int level) {
  if (level <= 1)
    return 0;
  if (level >= 255)
    return 100;
  return ((level - 1) * 100 + 127) / 254;
}

// Text in the biggest letters that fit. The setup screen's fonts are
// Spleen, every letter the same width: the 8 px tall one 5 px wide, 12 px 6
// and 16 px 8. Each letter's last column is blank, so a line may run 1 px
// past the width.
inline int walk_font_w(int px) { return px >= 16 ? 8 : px >= 12 ? 6 : 5; }

// Letters, not bytes: a UTF-8 lead byte starts each.
inline int walk_letters_(const char *s, int n) {
  int k = 0;
  for (int i = 0; i < n; i++)
    k += ((unsigned char) s[i] & 0xC0) != 0x80;
  return k;
}

struct WalkFit {
  int px{0};     // the size it fits at, 0 for none
  int lines{0};
};

// text in the biggest of sizes (n of them, biggest first) that fits in
// max_lines lines of width px, breaking at spaces. out (out_size bytes)
// gets the text with a newline at each break. With cut, a word too long for
// a line at the last size is cut across lines instead of not fitting.
inline WalkFit walk_fit(const char *text, int width, const int *sizes, int n, int max_lines, bool cut, char *out,
                        int out_size) {
  int len = 0;
  while (text[len] != 0)
    len++;
  for (int k = 0; k < n; k++) {
    const int cols = (width + 1) / walk_font_w(sizes[k]);
    const bool may_cut = cut && k == n - 1;
    int o = 0, lines = 1, at = 0;  // at: letters on the line so far
    bool ok = cols > 0;
    for (int i = 0; ok && i < len;) {
      while (i < len && text[i] == ' ')
        i++;
      int e = i;
      while (e < len && text[e] != ' ')
        e++;
      if (e == i)
        break;
      int word = walk_letters_(text + i, e - i);
      const bool fits_after = at > 0 && at + 1 + word <= cols;
      if (at > 0 && !fits_after) {
        out[o++] = '\n';
        lines++;
        at = 0;
      } else if (at > 0) {
        out[o++] = ' ';
        at++;
      }
      if (word > cols && !may_cut) {
        ok = false;
        break;
      }
      // The word, cut at the line's end when it is longer than a line.
      for (int b = i; b < e && o < out_size - 2;) {
        if (at == cols) {
          out[o++] = '\n';
          lines++;
          at = 0;
        }
        do
          out[o++] = text[b++];
        while (b < e && ((unsigned char) text[b] & 0xC0) == 0x80 && o < out_size - 2);
        at++;
      }
      i = e;
    }
    out[o] = 0;
    if (ok && lines <= max_lines)
      return WalkFit{sizes[k], lines};
  }
  return WalkFit{};
}

// Where is this scoreboard?'s screen: "This panel is" ("This is" on 64x64)
// and the name in the biggest letters that fit in two lines. On 64x64 a name
// that doesn't fit two lines of 12 px letters drops "This is" and takes up
// to four lines of 12 or 8.
struct WalkName {
  WalkFit fit;
  bool lead{true};  // "This panel is" or "This is" over it
  int lead_y{0};    // its top, under the heading's rule
  int name_y{0};    // the name's first line's top
};

inline WalkName walk_name(const char *name, int W, char *out, int out_size) {
  static constexpr int kBig[] = {16, 12, 8};
  static constexpr int kSmall[] = {12, 8};
  WalkName r;
  const bool wide = W >= 128;
  r.fit = walk_fit(name, W - (wide ? 4 : 2), kBig, wide ? 3 : 2, 2, wide, out, out_size);
  if (r.fit.px == 0) {
    r.lead = false;
    r.fit = walk_fit(name, W - 1, kSmall, 2, 4, true, out, out_size);
  }
  if (r.fit.px == 0)
    r.fit = WalkFit{8, 4};  // never: 32 bytes cut at 12 letters fit four lines
  const int h = r.fit.lines * (r.fit.px + 1) - 1;
  // The area under the rule, rows 12 to 63, the lead 10 rows over the name.
  const int total = r.lead ? 10 + h : h;
  r.lead_y = 12 + (52 - total) / 2;
  r.name_y = r.lead ? r.lead_y + 10 : r.lead_y;
  return r;
}

// Where's home's screen, under the heading: the town in the biggest
// letters that fit, its weather in 8 px letters and the home teams count in
// 8 px. On 128x64 the town is one line as typed ("Coppell, TX") and the
// count is "5 home teams nearby". On 64x64 the town loses its state
// ("Coppell") and may take two lines, the weather two when it doesn't fit
// one and there's room, and the count's "nearby" goes on a line of its own,
// or goes when there's no room.
struct WalkHome {
  WalkFit town;
  int town_y{0};
  int wx_lines{1};  // 2: on 64x64 the weather breaks after the temperature's first word
  int wx_y{0};
  int count_y{0};
  int nearby_y{-1};  // 64x64: "nearby" under the count, -1 for none
};

// town: as it should show (the caller drops the state on 64x64). wx: the
// weather line as it would read on one line.
inline WalkHome walk_home(const char *town, const char *wx, int W, char *town_out, int town_size, char *wx_out,
                          int wx_size) {
  static constexpr int kWide[] = {16, 12, 8};
  static constexpr int kNarrow[] = {12, 8};
  static constexpr int k8[] = {8};
  WalkHome r;
  if (W >= 128) {
    r.town = walk_fit(town, W - 4, kWide, 3, 1, false, town_out, town_size);
    if (r.town.px == 0)
      r.town = walk_fit(town, W - 4, k8, 1, 2, true, town_out, town_size);
    r.town_y = r.town.px >= 16 ? 13 : 15;
    const int end = r.town_y + r.town.lines * (r.town.px + 1) - 1;
    r.wx_y = end + 5 > 33 ? end + 5 : 33;
    walk_fit(wx, W - 4, k8, 1, 2, true, wx_out, wx_size);
    r.count_y = 47;
    return r;
  }
  r.town = walk_fit(town, W - 2, kNarrow, 2, 2, true, town_out, town_size);
  if (r.town.px == 0) {
    // Over 24 letters (a town can be 40): walk_fit left it cut across three
    // or four lines of 8 px. Keep the first two so it stays off the weather.
    r.town = WalkFit{8, 2};
    int nl = 0;
    for (int i = 0; town_out[i] != 0; i++)
      if (town_out[i] == '\n' && ++nl == 2) {
        town_out[i] = 0;
        break;
      }
  }
  const bool one12 = r.town.px >= 12 && r.town.lines == 1;
  r.town_y = one12 ? 13 : 12;
  r.wx_y = r.town_y + r.town.lines * (r.town.px + 1) - 1 + (one12 ? 5 : 3);
  // The weather on one line if it fits; else two if the count still fits
  // under them; else the temperature alone (its first word).
  WalkFit f = walk_fit(wx, W - 1, k8, 1, 1, false, wx_out, wx_size);
  if (f.px == 0) {
    f = walk_fit(wx, W - 1, k8, 1, 2, true, wx_out, wx_size);
    if (r.wx_y + 9 + 11 + 8 > 64) {
      int i = 0;
      while (wx[i] != 0 && wx[i] != ' ' && i < wx_size - 1) {
        wx_out[i] = wx[i];
        i++;
      }
      wx_out[i] = 0;
      f.lines = 1;
    }
  }
  r.wx_lines = f.lines;
  r.count_y = r.wx_y + (r.wx_lines - 1) * 9 + 11;
  r.nearby_y = r.count_y + 9 + 8 <= 64 ? r.count_y + 9 : -1;
  return r;
}

// "5 home teams", "1 home team", "No home teams": n from setup's walkthrough.
inline void walk_home_count(int n, char *out, int out_size) {
  if (n <= 0)
    snprintf(out, out_size, "No home teams");
  else
    snprintf(out, out_size, "%d home team%s", n, n == 1 ? "" : "s");
}

// Text cut to the letters that fit width px at the 8 px font (5 px a
// letter), UTF-8 letters counted once.
inline void walk_cut8_(const char *text, int width, char *out, int out_size) {
  const int most = (width + 1) / 5;
  int i = 0, letters = 0;
  while (text[i] != 0 && i < out_size - 1) {
    if (((unsigned char) text[i] & 0xC0) != 0x80 && ++letters > most)
      break;
    out[i] = text[i];
    i++;
  }
  out[i] = 0;
}

// Where's home with an offer: the home teams a phone's Use my location
// found, dim, before the owner adds any. The town on one line, the logos
// under it, the weather, and the phone's question on the last line.
struct WalkOffer {
  WalkFit town;
  int town_y{0};
  int logo_y{0}, logo_h{0};  // the logos' area, the full width
  int wx_y{0};
  int ask_y{0};
};

// town: as it should show (the caller drops the state on 64x64). wx: the
// weather line; on 64x64 the temperature alone when the line doesn't fit.
inline WalkOffer walk_offer(const char *town, const char *wx, int W, char *town_out, int town_size, char *wx_out,
                            int wx_size) {
  static constexpr int kSizes[] = {12, 8};
  static constexpr int k8[] = {8};
  WalkOffer r;
  r.town = walk_fit(town, W - 2, kSizes, 2, 1, false, town_out, town_size);
  if (r.town.px == 0) {
    walk_cut8_(town, W - 2, town_out, town_size);
    r.town = WalkFit{8, 1};
  }
  r.town_y = r.town.px >= 12 ? 11 : 13;
  if (walk_fit(wx, W - 1, k8, 1, 1, false, wx_out, wx_size).px == 0) {
    int i = 0;
    while (wx[i] != 0 && wx[i] != ' ' && i < wx_size - 1) {
      wx_out[i] = wx[i];
      i++;
    }
    wx_out[i] = 0;
  }
  r.logo_y = 23;
  r.logo_h = W >= 128 ? 22 : 24;
  r.wx_y = W >= 128 ? 46 : 47;
  r.ask_y = W >= 128 ? 55 : 56;
  return r;
}

// "Add all 5 on your phone", "Add all 5?" on 64x64.
inline void walk_offer_ask(int n, int W, char *out, int out_size) {
  snprintf(out, out_size, W >= 128 ? "Add all %d on your phone" : "Add all %d?", n);
}

// "5 teams added", "+5 teams" on 64x64: several teams added at once.
inline void walk_added_n(int n, int W, char *out, int out_size) {
  snprintf(out, out_size, W >= 128 ? "%d teams added" : "+%d teams", n);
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

// Where the k-th of shown logos of grid g goes, each row centered across W
// (the last one too when it is shorter) in an area from top, h px high.
struct WalkAt {
  int x{0}, y{0};
};
inline WalkAt walk_grid_at(const WalkGrid &g, int k, int shown, int W, int top, int h) {
  const int grid_h = g.rows * g.size + (g.rows - 1) * kWalkLogoGap;
  const int row = k / g.per_row, col = k % g.per_row;
  const int in_row = shown - row * g.per_row < g.per_row ? shown - row * g.per_row : g.per_row;
  const int row_w = in_row * g.size + (in_row - 1) * kWalkLogoGap;
  return WalkAt{(W - row_w) / 2 + col * (g.size + kWalkLogoGap), top + (h - grid_h) / 2 + row * (g.size + kWalkLogoGap)};
}

// The offer's logos: every offered team, however small that makes them, so
// none is offered unseen.
inline WalkGrid walk_offer_grid(int n, int W, const WalkOffer &o) { return walk_grid_fit_(n, W - 2, o.logo_h); }

// from to to, t of kWalkSlideMs in, easing out so it settles into place.
inline int walk_slide(int from, int to, uint32_t t) {
  if (t >= kWalkSlideMs)
    return to;
  const int64_t k = (int64_t) t * 1024 / kWalkSlideMs;                 // 0..1024
  const int64_t e = 1024 - (1024 - k) * (1024 - k) / 1024;             // ease out
  return from + (int) ((int64_t) (to - from) * e / 1024);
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

// You're all set's next game, the word before the other side: "vs " at home
// or at a neutral site (a bowl, a tournament), "at " away, "" when the team
// endpoint didn't say where (home -1).
inline const char *walk_next_vs(int8_t home, bool neutral) {
  if (neutral)
    return "vs ";
  return home == 1 ? "vs " : home == 0 ? "at " : "";
}

}  // namespace espn
