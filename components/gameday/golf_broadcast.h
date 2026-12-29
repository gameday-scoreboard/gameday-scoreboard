// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The Golf page's leaderboard on a 128 x 128 or 256 x 64 screen, in the
// Broadcast look: a TV leaderboard's table under a navy bar. A golfer alone
// in the lead has a taller gold row. A tie for the lead has even rows, each
// tied one gold; a tie that fills the table keeps the gold on the places and
// the top says how many are tied. When scores change between two reads the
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
#include "pixel_font_big.h"

namespace espn {

constexpr uint8_t kGolfTableRows = 6;     // golfers on the table; five on the strip under a taller row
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
  char place[5]{};          // "1", "T2"
  char name[16]{};          // the surname in capitals
  char today[6]{};          // the round's score, "" for none
  uint32_t mine{0};         // a followed golfer's colour, 0 for anybody else
  const ::golf::Flag *flag{nullptr};
};
struct GolfTable {
  GolfTableRow row[kGolfTableRows];
  uint8_t n{0};
  uint16_t tied{0};  // golfers in first place, the ones past the table too
  bool solo() const { return this->n > 0 && this->tied <= 1; }
  bool full() const { return this->tied >= kGolfTableRows; }
};
struct GolfTableHead {
  char event[48]{};  // in capitals, whole
  char word[12]{};   // "ROUND 4", "PLAYOFF", "FINAL"
  bool live{false};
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
  char more[sizeof(GolfTableHead::event)];
  snprintf(more, sizeof(more), "%s", s);
  golf_cut_words(more, (room + 1) / golf_card_cell(small));
  golf_cut_words(s, (room + 1) / golf_card_cell(big));
  if (strlen(more) <= strlen(s))
    return big;
  strcpy(s, more);  // shorter than the name s came with
  return small;
}

inline void golf_table_par(char (&out)[8], int total) {
  if (total == 0)
    snprintf(out, sizeof(out), "E");
  else
    snprintf(out, sizeof(out), "%+d", total);
}

inline void golf_table_shade(GolfCardCanvas &c, int x, int y, int w, int h, uint32_t top, uint32_t low) {
  for (int k = 0; k < h; k++)
    c.rect(x, y + k, w, 1, golf_card_mix(top, low, (float) k / (float) (h - 1)));
}

// ---- The rows ------------------------------------------------------------------

inline uint32_t golf_table_total_rgb(int total) {
  return total < 0 ? kGolfTableUnder : total > 0 ? kGolfTableOver : kGolfTableLevel;
}

inline void golf_table_flag(GolfCardCanvas &c, int x, int y, const ::golf::Flag *f) {
  for (int fy = 0; fy < ::golf::kFlagH; fy++)
    for (int fx = 0; fx < ::golf::kFlagW; fx++) {
      const ::golf::FlagRgb &p = ::golf::kFlagPalette[::golf::flag_pixel(f, fx, fy)];
      c.put(x + fx, y + fy, (uint32_t) p.r << 16 | (uint32_t) p.g << 8 | p.b);
    }
}

// One golfer: place, flag, name, holes finished and total. gold: the row of a
// golfer in the lead; lit: their total just changed, its colours swapped.
inline void golf_table_line(GolfCardCanvas &c, int x, int y, int w, int h, const GolfTableRow &r, bool gold, bool alt,
                            bool lit) {
  c.rect(x, y, w, h, gold ? kGolfTableGold : alt ? kGolfTableRowAlt : kGolfTableRow);
  if (r.mine != 0)
    c.rect(x, y, 2, h, r.mine);
  c.rect(x + 3, y + 1, 15, h - 2, r.first ? kGolfGold : kGolfTableLevel);
  golf_table_text_c(c, x + 3, 15, y, h, r.place, r.first ? 0x000000 : kGolfWhite, GolfCardFont::F8);
  golf_table_flag(c, x + 21, y + (h - ::golf::kFlagH) / 2, r.flag);
  const int sx = x + w - 21;
  char text[8];
  golf_table_par(text, r.total);
  const uint32_t total = golf_table_total_rgb(r.total);
  c.rect(sx, y + 1, 20, h - 2, lit ? kGolfWhite : total);
  golf_table_text_c(c, sx, 20, y, h, text, lit ? total : kGolfWhite, GolfCardFont::F8);
  int end = sx - 3;
  if (r.thru > 0) {
    snprintf(text, sizeof(text), r.thru >= golf::kHoles ? "F" : "%u", (unsigned) r.thru);
    golf_table_text_r(c, sx - 3, y, h, text, kGolfTableGrey, GolfCardFont::F8);
    end = sx - 14;
  }
  char name[sizeof(r.name)];
  snprintf(name, sizeof(name), "%s", r.name);
  const GolfCardFont f = golf_table_name(name, end - (x + 31), GolfCardFont::F12);
  golf_table_text(c, x + 31, y, h, name, gold ? kGolfGold : r.mine != 0 ? r.mine : kGolfWhite, f);
}

// The taller row of a golfer alone in the lead
inline void golf_table_lead(GolfCardCanvas &c, int x, int y, int w, int h, const GolfTableRow &r, bool lit) {
  golf_table_shade(c, x, y, w, h, kGolfTableGold, kGolfTableGoldLow);
  c.rect(x + 1, y + 1, 13, h - 2, kGolfGold);
  golf_table_text_c(c, x + 1, 13, y, h, r.place, 0x000000,
                    r.place[1] == '\0' ? GolfCardFont::F16 : GolfCardFont::F8);
  const int sx = x + w - 39;
  char text[24];
  char par[8];
  golf_table_par(par, r.total);
  const uint32_t total = golf_table_total_rgb(r.total), ink = lit ? total : kGolfWhite;
  c.rect(sx, y + 1, 38, h - 2, lit ? kGolfWhite : total);
  int gx = sx + (38 - ((int) strlen(par) * 12 - 1)) / 2;
  for (const char *p = par; *p != '\0'; p++, gx += 12) {
    const int g = spleen24_index(*p);
    for (int row = 0; g >= 0 && row < kSpleen12x24Rows; row++)
      for (int col = 0; col < 12; col++)
        if (kSpleen12x24[g][row] << col & 0x800)
          c.put(gx + col, y + (h - kSpleen12x24Rows) / 2 + row, ink);
  }
  char name[sizeof(r.name)];
  snprintf(name, sizeof(name), "%s", r.name);
  const GolfCardFont f = golf_table_name(name, w - 55, GolfCardFont::F16);
  golf_table_text(c, x + 16, y + 3, 10, name, kGolfGold, f);
  golf_table_flag(c, x + 16, y + h - 10, r.flag);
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

// The table's cells, down the square, and down the strip's left half then its
// right. A leader's taller row is cell 0; on the strip it covers cell 1 too.
struct GolfTableCell {
  int x, y, w, h;
};
inline GolfTableCell golf_table_cell(bool square, bool solo, int i) {
  if (square)
    return !solo ? GolfTableCell{0, 33 + i * 16, 128, 15}
           : i == 0 ? GolfTableCell{0, 23, 128, 28}
                    : GolfTableCell{0, 53 + (i - 1) * 15, 128, 14};
  return GolfTableCell{i / 3 * 129, 14 + i % 3 * 17, 127, solo && i == 0 ? 33 : 16};
}
// The golfer in a cell, -1 for nobody
inline int golf_table_at(const GolfTable &t, bool square, int i) {
  const int k = square || !t.solo() || i == 0 ? i : i == 1 ? -1 : i - 1;
  return k < t.n ? k : -1;
}

inline void golf_table_head(GolfCardCanvas &c, const GolfTableHead &head, const GolfTable &t) {
  const bool square = c.h >= 128;
  const int bar = square ? 21 : 12;
  golf_table_shade(c, 0, 0, c.w, bar, kGolfTableNavy, kGolfTableNavyLow);
  c.rect(0, bar, c.w, 1, kGolfGold);
  char event[sizeof(head.event)], tied[24] = "";
  snprintf(event, sizeof(event), "%s", head.event);
  if (t.full()) {
    char par[8];
    golf_table_par(par, t.row[0].total);
    snprintf(tied, sizeof(tied), "%u TIED AT %s", (unsigned) t.tied, par);
  }
  const int word_w = golf_table_text_w(head.word, GolfCardFont::F8);
  if (square) {
    const GolfCardFont f = golf_table_event(event, c.w - 2 - word_w - 4 - 3, GolfCardFont::F16);
    golf_table_text(c, 3, 0, bar + 1, event, kGolfGold, f);
    golf_table_text_r(c, c.w - 2, head.live ? 3 : 7, 6, head.word, kGolfWhite, GolfCardFont::F8);
    if (head.live) {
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
    if (t.row[0].thru > 0)
      golf_table_text_r(c, 105, 25, 6, "THR", kGolfTableGrey, GolfCardFont::F8);
    golf_table_text_r(c, 125, 25, 6, "TOT", kGolfTableGrey, GolfCardFont::F8);
    return;
  }
  const int tied_x = 156 - golf_table_text_w(tied, GolfCardFont::F8) / 2;
  const int end = t.full() ? tied_x - 8 : head.live ? 221 : c.w - 3;
  const GolfCardFont f = golf_table_event(event, end - word_w - 8 - 3, GolfCardFont::F12);
  golf_table_text(c, 3, 0, bar, event, kGolfGold, f);
  golf_table_text(c, 3 + golf_table_text_w(event, f) + 8, 0, bar, head.word, kGolfWhite, GolfCardFont::F8);
  if (t.full())
    golf_table_text(c, tied_x, 0, bar, tied, kGolfGold, GolfCardFont::F8);
  if (head.live) {
    c.rect(227, 4, 4, 4, kGolfRed);
    golf_table_text_r(c, 253, 0, bar, "LIVE", kGolfRed, GolfCardFont::F8);
  }
}

// One frame, t seconds into the race. was: the table before the change, the
// same as `now` when there is none to play.
inline void golf_table_draw(GolfCardCanvas &c, const GolfTableHead &head, const GolfTable &was, const GolfTable &now,
                            float t) {
  const bool square = c.h >= 128;
  const float u = golf_card_ease((t - ::golf::kChangeStart) / kGolfTableSlide);
  c.unclip();
  c.rect(0, 0, c.w, c.h, 0x000000);
  golf_table_head(c, head, u < 0.5f ? was : now);
  const bool blink = u >= 1.0f && t < ::golf::kLitEnd && (int) (t * 4) % 2 == 0;
  auto draw = [&](const GolfTable &tb, int k, int cell, int x, int y, int w, int h) {
    const GolfTableRow &r = tb.row[k];
    bool lit = false;
    for (int j = 0; blink && j < was.n; j++)
      lit = lit || (was.row[j].id == r.id && was.row[j].total != r.total);
    if (cell == 0 && tb.solo())
      golf_table_lead(c, x, y, w, golf_table_cell(square, true, 0).h, r, lit);
    else
      golf_table_line(c, x, y, w, h, r, r.first && !tb.full(), k % 2 == 1, lit);
  };
  // The top cell last: it slides over the ones under it
  for (int i = kGolfTableRows - 1; i >= 0; i--) {
    const GolfTableCell a = golf_table_cell(square, was.solo(), i), b = golf_table_cell(square, now.solo(), i);
    const int y = (int) lroundf(::golf::lerp(a.y, b.y, u)), h = (int) lroundf(::golf::lerp(a.h, b.h, u));
    const int from = golf_table_at(was, square, i), to = golf_table_at(now, square, i);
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
