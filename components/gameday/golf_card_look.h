// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The golf card between games as a picture (golf.h has the turns and the
// text): the leader alone on a strip of course with the score twice the
// size, the pin flag carrying the hole they're on, and the next two under
// it. When the board changed since the tour's last turn, the turn opens on
// the board as that turn left it and moves to now: a new leader rolls up
// into the strip and a glint crosses it, a golfer who climbed into a row
// rolls in, and a score that went up flashes blue (white when it's blue).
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
  bool tied{false};  // on a place shared with another golfer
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
// the tee they started on. "F" once they've played 18. "" when they have no
// hole in the board's round: not teed off yet (the tee ESPN last listed is
// the round before's), a playoff (ESPN's round 5, which lists no holes), a
// tour whose read has no holes (the LPGA, the DP World Tour), a final.
// As a number, 0 for "" and kGolfCardDone for "F", and as the flag's text.
constexpr uint8_t kGolfCardDone = golf::kHoles + 1;
inline uint8_t golf_card_hole_no(const GolfBoard &b, const GolfRow &r) {
  if (b.state != GolfState::IN || r.scores.start_hole == 0 || r.scores.current_round != b.round)
    return 0;
  if (r.thru >= golf::kHoles)
    return kGolfCardDone;
  return (uint8_t) (((unsigned) r.scores.start_hole - 1 + r.thru) % golf::kHoles + 1);
}
inline void golf_card_hole_text(uint8_t hole, char (&out)[3]) {
  if (hole == 0)
    out[0] = '\0';
  else if (hole >= kGolfCardDone)
    snprintf(out, sizeof(out), "F");
  else
    snprintf(out, sizeof(out), "%u", (unsigned) (hole % 100));
}
inline void golf_card_hole(const GolfBoard &b, const GolfRow &r, char (&out)[3]) {
  golf_card_hole_text(golf_card_hole_no(b, r), out);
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
    o.tied = r->tied && r->place != 0 && r->gone == GolfGone::NO;
    o.thru = r->thru;
    golf_card_hole(b, *r, o.hole);
  }
}

// Whether the board moved since the last turn: someone else in the top
// three, or a score, a hole played or a place shown among them (a third
// place that is T3 now because fourth caught up). False with no last turn
// (was all id 0).
inline bool golf_card_changed(const GolfCardRow (&was)[kGolfCardLines], const GolfCardRow (&now)[kGolfCardLines]) {
  bool had = false, moved = false;
  for (uint8_t i = 0; i < kGolfCardLines; i++) {
    had = had || was[i].id != 0;
    moved = moved || was[i].id != now[i].id || was[i].to_par != now[i].to_par || was[i].scored != now[i].scored ||
            was[i].thru != now[i].thru || strcmp(was[i].text.place, now[i].text.place) != 0 ||
            (i == 0 && was[i].tied != now[i].tied);  // a single panel shows a tie on the strip alone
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

constexpr uint32_t kGolfCardGround = 0x041A08, kGolfCardGreen = 0x3CC440, kGolfCardFlag = 0xF01E1E,
                   kGolfCardPin = 0xB4B4B4, kGolfCardGlint = 0xFFF4D0;
// The turn opens on the board as the last turn left it for kGolfCardOldMs,
// then moves to now over kGolfCardMoveMs; the turn is that much longer.
constexpr uint32_t kGolfCardOldMs = 700, kGolfCardMoveMs = 800;
constexpr uint32_t kGolfChangeMs = kGolfCardOldMs + kGolfCardMoveMs;

// The pin flag, waving: each column lifts and drops by up to a pixel, the
// hole's number on it moving as one.
inline void golf_card_pennant(GolfCardCanvas &c, int x0, int y0, int pw, int ph, const char *num, float t) {
  auto dy = [&](int xx) {
    const float k = (xx - x0) / 4.0f < 1.0f ? (xx - x0) / 4.0f : 1.0f;
    return (int) lroundf(k * sinf(2.0f * 3.14159265f * 1.2f * t - (xx - x0) * 0.5f));
  };
  for (int xx = x0; xx < x0 + pw; xx++) {
    const int d = dy(xx);
    for (int yy = y0; yy < y0 + ph; yy++) {
      if (xx == x0 + pw - 1 && (yy == y0 + ph / 2 - 1 || yy == y0 + ph / 2))
        continue;  // the swallow tail's notch
      c.put(xx, yy + d, kGolfCardFlag);
    }
  }
  if (num[0] == '\0')
    return;
  const int nw = golf_card_text_w(num, GolfCardFont::F8);
  const int tx = x0 + (pw - nw) / 2;
  golf_card_text(c, tx, y0 + (ph - 7) / 2 + dy(tx + nw / 2), num, kGolfWhite, GolfCardFont::F8);
}

// The leader's strip, oy pixels down. score_rgb: the score's colour now.
inline void golf_card_strip(GolfCardCanvas &c, const GolfCardRow &r, int oy, float t, bool wide, uint32_t score_rgb) {
  const int W = c.w;
  if (wide) {
    c.rect(0, 29 + oy, 10, 4, kGolfCardGreen);
    c.rect(3, 31 + oy, 3, 2, 0x000000);  // the cup
    c.rect(4, 3 + oy, 1, 29, kGolfCardPin);
    golf_card_pennant(c, 5, 3 + oy, 15, 11, r.hole, t);
    golf_card_text(c, 22, 2 + oy, r.text.name, r.text.name_rgb, GolfCardFont::F16);
    golf_card_text(c, 22, 20 + oy, r.text.place, r.text.place_rgb, GolfCardFont::F12);
    golf_card_text_r(c, W, 1 + oy, r.text.score, score_rgb, GolfCardFont::F16, 2);
  } else {
    c.rect(0, 24 + oy, 7, 4, kGolfCardGreen);
    c.rect(1, 26 + oy, 3, 2, 0x000000);
    c.rect(2, 3 + oy, 1, 24, kGolfCardPin);
    golf_card_pennant(c, 3, 3 + oy, 12, 10, r.hole, t);
    golf_card_text(c, 17, 1 + oy, r.text.name, r.text.name_rgb, GolfCardFont::F12);
    // The rows under the strip have no room for a tie's T; the strip does
    char place[8];
    snprintf(place, sizeof(place), "%s%s", r.tied && r.text.place[0] != 'T' ? "T" : "", r.text.place);
    golf_card_text(c, 17, 17 + oy, place, r.text.place_rgb, GolfCardFont::F8);
    golf_card_text_r(c, W, 12 + oy, r.text.score, score_rgb, GolfCardFont::F16);
  }
}

// A row under the strip, ox pixels across and y down.
inline void golf_card_line(GolfCardCanvas &c, const GolfCardRow &r, int y, bool wide, int name_x, int ox,
                           uint32_t score_rgb) {
  const int W = c.w;
  if (wide) {
    if (r.favorite)
      c.rect(ox, y, 2, 12, r.text.name_rgb);
    // Three figures fill the place's 16 px, so a tie at 100th or lower has no T
    const char *place = r.text.place[0] == 'T' && strlen(r.text.place) > 3 ? r.text.place + 1 : r.text.place;
    golf_card_text_r(c, 16 + ox, y + 2, place, r.text.place_rgb, GolfCardFont::F8);
    golf_card_text(c, 20 + ox, y, r.text.name, r.text.name_rgb, GolfCardFont::F12);
  } else {
    golf_card_text(c, ox, y + 2, r.text.place, r.text.place_rgb, GolfCardFont::F8);
    golf_card_text(c, name_x + ox, y, r.text.name, r.text.name_rgb, GolfCardFont::F12);
  }
  golf_card_text_r(c, W + ox, y, r.text.score, score_rgb, GolfCardFont::F12);
}

// What a score that went up flashes: blue, or white for one over par, which
// is blue already.
inline uint32_t golf_card_flash_rgb(uint32_t score_rgb) { return score_rgb == kGolfBlue ? kGolfWhite : kGolfBlue; }

// A golfer's score since the last turn went up: it flashes for a second
// after the board moves.
inline uint32_t golf_card_score_rgb(const GolfCardTurn &turn, const GolfCardRow &r, float t) {
  if (t >= 1.5f && t < 2.7f && ((int) ((t - 1.5f) / 0.3f)) % 2 == 0)
    for (const GolfCardRow &w : turn.was)
      if (w.id == r.id && w.scored && r.scored && r.to_par > w.to_par)
        return golf_card_flash_rgb(r.text.score_rgb);
  return r.text.score_rgb;
}

// A gold glint crosses the strip twice when the lead changed hands, lighting
// its words; t: seconds since the new leader was in.
inline void golf_card_glint(GolfCardCanvas &c, int bh, float t, uint32_t name_rgb) {
  if (t < 0.0f || t >= 1.2f)
    return;
  const float pos = -20.0f + fmodf(t, 0.6f) / 0.6f * (float) (c.w + 40);
  const int gw = c.w >= 128 ? 8 : 6;
  const uint16_t lit[4] = {GolfCardCanvas::rgb565(kGolfWhite), GolfCardCanvas::rgb565(kGolfRed),
                           GolfCardCanvas::rgb565(kGolfGold), GolfCardCanvas::rgb565(name_rgb)};
  for (int y = 0; y < bh; y++)
    for (int x = 0; x < c.w; x++) {
      const float d = x + y * 0.5f - pos;
      const uint16_t v = c.get(x, y);
      if (d < 0 || d >= gw || (v != lit[0] && v != lit[1] && v != lit[2] && v != lit[3]))
        continue;
      c.put(x, y, golf_card_mix(GolfCardCanvas::rgb888(v), kGolfCardGlint, 1.0f - fabsf(d - gw / 2.0f) / (gw / 2.0f) * 0.5f));
    }
}

// What the tour's next turn moves from: this turn's board, or the last one's
// again when this turn ended (a read, a game) before it had moved off it, up_ms
// after it began.
inline const GolfCardRow *golf_card_left(const GolfCardTurn &turn, uint32_t up_ms) {
  return turn.changed && up_ms < kGolfCardOldMs ? turn.was : turn.now;
}

// One frame. turn_ms: since the turn began (it begins kGolfChangeMs on when
// nothing changed); step_ms: since this step of the turn began.
inline void golf_card_draw(GolfCardCanvas &c, const GolfCardTurn &turn, uint32_t turn_ms, uint32_t step_ms, bool wide) {
  const int W = c.w;
  const float t = (turn.changed ? turn_ms : turn_ms + kGolfChangeMs) / 1000.0f;
  const float s = step_ms / 1000.0f;
  const bool old = turn.changed && t < kGolfCardOldMs / 1000.0f;
  const bool moving = turn.changed && !old && t < kGolfChangeMs / 1000.0f;
  const float u = moving ? golf_card_ease((t - kGolfCardOldMs / 1000.0f) / (kGolfCardMoveMs / 1000.0f)) : 1.0f;
  c.unclip();
  c.rect(0, 0, W, c.h, 0x000000);
  const int bh = wide ? 34 : 30;
  c.rect(0, 0, W, bh, kGolfCardGround);
  c.rect(0, bh, W, 1, kGolfGold);
  // The strip: the leader, or the old one rolling up and out for the new
  const GolfCardRow &lead = turn.now[0], &lead_was = turn.changed ? turn.was[0] : turn.now[0];
  const bool new_lead = turn.changed && lead_was.id != lead.id;
  c.clip(0, 0, W, bh);
  if (moving && new_lead) {
    const int off = (int) lroundf(u * bh);
    golf_card_strip(c, lead_was, -off, t, wide, lead_was.text.score_rgb);
    golf_card_strip(c, lead, bh - off, t, wide, lead.text.score_rgb);
  } else if (lead.id != 0 || lead_was.id != 0) {
    const GolfCardRow &r = old ? lead_was : lead;
    golf_card_strip(c, r, 0, t, wide, old ? r.text.score_rgb : golf_card_score_rgb(turn, r, t));
  }
  if (new_lead)
    golf_card_glint(c, bh, t - kGolfChangeMs / 1000.0f, lead.text.name_rgb);
  // The chase: the second row, and the third, which a followed golfer
  // below the top three takes in turns, sliding in from the right
  const int ys[2] = {wide ? 37 : 33, wide ? 51 : 48};
  for (int k = 0; k < 2; k++) {
    const int y = ys[k];
    c.clip(0, y, W, y + 13);
    const GolfCardRow &n = k == 1 ? turn.third : turn.now[1];
    const GolfCardRow &o = turn.changed ? turn.was[k + 1] : turn.now[k + 1];
    if (k == 1 && turn.third_was.id != turn.third.id && s < 0.35f) {
      const int off = (int) lroundf(golf_card_ease(s / 0.35f) * W);
      golf_card_line(c, turn.third_was, y, wide, turn.name_x, -off, turn.third_was.text.score_rgb);
      golf_card_line(c, n, y, wide, turn.name_x, W - off, n.text.score_rgb);
      continue;
    }
    // The same golfer on a new place (3, and T3 now) rolls in too
    if (moving && (o.id != n.id || strcmp(o.text.place, n.text.place) != 0)) {
      const int off = (int) lroundf(u * 14);
      if (o.id != 0)
        golf_card_line(c, o, y - off, wide, turn.name_x, 0, o.text.score_rgb);
      if (n.id != 0)
        golf_card_line(c, n, y + 14 - off, wide, turn.name_x, 0, n.text.score_rgb);
      continue;
    }
    const GolfCardRow &r = old ? o : n;
    if (r.id != 0)
      golf_card_line(c, r, y, wide, turn.name_x, 0, old ? r.text.score_rgb : golf_card_score_rgb(turn, r, t));
  }
  c.unclip();
}

}  // namespace espn
