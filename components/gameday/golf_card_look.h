// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The golf card between games as a picture (golf.h has the turns and the
// text): a hand-run leaderboard like the majors' boards. A green board, each
// name on a cream plate (a followed golfer's in their colour), the holes
// played in a slot and the score on a white tile, red under par and blue
// over, with no minus sign. When the board changed since the tour's last
// turn, the turn opens on the board as that turn left it and only what
// changed flips; the header flips to NEW LEADER or TIED AT THE TOP and back.
// The component (golf_card.cpp) paints a frame into the card's canvas
// twenty times a second while the card is up.
// Pure, with no ESPHome includes, so the host tests compile it directly.
#pragma once

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "golf.h"
#include "pixel_font.h"

namespace espn {

// ---- The rows ----------------------------------------------------------------

// One row as the card draws it: golf_card()'s text and colours, and the
// golfer's id, total to par and where they are in their round.
struct GolfCardRow {
  uint32_t id{0};  // ESPN athlete id; 0 for no row
  GolfCardLine text;
  int8_t to_par{0};
  bool scored{false};
  bool favorite{false};
  uint8_t thru{0};
  char hole[3]{};  // the hole they're on, "F" once their round is done, "" when not known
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

// The hole a golfer is on: the hole after the ones they've finished, from
// the tee they started on. "F" once they've played 18, "" when the read has
// no holes (the LPGA's and the DP World Tour's list none) or the
// tournament is over.
inline void golf_card_hole(const GolfBoard &b, const GolfRow &r, char (&out)[3]) {
  out[0] = '\0';
  if (b.state != GolfState::IN || r.scores.start_hole == 0)
    return;
  if (r.thru >= golf::kHoles) {
    snprintf(out, sizeof(out), "F");
    return;
  }
  const unsigned h = ((unsigned) r.scores.start_hole - 1 + r.thru) % golf::kHoles + 1;
  snprintf(out, sizeof(out), "%u", h);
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
    golf_card_hole(b, *r, o.hole);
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
            was[i].thru != now[i].thru;
  }
  return had && moved;
}

// ---- Pixels -----------------------------------------------------------------

// A w x h RGB565 picture, `stride` pixels a row, with a clip rectangle.
struct GolfCardCanvas {
  uint16_t *px{nullptr};
  int w{0}, h{0}, stride{0};
  int cx0{0}, cy0{0}, cx1{0}, cy1{0};
  // A squashed copy (golf_flip_tile): row y lands at sq_to + (y - sq_from) * sq
  float sq{1.0f};
  int sq_from{0}, sq_to{0};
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
    if (sq < 1.0f)
      y = sq_to + (int) ((y - sq_from) * sq);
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

// ---- The look -----------------------------------------------------------------

constexpr uint32_t kGolfFlipBoard = 0x06300F, kGolfFlipPlate = 0xC8BE96, kGolfFlipInk = 0x082810,
                   kGolfFlipSlot = 0x021A08, kGolfFlipTile = 0xDCDCDC;
// The turn opens on the board as the last turn left it for kGolfCardOldMs;
// then the rows flip, each a little after the one above, and the header
// says what happened at the top. The turn is kGolfChangeMs longer.
constexpr uint32_t kGolfCardOldMs = 700, kGolfCardMoveMs = 800;
constexpr uint32_t kGolfChangeMs = kGolfCardOldMs + kGolfCardMoveMs;
constexpr float kGolfFlipS = 0.36f;  // one tile's flip
// The header's moment: it flips to the news, holds it, then flips back
constexpr float kGolfFlipHeadIn = 1.4f, kGolfFlipHeadOut = 3.4f;

// One tile at x, y, w x h: draw_now paints its face. p from 0 to 1 flips
// it: the old face squashes shut to a line, then the new one opens. p of 1
// or more is the new face standing still; below 0, the old one.
template <class Now, class Old>
inline void golf_flip_tile(const GolfCardCanvas &c, int x, int y, int w, int h, float p, uint32_t edge_rgb, Now draw_now,
                           Old draw_old) {
  GolfCardCanvas t = c;
  t.clip(x, y, x + w, y + h);
  if (p >= 1.0f) {
    draw_now(t);
    return;
  }
  p = p < 0 ? 0 : p;
  const float k = fabsf(1.0f - 2.0f * p);  // 1 open, 0 edge on
  const int hh = (int) lroundf(h * k);
  if (hh == 0) {
    t.rect(x, y + h / 2, w, 1, golf_card_mix(edge_rgb, 0x000000, 0.6f));
    return;
  }
  t.sq = k;
  t.sq_from = y;
  t.sq_to = y + (h - hh) / 2;
  if (p < 0.5f)
    draw_old(t);
  else
    draw_now(t);
}

// The score as the hand-run boards hang it: no minus sign, red under par,
// blue over, E in ink. A golfer with no score keeps the card's text.
inline uint32_t golf_flip_score(const GolfCardRow &r, char (&out)[5]) {
  if (!r.scored) {
    snprintf(out, sizeof(out), "%s", r.text.score);
    return kGolfDim;
  }
  if (r.to_par == 0) {
    snprintf(out, sizeof(out), "E");
    return kGolfFlipInk;
  }
  snprintf(out, sizeof(out), "%d", r.to_par < 0 ? -r.to_par : r.to_par);
  return r.to_par < 0 ? kGolfRed : kGolfBlue;
}

// Holes played, in the slot: F once the round is done, blank before it starts
inline void golf_flip_thru(const GolfCardRow &r, char (&out)[3]) {
  if (r.thru >= golf::kHoles)
    snprintf(out, sizeof(out), "F");
  else if (r.thru == 0)
    out[0] = '\0';
  else
    snprintf(out, sizeof(out), "%u", (unsigned) r.thru);
}

// A followed golfer's plate is in their colour
inline uint32_t golf_flip_plate(const GolfCardRow &r) { return r.favorite ? r.text.name_rgb : kGolfFlipPlate; }

// One row y down: n as it is, o as the last turn (or step) showed it. Each
// tile that changed flips, place first, the score last, from `start`
// seconds; start below 0 draws n still.
inline void golf_flip_row(GolfCardCanvas &c, const GolfCardRow &n, const GolfCardRow &o, int y, bool wide, float t,
                          float start) {
  const int h = wide ? 16 : 14;
  auto p_of = [&](float delay, bool changed) { return start < 0 || !changed ? 1.0f : (t - start - delay) / kGolfFlipS; };
  // The place sits on the board itself
  const int pw = wide ? 18 : 9;
  auto place = [&](const GolfCardRow &r) {
    return [&r, pw, y, wide](GolfCardCanvas &k) {
      k.rect(0, y, pw, wide ? 16 : 14, kGolfFlipBoard);
      if (r.id != 0)
        golf_card_text_r(k, pw, y + (wide ? 4 : 3), r.text.place,
                         r.text.place_rgb == kGolfGold ? kGolfGold : kGolfFlipPlate,
                         wide ? GolfCardFont::F12 : GolfCardFont::F8);
    };
  };
  golf_flip_tile(c, 0, y, pw, h, p_of(0.0f, strcmp(o.text.place, n.text.place) != 0), kGolfFlipBoard, place(n), place(o));
  // The name on its plate
  const int nx = wide ? 20 : 10, nw = wide ? 58 : 34;
  auto plate = [&](const GolfCardRow &r) {
    return [&r, nx, nw, y, h, wide](GolfCardCanvas &k) {
      if (r.id == 0)
        return;
      k.rect(nx, y, nw, h, golf_flip_plate(r));
      golf_card_text(k, nx + (wide ? 1 : 2), y + (wide ? 0 : 1), r.text.name, kGolfFlipInk,
                     wide ? GolfCardFont::F16 : GolfCardFont::F12);
    };
  };
  golf_flip_tile(c, nx, y, nw, h, p_of(0.1f, o.id != n.id), golf_flip_plate(n), plate(n), plate(o));
  // Holes played, in a slot (a wide display only)
  if (wide) {
    auto slot = [&](const GolfCardRow &r) {
      return [&r, y](GolfCardCanvas &k) {
        if (r.id == 0)
          return;
        k.rect(80, y, 16, 16, kGolfFlipSlot);
        char s[3];
        golf_flip_thru(r, s);
        golf_card_text(k, 88 - golf_card_text_w(s, GolfCardFont::F8) / 2, y + 4, s, kGolfFlipPlate, GolfCardFont::F8);
      };
    };
    golf_flip_tile(c, 80, y, 16, h, p_of(0.2f, o.thru != n.thru || o.id != n.id), kGolfFlipSlot, slot(n), slot(o));
  }
  // The score on its white tile
  const int sx = wide ? 98 : 46, sw = wide ? 30 : 18;
  auto score = [&](const GolfCardRow &r) {
    return [&r, sx, sw, y, h, wide](GolfCardCanvas &k) {
      if (r.id == 0)
        return;
      k.rect(sx, y, sw, h, kGolfFlipTile);
      char s[5];
      const uint32_t rgb = golf_flip_score(r, s);
      const GolfCardFont f = wide ? GolfCardFont::F16 : GolfCardFont::F12;
      golf_card_text(k, sx + sw / 2 - golf_card_text_w(s, f) / 2, y + (wide ? 0 : 1), s, rgb, f);
    };
  };
  golf_flip_tile(c, sx, y, sw, h, p_of(0.3f, o.to_par != n.to_par || o.scored != n.scored || o.id != n.id),
                 kGolfFlipTile, score(n), score(o));
}

// Two golfers level at the top
inline bool golf_flip_tied(const GolfCardRow (&r)[kGolfCardLines]) {
  return r[0].id != 0 && r[1].id != 0 && r[0].scored && r[1].scored && r[0].to_par == r[1].to_par;
}

// One frame. turn_ms: since the turn began (it begins kGolfChangeMs on when
// nothing changed); step_ms: since this step of the turn began.
inline void golf_card_draw(GolfCardCanvas &c, const GolfCardTurn &turn, uint32_t turn_ms, uint32_t step_ms, bool wide) {
  const int W = c.w;
  const float t = (turn.changed ? turn_ms : turn_ms + kGolfChangeMs) / 1000.0f;
  const float s = step_ms / 1000.0f;
  c.unclip();
  c.rect(0, 0, W, c.h, kGolfFlipBoard);
  // The header: LEADERS, flipping to what happened at the top and back
  const bool tied = golf_flip_tied(turn.now);
  const bool moment = turn.changed && (turn.was[0].id != turn.now[0].id || (tied && !golf_flip_tied(turn.was)));
  const char *news = tied ? (wide ? "TIED AT THE TOP" : "TIED AT TOP") : "NEW LEADER";
  auto head = [&](const char *txt) {
    return [txt, W](GolfCardCanvas &k) {
      k.rect(0, 0, W, 9, kGolfFlipBoard);
      golf_card_text(k, W / 2 - golf_card_text_w(txt, GolfCardFont::F8) / 2, 1, txt,
                     txt[0] == 'L' ? kGolfFlipPlate : kGolfGold, GolfCardFont::F8);
    };
  };
  if (moment && t >= kGolfFlipHeadOut)
    golf_flip_tile(c, 0, 0, W, 9, (t - kGolfFlipHeadOut) / kGolfFlipS, kGolfFlipBoard, head("LEADERS"), head(news));
  else if (moment)
    golf_flip_tile(c, 0, 0, W, 9, (t - kGolfFlipHeadIn) / kGolfFlipS, kGolfFlipBoard, head(news), head("LEADERS"));
  else
    head("LEADERS")(c);
  // The rows, each flipping a little after the one above. A followed
  // golfer below the top three takes the third row in turns, flipping in.
  const int ys[kGolfCardLines] = {10, 28, 46};
  const float first = kGolfCardOldMs / 1000.0f;
  for (uint8_t j = 0; j < kGolfCardLines; j++) {
    if (j == 2 && turn.third_was.id != turn.third.id) {
      golf_flip_row(c, turn.third, turn.third_was, ys[j], wide, s, 0.0f);
      continue;
    }
    const GolfCardRow &n = j == 2 ? turn.third : turn.now[j];
    golf_flip_row(c, n, turn.changed ? turn.was[j] : n, ys[j], wide, t, turn.changed ? first + j * 0.12f : -1.0f);
  }
  c.unclip();
}

}  // namespace espn
