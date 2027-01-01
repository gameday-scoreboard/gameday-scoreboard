// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// Draws Keep score (keep_score.h) into one RGB565 frame the size of the
// screen: 64x64, 128x64, 192x64, 256x64 or 128x128. Each side has a bar in
// its color with its name, its points as big as the room allows, and a square
// for each game won. Between them, or along the bottom, the clock, the
// round, or what the game goes to. Over it when they are up: the remote's
// buttons, "END THE GAME?", and the win over its confetti (celebrate_fx.h).
//
// The digits are drawn, not a font: an LVGL font this tall costs 256 bytes a
// glyph for every size, and these fit any box. The small text is the panel's
// own Spleen glyphs (pixel_font.h). Nothing here allocates.
// Pure, with no ESPHome includes, so the host tests compile it directly.
#pragma once

#include <cstdint>
#include <cstdio>
#include <cstring>

#include "celebrate_fx.h"
#include "keep_score.h"
#include "pixel_font.h"

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize("Os")
#endif

namespace espn {

constexpr uint32_t kKeepWhite = 0xFFFFFF, kKeepGrey = 0x9098A8, kKeepDim = 0x303640, kKeepGold = 0xFFB000;
constexpr uint32_t kKeepFlashMs = 450;  // a moved score in its side's color
constexpr uint32_t kKeepBuzzMs = 2500;  // the border after the clock runs out
constexpr uint32_t kKeepShowMs = 8000;  // the win's confetti, then the final score stands

// ---- Text ----

// The three fonts by cell: 5x8, 6x12 and 8x16.
struct KeepFont {
  int w, h;
};
constexpr KeepFont kKeepF8{5, 8}, kKeepF12{6, 12}, kKeepF16{8, 16};

inline int keep_text_w(const char *s, KeepFont f, int scale = 1) { return (int) strlen(s) * f.w * scale; }

inline void keep_text(CelebFrame &f, int x, int y, const char *s, KeepFont font, uint32_t rgb, int scale = 1) {
  for (; *s != '\0'; s++, x += font.w * scale) {
    if (*s < kPixelFontFirst || *s > kPixelFontLast)
      continue;
    const int g = *s - kPixelFontFirst;
    const uint8_t *rows = font.h == 8 ? kSpleen5x8[g] : font.h == 12 ? kSpleen6x12[g] : kSpleen8x16[g];
    for (int r = 0; r < font.h; r++)
      for (int c = 0; c < font.w; c++)
        if ((rows[r] >> (7 - c)) & 1)
          f.rect(x + c * scale, y + r * scale, x + (c + 1) * scale - 1, y + (r + 1) * scale - 1, rgb);
  }
}

// In the middle of x0 to x1, in the biggest of the fonts up to `most` that
// fits. Returns the font's height.
inline int keep_text_mid(CelebFrame &f, int x0, int x1, int y, const char *s, KeepFont most, uint32_t rgb) {
  KeepFont font = most;
  if (font.h == 16 && keep_text_w(s, font) > x1 - x0 + 1)
    font = kKeepF12;
  if (font.h == 12 && keep_text_w(s, font) > x1 - x0 + 1)
    font = kKeepF8;
  // The glyphs' last column is blank, so the ink sits half a pixel left of the middle.
  keep_text(f, x0 + (x1 - x0 + 2 - keep_text_w(s, font)) / 2, y + (most.h - font.h) / 2, s, font, rgb);
  return font.h;
}

// ---- The big digits ----

// The seven strokes of each digit: top, top right, bottom right, bottom,
// bottom left, top left, middle.
constexpr uint8_t kKeepStrokes[10] = {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F};

// One digit in a w by h box from (x, y): solid strokes t thick, joined, with
// the outer corners cut, like the numbers on a gym scoreboard.
inline void keep_digit(CelebFrame &f, int x, int y, int w, int h, int t, int digit, uint32_t rgb) {
  if (digit < 0 || digit > 9)
    return;
  const int x1 = x + w - 1, y1 = y + h - 1, my = y + (h - t) / 2;
  if (digit == 1) {
    // A stem with a flag and a foot reads as a 1 from across a yard; the
    // two right strokes alone look like half of something.
    const int cx = x + (w - t) / 2;
    f.rect(cx, y, cx + t - 1, y1, rgb);
    for (int i = 0; i < t; i++)
      f.vline(cx - 1 - i, y + i, y + i + t - 1, rgb);
    const int foot = t + t / 2 < (w - t) / 2 ? t + t / 2 : (w - t) / 2;
    f.rect(cx - foot, y1 - t + 1, cx + t - 1 + foot, y1, rgb);
    return;
  }
  const uint8_t s = kKeepStrokes[digit];
  if (s & 0x01)
    f.rect(x, y, x1, y + t - 1, rgb);
  if (s & 0x02)
    f.rect(x1 - t + 1, y, x1, my + t - 1, rgb);
  if (s & 0x04)
    f.rect(x1 - t + 1, my, x1, y1, rgb);
  if (s & 0x08)
    f.rect(x, y1 - t + 1, x1, y1, rgb);
  if (s & 0x10)
    f.rect(x, my, x + t - 1, y1, rgb);
  if (s & 0x20)
    f.rect(x, y, x + t - 1, my + t - 1, rgb);
  if (s & 0x40)
    f.rect(x, my, x1, my + t - 1, rgb);
  // Cut the corners two strokes make
  const int cut = t / 2;
  for (int i = 0; i < cut; i++) {
    const int n = cut - 1 - i;
    if ((s & 0x21) == 0x21)
      f.hline(x, x + n, y + i, 0);
    if ((s & 0x03) == 0x03)
      f.hline(x1 - n, x1, y + i, 0);
    if ((s & 0x18) == 0x18)
      f.hline(x, x + n, y1 - i, 0);
    if ((s & 0x0C) == 0x0C)
      f.hline(x1 - n, x1, y1 - i, 0);
  }
}

// A score in the box from (x, y), w by h: digits as tall as the box and at
// most two thirds as wide, narrower when three have to fit.
inline void keep_number(CelebFrame &f, int x, int y, int w, int h, int v, uint32_t rgb) {
  char s[8];
  snprintf(s, sizeof(s), "%d", v < 0 ? 0 : v);
  const int n = (int) strlen(s);
  // Room is always kept for two, so 9 going to 10 doesn't change the size.
  const int slots = n < 2 ? 2 : n;
  const int gap = w >= 56 ? 4 : 2;
  int dw = (w - gap * (slots - 1)) / slots;
  if (dw > h * 2 / 3)
    dw = h * 2 / 3;
  int t = dw / 4;
  if (t < 2)
    t = 2;
  int at = x + (w - (dw * n + gap * (n - 1))) / 2;
  for (int i = 0; i < n; i++, at += dw + gap)
    keep_digit(f, at, y, dw, h, t, s[i] - '0', rgb);
}

// ---- The scoreboard ----

// Black or white, whichever reads on a bar of this color (celeb_plan.h).
inline uint32_t keep_ink(uint32_t rgb) { return celeb_words_rgb(CelebKind::FLASH, rgb); }

// A name as it is drawn: capitals, cut to `most` letters.
inline void keep_caps(char *out, size_t size, const char *in, size_t most = SIZE_MAX) {
  size_t n = 0;
  for (; in[n] != '\0' && n + 1 < size && n < most; n++)
    out[n] = in[n] >= 'a' && in[n] <= 'z' ? (char) (in[n] - 'a' + 'A') : in[n];
  out[n] = '\0';
}

inline void keep_clock_text(char *out, size_t size, uint32_t s) {
  snprintf(out, size, "%u:%02u", (unsigned) (s / 60), (unsigned) (s % 60));
}

// What stands between the two sides: the clock when there is one, else the
// round, else what the game goes to, else what they called it. Long says it in
// full on a wide screen.
inline void keep_middle(char *out, size_t size, const KeepGame &g, const KeepRun &r, uint32_t now, bool longer) {
  if (g.over)
    snprintf(out, size, "FINAL");
  else if (g.clock != (uint8_t) KeepClock::NONE)
    keep_clock_text(out, size, keep_clock_s(g, r, now));
  else if (g.rounds())
    snprintf(out, size, longer ? "ROUND %u" : "R%u", (unsigned) g.round_n);
  else if (g.to > 0)
    snprintf(out, size, "TO %u", (unsigned) g.to);
  else if (longer || strlen(g.called()) <= (g.wins[0] | g.wins[1] ? 8 : 12))
    keep_caps(out, size, g.called());  // whole or not at all, clear of the squares for games won
  else
    out[0] = '\0';
}

struct KeepLayout {
  int bar;          // the name bars' height
  KeepFont name;
  int side;         // each side's width, from the screen's edges
  int num_y, num_h;
  int foot_y;       // the row under the numbers
  KeepFont foot;
  bool column;      // the middle has a column of its own, not the bottom row
};

inline KeepLayout keep_layout(int w, int h) {
  KeepLayout l{};
  if (h >= 128) {
    l = {18, kKeepF16, w / 2, 26, 72, 108, kKeepF16, false};
  } else if (w >= 256) {
    l = {16, kKeepF16, 92, 20, 36, 56, kKeepF8, true};
  } else if (w >= 128) {
    l = {11, kKeepF8, w / 2, 14, 35, 52, kKeepF12, false};
  } else {
    l = {10, kKeepF8, w / 2, 14, 34, 54, kKeepF8, false};
  }
  return l;
}

inline void keep_draw_board(CelebFrame &f, const KeepGame &g, const KeepRun &r, uint32_t now) {
  const KeepLayout l = keep_layout(f.w, f.h);
  const int server = g.rules().serve && !g.over ? keep_server(g) : -1;
  f.clear();
  for (int i = 0; i < 2; i++) {
    const int x0 = i == 0 ? 0 : f.w - l.side, x1 = x0 + l.side - 1;
    // A pixel of black between the two bars where they meet
    const int b0 = x0 + (i == 1 && !l.column ? 1 : 0), b1 = x1 - (i == 0 && !l.column ? 1 : 0);
    const uint32_t rgb = g.rgb[i];
    // The winner's bar blinks while the final stands.
    const bool blink = g.over && g.winner == i && (now / 500) % 2 == 1;
    f.rect(b0, 0, b1, l.bar - 1, blink ? kKeepWhite : rgb);
    const uint32_t ink = blink ? 0x000000 : keep_ink(rgb);
    // The name cut to whole letters where the bar is short, clear of the serve mark
    char name[kKeepNameMax + 1];
    keep_caps(name, sizeof(name), g.name[i]);
    const int room = b1 - b0 + 1 - (g.rules().serve ? 7 : 1);
    KeepFont nf = l.name;
    if (nf.h == 16 && keep_text_w(name, nf) > room)
      nf = kKeepF12;
    if (nf.h == 12 && keep_text_w(name, nf) > room)
      nf = kKeepF8;
    const int fits = room / nf.w;
    if ((int) strlen(name) > fits)
      name[fits] = '\0';
    keep_text(f, b0 + (b1 - b0 + 2 - keep_text_w(name, nf)) / 2, (l.bar - nf.h + 1) / 2, name, nf, ink);
    if (server == i) {
      // The serve: a ball at the bar's outer end
      const int cy = l.bar / 2, cx = i == 0 ? b0 + 3 : b1 - 3;
      f.disc(cx, cy, 2, ink);
    }
    const bool lit = r.moved_ms != 0 && r.moved == i && now - r.moved_ms < kKeepFlashMs && !g.over;
    // Closer to the edge than to the other number where the screen is short
    // of width, or 27 and 30 read as 2730.
    const int in = l.side > 64 ? 4 : l.side == 64 ? 7 : 3, out = l.side > 64 ? 4 : l.side == 64 ? 1 : 0;
    keep_number(f, x0 + (i == 0 ? out : in), l.num_y, l.side - in - out, l.num_h, g.score[i],
                lit ? celeb_bright(rgb) : g.over && g.winner != i ? kKeepGrey : kKeepWhite);

    // Under the number: this round's points, or a square for each game won
    const int fy = l.foot_y;
    if (g.rounds() && !g.over) {
      char s[8];
      snprintf(s, sizeof(s), "+%u", (unsigned) g.round[i]);
      const uint32_t c = g.round[i] > 0 ? celeb_bright(rgb) : kKeepDim;
      const int tw = keep_text_w(s, l.foot);
      keep_text(f, i == 0 ? x0 + 2 : x1 - tw, fy, s, l.foot, c);
    }
    const int q = f.h >= 128 ? 4 : 2, most = l.side >= 64 ? 5 : 3;
    const int wins = g.wins[i] < most ? g.wins[i] : most;
    // In rounds the corner is taken, so the squares go between the number and the bar
    const int wy = g.rounds() && !g.over ? l.bar + 1 : fy + l.foot.h / 2 - q / 2;
    for (int k = 0; k < wins; k++) {
      const int wx = i == 0 ? x0 + 2 + k * (q + 2) : x1 - 1 - q - k * (q + 2);
      f.rect(wx, wy, wx + q - 1, wy + q - 1, kKeepGold);
    }
  }

  char mid[16];
  keep_middle(mid, sizeof(mid), g, r, now, f.w >= 128);
  const bool clock = g.clock != (uint8_t) KeepClock::NONE && !g.over;
  const uint32_t mc = g.over ? kKeepGold : !clock ? kKeepGrey : keep_buzzer(g, r) ? 0xFF3030 : r.running ? kKeepWhite : kKeepGrey;
  if (l.column) {
    const int x0 = l.side, x1 = f.w - l.side - 1;
    if (clock) {
      const bool wide = strlen(mid) > 4;
      const KeepFont cf = wide ? kKeepF12 : kKeepF16;
      keep_text(f, x0 + (x1 - x0 + 3 - keep_text_w(mid, cf, 2)) / 2, wide ? 20 : 16, mid, cf, mc, 2);
      char under[16];
      if (g.to > 0) {
        snprintf(under, sizeof(under), "TO %u", (unsigned) g.to);
        keep_text_mid(f, x0, x1, 50, under, kKeepF12, kKeepGrey);
      }
    } else {
      keep_text_mid(f, x0, x1, 22, mid, kKeepF16, mc);
      if (g.rounds() && !g.over) {
        char under[16];
        snprintf(under, sizeof(under), "TO %u", (unsigned) g.to);
        if (g.to > 0)
          keep_text_mid(f, x0, x1, 42, under, kKeepF12, kKeepGrey);
      }
    }
  } else if (mid[0] != '\0') {
    keep_text_mid(f, 0, f.w - 1, l.foot_y, mid, l.foot, mc);
  }

  // The clock ran out: a red border for a moment
  if (keep_buzzer(g, r) && now - r.touched_ms < kKeepBuzzMs && (now / 250) % 2 == 0) {
    f.rect(0, 0, f.w - 1, 1, 0xFF2020);
    f.rect(0, f.h - 2, f.w - 1, f.h - 1, 0xFF2020);
    f.rect(0, 0, 1, f.h - 1, 0xFF2020);
    f.rect(f.w - 2, 0, f.w - 1, f.h - 1, 0xFF2020);
  }
}

// OFF on the remote: one more ends the game.
inline void keep_draw_ask(CelebFrame &f) {
  f.clear();
  const int top = (f.h - 64) / 2;
  if (f.w >= 128) {
    keep_text_mid(f, 0, f.w - 1, top + 10, "END THE GAME?", kKeepF16, kKeepGold);
    keep_text_mid(f, 0, f.w - 1, top + 32, "OFF: end it", kKeepF12, kKeepWhite);
    keep_text_mid(f, 0, f.w - 1, top + 46, "1: keep playing", kKeepF12, kKeepGrey);
  } else {
    keep_text_mid(f, 0, 63, top + 4, "END THE", kKeepF12, kKeepGold);
    keep_text_mid(f, 0, 63, top + 16, "GAME?", kKeepF12, kKeepGold);
    keep_text_mid(f, 0, 63, top + 36, "OFF: end it", kKeepF8, kKeepWhite);
    keep_text_mid(f, 0, 63, top + 48, "1: play on", kKeepF8, kKeepGrey);
  }
}

// What the remote's buttons do, for a game the remote started.
constexpr uint32_t kKeepHelpMs = 6000;
inline void keep_draw_help(CelebFrame &f, const KeepGame &g) {
  f.clear();
  const int top = (f.h - 64) / 2;
  const bool wide = f.w >= 128;
  const int half = f.w / 2;
  const char *night = g.rounds() ? (wide ? "NIGHT: end round" : "NIGHT: round") : "NIGHT: clock";
  const char *name = g.called()[0] != '\0' ? g.called() : wide ? g.rules().name : g.rules().small;
  keep_text_mid(f, 0, f.w - 1, top + 1, name, wide ? kKeepF12 : kKeepF8, kKeepGold);
  for (int i = 0; i < 2; i++) {
    const int x0 = i * half, x1 = x0 + half - 1;
    char s[12];
    snprintf(s, sizeof(s), "%d: +1", i + 1);
    keep_text_mid(f, x0, x1, top + 15, s, wide ? kKeepF12 : kKeepF8, celeb_bright(g.rgb[i]));
    snprintf(s, sizeof(s), "%d: -1", i + 3);
    keep_text_mid(f, x0, x1, top + 29, s, wide ? kKeepF12 : kKeepF8, celeb_bright(g.rgb[i]));
  }
  keep_text_mid(f, 0, f.w - 1, top + 43, night, kKeepF8, kKeepWhite);
  keep_text_mid(f, 0, f.w - 1, top + 54, "OFF: end", kKeepF8, kKeepGrey);
}

// What the panel shows now, when the win's confetti isn't up.
inline void keep_draw(CelebFrame &f, const KeepGame &g, const KeepRun &r, uint32_t now) {
  if (r.ask_ms != 0)
    keep_draw_ask(f);
  else if (r.help_ms != 0 && now - r.help_ms < kKeepHelpMs)
    keep_draw_help(f, g);
  else
    keep_draw_board(f, g, r, now);
}

// Everything in keep_draw's picture that moves by itself, in one number: the
// same number, and nobody touched the game, is the same picture. Never 0.
inline uint32_t keep_picture_key(const KeepGame &g, const KeepRun &r, uint32_t now) {
  uint32_t k = 0x80000000u;
  if (r.ask_ms != 0)
    return k | 1u << 20;
  if (r.help_ms != 0 && now - r.help_ms < kKeepHelpMs)
    return k | 1u << 21;
  if (g.clock != (uint8_t) KeepClock::NONE)
    k |= keep_clock_s(g, r, now);  // 5,999 at most: 13 bits
  if (r.moved_ms != 0 && now - r.moved_ms < kKeepFlashMs)
    k |= 1u << 16;
  if (keep_buzzer(g, r) && now - r.touched_ms < kKeepBuzzMs)
    k |= 1u << 17 | ((now / 250) % 2) << 18;
  if (g.over)
    k |= ((now / 500) % 2) << 19;
  return k;
}

// The win's words: the name, WINS! and the score. Over the confetti, black
// round each letter keeps them clear of it; on the flash's one color they
// need none.
inline void keep_win_words(CelebFrame &f, const KeepGame &g, uint32_t words, uint32_t digits, bool edge) {
  char line[24], score[12], name[kKeepNameMax + 1];
  keep_caps(name, sizeof(name), g.name[g.winner]);
  snprintf(score, sizeof(score), "%u-%u", (unsigned) g.score[g.winner], (unsigned) g.score[1 - g.winner]);
  const int top = (f.h - 64) / 2;
  auto put = [&f, edge](int y, const char *s, KeepFont font, uint32_t rgb, int scale) {
    const int x = (f.w + scale - keep_text_w(s, font, scale)) / 2;
    for (int dy = -1; edge && dy <= 1; dy++)
      for (int dx = -1; dx <= 1; dx++)
        if (dx != 0 || dy != 0)
          keep_text(f, x + dx, y + dy, s, font, 0x000000, scale);
    keep_text(f, x, y, s, font, rgb, scale);
  };
  if (f.w >= 128) {
    snprintf(line, sizeof(line), "%s WINS!", name);
    put(top + 8, line, keep_text_w(line, kKeepF16) <= f.w - 2 ? kKeepF16 : kKeepF12, words, 1);
    put(top + 28, score, kKeepF16, digits, 2);
  } else {
    put(top + 5, name, keep_text_w(name, kKeepF12) <= 62 ? kKeepF12 : kKeepF8, words, 1);
    put(top + 19, "WINS!", kKeepF12, words, 1);
    put(top + 39, score, kKeepF16, digits, 1);
  }
}

// The win's words over the frame the celebration just drew.
inline void keep_draw_win(CelebFrame &f, const KeepGame &g) { keep_win_words(f, g, kKeepWhite, kKeepGold, true); }

// Celebrations on Subtle: the whole screen in the winner's color, with the
// win's words in white, or black on a color too light for white.
inline void keep_draw_flash(CelebFrame &f, const KeepGame &g, uint32_t rgb) {
  f.clear(rgb);
  const uint32_t ink = keep_ink(rgb);
  keep_win_words(f, g, ink, ink, false);
}

// The celebration a win plays, by the owner's Celebrations setting: the
// board's own confetti on Full, a flash of the side's color on Subtle.
inline CelebPlan keep_win_plan(const KeepGame &g, CelebLevel level) {
  CelebPlan p;
  if (level == CelebLevel::OFF)
    return p;
  p.kind = level == CelebLevel::FULL ? CelebKind::WIN : CelebKind::FLASH;
  p.color = celeb_bright(g.rgb[g.winner]);
  p.alt = celeb_alt_for(p.color);
  p.duration_ms = level == CelebLevel::FULL ? kKeepShowMs : kCelebFlashMs;
  return p;
}

// What a win puts up before the final score stands: the confetti on Full, the
// flash on Subtle, nothing on Off.
enum class KeepWinShow : uint8_t { NONE, FLASH, CONFETTI };
inline KeepWinShow keep_win_show(const CelebPlan &plan) {
  if (celeb_animated(plan.kind))
    return KeepWinShow::CONFETTI;
  return plan.kind == CelebKind::FLASH ? KeepWinShow::FLASH : KeepWinShow::NONE;
}

// The flash is still up `since_ms` after the win.
inline bool keep_flash_up(uint32_t since_ms) { return since_ms < kCelebFlashMs; }

// The Subtle flash on the screen: whether one is up, when it began and its
// color. `on` says so by itself, so a flash may begin at millisecond 0.
struct KeepWinFlash {
  bool on{false};
  uint32_t start_ms{0};
  uint32_t rgb{0};
};

// What one pass of the screen does about the win. `was_won` is the winner's
// side + 1 as of the pass before, 0 while a game was on.
//   CONFETTI, FLASH  a side has just won, or points at the buzzer handed the
//                    win to the other side: its show starts, the flash in fl
//   END              nothing plays: the win has no show (Off), or the winning
//                    point was taken back or the next game started
//   SAME             nothing new; a show that is up carries on
enum class KeepWinDo : uint8_t { SAME, END, FLASH, CONFETTI };
inline KeepWinDo keep_win_step(KeepWinFlash &fl, const KeepGame &g, uint8_t was_won, CelebLevel level, uint32_t now) {
  const uint8_t won = g.over ? g.winner + 1 : 0;
  if (won != 0 && won != was_won) {
    const CelebPlan plan = keep_win_plan(g, level);
    const KeepWinShow what = keep_win_show(plan);
    fl.on = what == KeepWinShow::FLASH;
    fl.start_ms = now;
    fl.rgb = plan.color;
    return what == KeepWinShow::CONFETTI ? KeepWinDo::CONFETTI : fl.on ? KeepWinDo::FLASH : KeepWinDo::END;
  }
  if (!g.over) {
    fl.on = false;
    return KeepWinDo::END;
  }
  return KeepWinDo::SAME;
}

// The flash is the picture to draw now; it ends itself when its time is up.
inline bool keep_flash_now(KeepWinFlash &fl, uint32_t now) {
  if (fl.on && !keep_flash_up(now - fl.start_ms))
    fl.on = false;
  return fl.on;
}

}  // namespace espn

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif
