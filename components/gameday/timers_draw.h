// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// Draws a timer (timers.h) into one RGB565 frame the size of the screen: a
// bar that says what it is in a color you can tell across a room, the time in
// Keep score's big digits, and a line under it. A new round or level blinks
// the bar, the last three seconds turn gold, and a timer that is done
// flashes. Nothing here allocates. Pure, with no ESPHome includes, so the
// host tests compile it directly.
#pragma once

#include "keep_score_draw.h"
#include "timers.h"

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize("Os")
#endif

namespace espn {

constexpr uint32_t kTimerBlue = 0x2F7BFF, kTimerRed = 0xE8202A, kTimerGreen = 0x28C860, kTimerAmber = 0xFFA800,
                   kTimerFelt = 0x0A8040, kTimerSlate = 0x505868;
constexpr uint32_t kTimerBlinkMs = 1200;
constexpr uint32_t kTimerGoldMs = 3000;

// "7:05", or "2:41" in hours and minutes from an hour and 40 minutes up,
// where minutes alone would need three digits.
inline bool timer_hours(uint32_t s) { return s >= 6000; }
inline void timer_text(char *out, size_t size, uint32_t s) {
  // Rounded up, so 2:41 is on show until 2 hours 40 minutes are left.
  if (timer_hours(s))
    s = (s + 59) / 60;
  snprintf(out, size, "%u:%02u", (unsigned) (s / 60), (unsigned) (s % 60));
}

// Digits and a colon as tall as the box allows, in its middle.
inline void timer_digits(CelebFrame &f, int x, int y, int w, int h, const char *s, uint32_t rgb) {
  const int digits = (int) strlen(s) - 1;
  const int gap = w >= 100 ? 4 : 2;
  // The colon is a stroke wide, and strokes are a quarter of a digit.
  int dw = (w - gap * digits) * 4 / (4 * digits + 1);
  if (dw > h * 2 / 3)
    dw = h * 2 / 3;
  const int t = dw / 4 < 2 ? 2 : dw / 4;
  int at = x + (w - (dw * digits + t + gap * digits)) / 2;
  for (; *s != '\0'; s++) {
    if (*s == ':') {
      f.rect(at, y + h * 3 / 10 - t / 2, at + t - 1, y + h * 3 / 10 - t / 2 + t - 1, rgb);
      f.rect(at, y + h * 7 / 10 - t / 2, at + t - 1, y + h * 7 / 10 - t / 2 + t - 1, rgb);
      at += t + gap;
    } else {
      keep_digit(f, at, y, dw, h, t, *s - '0', rgb);
      at += dw + gap;
    }
  }
}

inline bool timer_blinks(const TimerSet &t, const TimerNow &n) {
  if (n.phase == TimerPhase::DONE)
    return n.into_ms < kTimerFlashMs;
  return t.running && n.phase != TimerPhase::COUNT && n.into_ms < kTimerBlinkMs;
}

// Everything the picture depends on, in one number, never 0.
inline uint32_t timer_picture_key(const TimerSet &t, const TimerNow &n) {
  const uint32_t blink = timer_blinks(t, n) ? 1 + (n.into_ms / 250) % 2 : 0;
  const uint32_t s = n.phase == TimerPhase::DONE ? n.into_ms / 1000 : n.left_s();
  uint32_t k = 2166136261u;
  for (uint32_t v : {s, blink, (uint32_t) n.phase, (uint32_t) n.round, (uint32_t) t.running, (uint32_t) t.extra})
    k = (k ^ v) * 16777619u;
  return k | 0x80000000u;
}

inline void timer_draw(CelebFrame &f, const TimerSet &t, const TimerNow &n) {
  f.clear();
  const bool tall = f.h >= 128, wide = f.w >= 128, done = n.phase == TimerPhase::DONE;
  const bool off_beat = timer_blinks(t, n) && (n.into_ms / 250) % 2 == 1;
  const KeepFont bf = tall || f.w >= 192 ? kKeepF16 : wide ? kKeepF12 : kKeepF8;
  const int bar = tall ? 20 : wide ? 15 : 11;

  // The bar
  char title[24], line[24] = "";
  uint32_t rgb = kTimerBlue;
  snprintf(title, sizeof(title), "%s", t.name[0] != '\0' ? t.name : "TIMER");
  switch (n.phase) {
    case TimerPhase::READY:
      snprintf(title, sizeof(title), "GET READY");
      rgb = kTimerAmber;
      break;
    case TimerPhase::WORK:
      snprintf(title, sizeof(title), "WORK");
      rgb = kTimerRed;
      break;
    case TimerPhase::REST:
      snprintf(title, sizeof(title), "REST");
      rgb = kTimerGreen;
      break;
    case TimerPhase::LEVEL:
      snprintf(title, sizeof(title), "LEVEL %d", n.round);
      rgb = kTimerFelt;
      break;
    case TimerPhase::DONE:
      rgb = t.kind == (uint8_t) TimerKind::TIMER ? kTimerRed : kTimerGreen;
      if (t.kind != (uint8_t) TimerKind::TIMER)
        snprintf(title, sizeof(title), "DONE");
      else if (t.name[0] == '\0')
        snprintf(title, sizeof(title), "TIME'S UP");
      break;
    default:
      break;
  }
  if (!t.running && !done) {
    snprintf(title, sizeof(title), "PAUSED");
    rgb = kTimerSlate;
  }
  const uint32_t bar_rgb = off_beat ? kKeepWhite : rgb;
  f.rect(0, 0, f.w - 1, bar - 1, bar_rgb);
  keep_text_mid(f, 0, f.w - 1, (bar - bf.h + 1) / 2, title, bf, keep_ink(bar_rgb));

  // The line under the time, and the bar along the bottom
  uint32_t line_rgb = kKeepGrey;
  uint32_t part = 0, whole = 0;  // of the bottom bar
  if (t.kind == (uint8_t) TimerKind::WORKOUT) {
    if (done)
      snprintf(line, sizeof(line), t.rounds == 1 ? "1 ROUND" : "%u ROUNDS", (unsigned) t.rounds);
    else
      snprintf(line, sizeof(line), wide ? "ROUND %d OF %u" : "%d OF %u", n.round, (unsigned) t.rounds);
  } else if (t.kind == (uint8_t) TimerKind::POKER) {
    snprintf(line, sizeof(line), "%u/%u", (unsigned) timer_blind(t, n.round), (unsigned) (2 * timer_blind(t, n.round)));
    line_rgb = kKeepWhite;
  } else if (done) {
    const uint32_t m = n.into_ms / 60000;
    if (m == 0)
      snprintf(line, sizeof(line), "%s", t.name[0] != '\0' ? "IS DONE" : "");
    else
      snprintf(line, sizeof(line), "%u MIN AGO", (unsigned) m);
  } else {
    whole = timer_total_ms(t);
    part = n.left_ms;
    if (timer_hours(n.left_s()))
      snprintf(line, sizeof(line), wide ? "HOURS : MINUTES" : "HRS : MIN");
  }
  const bool poker = t.kind == (uint8_t) TimerKind::POKER;
  char next[24] = "";
  if (poker && n.round < kTimerLevels)
    snprintf(next, sizeof(next), wide ? "NEXT %u/%u" : "%u/%u", (unsigned) timer_blind(t, n.round + 1),
             (unsigned) (2 * timer_blind(t, n.round + 1)));

  // The time left, or a block for each of the workout's rounds
  const int foot_h = tall ? 5 : 3;
  int bottom = f.h - 1;
  if (whole > 0) {
    const int w = (int) ((uint64_t) (f.w - 2) * part / whole);
    f.rect(1, bottom - foot_h, f.w - 2, bottom - 1, kKeepDim);
    if (w > 0)
      f.rect(1, bottom - foot_h, w, bottom - 1, rgb);
    bottom -= foot_h + 2;
  } else if (t.kind == (uint8_t) TimerKind::WORKOUT && t.rounds <= 16) {
    const int cell = (f.w - 1) / t.rounds, x0 = (f.w - cell * t.rounds + 1) / 2;
    for (int i = 0; i < t.rounds; i++)
      f.rect(x0 + i * cell, bottom - foot_h, x0 + (i + 1) * cell - 2, bottom - 1,
             done || i + 1 < n.round ? kTimerGreen : i + 1 == n.round && n.phase != TimerPhase::READY ? rgb : kKeepDim);
    bottom -= foot_h + 2;
  }

  // The time beside the blinds on the widest screens, above them on the rest.
  const bool beside = poker && f.w >= 256 && !tall;
  int x0 = 2, x1 = f.w - 3;
  const KeepFont lf = poker && wide ? kKeepF16 : tall ? kKeepF16 : kKeepF8;
  const KeepFont nf = tall ? kKeepF12 : kKeepF8;
  if (beside) {
    x1 = f.w / 2 - 6;
    const int l = f.w / 2 + 1, r = f.w - 2, scale = keep_text_w(line, kKeepF16, 2) <= r - l + 1 ? 2 : 1;
    const int y = bar + (bottom - bar - 16 * scale - 12) / 2;
    keep_text(f, l + (r - l + 2 - keep_text_w(line, kKeepF16, scale)) / 2, y, line, kKeepF16, line_rgb, scale);
    keep_text_mid(f, l, r, y + 16 * scale, next, kKeepF12, kKeepGrey);
  } else {
    if (poker) {
      keep_text_mid(f, 0, f.w - 1, bottom - nf.h + 1, next, nf, kKeepGrey);
      bottom -= nf.h;
    }
    if (line[0] != '\0') {
      keep_text_mid(f, 0, f.w - 1, bottom - lf.h + 1, line, lf, line_rgb);
      bottom -= lf.h;
    }
  }

  // The time
  char s[12];
  uint32_t left = n.left_s(), ink = kKeepWhite;
  if (done) {
    left = t.kind == (uint8_t) TimerKind::WORKOUT ? (timer_total_ms(t) - kTimerReadyMs) / 1000 : 0;
    if (t.kind == (uint8_t) TimerKind::TIMER)
      ink = off_beat ? kKeepWhite : kTimerRed;
  } else if (!t.running) {
    ink = kKeepGrey;
  } else if (n.left_ms <= kTimerGoldMs && n.phase != TimerPhase::LEVEL) {
    ink = kKeepGold;
  }
  timer_text(s, sizeof(s), left);
  const int pad = tall ? 8 : 3;
  timer_digits(f, x0, bar + pad, x1 - x0 + 1, bottom - bar - 2 * pad + 1, s, ink);
}

}  // namespace espn

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif
