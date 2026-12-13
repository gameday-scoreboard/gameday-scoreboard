// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The UFC page's result splash, drawn over the bout board when a bout ends:
// the method flashes as one big word (KO red, SUB yellow, DEC white, SPLIT
// grey), then the winner, how, the round and the time, then the judges'
// three cards when it went to them. A draw or no contest names both
// fighters. ufc_result.h says when it plays.
//
// Pure, with no ESPHome includes, so the host tests draw frames.
#pragma once

#include "ufc_page.h"
#include "ufc_result.h"

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize("Os")
#endif

namespace espn {

inline uint32_t ufc_method_rgb(UfcMethod m) {
  switch (m) {
    case UfcMethod::KO:
    case UfcMethod::DQ:
      return kUfcRed;
    case UfcMethod::SUB:
      return kUfcYellow;
    case UfcMethod::UNANIMOUS:
      return kUfcWhite;
    default:
      return kUfcGrey;
  }
}

namespace detail {

// The big word, centred: Spleen 8x16 doubled when `big` asks for it and it
// fits, else the largest font that does
inline void ufc_word(UfcCanvas &c, int y, const char *s, uint32_t rgb, bool big) {
  const int len = (int) strlen(s);
  if (big && len * 16 <= c.w) {
    ufc_text_big(c, c.w / 2, y, s, rgb);
    return;
  }
  ufc_text_c(c, c.w / 2, y + (big ? 8 : 0), s, rgb, len * 8 <= c.w ? UfcFont::F16 : UfcFont::F12);
}

// The winner in gold, or both fighters when nobody won: on one line, or two
// on a single panel. `y` is the top of a 16 pixel row.
inline void ufc_splash_names(UfcCanvas &c, int y, const UfcBout &b, const UfcFighter *w) {
  char line[48];
  if (w != nullptr) {
    ufc_fit(line, sizeof(line), ufc_name_or_tba(*w), (size_t) (c.w / 5));
  } else {
    char red[16], blue[16];
    ufc_fit(red, sizeof(red), ufc_name_or_tba(b.red), 11);
    ufc_fit(blue, sizeof(blue), ufc_name_or_tba(b.blue), 11);
    if (c.w < 128) {
      ufc_text_c(c, c.w / 2, y, red, kUfcRed, UfcFont::F8);
      ufc_text_c(c, c.w / 2, y + 8, blue, kUfcBlue, UfcFont::F8);
      return;
    }
    snprintf(line, sizeof(line), "%s - %s", red, blue);
  }
  UfcFont f = UfcFont::F8;
  int down = 4;
  if (ufc_text_w(line, UfcFont::F16) <= c.w) {
    f = UfcFont::F16;
    down = 0;
  } else if (ufc_text_w(line, UfcFont::F12) <= c.w) {
    f = UfcFont::F12;
    down = 2;
  }
  ufc_text_c(c, c.w / 2, y + down, line, w != nullptr ? kUfcGold : kUfcSoft, f);
}

// How many letters of `s` go on a line of `max`: all, else up to a space
inline size_t ufc_wrap(const char *s, size_t max) {
  if (strlen(s) <= max)
    return strlen(s);
  size_t k = max;
  while (k > 0 && s[k] != ' ')
    k--;
  return k > 0 ? k : max;
}

// How, the round and the time; on a single panel the winner's record too
inline void ufc_splash_how(UfcCanvas &c, const UfcBout &b, const UfcResult &r, const UfcSplash &s,
                           const UfcFighter *w) {
  char when[16] = "", line[48];
  const int cx = c.w / 2;
  if (b.round > 0) {
    const int k = snprintf(when, sizeof(when), "R%u", (unsigned) b.round);
    if (b.clock_s > 0)  // 0 until ESPN puts the time in
      snprintf(when + k, sizeof(when) - k, " %u:%02u", (unsigned) (b.clock_s / 60), (unsigned) (b.clock_s % 60));
  }
  if (c.w >= 128) {
    const int k = (int) ufc_wrap(r.how, 24 - strlen(when));
    snprintf(line, sizeof(line), "%.*s%s%s", k, r.how, k > 0 ? " " : "", when);
    ufc_text_c(c, cx, 52, line, kUfcWhite, UfcFont::F8);
    return;
  }
  const size_t k = ufc_wrap(r.how, 12);
  snprintf(line, sizeof(line), "%.*s", (int) k, r.how);
  ufc_text_c(c, cx, 36, line, kUfcWhite, UfcFont::F8);
  const char *rest = r.how + k;
  while (*rest == ' ')
    rest++;
  if (*rest != '\0') {  // "TRIANGLE CHOKE" takes two lines, and the record goes
    snprintf(line, sizeof(line), "%.*s", (int) ufc_wrap(rest, 12), rest);
    ufc_text_c(c, cx, 45, line, kUfcWhite, UfcFont::F8);
    ufc_text_c(c, cx, 55, when, kUfcWhite, UfcFont::F8);
    return;
  }
  ufc_text_c(c, cx, 46, when, kUfcWhite, UfcFont::F8);
  const char *before = w == nullptr ? "" : w == &b.red ? s.red_before : s.blue_before;
  char after[kUfcRecordMax + 2];
  ufc_record_won(after, sizeof(after), before);
  if (after[0] == '\0')
    return;
  snprintf(line, sizeof(line), "%s>%s", before, after);
  ufc_text_c(c, cx, 55, strlen(line) <= 12 ? line : after, kUfcGrey, UfcFont::F8);
}

// The judges' three cards, the winner's total first (red's when nobody won)
inline void ufc_splash_judges(UfcCanvas &c, const UfcBout &b, const UfcFighter *w) {
  const bool blue = w == &b.blue;
  const UfcFighter &a = blue ? b.blue : b.red, &z = blue ? b.red : b.blue;
  const bool wide = c.w >= 128;
  for (int i = 0; i < 3; i++) {
    char t[8];
    snprintf(t, sizeof(t), "%u-%u", (unsigned) a.judge[i], (unsigned) z.judge[i]);
    ufc_text_c(c, wide ? c.w / 2 + (i - 1) * 35 : 32, wide ? 48 : 37 + i * 9, t, kUfcWhite, UfcFont::F8);
  }
  if (wide)
    ufc_text_c(c, c.w / 2, 56, "ALL 3 JUDGES", kUfcGrey, UfcFont::F8);
}

// The splash on one or two panels, or in the room the faces leave on a
// bigger screen
inline void ufc_splash_part(UfcCanvas &c, const UfcBout &b, const UfcResult &r, const UfcSplash &s, uint32_t ms) {
  const char *word = ufc_method_word(r.method);
  ufc_fill(c, 0, 0, c.w - 1, c.h - 1, 0x000000);
  const uint32_t rgb = ufc_method_rgb(r.method);
  if (ms < kUfcFlashMs) {
    const bool own = (ms / kUfcFlashStepMs) % 2 == 0;
    ufc_word(c, 16, word, own ? rgb : rgb == kUfcWhite ? kUfcDim : kUfcWhite, true);
    return;
  }
  const bool wide = c.w >= 128;
  const bool judges = s.cards_ms != 0 && ms >= s.cards_ms;
  const UfcFighter *w = ufc_winner(b, r.method);  // null when nobody won
  ufc_word(c, 0, word, rgb, wide);
  ufc_splash_names(c, wide ? (judges ? 31 : 33) : 18, b, w);
  if (judges)
    ufc_splash_judges(c, b, w);
  else
    ufc_splash_how(c, b, r, s, w);
}

}  // namespace detail

// One frame, `ms` after the splash started. False once it is over, with
// nothing drawn: the bout board is back. A 256x64 or 128x128 screen shows the
// faces as the bout board has them (or the flags, from `pics`), a gold bar
// under the winner's once the word has flashed, and the splash under them on
// the square or between them on the strip.
inline bool ufc_splash_draw(UfcCanvas &c, const UfcBout &b, const UfcResult &r, const UfcSplash &s, uint32_t ms,
                            const UfcPageIn *pics = nullptr) {
  if (ms >= ufc_splash_ms(s) || ufc_method_word(r.method)[0] == '\0')
    return false;
  if (!ufc_fills(c)) {
    detail::ufc_splash_part(c, b, r, s, ms);
    return true;
  }
  const bool square = ufc_square(c);
  const int face = square ? 48 : 56, right = c.w - face;
  ufc_fill(c, 0, 0, c.w - 1, c.h - 1, 0x000000);
  for (int i = 0; pics != nullptr && i < 2; i++)
    ufc_spot(c, i == 0 ? 0 : right, 0, face, pics->pic[i], pics->faces, i == 1);
  const UfcFighter *w = ufc_winner(b, r.method);
  if (w != nullptr && ms >= kUfcFlashMs) {
    const int x = w == &b.red ? 0 : right;
    ufc_fill(c, x, face + 1, x + face - 1, face + 2, kUfcGold);
  }
  UfcCanvas v = square ? ufc_view(c, 0, 56, c.w, 64) : ufc_view(c, face, 0, c.w - 2 * face, c.h);
  detail::ufc_splash_part(v, b, r, s, ms);
  return true;
}

}  // namespace espn

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif
