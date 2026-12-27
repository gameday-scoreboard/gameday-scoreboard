// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The UFC page's moments during a bout: a knockdown flashes the whole board
// with the word, the round and the clock (on a 256x64 or 128x128 screen it
// hits instead: a burst behind the word that shakes and settles), and a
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
// The bigger screens' knockdown: the shake settles over kUfcShakeMs, drawn a
// frame every kUfcFastFrameMs for kUfcFastMs (the page draws every
// kUfcFrameMs otherwise), and the burst dims from kUfcFadeMs for kUfcFadeLenMs.
constexpr uint32_t kUfcShakeMs = 900, kUfcFastMs = 1000, kUfcFastFrameMs = 50, kUfcFrameMs = 250;
constexpr uint32_t kUfcFadeMs = 2000, kUfcFadeLenMs = 600;
// A play is new only against a card read this recently. After a longer gap it
// could be minutes old, so it is noted and not shown.
constexpr uint32_t kUfcPlayFreshMs = kUfcLiveMs + kUfcStaleMs;
// A knockdown read while a team's game has the screen waits this long for the
// UFC page, then flashes with the round and clock it was read at. A submission
// attempt doesn't wait: its line says what is happening now.
constexpr uint32_t kUfcDownWaitMs = 2 * 60 * 1000;

struct UfcMoment {
  uint32_t bout{0};            // the bout `seen` is about
  uint32_t seen[kUfcSeen]{};   // its plays already handled, the oldest replaced first
  uint8_t next{0};
  uint32_t play{0};            // the one to show, 0 for none
  bool knockdown{false};       // else a submission attempt
  bool waiting{false};         // a knockdown not drawn yet: start_ms is when it was read
  bool late{false};            // it waited: drawn with the round and clock below
  uint8_t round{0};            // the round and the clock at the read that had it
  uint16_t clock_s{0};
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

inline uint32_t ufc_mix(uint32_t a, uint32_t b, float t) {
  if (t < 0)
    t = 0;
  if (t > 1)
    t = 1;
  uint32_t out = 0;
  for (int s = 0; s <= 16; s += 8)
    out |= (uint32_t) (((a >> s) & 0xFF) * (1 - t) + ((b >> s) & 0xFF) * t + 0.5f) << s;
  return out;
}

// atan2 to within 0.0003 radians, a few multiplies where libm's takes far longer
inline float ufc_atan2(float y, float x) {
  const float ax = fabsf(x), ay = fabsf(y), hi = ax > ay ? ax : ay, lo = ax > ay ? ay : ax;
  if (hi == 0)
    return 0;
  const float a = lo / hi, s = a * a;
  float r = ((-0.0464964749f * s + 0.15931422f) * s - 0.327622764f) * s * a + a;
  if (ay > ax)
    r = 1.57079637f - r;
  if (x < 0)
    r = 3.14159274f - r;
  return y < 0 ? -r : r;
}

// The shake: an offset in pixels, `amp` at the hit and none by kUfcShakeMs,
// a new one each kUfcFastFrameMs
inline int ufc_shake(uint32_t ms, int amp, int phase) {
  static const int8_t pat[] = {1, -1, 1, 0, -1, 1, -1, 0};
  if (ms >= kUfcShakeMs)
    return 0;
  const float a = amp * (1 - (float) ms / kUfcShakeMs);
  return (int) lroundf(a * pat[(ms / kUfcFastFrameMs + phase) % 8]);
}

// Sixteen rays round (cx, cy) from row `top` down, turned by `rot` radians,
// in `a` and `b` by turns. Each pixel's ray is the number of the eight lines
// between the rays that it lies to the left of, odd or even, so no angle is
// worked out a pixel.
inline void ufc_rays(UfcCanvas &c, int top, float cx, float cy, float rot, uint32_t a, uint32_t b) {
  if (c.px == nullptr)
    return;
  float cs[8], sn[8];
  for (int k = 0; k < 8; k++) {
    const float th = k * 0.39269908f - rot;  // pi / 8 apart
    cs[k] = cosf(th);
    sn[k] = sinf(th);
  }
  auto rgb565 = [](uint32_t rgb) {
    return (uint16_t) (((rgb >> 8) & 0xF800) | ((rgb >> 5) & 0x07E0) | ((rgb >> 3) & 0x001F));
  };
  const uint16_t pa = rgb565(a), pb = rgb565(b);
  const int stride = c.stride ? c.stride : c.w;
  for (int y = top; y < c.h; y++) {
    const float dy = y + 0.5f - cy, dx = 0.5f - cx;
    float side[8];
    for (int k = 0; k < 8; k++)
      side[k] = dy * cs[k] - dx * sn[k];
    uint16_t *row = c.px + y * stride;
    for (int x = 0; x < c.w; x++) {
      int n = 0;
      for (int k = 0; k < 8; k++) {
        n += side[k] > 0;
        side[k] -= sn[k];
      }
      row[x] = (n & 1) ? pb : pa;
    }
  }
}

// A torn star of twelve points round (cx, cy), their tips r1 and every other
// one shorter, the dips between them r0, from row `top` down
inline void ufc_star(UfcCanvas &c, int top, float cx, float cy, float r0, float r1, float rot, uint32_t rgb) {
  const float seg = 2 * 3.14159274f / 12;
  const int r = (int) r1 + 2;
  for (int y = (int) cy - r; y <= (int) cy + r; y++) {
    if (y < top)
      continue;
    for (int x = (int) cx - r; x <= (int) cx + r; x++) {
      const float dx = x + 0.5f - cx, dy = y + 0.5f - cy, d2 = dx * dx + dy * dy;
      if (d2 > r1 * r1)
        continue;
      const float turns = (ufc_atan2(dy, dx) - rot + 20 * 3.14159274f) / seg;
      const int i = (int) floorf(turns);
      const float u = turns - i, peak = u < 0.5f ? u * 2 : (1 - u) * 2;
      const float tip = (i % 2) ? r1 : r1 * 0.78f, reach = r0 + (tip - r0) * peak;
      if (d2 <= reach * reach)
        c.put(x, y, rgb);
    }
  }
}

// The 8x16 font twice its size, centred on cx, edged a pixel all round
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

// How far the burst has turned `ms` into it, in radians: quick at the hit,
// slowing to a stop with the shake. The page draws only every kUfcFrameMs
// after that, where a turning ray would jump about 10 pixels a frame at the
// ends of a 256x64 screen, so it holds still.
inline float ufc_burst_turn(uint32_t ms) {
  const float t = ms < kUfcShakeMs ? ms : kUfcShakeMs;
  return (t - t * t / (2.f * kUfcShakeMs)) / 2000.f;
}

// A 256x64 or 128x128 screen's knockdown, `ms` into it: a gold and orange
// burst behind the word, turning a little, with a white hot centre that
// shrinks, all but the names shaking and settling within a second. From two
// seconds the burst dims and the word turns gold. No frame lights more than
// a screen gold under the names (the flash the smaller boards make): half the
// rays are dark orange, and the white is only the centre.
inline void ufc_impact(UfcCanvas &c, const char *red, const char *blue, const char *when, uint32_t ms) {
  const bool square = ufc_square(c);
  const int top = 9;
  const int sx = ufc_shake(ms, square ? 4 : 3, 0), sy = ufc_shake(ms, square ? 3 : 2, 3);
  const float cx = c.w / 2.f + sx, cy = (square ? 66.f : 34.f) + sy;
  const float fade = ms < kUfcFadeMs ? 0.f : fminf(1.f, (float) (ms - kUfcFadeMs) / kUfcFadeLenMs);
  const uint32_t ray_a = ufc_mix(kUfcGold, 0x2A1600, fade), ray_b = ufc_mix(0x9A3C00, 0x120800, fade);
  const float rot = ufc_burst_turn(ms);
  ufc_fill(c, 0, 0, c.w - 1, top - 1, 0x000000);
  ufc_rays(c, top, cx, cy, rot, ray_a, ray_b);
  const float hot = ms < 700 ? (square ? 40.f : 28.f) * (1 - ms / 900.f) : 0;
  if (hot > 2)
    ufc_star(c, top, cx, cy, hot * 0.6f, hot, rot * 2, 0xFFFFFF);
  ufc_text_c(c, c.w / 4, 0, red, kUfcRed, UfcFont::F8);
  ufc_text_c(c, c.w * 3 / 4, 0, blue, kUfcBlue, UfcFont::F8);
  // Black edged in white on the burst, then gold edged in black on the dim one
  const bool settled = fade > 0.5f;
  const uint32_t word = settled ? kUfcGold : 0x000000, edge = settled ? 0x000000 : 0xFFFFFF;
  const int x = (int) cx;
  if (square) {
    ufc_big_edged(c, x, 24 + sy, "KNOCK", word, edge);
    ufc_big_edged(c, x, 60 + sy, "DOWN", word, edge);
    ufc_text_edged(c, x, 100 + sy, when, kUfcWhite, 0x000000, UfcFont::F16);
  } else {
    ufc_big_edged(c, x, 13 + sy, "KNOCKDOWN", word, edge);  // 144 of the 256 pixels
    ufc_text_edged(c, x, 49 + sy, when, kUfcWhite, 0x000000, UfcFont::F12);
  }
}

}  // namespace detail

// How often the page draws a frame: every kUfcFastFrameMs while a knockdown
// shakes a 256x64 or 128x128 screen (`big`), else every kUfcFrameMs. A
// knockdown in a bout other than the one on the board (one followed or held
// over the live one) draws fast too, for that second.
inline uint32_t ufc_frame_every(const UfcMoment &m, bool big, uint32_t now_ms) {
  return big && m.play != 0 && m.knockdown && now_ms - m.start_ms < kUfcFastMs ? kUfcFastFrameMs : kUfcFrameMs;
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
  if (!down && m.waiting && now_ms - m.start_ms < kUfcDownWaitMs)
    return false;  // a knockdown nobody has seen yet goes first
  m.play = play;
  m.knockdown = down;
  m.waiting = down;
  m.late = false;
  m.round = b.round;
  m.clock_s = ufc_clock_left(b, now_ms, now_ms);
  m.start_ms = now_ms;
  return true;
}

// The page draws a frame of the bout: a knockdown that waited starts now, or
// is let go when it is too old.
inline void ufc_moment_seen(UfcMoment &m, const UfcBout &b, uint32_t now_ms) {
  if (!m.waiting || m.bout != b.id)
    return;
  m.waiting = false;
  const uint32_t ms = now_ms - m.start_ms;
  if (ms >= kUfcDownWaitMs) {
    m.play = 0;
    return;
  }
  m.late = ms >= 1000;
  m.start_ms = now_ms;
}

// The bout's knockdown is still to flash, or on the board
inline bool ufc_moment_on(const UfcMoment &m, const UfcBout &b, uint32_t now_ms) {
  return m.play != 0 && m.knockdown && m.bout == b.id && ufc_on(b.state) &&
         now_ms - m.start_ms < (m.waiting ? kUfcDownWaitMs : kUfcDownMs);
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
  char red[24], blue[24], when[24];
  const size_t letters = c.w > 128 ? 20 : 12;
  ufc_fit(red, sizeof(red), detail::ufc_name_or_tba(b.red), letters);
  ufc_fit(blue, sizeof(blue), detail::ufc_name_or_tba(b.blue), letters);
  const int k = snprintf(when, sizeof(when), "R%u ", (unsigned) (m.late ? m.round : b.round));
  ufc_clock_text(when + k, sizeof(when) - k, m.late ? m.clock_s : clock_s);
  if (ufc_fills(c)) {
    detail::ufc_impact(c, red, blue, when, ms);
    return true;
  }
  const bool wide = c.w >= 128;
  const bool lit = ms < kUfcDownFlashMs && (ms / kUfcDownStepMs) % 2 == 0;
  const uint32_t word = lit ? 0x000000 : kUfcGold, small = lit ? 0x000000 : kUfcWhite;
  const int top = wide ? 9 : 18, cx = c.w / 2;
  ufc_fill(c, 0, 0, c.w - 1, top - 1, 0x000000);
  ufc_fill(c, 0, top, c.w - 1, c.h - 1, lit ? kUfcGold : 0x000000);
  // Both names stay, in their corners' colours
  if (wide) {
    ufc_text_c(c, c.w / 4, 0, red, kUfcRed, UfcFont::F8);
    ufc_text_c(c, c.w * 3 / 4, 0, blue, kUfcBlue, UfcFont::F8);
  } else {
    ufc_text(c, 0, 0, red, kUfcRed, UfcFont::F8);
    ufc_text_r(c, 64, 9, blue, kUfcBlue, UfcFont::F8);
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
