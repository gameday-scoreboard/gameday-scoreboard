// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// What the two and four game screens (games_board.h) are painted with: a
// canvas that can be cut into tiles, team colors the LEDs can show, words in
// the panel's Spleen fonts (pixel_font.h) set closer than their cells, score
// numerals at any size, and a logo scaled to the space it has.
//
// Pure, with no ESPHome includes, so the host tests draw frames
// (tests/test_games_board.cpp). Whole numbers only, and nothing allocates.
#pragma once

#include <climits>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "games_view.h"
#include "pixel_font.h"

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize("Os")
#endif

namespace espn {

constexpr uint32_t kGamesWhite = 0xF4F4F4, kGamesSoft = 0xB8B8B8, kGamesGrey = 0x808080, kGamesGold = 0xFFC400,
                   kGamesRed = 0xC01010, kGamesNear = 0xFF4040;  // near: the red zone, on black

// A tile of the screen's RGB565 picture: w x h with its top left at (ox, oy).
// Writes outside it are dropped.
struct GamesCanvas {
  uint16_t *px{nullptr};
  int w{0}, h{0}, stride{0};
  int ox{0}, oy{0};
  // A sweep across the whole screen, bottom left to top right: only pixels
  // it has passed are drawn (games_board_draw).
  int sweep{INT_MAX};

  bool in(int x, int y) const { return x >= 0 && y >= 0 && x < this->w && y < this->h; }
  uint16_t *at(int x, int y) const { return this->px + (y + this->oy) * this->stride + x + this->ox; }
  void put(int x, int y, uint32_t rgb) {
    if (!this->in(x, y) || x + this->ox - y - this->oy >= this->sweep)
      return;
    *this->at(x, y) = (uint16_t) (((rgb >> 8) & 0xF800) | ((rgb >> 5) & 0x07E0) | ((rgb >> 3) & 0x001F));
  }
  uint32_t get(int x, int y) const {
    if (!this->in(x, y))
      return 0;
    const uint32_t v = *this->at(x, y);
    return (v & 0xF800) << 8 | (v & 0x07E0) << 5 | (v & 0x001F) << 3;
  }
  void fill(int x, int y, int fw, int fh, uint32_t rgb) {
    for (int r = y; r < y + fh; r++)
      for (int k = x; k < x + fw; k++)
        this->put(k, r, rgb);
  }
  GamesCanvas tile(int x, int y, int tw, int th) const {
    GamesCanvas c = *this;
    c.ox += x, c.oy += y;
    c.w = tw, c.h = th;
    return c;
  }
};

// ---- Colors ----------------------------------------------------------------

// k of 256 parts of b over a
inline uint32_t games_mix(uint32_t a, uint32_t b, int k) {
  k = k < 0 ? 0 : k > 256 ? 256 : k;
  uint32_t out = 0;
  for (int s = 16; s >= 0; s -= 8)
    out |= (((a >> s & 255) * (uint32_t) (256 - k) + (b >> s & 255) * (uint32_t) k) >> 8) << s;
  return out;
}
inline uint32_t games_dim(uint32_t c, int k) { return games_mix(0, c, k); }

inline int games_peak(uint32_t c) {
  const int r = c >> 16 & 255, g = c >> 8 & 255, b = c & 255;
  return r > g ? (r > b ? r : b) : (g > b ? g : b);
}

// A team's color as bright as `to`, its hue kept. A color near black gives
// way to the team's second one, and a dark one is at most doubled, so navy
// stays navy.
inline uint32_t games_lift(uint32_t c, uint32_t alt, int to) {
  if (games_peak(c) < 24)
    c = games_peak(alt) > 24 ? alt : kGamesGrey;
  const int p = games_peak(c);
  if (to > p * 2)
    to = p * 2 < 125 ? 125 : p * 2;
  if (p >= to)
    return c;
  return (uint32_t) ((c >> 16 & 255) * to / p) << 16 | (uint32_t) ((c >> 8 & 255) * to / p) << 8 |
         (uint32_t) ((c & 255) * to / p);
}

struct GamesColors {
  uint32_t side[2];
};

// Whether two colors look alike
inline bool games_alike(uint32_t a, uint32_t b) {
  int apart = 0;
  for (int s = 16; s >= 0; s -= 8) {
    const int d = (int) (a >> s & 255) - (int) (b >> s & 255);
    apart += d < 0 ? -d : d;
  }
  return apart < 90;
}

// Both sides' colors. When the two would look alike the right one gets its
// second color, or the left one does where that is no help, unless it is
// white: the scores are.
inline GamesColors games_colors(const Spot &g, int to) {
  const SpotSide &a = g.side[0], &b = g.side[1];
  GamesColors out{{games_lift(a.rgb, a.alt, to), games_lift(b.rgb, b.alt, to)}};
  if (!games_alike(out.side[0], out.side[1]))
    return out;
  const uint32_t right = games_peak(b.alt) > 60 ? games_lift(b.alt, 0, to) : out.side[1];
  const uint32_t left = games_peak(a.alt) > 60 ? games_lift(a.alt, 0, to) : out.side[0];
  if (games_alike(out.side[0], right) && !games_alike(left, out.side[1]) && !games_alike(left, kGamesWhite))
    out.side[0] = left;
  else
    out.side[1] = right;
  return out;
}

// Black letters on a light color
inline bool games_dark_ink(uint32_t c) {
  return (299 * (c >> 16 & 255) + 587 * (c >> 8 & 255) + 114 * (c & 255)) / 1000 > 125;
}

// ---- Words -----------------------------------------------------------------

enum class GamesFont : uint8_t { F8, F12, F16 };
enum GamesStyle : uint8_t { GAMES_PLAIN = 0, GAMES_BOLD = 1, GAMES_SHADOW = 2 };

inline int games_letter_w(char ch, GamesFont f, uint8_t style) {
  if (ch == ' ')
    return f == GamesFont::F8 ? 3 : 4;
  if (ch == ':')
    return f == GamesFont::F16 ? 6 : f == GamesFont::F12 ? 5 : 4;
  const int w = f == GamesFont::F8 ? 5 : f == GamesFont::F12 ? 6 : 8;
  return w + ((style & GAMES_BOLD) != 0 && f != GamesFont::F16 ? 1 : 0);
}

inline int games_text_w(const char *s, GamesFont f, uint8_t style = GAMES_PLAIN) {
  int w = -1;
  for (; *s != '\0'; s++)
    w += games_letter_w(*s, f, style);
  return w;
}

inline void games_letter(GamesCanvas &c, int x, int y, char ch, uint32_t rgb, GamesFont f, bool bold) {
  if (ch < kPixelFontFirst || ch > kPixelFontLast)
    ch = '?';
  if (bold && f == GamesFont::F8 && ch == '0')
    ch = 'O';  // the font's 0 has a dot in it, and in bold reads as an 8
  const int i = ch - kPixelFontFirst;
  const uint8_t *rows = f == GamesFont::F8 ? kSpleen5x8[i] : f == GamesFont::F12 ? kSpleen6x12[i] : kSpleen8x16[i];
  const int h = f == GamesFont::F8 ? 8 : f == GamesFont::F12 ? 12 : 16;
  if (ch == ':')
    x--;  // its cell is empty on the left
  for (int r = 0; r < h; r++)
    for (int k = 0; k < 8; k++)
      if (rows[r] & (0x80 >> k)) {
        c.put(x + k, y + r, rgb);
        // Bold is a second column, but never into a gap one wide: a small 4
        // or N filled in can't be read.
        if (bold && (k > 5 || (rows[r] & (0x20 >> k)) == 0))
          c.put(x + k + 1, y + r, rgb);
      }
}

// A line of text centered on cx, its top at y
inline void games_text(GamesCanvas &c, int cx, int y, const char *s, uint32_t rgb, GamesFont f,
                       uint8_t style = GAMES_PLAIN) {
  const bool bold = (style & GAMES_BOLD) != 0;
  const int x0 = cx - games_text_w(s, f, style) / 2;
  if ((style & GAMES_SHADOW) != 0) {
    int x = x0;
    for (const char *p = s; *p != '\0'; x += games_letter_w(*p, f, style), p++)
      for (int d = 0; d < 9; d++)
        games_letter(c, x + d % 3 - 1, y + d / 3 - 1, *p, 0, f, bold);
  }
  int x = x0;
  for (; *s != '\0'; x += games_letter_w(*s, f, style), s++)
    games_letter(c, x, y, *s, rgb, f, bold);
}
// ... ending at `right`
inline void games_text_r(GamesCanvas &c, int right, int y, const char *s, uint32_t rgb, GamesFont f,
                         uint8_t style = GAMES_PLAIN) {
  const int w = games_text_w(s, f, style);
  games_text(c, right - w + 1 + w / 2, y, s, rgb, f, style);
}

// ---- Numerals --------------------------------------------------------------

// A score numeral's size: w x h with strokes tx wide and ty tall, `gap`
// between two of them.
struct GamesNum {
  int w, h, tx, ty, gap;
};

// Whether (x, y) is lit in digit d, like a jersey's: seven bars, corners cut.
inline bool games_digit_on(int d, int x, int y, const GamesNum &n) {
  const int w = n.w, h = n.h, tx = n.tx, ty = n.ty;
  if (d == 1) {  // a stem with a flag, and a foot
    const int sx = (w - tx) / 2 + (w > 6 ? 1 : 0), in = tx > 2 ? 1 : 0;
    if (x >= sx && x < sx + tx)
      return true;
    if (y >= h - ty)
      return x >= sx - tx + in && x < sx + 2 * tx - in;
    const int from = ty / 2 + (sx - x) / 2;
    return x < sx && x >= sx - tx && y >= from && y < from + ty;
  }
  static const uint8_t kBars[10] = {0x3F, 0, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F};  // bit 0 is the top
  const uint8_t s = kBars[d];
  const bool top = s & 1, tr = s & 2, br = s & 4, bottom = s & 8, bl = s & 16, tl = s & 32, mid = s & 64;
  const int m0 = (h - ty) / 2, m1 = m0 + ty, cut = tx >= 4 ? 3 : tx >= 3 ? 2 : 1;
  auto corner = [&](int cx, int cy) { return cx >= 0 && cy >= 0 && cx + cy < cut; };
  if ((top && tl && corner(x, y)) || (top && tr && corner(w - 1 - x, y)) || (bottom && bl && corner(x, h - 1 - y)) ||
      (bottom && br && corner(w - 1 - x, h - 1 - y)))
    return false;
  if ((d == 2 && corner(w - 1 - x, m1 - 1 - y) && y >= m0) || (d == 5 && corner(w - 1 - x, y - m0) && y < m1))
    return false;
  // The waist of an 8 and a 3
  if ((d == 8 || d == 3) && w > 7 && (x == w - 1 || (d == 8 && x == 0)) && y >= m0 + (ty > 2 ? 1 : 0) &&
      y < m1 - (ty > 3 ? 1 : 0))
    return false;
  if ((top && y < ty) || (bottom && y >= h - ty))
    return true;
  if (mid && y >= m0 && y < m1)
    return d != 3 || x >= w / 4;
  return (y < m1 && ((tl && x < tx) || (tr && x >= w - tx))) || (y >= m0 && ((bl && x < tx) || (br && x >= w - tx)));
}

inline GamesNum games_num_narrow(GamesNum n) {
  n.w -= n.w > 9 ? 4 : n.w > 6 ? 2 : 0;
  n.tx = n.tx > 2 ? n.tx - 1 : n.tx;
  n.tx = std::min<int>(n.tx, (n.w - 1) / 2);  // a hole left in the 0, 6, 8 and 9
  n.gap = 1;
  return n;
}

// The columns a score centered on cx fills with its outline, the last one too.
// Digits all count as wide, so that letters beside it don't jump at each 1;
// three of them start with one.
struct GamesSpan {
  int from{0}, to{-1};
};
inline GamesSpan games_number_span(int cx, int v, GamesNum n) {
  const int len = v > 99 ? 3 : v > 9 ? 2 : 1;
  if (len > 2)
    n = games_num_narrow(n);
  const int wide = len * n.w + (len - 1) * n.gap - (len > 2 ? n.w / 4 : 0), from = cx - wide / 2;
  return {from - 1, from + wide};
}

// A score centered on cx with its top at y, outlined in black. Three digits
// are set narrower.
inline void games_number(GamesCanvas &c, int cx, int y, int v, GamesNum n, uint32_t rgb, bool outline = true) {
  char s[8];
  snprintf(s, sizeof(s), "%d", v < 0 ? 0 : v > 999 ? 999 : v);
  const int len = (int) strlen(s);
  if (len > 2)
    n = games_num_narrow(n);
  int wide = len * n.w + (len - 1) * n.gap;
  for (const char *p = s; *p != '\0'; p++)
    wide -= *p == '1' ? n.w / 4 : 0;
  for (int pass = outline ? 0 : 1; pass < 2; pass++) {
    int x = cx - wide / 2;
    for (const char *p = s; *p != '\0'; p++) {
      const int d = *p - '0', off = d == 1 ? -(n.w / 8) : 0;
      for (int r = 0; r < n.h; r++)
        for (int k = 0; k < n.w; k++) {
          if (!games_digit_on(d, k, r, n))
            continue;
          if (pass == 1)
            c.put(x + off + k, y + r, rgb);
          else
            for (int q = 0; q < 9; q++)
              c.put(x + off + k + q % 3 - 1, y + r + q / 3 - 1, 0);
        }
      x += n.w - (d == 1 ? n.w / 4 : 0) + n.gap;
    }
  }
}

// ---- Logos -----------------------------------------------------------------

// A logo's pixel (i, j) at `side` pixels a side, averaged from the ones it
// covers. Returns its alpha, 0 to 255.
inline int games_pic_at(const SpotPic &p, int side, int i, int j, uint32_t &rgb) {
  const int x0 = i * p.w / side, y0 = j * p.h / side;
  int x1 = (i + 1) * p.w / side, y1 = (j + 1) * p.h / side;
  x1 += x1 == x0 ? 1 : 0, y1 += y1 == y0 ? 1 : 0;
  uint32_t r = 0, g = 0, b = 0, sum = 0;
  for (int y = y0; y < y1; y++)
    for (int x = x0; x < x1; x++) {
      const size_t k = (size_t) y * p.w + x;
      const uint32_t v = p.px[k * 2] | (uint32_t) p.px[k * 2 + 1] << 8, a = p.px[(size_t) p.w * p.h * 2 + k];
      r += (v >> 8 & 0xF8) * a, g += (v >> 3 & 0xFC) * a, b += (v << 3 & 0xF8) * a;
      sum += a;
    }
  if (sum == 0)
    return 0;
  rgb = (r / sum) << 16 | (g / sum) << 8 | b / sum;
  return (int) (sum / (uint32_t) ((x1 - x0) * (y1 - y0)));
}

// A side's logo `size` pixels a side at (x, y), k of 256 bright, on a soft
// dark edge so it stands off its own team's color. Its letters until the
// logo is here, clear of the columns in `keep`, which are filled next: letters
// that would reach them go down to `under`, or are smaller without one.
inline void games_logo(GamesCanvas &c, int x, int y, const SpotSide &s, int size, int k = 256, GamesSpan keep = {},
                       int under = -1) {
  if (s.pic.px == nullptr || s.pic.w <= 0 || s.pic.h <= 0) {
    GamesFont f = size >= 38 ? GamesFont::F16 : size >= 28 ? GamesFont::F12 : GamesFont::F8;
    int cx, top;
    while (true) {
      const int half = f == GamesFont::F16 ? 8 : f == GamesFont::F12 ? 6 : 4, tw = games_text_w(s.abbr, f);
      cx = x + size / 2;  // kept inside a tile the logo would run off
      cx = cx - tw / 2 < 1 ? 1 + tw / 2 : cx + tw / 2 > c.w - 2 ? c.w - 2 - tw / 2 : cx;
      top = y + size / 2 - half;
      const bool clear = cx - tw / 2 > keep.to || cx - tw / 2 + tw <= keep.from;
      if (!clear && under >= 0)
        top = under;
      if (clear || under >= 0 || f == GamesFont::F8)
        break;
      f = f == GamesFont::F16 ? GamesFont::F12 : GamesFont::F8;
    }
    games_text(c, cx, top, s.abbr, games_dim(kGamesWhite, k), f, GAMES_SHADOW);
    return;
  }
  uint32_t rgb = 0;
  for (int j = 0; j < size; j++)
    for (int i = 0; i < size; i++) {
      if (games_pic_at(s.pic, size, i, j, rgb) <= 150)
        continue;
      static const int8_t kEdge[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
      for (const auto &e : kEdge)
        c.put(x + i + e[0], y + j + e[1], games_dim(c.get(x + i + e[0], y + j + e[1]), 90));
    }
  for (int j = 0; j < size; j++)
    for (int i = 0; i < size; i++) {
      const int a = games_pic_at(s.pic, size, i, j, rgb);
      if (a > 24)
        c.put(x + i, y + j, games_mix(c.get(x + i, y + j), rgb, a * k / 255));
    }
}

}  // namespace espn

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif
