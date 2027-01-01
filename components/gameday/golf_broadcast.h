// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The Golf page's leaderboard in the Broadcast look: a TV leaderboard's table
// under a navy bar, six golfers on a 128 x 128 or 256 x 64 screen and four on
// a smaller one. A golfer alone in the lead has a taller gold row. A tie for
// the lead has even rows, each tied one gold; a tie that fills the table keeps
// the gold on the places and the top says how many are tied. When scores change between two reads the
// rows roll to the new order and the top row slides open or closed, on
// golf_race.h's clock. golf_page.h says who stands where, as it does for the
// Spotlight look (golf_spotlight.h).
// Pure, with no ESPHome includes, so the host tests compile it directly.
#pragma once

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "golf_card_look.h"
#include "golf_flags.h"
#include "golf_race.h"
#include "golf_race_draw.h"
#include "pixel_font_big.h"

namespace espn {

constexpr uint8_t kGolfTableRows = 6;     // golfers on the table; five on the strip under a taller row
constexpr uint8_t kGolfTableSmallRows = 4;  // on a 128 x 64 or 64 x 64 screen
constexpr float kGolfTableSlide = 0.5f;  // seconds the rows take to roll and the top row to open or close

constexpr uint32_t kGolfTableNavy = 0x0C2054, kGolfTableNavyLow = 0x040C24, kGolfTableRow = 0x0F101A,
                   kGolfTableRowAlt = 0x181926, kGolfTableGold = 0x4A3604, kGolfTableGoldLow = 0x2C2002,
                   kGolfTableUnder = 0xA81414, kGolfTableOver = 0x1E46BE, kGolfTableLevel = 0x40404C,
                   kGolfTableGrey = 0x787878;

struct GolfTableRow {
  uint32_t id{0};
  int16_t total{0};
  uint8_t thru{0};          // holes finished in the round; 0 for none, or a tour that doesn't say
  bool first{false};        // in first place, alone or tied
  bool changed{false};      // the total isn't the read before's
  char place[5]{};          // "1", "T2"
  char name[16]{};          // the surname in capitals
  char today[6]{};          // the round's score, "" for none
  uint32_t mine{0};         // a followed golfer's colour, 0 for anybody else
  const ::golf::Flag *flag{nullptr};
};
struct GolfTable {
  GolfTableRow row[kGolfTableRows];
  uint8_t n{0};
  uint8_t rows{kGolfTableRows};  // the rows this screen has
  uint16_t tied{0};  // golfers in first place, the ones past the table too
  char word[12]{};   // "ROUND 4", "PLAYOFF", "FINAL"
  bool live{false};
  bool solo() const { return this->n > 0 && this->tied <= 1; }
  bool full() const { return this->tied >= this->rows; }
};

// Cuts s to `max` letters, back to the space before a word that doesn't fit.
inline void golf_cut_words(char *s, int max) {
  int len = (int) strlen(s);
  if (len > max) {
    len = max > 0 ? max : 0;
    int k = len;
    if (s[len] != ' ')
      while (k > 0 && s[k - 1] != ' ')
        k--;
    if (k > 0)
      len = k;
  }
  while (len > 0 && s[len - 1] == ' ')
    len--;
  s[len] = '\0';
}

// ---- Words -------------------------------------------------------------------

// A line's width, without the blank column after its last letter
inline int golf_table_text_w(const char *s, GolfCardFont f) { return golf_card_text_w(s, f) - 1; }

// Text whose capitals sit in the middle of a row h tall from y
inline void golf_table_text(GolfCardCanvas &c, int x, int y, int h, const char *s, uint32_t rgb, GolfCardFont f) {
  const int top = f == GolfCardFont::F16 ? 2 : 1, cap = f == GolfCardFont::F8 ? 6 : f == GolfCardFont::F12 ? 8 : 10;
  golf_card_text(c, x, y + (h - cap) / 2 - top, s, rgb, f);
}
inline void golf_table_text_r(GolfCardCanvas &c, int right, int y, int h, const char *s, uint32_t rgb,
                              GolfCardFont f) {
  golf_table_text(c, right - golf_table_text_w(s, f), y, h, s, rgb, f);
}
inline void golf_table_text_c(GolfCardCanvas &c, int x, int w, int y, int h, const char *s, uint32_t rgb,
                              GolfCardFont f) {
  golf_table_text(c, x + (w - golf_table_text_w(s, f)) / 2, y, h, s, rgb, f);
}

// The biggest of the fonts from `f` down that the whole name fits `room`
// pixels in. A name too long for the smallest loses what follows its hyphen
// or slash (Neergaard-Petersen, a pair's "Smalley/S"), then its last letters.
inline GolfCardFont golf_table_name(char *s, int room, GolfCardFont f) {
  for (int pass = 0;; pass++) {
    for (int k = (int) f; k >= 0; k--)
      if (golf_table_text_w(s, (GolfCardFont) k) <= room)
        return (GolfCardFont) k;
    const size_t cut = strcspn(s, "-/");
    if (pass > 0 || s[cut] == '\0')
      break;
    s[cut] = '\0';
  }
  s[(room + 1) / golf_card_cell(GolfCardFont::F8)] = '\0';
  return GolfCardFont::F8;
}

// The event's name cut to whole words in `room` pixels: in the bigger font,
// unless the one under it shows more of the name.
inline GolfCardFont golf_table_event(char *s, int room, GolfCardFont big) {
  const GolfCardFont small = (GolfCardFont) ((int) big - 1);
  char more[48];
  snprintf(more, sizeof(more), "%s", s);
  golf_cut_words(more, (room + 1) / golf_card_cell(small));
  golf_cut_words(s, (room + 1) / golf_card_cell(big));
  if (strlen(more) <= strlen(s))
    return big;
  strcpy(s, more);  // shorter than the name s came with
  return small;
}

inline void golf_table_shade(GolfCardCanvas &c, int x, int y, int w, int h, uint32_t top, uint32_t low) {
  for (int k = 0; k < h; k++)
    c.rect(x, y + k, w, 1, golf_card_mix(top, low, (float) k / (float) (h - 1)));
}

// ---- The rows ------------------------------------------------------------------

inline uint32_t golf_table_total_rgb(int total) {
  return total < 0 ? kGolfTableUnder : total > 0 ? kGolfTableOver : kGolfTableLevel;
}

// One golfer: place, flag, name, holes finished and total; a single panel has
// no room for the flag, the holes or a followed golfer's edge. gold: the row of a
// golfer in the lead; lit: their total just changed, its colours swapped.
inline void golf_table_line(GolfCardCanvas &c, int x, int y, int w, int h, const GolfTableRow &r, bool gold, bool alt,
                            bool lit) {
  c.rect(x, y, w, h, gold ? kGolfTableGold : alt ? kGolfTableRowAlt : kGolfTableRow);
  const bool small = w <= 64;
  if (r.mine != 0 && !small)
    c.rect(x, y, 2, h, r.mine);
  // A followed golfer from down the board can have a place like T45
  const int px = small ? x : x + 3, place_w = golf_table_text_w(r.place, GolfCardFont::F8) + 1;
  const int pw = place_w > (small ? 12 : 15) ? place_w : small ? 12 : 15;
  c.rect(px, y + 1, pw, h - 2, r.first ? kGolfGold : kGolfTableLevel);
  golf_table_text_c(c, px, pw, y, h, r.place, r.first ? 0x000000 : kGolfWhite, GolfCardFont::F8);
  int nx = px + pw + 2;
  if (!small) {
    ::golf::draw_race_flag(c, nx + 1, y + (h - ::golf::kFlagH) / 2, r.flag);
    nx += 11;
  }
  const int sw = small ? 18 : 20, sx = x + w - sw - (small ? 0 : 1);
  char text[8];
  golf_par_text(text, sizeof(text), r.total);
  const uint32_t total = golf_table_total_rgb(r.total);
  c.rect(sx, y + 1, sw, h - 2, lit ? kGolfWhite : total);
  golf_table_text_c(c, sx, sw, y, h, text, lit ? total : kGolfWhite, GolfCardFont::F8);
  int end = small ? sx - 1 : sx - 3;
  if (r.thru > 0 && !small) {
    snprintf(text, sizeof(text), r.thru >= golf::kHoles ? "F" : "%u", (unsigned) r.thru);
    golf_table_text_r(c, sx - 3, y, h, text, kGolfTableGrey, GolfCardFont::F8);
    end = sx - 14;
  }
  char name[sizeof(r.name)];
  snprintf(name, sizeof(name), "%s", r.name);
  const GolfCardFont f = golf_table_name(name, end - nx, GolfCardFont::F12);
  // With no edge to mark them, a followed golfer keeps their colour on a gold row
  golf_table_text(c, nx, y, h, name, gold && (r.mine == 0 || !small) ? kGolfGold : r.mine != 0 ? r.mine : kGolfWhite,
                  f);
}

// The taller row on a single panel: the name over the place, the holes and the
// total
inline void golf_table_lead_single(GolfCardCanvas &c, int x, int y, int w, int h, const GolfTableRow &r, bool lit) {
  const uint32_t ink = r.mine != 0 ? r.mine : kGolfGold, total = golf_table_total_rgb(r.total);
  char text[16];
  snprintf(text, sizeof(text), "%s", r.name);
  const GolfCardFont f = golf_table_name(text, w - 3, GolfCardFont::F12);
  golf_table_text(c, x + 2, y + 2, f == GolfCardFont::F12 ? 8 : 6, text, ink, f);
  c.rect(x, y + 12, 12, h - 13, kGolfGold);
  golf_table_text_c(c, x, 12, y + 12, h - 13, r.place, 0x000000, GolfCardFont::F8);
  if (r.thru >= golf::kHoles)
    golf_table_text(c, x + 15, y + 14, 6, "F", kGolfWhite, GolfCardFont::F8);
  else if (r.thru > 0) {
    snprintf(text, sizeof(text), "TH%u", (unsigned) r.thru);
    golf_table_text(c, x + 15, y + 14, 6, text, kGolfWhite, GolfCardFont::F8);
  }
  golf_par_text(text, sizeof(text), r.total);
  c.rect(x + w - 27, y + 11, 27, h - 12, lit ? kGolfWhite : total);
  golf_table_text_c(c, x + w - 27, 27, y + 11, h - 12, text, lit ? total : kGolfWhite, GolfCardFont::F12);
}

// Digits, a sign, E and the 12 x 24 font's T
template<size_t N, size_t ROWS>
inline void golf_big_digits(GolfCardCanvas &c, int x, int y, const char *s, uint32_t rgb,
                            const uint16_t (&font)[N][ROWS], int cell) {
  for (; *s != '\0'; s++, x += cell) {
    const int g = spleen24_index(*s);
    for (size_t row = 0; g >= 0 && g < (int) N && row < ROWS; row++)
      for (int col = 0; col < cell; col++)
        if (font[g][row] >> (cell - 1 - col) & 1)
          c.put(x + col, y + (int) row, rgb);
  }
}

// The taller row of a golfer alone in the lead. On a 128 x 64 screen it has
// one line, so no flag and no holes.
inline void golf_table_lead(GolfCardCanvas &c, int x, int y, int w, int h, const GolfTableRow &r, bool lit) {
  golf_table_shade(c, x, y, w, h, kGolfTableGold, kGolfTableGoldLow);
  if (w <= 64) {
    golf_table_lead_single(c, x, y, w, h, r, lit);
    return;
  }
  const bool low = h < 24;
  // A followed golfer's edge, as on the other rows, takes its 2 px off the place
  const int edge = r.mine != 0 ? 2 : 0;
  c.rect(x, y, edge, h, r.mine);
  c.rect(x + 1 + edge, y + 1, 13 - edge, h - 2, kGolfGold);
  golf_table_text_c(c, x + 1 + edge, 13 - edge, y, h, r.place, 0x000000,
                    r.place[1] == '\0' ? GolfCardFont::F16 : GolfCardFont::F8);
  const int sw = low ? 27 : 38, sx = x + w - sw - 1;
  char text[24];
  char par[8];
  golf_par_text(par, sizeof(par), r.total);
  const uint32_t total = golf_table_total_rgb(r.total), ink = lit ? total : kGolfWhite;
  c.rect(sx, y + 1, sw, h - 2, lit ? kGolfWhite : total);
  char name[sizeof(r.name)];
  snprintf(name, sizeof(name), "%s", r.name);
  const GolfCardFont f = golf_table_name(name, w - sw - 17, GolfCardFont::F16);
  if (low) {
    golf_table_text_c(c, sx, sw, y, h, par, ink, GolfCardFont::F16);
    golf_table_text(c, x + 16, y, h, name, kGolfGold, f);
    return;
  }
  golf_big_digits(c, sx + (sw - ((int) strlen(par) * 12 - 1)) / 2, y + (h - kSpleen12x24Rows) / 2, par, ink, kSpleen12x24, 12);
  golf_table_text(c, x + 16, y + 3, 10, name, kGolfGold, f);
  ::golf::draw_race_flag(c, x + 16, y + h - 10, r.flag);
  if (r.thru >= golf::kHoles)
    snprintf(text, sizeof(text), "FINISHED");
  else if (r.thru > 0)
    snprintf(text, sizeof(text), "THRU %u", (unsigned) r.thru);
  else if (r.today[0] != '\0')
    snprintf(text, sizeof(text), "TODAY %s", r.today);
  else
    text[0] = '\0';
  golf_table_text(c, x + 28, y + h - 10, 6, text, kGolfWhite, GolfCardFont::F8);
}

// ---- The table -------------------------------------------------------------------

// The screens the table is laid out for: 256 x 64, 128 x 128, 128 x 64 and one
// panel
enum class GolfTableShape : uint8_t { STRIP, SQUARE, WIDE, SINGLE };
inline GolfTableShape golf_table_shape(int w, int h) {
  return h >= 128 ? GolfTableShape::SQUARE
         : w >= 256 ? GolfTableShape::STRIP
         : w >= 128 ? GolfTableShape::WIDE
                    : GolfTableShape::SINGLE;
}
inline uint8_t golf_table_rows(int w, int h) {
  return golf_table_shape(w, h) < GolfTableShape::WIDE ? kGolfTableRows : kGolfTableSmallRows;
}

// The table's cells, down the screen, and on the strip down its left half then
// its right. A leader's taller row is cell 0; on the strip it covers cell 1 too.
struct GolfTableCell {
  int x, y, w, h;
};
inline GolfTableCell golf_table_cell(GolfTableShape shape, bool solo, int i) {
  if (shape == GolfTableShape::WIDE)
    return !solo ? GolfTableCell{0, 12 + i * 13, 128, 12}
           : i == 0 ? GolfTableCell{0, 11, 128, 20}
                    : GolfTableCell{0, 32 + (i - 1) * 11, 128, 10};
  if (shape == GolfTableShape::SINGLE)
    return !solo ? GolfTableCell{0, 11 + i * 13, 64, 12}
           : i == 0 ? GolfTableCell{0, 10, 64, 23}
                    : GolfTableCell{0, 33 + (i - 1) * 10, 64, 10};
  if (shape == GolfTableShape::SQUARE)
    return !solo ? GolfTableCell{0, 33 + i * 16, 128, 15}
           : i == 0 ? GolfTableCell{0, 23, 128, 28}
                    : GolfTableCell{0, 53 + (i - 1) * 15, 128, 14};
  return GolfTableCell{i / 3 * 129, 14 + i % 3 * 17, 127, solo && i == 0 ? 33 : 16};
}
// The golfer in a cell, -1 for nobody
inline int golf_table_at(const GolfTable &t, GolfTableShape shape, int i) {
  const int k = shape != GolfTableShape::STRIP || !t.solo() || i == 0 ? i : i == 1 ? -1 : i - 1;
  return k < t.n ? k : -1;
}

// The bar on a 128 x 64 screen or a single panel, in the small letters: a tie
// that fills the table has its count in place of LIVE, and on a single panel
// in place of everything.
inline void golf_table_head_small(GolfCardCanvas &c, const char *name, const GolfTable &t) {
  const bool wide = c.w >= 128;
  const int bar = wide ? 10 : 9;
  golf_table_shade(c, 0, 0, c.w, bar, kGolfTableNavy, kGolfTableNavyLow);
  c.rect(0, bar, c.w, 1, kGolfGold);
  char event[48], word[12], tied[24] = "";
  // "ROUND 4" is R4 here
  if (strncmp(t.word, "ROUND ", 6) == 0)
    snprintf(word, sizeof(word), "R%s", t.word + 6);
  else
    snprintf(word, sizeof(word), "%s", t.word);
  if (t.full()) {
    char par[8];
    golf_par_text(par, sizeof(par), t.row[0].total);
    snprintf(tied, sizeof(tied), "%u TIED AT %s", (unsigned) t.tied, par);
    if (!wide && golf_table_text_w(tied, GolfCardFont::F8) > c.w)
      snprintf(tied, sizeof(tied), "%u TIED %s", (unsigned) t.tied, par);
    if (!wide) {
      golf_table_text_c(c, 0, c.w, 0, bar, tied, kGolfGold, GolfCardFont::F8);
      return;
    }
  }
  const int word_w = golf_table_text_w(word, GolfCardFont::F8), left = wide ? 2 : 1;
  const int end = !wide ? c.w : t.full() ? c.w - 1 - golf_table_text_w(tied, GolfCardFont::F8) - 6 : t.live ? 97 : c.w - 1;
  const int room = end - left - (word_w > 0 ? word_w + (wide ? 6 : 3) : 0);
  snprintf(event, sizeof(event), "%s", name);
  golf_cut_words(event, (room + 1) / golf_card_cell(GolfCardFont::F8));
  golf_table_text(c, left, 0, bar, event, kGolfGold, GolfCardFont::F8);
  if (wide)
    golf_table_text(c, left + golf_table_text_w(event, GolfCardFont::F8) + 6, 0, bar, word, kGolfWhite, GolfCardFont::F8);
  else
    golf_table_text_r(c, c.w, 0, bar, word, kGolfWhite, GolfCardFont::F8);
  if (!wide)
    return;
  if (t.full()) {
    golf_table_text_r(c, c.w - 1, 0, bar, tied, kGolfGold, GolfCardFont::F8);
  } else if (t.live) {
    c.rect(101, 3, 4, 4, kGolfRed);
    golf_table_text_r(c, c.w - 1, 0, bar, "LIVE", kGolfRed, GolfCardFont::F8);
  }
}

// name: the event's, in capitals and whole
inline void golf_table_head(GolfCardCanvas &c, const char *name, const GolfTable &t) {
  if (t.rows < kGolfTableRows) {
    golf_table_head_small(c, name, t);
    return;
  }
  const bool square = c.h >= 128;
  const int bar = square ? 21 : 12;
  golf_table_shade(c, 0, 0, c.w, bar, kGolfTableNavy, kGolfTableNavyLow);
  c.rect(0, bar, c.w, 1, kGolfGold);
  char event[48], tied[24] = "";
  snprintf(event, sizeof(event), "%s", name);
  if (t.full()) {
    char par[8];
    golf_par_text(par, sizeof(par), t.row[0].total);
    snprintf(tied, sizeof(tied), "%u TIED AT %s", (unsigned) t.tied, par);
  }
  const int word_w = golf_table_text_w(t.word, GolfCardFont::F8);
  if (square) {
    const GolfCardFont f = golf_table_event(event, c.w - 2 - word_w - 4 - 3, GolfCardFont::F16);
    golf_table_text(c, 3, 0, bar + 1, event, kGolfGold, f);
    golf_table_text_r(c, c.w - 2, t.live ? 3 : 7, 6, t.word, kGolfWhite, GolfCardFont::F8);
    if (t.live) {
      c.rect(100, 13, 4, 4, kGolfRed);
      golf_table_text_r(c, c.w - 2, 12, 6, "LIVE", kGolfRed, GolfCardFont::F8);
    }
    // The line over even rows: the columns' names, or how many are tied
    if (t.solo())
      return;
    if (t.full()) {
      golf_table_text_c(c, 0, c.w, 25, 6, tied, kGolfGold, GolfCardFont::F8);
      return;
    }
    golf_table_text(c, 4, 25, 6, "POS", kGolfTableGrey, GolfCardFont::F8);
    golf_table_text(c, 32, 25, 6, "PLAYER", kGolfTableGrey, GolfCardFont::F8);
    bool holes = false;  // the first to tee off are seldom the leaders
    for (int i = 0; i < t.n; i++)
      holes = holes || t.row[i].thru > 0;
    if (holes)
      golf_table_text_r(c, 105, 25, 6, "THR", kGolfTableGrey, GolfCardFont::F8);
    golf_table_text_r(c, 125, 25, 6, "TOT", kGolfTableGrey, GolfCardFont::F8);
    return;
  }
  const int tied_x = 156 - golf_table_text_w(tied, GolfCardFont::F8) / 2;
  const int end = t.full() ? tied_x - 8 : t.live ? 221 : c.w - 3;
  const GolfCardFont f = golf_table_event(event, end - word_w - 8 - 3, GolfCardFont::F12);
  golf_table_text(c, 3, 0, bar, event, kGolfGold, f);
  golf_table_text(c, 3 + golf_table_text_w(event, f) + 8, 0, bar, t.word, kGolfWhite, GolfCardFont::F8);
  if (t.full())
    golf_table_text(c, tied_x, 0, bar, tied, kGolfGold, GolfCardFont::F8);
  if (t.live) {
    c.rect(227, 4, 4, 4, kGolfRed);
    golf_table_text_r(c, 253, 0, bar, "LIVE", kGolfRed, GolfCardFont::F8);
  }
}

// One frame, t seconds into the race. was: the table before the change, the
// same as `now` when there is none to play.
inline void golf_table_draw(GolfCardCanvas &c, const char *event, const GolfTable &was, const GolfTable &now,
                            float t) {
  const GolfTableShape shape = golf_table_shape(c.w, c.h);
  const float u = golf_card_ease((t - ::golf::kChangeStart) / kGolfTableSlide);
  c.unclip();
  c.rect(0, 0, c.w, c.h, 0x000000);
  golf_table_head(c, event, u < 0.5f ? was : now);
  const bool blink = u >= 1.0f && t < ::golf::kLitEnd && (int) (t * 4) % 2 == 0;
  auto draw = [&](const GolfTable &tb, int k, int cell, int x, int y, int w, int h) {
    const GolfTableRow &r = tb.row[k];
    const bool lit = blink && r.changed;
    if (cell == 0 && tb.solo())
      golf_table_lead(c, x, y, w, golf_table_cell(shape, true, 0).h, r, lit);
    else
      golf_table_line(c, x, y, w, h, r, r.first && !tb.full(), k % 2 == 1, lit);
  };
  // The top cell last: it slides over the ones under it
  for (int i = now.rows - 1; i >= 0; i--) {
    const GolfTableCell a = golf_table_cell(shape, was.solo(), i), b = golf_table_cell(shape, now.solo(), i);
    const int y = (int) lroundf(::golf::lerp(a.y, b.y, u)), h = (int) lroundf(::golf::lerp(a.h, b.h, u));
    const int from = golf_table_at(was, shape, i), to = golf_table_at(now, shape, i);
    c.clip(a.x, y, a.x + a.w, y + h);
    const bool same = from >= 0 && to >= 0 && was.row[from].id == now.row[to].id;
    if (u > 0.0f && u < 1.0f && from >= 0 && to >= 0 && !same) {
      const int off = (int) lroundf(u * h);
      draw(was, from, i, a.x, y - off, a.w, h);
      draw(now, to, i, a.x, y + h - off, a.w, h);
    } else if (same && was.solo() != now.solo() && i == 0 && u > 0.0f && u < 1.0f) {
      // The same golfer's row opens or closes: the taller one, cut to the cell
      draw(was.solo() ? was : now, 0, i, a.x, y, a.w, h);
    } else if (to < 0 ? u < 1.0f && from >= 0 : from >= 0 && u < 0.5f) {
      draw(was, from, i, a.x, y, a.w, h);
    } else if (to >= 0 && u > 0.0f) {
      draw(now, to, i, a.x, y, a.w, h);
    }
  }
  c.unclip();
}

}  // namespace espn
