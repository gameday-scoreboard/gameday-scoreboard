// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The UFC page's moments during a bout: a knockdown flashes the whole board
// with the word, the round and the clock (on a 256x64 or 128x128 screen it
// lands as a gold burst that shakes and settles, ufc_impact_draw), and a
// submission attempt takes the weight class's line for a few seconds.
//
// ESPN's scoreboard lists a bout's last ten plays, each an id and a type with
// no fighter, so the board says what happened and not to whom. The same play
// comes back in read after read, and ESPN's ids don't always go up from one
// play to the next, so the ids already seen are kept for the bout on.
//
// Pure, with no ESPHome includes, so the host tests run it and draw frames.
#pragma once

#include <cmath>

#include "ufc_page.h"

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize("Os")
#endif

namespace espn {

constexpr uint8_t kUfcSeen = 16;
constexpr uint32_t kUfcDownMs = 4500;       // the knockdown's time on the board
constexpr uint32_t kUfcDownFlashMs = 2000;  // of which it flashes this long,
constexpr uint32_t kUfcDownStepMs = 500;    // lit and dark for this long each
constexpr uint32_t kUfcCueMs = 6000;        // the submission attempt's line
// On a 256x64 or 128x128 screen the knockdown shakes for kUfcShakeMs, so for
// its first kUfcFastMs the page draws a frame every kUfcFastFrameMs, not
// every kUfcFrameMs: at four frames a second the shake would be four jumps.
constexpr uint32_t kUfcShakeMs = 900;
constexpr uint32_t kUfcFastMs = 1000;
constexpr uint32_t kUfcFastFrameMs = 50;
constexpr uint32_t kUfcFrameMs = 250;
// The burst dims from kUfcFadeMs for kUfcFadeLenMs, and the word turns gold
constexpr uint32_t kUfcFadeMs = 2000;
constexpr uint32_t kUfcFadeLenMs = 600;
// A play is new only against a card read this recently. After a longer gap it
// could be minutes old, so it is noted and not shown.
constexpr uint32_t kUfcPlayFreshMs = kUfcLiveMs + kUfcStaleMs;

struct UfcMoment {
  uint32_t bout{0};            // the bout `seen` is about
  uint32_t seen[kUfcSeen]{};   // its plays already handled, the oldest replaced first
  uint8_t next{0};
  uint32_t play{0};            // the one to show, 0 for none
  bool knockdown{false};       // else a submission attempt
  uint32_t start_ms{0};
};

namespace detail {

// True the first time a play is given
inline bool ufc_note_play(UfcMoment &m, uint32_t id) {
  for (uint32_t s : m.seen)
    if (s == id)
      return false;
  m.seen[m.next] = id;
  m.next = (uint8_t) ((m.next + 1) % kUfcSeen);
  return true;
}

// a part of the way to b, t from 0 to 1
inline uint32_t ufc_mix(uint32_t a, uint32_t b, float t) {
  t = t < 0 ? 0 : t > 1 ? 1 : t;
  uint32_t out = 0;
  for (int s = 0; s <= 16; s += 8)
    out |= (uint32_t) (((a >> s) & 0xFF) * (1 - t) + ((b >> s) & 0xFF) * t + 0.5f) << s;
  return out;
}

// The angle of (dx, dy) in turns, 0 to 1, from +x towards +y. A polynomial
// for atan, within 0.0015 rad: the burst asks it of every pixel of the
// screen up to 20 times a second, too often for atan2f.
inline float ufc_turn(float dx, float dy) {
  const float ax = fabsf(dx), ay = fabsf(dy);
  if (ax == 0 && ay == 0)
    return 0;
  const float z = ax > ay ? ay / ax : ax / ay;
  float t = 0.125f * z - z * (z - 1) * (0.038946f + 0.010552f * z);
  if (ay > ax)
    t = 0.25f - t;
  if (dx < 0)
    t = 0.5f - t;
  if (dy < 0)
    t = 1 - t;
  return t;
}

// The shake's offset at ms into the knockdown: amp pixels at first, nothing
// once it settles. A new step every 50 ms; phase starts a step further on,
// so x and y don't move together.
inline int ufc_shake(uint32_t ms, int amp, int phase) {
  static const int8_t kStep[8] = {1, -1, 1, 0, -1, 1, -1, 0};
  if (ms >= kUfcShakeMs)
    return 0;
  const float a = amp * (1 - (float) ms / kUfcShakeMs) * kStep[(ms / 50 + phase) % 8];
  return (int) lroundf(a);
}

// A torn star: n points out to r1 from a body of radius r0, every other one
// shorter, turned by rot turns
inline void ufc_star(UfcCanvas &c, float cx, float cy, float r0, float r1, int n, float rot, uint32_t rgb) {
  const int reach = (int) r1 + 2;
  for (int y = (int) cy - reach; y <= (int) cy + reach; y++)
    for (int x = (int) cx - reach; x <= (int) cx + reach; x++) {
      const float dx = x + 0.5f - cx, dy = y + 0.5f - cy;
      float t = ufc_turn(dx, dy) - rot;
      t -= floorf(t);
      const float s = t * n;
      const int point = (int) s;
      const float u = s - point, tri = u < 0.5f ? u * 2 : (1 - u) * 2;  // 0 between points, 1 at a tip
      const float tip = point % 2 ? r1 : r1 * 0.78f;
      const float edge = r0 + (tip - r0) * tri;
      if (dx * dx + dy * dy <= edge * edge)
        c.put(x, y, rgb);
    }
}

// The 8x16 font twice its size, centred on cx, edged one pixel round in edge
inline void ufc_big_edged(UfcCanvas &c, int cx, int y, const char *s, uint32_t rgb, uint32_t edge) {
  for (int dy = -1; dy <= 1; dy++)
    for (int dx = -1; dx <= 1; dx++)
      if (dx != 0 || dy != 0)
        ufc_text_big(c, cx + dx, y + dy, s, edge);
  ufc_text_big(c, cx, y, s, rgb);
}
inline void ufc_text_edged(UfcCanvas &c, int cx, int y, const char *s, uint32_t rgb, uint32_t edge, UfcFont f) {
  for (int dy = -1; dy <= 1; dy++)
    for (int dx = -1; dx <= 1; dx++)
      if (dx != 0 || dy != 0)
        ufc_text_c(c, cx + dx, y + dy, s, edge, f);
  ufc_text_c(c, cx, y, s, rgb, f);
}

}  // namespace detail

// The knockdown on a 256x64 or 128x128 screen, ms into it, under the names
// already drawn in the top 9 rows: 16 rays in gold and dark orange turning
// slowly round a white hot centre that shrinks away in its first 700 ms,
// the burst and the words shaking and settling over kUfcShakeMs, then from
// kUfcFadeMs the rays dim and the word turns gold. No frame lights more
// than the old all-gold flash: half the rays are dark orange and the white
// is only the centre.
inline void ufc_impact_draw(UfcCanvas &c, const char *when, uint32_t ms) {
  const bool square = ufc_square(c);
  const int sx = detail::ufc_shake(ms, square ? 4 : 3, 0), sy = detail::ufc_shake(ms, square ? 3 : 2, 3);
  const int cx = c.w / 2 + sx;
  const float bx = (float) cx, by = (square ? 66.f : 34.f) + sy;
  const float fade = ms < kUfcFadeMs ? 0.f : (float) (ms - kUfcFadeMs) / kUfcFadeLenMs;
  const uint32_t ray_a = detail::ufc_mix(kUfcGold, 0x2A1600, fade), ray_b = detail::ufc_mix(0x9A3C00, 0x120800, fade);
  const float rot = ms / 3000.f / 6.2831853f;  // a third of a radian a second
  for (int y = 9; y < c.h; y++)
    for (int x = 0; x < c.w; x++)
      c.put(x, y, (int) ((detail::ufc_turn(x + 0.5f - bx, y + 0.5f - by) + rot) * 16) % 2 ? ray_a : ray_b);
  if (ms < 700) {
    const float hot = (square ? 40.f : 28.f) * (1 - ms / 900.f);
    detail::ufc_star(c, bx, by, hot * 0.6f, hot, 12, rot * 2, 0xFFFFFF);
  }
  const bool gold = fade > 0.5f;
  const uint32_t word = gold ? kUfcGold : 0x000000, edge = gold ? 0x000000 : 0xFFFFFF;
  if (square) {
    detail::ufc_big_edged(c, cx, 24 + sy, "KNOCK", word, edge);
    detail::ufc_big_edged(c, cx, 60 + sy, "DOWN", word, edge);
    detail::ufc_text_edged(c, cx, 100 + sy, when, kUfcWhite, 0x000000, UfcFont::F16);
  } else {
    detail::ufc_big_edged(c, cx, 13 + sy, "KNOCKDOWN", word, edge);  // 144 of the 256 pixels
    detail::ufc_text_edged(c, cx, 49 + sy, when, kUfcWhite, 0x000000, UfcFont::F12);
  }
}

// How long the page waits for its next frame: kUfcFastFrameMs while a
// knockdown shakes a 256x64 or 128x128 screen (`fills`), else kUfcFrameMs
inline uint32_t ufc_moment_frame_ms(const UfcMoment &m, bool fills, uint32_t now_ms) {
  return fills && m.play != 0 && m.knockdown && now_ms - m.start_ms < kUfcFastMs ? kUfcFastFrameMs : kUfcFrameMs;
}

// A card was read. `before` is the card before it, null when there was none
// or it was too old. True when the bout on has a new play to show; a
// knockdown wins over a submission attempt in the same read.
inline bool ufc_moment_read(UfcMoment &m, const UfcCard &card, const UfcCard *before, uint32_t now_ms) {
  int on = -1;
  for (int i = 0; i < card.n && on < 0; i++)
    if (ufc_on(card.bout[i].state))
      on = i;
  if (on < 0)
    return false;
  const UfcBout &b = card.bout[on];
  const int was = before != nullptr ? ufc_find(*before, b.id) : -1;
  if (m.bout != b.id) {
    m = UfcMoment{};
    m.bout = b.id;
    if (was >= 0)
      for (uint32_t id : before->bout[was].play)
        if (id != 0)
          detail::ufc_note_play(m, id);
  }
  uint32_t play = 0;
  bool down = false;
  for (uint8_t i = 0; i < kUfcPlays && b.play[i] != 0; i++) {
    const bool k = (b.knockdowns >> i) & 1;
    if (detail::ufc_note_play(m, b.play[i]) && (play == 0 || (k && !down))) {
      play = b.play[i];
      down = k;
    }
  }
  if (play == 0 || was < 0)
    return false;
  m.play = play;
  m.knockdown = down;
  m.start_ms = now_ms;
  return true;
}

// The line in place of the weight class after a submission attempt, else null
inline const char *ufc_moment_cue(const UfcBout &b, const UfcMoment &m, uint32_t now_ms) {
  return m.play != 0 && !m.knockdown && m.bout == b.id && ufc_on(b.state) && now_ms - m.start_ms < kUfcCueMs
             ? "SUB ATTEMPT"
             : nullptr;
}

// The knockdown's frame, in place of the bout board. False with nothing drawn
// when there is none to show.
inline bool ufc_moment_draw(UfcCanvas &c, const UfcBout &b, const UfcMoment &m, uint16_t clock_s, uint32_t now_ms) {
  const uint32_t ms = now_ms - m.start_ms;
  if (m.play == 0 || !m.knockdown || m.bout != b.id || !ufc_on(b.state) || ms >= kUfcDownMs)
    return false;
  const bool wide = c.w >= 128, big = ufc_fills(c);
  const bool lit = ms < kUfcDownFlashMs && (ms / kUfcDownStepMs) % 2 == 0;
  const uint32_t word = lit ? 0x000000 : kUfcGold, small = lit ? 0x000000 : kUfcWhite;
  const int top = wide ? 9 : 18, cx = c.w / 2;
  ufc_fill(c, 0, 0, c.w - 1, top - 1, 0x000000);
  if (!big)
    ufc_fill(c, 0, top, c.w - 1, c.h - 1, lit ? kUfcGold : 0x000000);
  // Both names stay, in their corners' colours
  char text[24];
  const size_t letters = c.w > 128 ? 20 : 12;
  ufc_fit(text, sizeof(text), detail::ufc_name_or_tba(b.red), letters);
  if (wide)
    ufc_text_c(c, c.w / 4, 0, text, kUfcRed, UfcFont::F8);
  else
    ufc_text(c, 0, 0, text, kUfcRed, UfcFont::F8);
  ufc_fit(text, sizeof(text), detail::ufc_name_or_tba(b.blue), letters);
  if (wide)
    ufc_text_c(c, c.w * 3 / 4, 0, text, kUfcBlue, UfcFont::F8);
  else
    ufc_text_r(c, 64, 9, text, kUfcBlue, UfcFont::F8);
  // The round and the clock
  char when[24];
  const int k = snprintf(when, sizeof(when), "R%u ", (unsigned) b.round);
  ufc_clock_text(when + k, sizeof(when) - k, clock_s);
  if (big) {
    ufc_impact_draw(c, when, ms);
    return true;
  }
  if (wide) {
    // The 6x12 font doubled: 108 of the 128 pixels
    const char *s = "KNOCKDOWN";
    for (int x = cx - (int) strlen(s) * 6; *s != '\0'; s++, x += 12)
      for (int r = 0; r < 12; r++)
        for (int k = 0; k < 6; k++)
          if (kSpleen6x12[*s - kPixelFontFirst][r] & (0x80 >> k))
            ufc_fill(c, x + k * 2, 16 + r * 2, x + k * 2 + 1, 17 + r * 2, word);
  } else {
    ufc_text_c(c, cx, 20, "KNOCK", word, UfcFont::F16);
    ufc_text_c(c, cx, 35, "DOWN", word, UfcFont::F16);
  }
  if (wide)
    ufc_text_c(c, cx, 47, when, small, UfcFont::F12);
  else
    ufc_text_c(c, cx, 54, when, small, UfcFont::F8);
  return true;
}

}  // namespace espn

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif
