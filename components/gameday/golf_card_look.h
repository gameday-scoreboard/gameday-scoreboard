// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The golf card between games as a picture (golf.h has the turns and the
// text): the top three, each with their round today as a stripe of 18
// cells under the name in the scorecard's colours (golf_scorecard.h: red
// birdie, blue bogey, gold eagle), the hole they're on blinking. When the
// board changed since the tour's last turn, the turn opens on the board as
// that turn left it: the holes played since flash in, the scores tick, then
// the rows slide into their new order and a glint crosses a new leader.
// The component (golf_card.cpp) paints a frame into the card's canvas
// twenty times a second while the card is up.
// Pure, with no ESPHome includes, so the host tests compile it directly.
#pragma once

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "golf.h"
#include "golf_scorecard.h"
#include "pixel_font.h"

namespace espn {

// ---- The rows ----------------------------------------------------------------

// One row as the card draws it: golf_card()'s text and colours, the
// golfer's id, total to par and place, and their round today as cells.
struct GolfCardRow {
  uint32_t id{0};  // ESPN athlete id; 0 for no row
  GolfCardLine text;
  int8_t to_par{0};
  bool scored{false};
  bool favorite{false};
  uint8_t thru{0};
  uint16_t place{0};
  // Today's holes in the order played from the tee they started on:
  // ::golf::HoleClass each, kNotPlayed for a hole played on a tour that
  // lists no holes (the LPGA, the DP World Tour). played counts them.
  uint8_t cell[golf::kHoles]{};
  uint8_t played{0};
  bool on_course{false};  // the hole after the played ones blinks
};

// What a turn draws: the top three now and as the tour's last turn left
// them, and the third row at this step and the step before (a followed
// golfer below the top three takes it in turns).
struct GolfCardTurn {
  GolfCardRow now[kGolfCardLines];
  GolfCardRow was[kGolfCardLines];  // the last turn's; all id 0 when nothing changed or there was none
  GolfCardRow third;
  GolfCardRow third_was;
  uint8_t name_x{11};  // where a single panel's names start (golf_card)
  bool changed{false};
};

// A golfer's round today as cells (GolfCardRow cell, played, on_course).
// The holes come in play order from the tee they started on; a read with
// no holes gives only how many are played.
inline void golf_card_cells(const GolfBoard &b, const GolfRow &r, GolfCardRow &o) {
  const golf::GolfCompetitor &g = r.scores;
  const int rd = (b.round >= 1 && b.round <= golf::kRounds ? b.round : g.current_round) - 1;
  uint8_t n = 0;
  if (rd >= 0 && g.current_round == rd + 1) {
    const int from = g.start_hole >= 1 && g.start_hole <= golf::kHoles ? g.start_hole - 1 : 0;
    for (; n < golf::kHoles; n++) {
      const int h = (from + n) % golf::kHoles;
      const uint8_t s = g.strokes[rd][h];
      if (s == 0)
        break;
      o.cell[n] = (uint8_t) ::golf::hole_class(s, golf::hole_par(g, rd, h));
    }
  }
  o.played = r.thru > n && r.thru <= golf::kHoles ? r.thru : n;
  o.on_course = b.state == GolfState::IN && o.played < golf::kHoles;
}

// The card's rows at step `step` (golf.h golf_card_row): lines 0 to 2.
inline void golf_card_rows(const GolfBoard &b, uint32_t step, bool wide, const uint32_t *follow, size_t nfollow,
                           GolfCardRow (&out)[kGolfCardLines], uint8_t &name_x) {
  GolfCardText t;
  golf_card(b, step, wide, follow, nfollow, t);
  name_x = t.name_x;
  for (uint8_t i = 0; i < kGolfCardLines; i++) {
    out[i] = GolfCardRow{};
    const GolfRow *r = golf_card_row(b, step, i);
    if (r == nullptr || i >= t.n)
      continue;
    GolfCardRow &o = out[i];
    o.id = r->id != 0 ? r->id : 0xFFFFFFFFu - i;  // a row ESPN gave no id still draws
    o.text = t.line[i];
    int p = 0;
    o.scored = golf_score(r->score, p);
    o.to_par = (int8_t) p;
    o.favorite = r->favorite;
    o.thru = r->thru;
    o.place = r->place;
    golf_card_cells(b, *r, o);
  }
}

// Whether the board moved since the last turn: someone else in the top
// three, or a score or a hole played among them. False with no last turn
// (was all id 0).
inline bool golf_card_changed(const GolfCardRow (&was)[kGolfCardLines], const GolfCardRow (&now)[kGolfCardLines]) {
  bool had = false, moved = false;
  for (uint8_t i = 0; i < kGolfCardLines; i++) {
    had = had || was[i].id != 0;
    moved = moved || was[i].id != now[i].id || was[i].to_par != now[i].to_par || was[i].scored != now[i].scored ||
            was[i].thru != now[i].thru || was[i].played != now[i].played;
  }
  return had && moved;
}

// ---- Pixels -----------------------------------------------------------------

// A w x h RGB565 picture, `stride` pixels a row, with a clip rectangle.
struct GolfCardCanvas {
  uint16_t *px{nullptr};
  int w{0}, h{0}, stride{0};
  int cx0{0}, cy0{0}, cx1{0}, cy1{0};
  void clip(int x0, int y0, int x1, int y1) {
    cx0 = x0 < 0 ? 0 : x0;
    cy0 = y0 < 0 ? 0 : y0;
    cx1 = x1 > w ? w : x1;
    cy1 = y1 > h ? h : y1;
  }
  void unclip() { clip(0, 0, w, h); }
  static uint16_t rgb565(uint32_t rgb) {
    return (uint16_t) (((rgb >> 8) & 0xF800) | ((rgb >> 5) & 0x07E0) | ((rgb >> 3) & 0x001F));
  }
  static uint32_t rgb888(uint16_t v) {
    const uint32_t r = (v >> 11) & 31, g = (v >> 5) & 63, b = v & 31;
    return ((r * 255 / 31) << 16) | ((g * 255 / 63) << 8) | (b * 255 / 31);
  }
  bool in(int x, int y) const { return px != nullptr && x >= cx0 && y >= cy0 && x < cx1 && y < cy1; }
  void put(int x, int y, uint32_t rgb) {
    if (in(x, y))
      px[y * stride + x] = rgb565(rgb);
  }
  uint16_t get(int x, int y) const { return in(x, y) ? px[y * stride + x] : 0; }
  void rect(int x, int y, int rw, int rh, uint32_t rgb) {
    for (int yy = y; yy < y + rh; yy++)
      for (int xx = x; xx < x + rw; xx++)
        put(xx, yy, rgb);
  }
};

// The panel's three Spleen sizes, drawn k times over.
enum class GolfCardFont : uint8_t { F8, F12, F16 };
inline int golf_card_cell(GolfCardFont f) { return f == GolfCardFont::F8 ? 5 : f == GolfCardFont::F12 ? 6 : 8; }
inline int golf_card_text_w(const char *s, GolfCardFont f, int k = 1) {
  return (int) strlen(s) * golf_card_cell(f) * k;
}

inline void golf_card_text(GolfCardCanvas &c, int x, int y, const char *s, uint32_t rgb, GolfCardFont f, int k = 1) {
  const int w = golf_card_cell(f), h = f == GolfCardFont::F8 ? 8 : f == GolfCardFont::F12 ? 12 : 16;
  for (; *s != '\0'; s++, x += w * k) {
    char ch = *s;
    if (ch < kPixelFontFirst || ch > kPixelFontLast)
      ch = '?';
    const int i = ch - kPixelFontFirst;
    const uint8_t *rows = f == GolfCardFont::F8 ? kSpleen5x8[i] : f == GolfCardFont::F12 ? kSpleen6x12[i] : kSpleen8x16[i];
    for (int r = 0; r < h * k; r++)
      for (int col = 0; col < w * k; col++)
        if (rows[r / k] & (0x80 >> (col / k)))
          c.put(x + col, y + r, rgb);
  }
}
inline void golf_card_text_r(GolfCardCanvas &c, int right, int y, const char *s, uint32_t rgb, GolfCardFont f,
                             int k = 1) {
  golf_card_text(c, right - golf_card_text_w(s, f, k), y, s, rgb, f, k);
}

inline uint32_t golf_card_mix(uint32_t a, uint32_t b, float t) {
  t = t < 0 ? 0 : t > 1 ? 1 : t;
  uint32_t out = 0;
  for (int s = 16; s >= 0; s -= 8) {
    const float v = (float) ((a >> s) & 255) * (1 - t) + (float) ((b >> s) & 255) * t + 0.5f;
    out |= (uint32_t) v << s;
  }
  return out;
}

// Smooth start and stop, 0 to 1
inline float golf_card_ease(float u) {
  u = u < 0 ? 0 : u > 1 ? 1 : u;
  return u * u * (3 - 2 * u);
}

// ---- The look -----------------------------------------------------------------

constexpr uint32_t kGolfCardPar = 0x3C3C3C, kGolfCardUnplayed = 0x161616, kGolfCardFresh = 0xFFFFFF,
                   kGolfCardGlint = 0xFFF4D0;
// The turn opens on the board as the last turn left it for kGolfCardOldMs
// (the new holes flash in from its start), then the rows slide over the
// rest of kGolfCardMoveMs; the turn is that much longer.
constexpr uint32_t kGolfCardOldMs = 700, kGolfCardMoveMs = 800;
constexpr uint32_t kGolfChangeMs = kGolfCardOldMs + kGolfCardMoveMs;
// Rows are kGolfCardPitch apart from y 1; each is 20 px with its stripe.
constexpr int kGolfCardPitch = 21;

// Hole i's cell (play order): x, and the cell's width and top in its row
inline int golf_card_cell_x(int i, bool wide) { return wide ? 28 + i * 5 + (i >= 9 ? 3 : 0) : 10 + i * 3 + (i >= 9 ? 1 : 0); }

inline uint32_t golf_card_cell_rgb(uint8_t cls) {
  const ::golf::HoleColours &h = ::golf::hole_colours((::golf::HoleClass) (cls < ::golf::kHoleClasses ? cls : 0));
  return h.has_fill ? h.fill : kGolfCardPar;
}

// A row at y. reveal: cells drawn so far as the card wipes in; the cells
// from fresh_from on flash in (fresh_t seconds since they began, < 0 for
// none); score_from: the row whose score to show, when not r's.
inline void golf_card_line(GolfCardCanvas &c, const GolfCardRow &r, int y, float t, bool wide, int name_x,
                           int reveal = golf::kHoles, int fresh_from = golf::kHoles, float fresh_t = -1.0f,
                           const GolfCardRow *score_from = nullptr, bool backing = false) {
  const int W = c.w;
  if (backing)
    c.rect(0, y - 1, W, 20, 0x000000);  // a row moving up passes over
  const GolfCardLine &sc = score_from != nullptr ? score_from->text : r.text;
  if (wide) {
    golf_card_text_r(c, 22, y + 2, r.text.place, r.text.place_rgb, GolfCardFont::F12);
    golf_card_text(c, 28, y, r.text.name, r.text.name_rgb, GolfCardFont::F16);
    golf_card_text_r(c, W, y, sc.score, sc.score_rgb, GolfCardFont::F16);
  } else {
    golf_card_text(c, 0, y + 2, r.text.place, r.text.place_rgb, GolfCardFont::F8);
    golf_card_text(c, name_x, y, r.text.name, r.text.name_rgb, GolfCardFont::F12);
    golf_card_text_r(c, W, y, sc.score, sc.score_rgb, GolfCardFont::F12);
  }
  const int cw = wide ? 4 : 2, sy = y + (wide ? 17 : 14);
  for (int i = 0; i < golf::kHoles && i < reveal; i++) {
    const int x = golf_card_cell_x(i, wide);
    if (i < r.played) {
      uint32_t rgb = golf_card_cell_rgb(r.cell[i]);
      int top = sy, h = 2;
      if (i >= fresh_from && fresh_t >= 0.0f && fresh_t < 0.5f) {
        if (fresh_t < 0.2f)
          rgb = kGolfCardFresh;
        top--;
        h += 2;
      }
      c.rect(x, top, cw, h, rgb);
    } else {
      const bool lit = i == r.played && r.on_course && ((int) (t / 0.25f)) % 2 == 0;
      c.rect(x, sy, cw, 2, lit ? kGolfWhite : kGolfCardUnplayed);
    }
  }
}

// A gold glint crossing the text of x0..x1, y0..y1 as pos grows
inline void golf_card_glint(GolfCardCanvas &c, int x0, int y0, int x1, int y1, float pos, int gw) {
  const uint16_t lit[3] = {GolfCardCanvas::rgb565(kGolfWhite), GolfCardCanvas::rgb565(kGolfRed),
                           GolfCardCanvas::rgb565(kGolfGold)};
  for (int y = y0; y < y1; y++)
    for (int x = x0; x < x1; x++) {
      const float d = x + (y - y0) * 0.5f - pos;
      const uint16_t v = c.get(x, y);
      if (d < 0 || d >= gw || (v != lit[0] && v != lit[1] && v != lit[2]))
        continue;
      c.put(x, y, golf_card_mix(GolfCardCanvas::rgb888(v), kGolfCardGlint, 1.0f - fabsf(d - gw / 2.0f) / (gw / 2.0f) * 0.5f));
    }
}

// One frame. turn_ms: since the turn began (it begins kGolfChangeMs on when
// nothing changed); step_ms: since this step of the turn began.
inline void golf_card_draw(GolfCardCanvas &c, const GolfCardTurn &turn, uint32_t turn_ms, uint32_t step_ms, bool wide) {
  const int W = c.w;
  const float t = (turn.changed ? turn_ms : turn_ms + kGolfChangeMs) / 1000.0f;
  const float s = step_ms / 1000.0f;
  // The stripes wipe in left to right over the turn's first half second
  const int reveal = turn_ms < 500 ? (int) (turn_ms * golf::kHoles / 500) : golf::kHoles;
  const int nx = turn.name_x;
  c.unclip();
  c.rect(0, 0, W, c.h, 0x000000);
  if (turn.changed && t < 1.1f) {
    // The last turn's order; the holes played since flash in at 0.7 s and
    // the scores tick at 0.85 s
    for (int i = 0; i < kGolfCardLines; i++) {
      const GolfCardRow &o = turn.was[i];
      const GolfCardRow *cur = nullptr;
      for (const GolfCardRow &n : turn.now)
        if (o.id != 0 && n.id == o.id)
          cur = &n;
      const int y = 1 + i * kGolfCardPitch;
      if (o.id == 0)
        continue;
      if (t < 0.7f || cur == nullptr) {
        golf_card_line(c, o, y, t, wide, nx, reveal);
        continue;
      }
      GolfCardRow show = *cur;
      memcpy(show.text.place, o.text.place, sizeof(show.text.place));
      show.text.place_rgb = o.text.place_rgb;
      golf_card_line(c, show, y, t, wide, nx, reveal, o.played, t - 0.7f, t < 0.85f ? &o : nullptr);
    }
    return;
  }
  if (turn.changed && t < 1.5f) {
    // Into the new order; a row moving up passes over the others
    const float e = golf_card_ease((t - 1.1f) / 0.4f);
    for (int pass = 0; pass < 2; pass++)
      for (int j = 0; j < kGolfCardLines; j++) {
        const GolfCardRow &n = turn.now[j];
        int i = kGolfCardLines;
        for (int k = 0; k < kGolfCardLines; k++)
          if (n.id != 0 && turn.was[k].id == n.id)
            i = k;
        if (n.id == 0 || (i > j) != (pass == 1))
          continue;
        const int y = 1 + (int) lroundf((i + (j - i) * e) * kGolfCardPitch);
        golf_card_line(c, n, y, t, wide, nx, golf::kHoles, golf::kHoles, -1.0f, nullptr, i > j);
      }
    return;
  }
  const bool new_lead = turn.changed && turn.was[0].id != turn.now[0].id;
  for (int j = 0; j < kGolfCardLines; j++) {
    const int y = 1 + j * kGolfCardPitch;
    if (j == 2) {
      // The third row: a followed golfer below the top three takes it in
      // turns, rolling up into it
      const GolfCardRow &n = turn.third, &o = turn.third_was;
      if (o.id != n.id && s < 0.35f) {
        const int off = (int) lroundf(golf_card_ease(s / 0.35f) * kGolfCardPitch);
        c.clip(0, y - 1, W, y + kGolfCardPitch - 1);
        if (o.id != 0)
          golf_card_line(c, o, y - off, t, wide, nx);
        if (n.id != 0)
          golf_card_line(c, n, y + kGolfCardPitch - off, t, wide, nx);
        c.unclip();
      } else if (n.id != 0) {
        golf_card_line(c, n, y, t, wide, nx, reveal);
      }
      continue;
    }
    const GolfCardRow &n = turn.now[j];
    if (n.id == 0)
      continue;
    golf_card_line(c, n, y, t, wide, nx, reveal);
    // A glint crosses a new leader twice
    if (new_lead && n.place == 1 && t >= 1.5f && t < 2.5f)
      golf_card_glint(c, 0, y, W, y + 17, -20.0f + fmodf(t - 1.5f, 0.5f) / 0.5f * (float) (W + 40), wide ? 8 : 6);
  }
}

}  // namespace espn
