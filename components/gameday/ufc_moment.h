// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The UFC page's moments during a bout: a knockdown flashes the whole board
// with the word, the round and the clock (twice the size on a 256x64 or
// 128x128 screen), and a submission attempt takes the weight class's line for
// a few seconds.
//
// ESPN's scoreboard lists a bout's last ten plays, each an id and a type with
// no fighter, so the board says what happened and not to whom. The same play
// comes back in read after read, and ESPN's ids don't always go up from one
// play to the next, so the ids already seen are kept for the bout on.
//
// Pure, with no ESPHome includes, so the host tests run it and draw frames.
#pragma once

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

}  // namespace detail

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
  const bool wide = c.w >= 128, big = ufc_fills(c), square = ufc_square(c);
  const bool lit = ms < kUfcDownFlashMs && (ms / kUfcDownStepMs) % 2 == 0;
  const uint32_t word = lit ? 0x000000 : kUfcGold, small = lit ? 0x000000 : kUfcWhite;
  const int top = wide ? 9 : 18, cx = c.w / 2;
  ufc_fill(c, 0, 0, c.w - 1, top - 1, 0x000000);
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
  const int k = snprintf(when, sizeof(when), "R%u ", (unsigned) (m.late ? m.round : b.round));
  ufc_clock_text(when + k, sizeof(when) - k, m.late ? m.clock_s : clock_s);
  if (square) {
    // Letters twice the size: KNOCK, DOWN, then the round and the clock
    ufc_text_big(c, cx, 22, "KNOCK", word);
    ufc_text_big(c, cx, 58, "DOWN", word);
    if ((int) strlen(when) * 16 <= c.w)
      ufc_text_big(c, cx, 94, when, small);
    else
      ufc_text_c(c, cx, 102, when, small, UfcFont::F16);
    return true;
  }
  if (big) {
    ufc_text_big(c, cx, 13, "KNOCKDOWN", word);  // 144 of the 256 pixels
    ufc_text_c(c, cx, 49, when, small, UfcFont::F12);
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
