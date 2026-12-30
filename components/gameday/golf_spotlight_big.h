// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The Golf page's race on a 128 x 128 or 256 x 64 screen, in the Spotlight
// look (golf_spotlight.h has the smaller screens'): the leader on a big piece
// of course, over the lanes on the square and left of them on the strip, and
// second to sixth racing in five lanes. A change between two reads plays as
// it does there, on golf_race.h's clock.
// Pure, with no ESPHome includes, so the host tests compile it directly.
#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>

#include "golf_broadcast.h"
#include "golf_card_look.h"
#include "golf_race_draw.h"
#include "golf_spotlight.h"
#include "pixel_font_big.h"

namespace espn {

constexpr uint8_t kGolfSpotBigBelow = 6;  // the slot of a golfer under the five lanes
constexpr uint32_t kGolfSpotGroundTop = 0x041E0A, kGolfSpotGroundLow = 0x021206;

// A golfer as one read has them, and in the race as the read before had them
// and as this one does (GolfSpotRow has the smaller screens').
struct GolfSpotSide {
  int16_t total{0};
  uint8_t hole{0};     // golf_card_hole_no
  uint8_t thru{0};     // holes finished in the round, 0 for none or not known
  bool first{false};   // in first place, alone or tied
  char place[5]{};     // "1", "T2"
  char today[6]{};     // the round's score, "" for none
};
struct GolfSpotBigRow {
  char name[16]{};    // the surname in capitals
  uint32_t mine{0};   // a followed golfer's colour, 0 for anybody else
  GolfSpotSide was, now;
  uint8_t slot_was{kGolfSpotBigBelow}, slot_now{kGolfSpotBigBelow};
};

// The leader's piece of course is hero_w x hero_h with a gold line beside or
// under it; the lanes start at x.
struct GolfSpotBigLayout {
  int16_t hero_w, hero_h, x;
  GolfSpotLayout lane;
};
inline GolfSpotBigLayout golf_spot_big_layout(bool square) {
  return square ? GolfSpotBigLayout{128, 56, 0, {56, 59, 14, 0, 78, 108, 0, 12, 102, 5, 3}}
                : GolfSpotBigLayout{122, 64, 124, {64, 3, 12, 0, 206, 236, 0, 11, 230, 5, 3}};
}

// Digits, a sign, E and the 12 x 24 font's T
template<size_t N, size_t ROWS>
inline void golf_spot_digits(GolfCardCanvas &c, int x, int y, const char *s, uint32_t rgb,
                             const uint16_t (&font)[N][ROWS], int cell) {
  for (; *s != '\0'; s++, x += cell) {
    const int g = spleen24_index(*s);
    for (size_t row = 0; g >= 0 && g < (int) N && row < ROWS; row++)
      for (int col = 0; col < cell; col++)
        if (font[g][row] >> (cell - 1 - col) & 1)
          c.put(x + col, y + (int) row, rgb);
  }
}

// The leader, oy pixels down. c is the hero's own canvas.
inline void golf_spot_hero(GolfCardCanvas &c, const GolfSpotBigRow &r, const GolfSpotSide &s, int oy, float t,
                           uint32_t name_rgb, uint32_t score_rgb) {
  const int h = c.h;
  golf_table_shade(c, 0, oy, c.w, h, kGolfSpotGroundTop, kGolfSpotGroundLow);
  c.rect(0, h - 6 + oy, 14, 5, kGolfCardGreen);
  c.rect(4, h - 4 + oy, 4, 3, 0x000000);  // the cup
  c.rect(5, 3 + oy, 1, h - 6, kGolfCardPin);
  char text[16];
  golf_card_hole_text(s.hole, *(char(*)[3]) text);
  golf_card_pennant(c, 6, 4 + oy, 17, 12, text, t);
  snprintf(text, sizeof(text), "%s", r.name);
  const GolfCardFont f = golf_table_name(text, c.w - 28, GolfCardFont::F16);
  golf_table_text(c, 27, 5 + oy, 10, text, name_rgb, f);
  // The holes and the round's score, a line each when there's one to show
  int y = (h < 60 ? 19 : 21) + oy;
  if (s.thru > 0) {
    if (s.thru >= golf::kHoles)
      snprintf(text, sizeof(text), "FINISHED");
    else
      snprintf(text, sizeof(text), "THRU %u", (unsigned) s.thru);
    golf_table_text(c, 27, y, 6, text, kGolfTableGrey, GolfCardFont::F8);
    y += h < 60 ? 8 : 9;
  }
  if (s.today[0] != '\0') {
    snprintf(text, sizeof(text), "TODAY %s", s.today);
    golf_table_text(c, 27, y, 6, text, kGolfWhite, GolfCardFont::F8);
  }
  golf_spot_digits(c, 27, h - 19 + oy, s.place, kGolfGold, kSpleen12x24, 12);
  golf_par_text(text, sizeof(text), s.total);
  golf_spot_digits(c, c.w - 1 - (int) strlen(text) * 16, h - 24 + oy, text, score_rgb, kSpleen16x32, 16);
}

// One lane at `slot`, 1 to 5 (between them and past them while the change
// plays); lead is the best total at this moment.
inline void golf_spot_big_lane(GolfCardCanvas &c, const GolfSpotBigLayout &b, const GolfSpotBigRow &r, float slot,
                               float lead, float t, float k) {
  const GolfSpotLayout &l = b.lane;
  const int y = l.lane_top + (int) std::lround((slot - 1) * l.lane_h), h = l.track_h;
  c.rect(b.x, y, c.w - b.x, l.lane_h, 0x000000);  // over a lane it is passing
  const float total = ::golf::lerp(r.was.total, r.now.total, k);
  const bool moved = r.was.total != r.now.total, worse = r.now.total > r.was.total;
  golf_spot_track(c, l, y, r.slot_was, total > lead ? total - lead : 0.0f, k > 0.0f && k < 1.0f && moved, t);
  const bool lit = moved && golf_spot_lit(t);
  const GolfSpotSide &s = k < 0.5f ? r.was : r.now;
  golf_table_text(c, b.x + 2, y, h, s.place, s.first ? kGolfGold : kGolfTableGrey, GolfCardFont::F8);
  char text[16];
  snprintf(text, sizeof(text), "%s", r.name);
  const GolfCardFont f = golf_table_name(text, l.track_x - 1 - (b.x + 15), GolfCardFont::F12);
  golf_table_text(c, b.x + 15, y, h, text, lit && !worse ? kGolfGold : r.mine != 0 ? r.mine : kGolfWhite, f);
  golf_par_text(text, sizeof(text), s.total);
  const uint32_t rgb = golf_score_rgb(s.total);
  golf_table_text_r(c, c.w, y, h, text, lit && worse ? golf_card_flash_rgb(rgb) : rgb, GolfCardFont::F12);
}

// One frame, t seconds into the race. rows: at most the top six of both reads.
inline void golf_spotlight_big_draw(GolfCardCanvas &c, const GolfSpotBigRow *rows, size_t n, float t) {
  const GolfSpotBigLayout b = golf_spot_big_layout(c.h >= 128);
  const float k = ::golf::change_progress(t);
  const GolfSpotBigRow *old_lead = nullptr, *lead = nullptr;
  for (size_t i = 0; i < n; i++) {
    if (rows[i].slot_was == 0)
      old_lead = &rows[i];
    if (rows[i].slot_now == 0)
      lead = &rows[i];
  }
  c.unclip();
  c.rect(0, 0, c.w, c.h, 0x000000);
  if (lead == nullptr)
    return;
  if (old_lead == nullptr)
    old_lead = lead;
  // The golfers going down first: one coming up passes over
  c.clip(b.x, b.x > 0 ? 0 : b.hero_h + 1, c.w, c.h);
  const float best = ::golf::lerp(old_lead->was.total, lead->now.total, k);
  for (int up = 0; up < 2; up++)
    for (size_t i = 0; i < n; i++) {
      const float slot = ::golf::lerp(rows[i].slot_was, rows[i].slot_now, k);
      if ((rows[i].slot_now < rows[i].slot_was) == (up == 1) && slot > 0.0f && slot < kGolfSpotBigBelow)
        golf_spot_big_lane(c, b, rows[i], slot, best, t, k);
    }
  c.unclip();
  c.rect(b.x > 0 ? b.hero_w : 0, b.x > 0 ? 0 : b.hero_h, b.x > 0 ? 1 : c.w, b.x > 0 ? c.h : 1, kGolfGold);
  // The leader's own canvas, so the words and the glint stop at its edges
  GolfCardCanvas hero = c;
  hero.w = b.hero_w;
  hero.h = b.hero_h;
  hero.stride = c.stride > 0 ? c.stride : c.w;
  hero.unclip();
  auto name = [](const GolfSpotBigRow &r) { return r.mine != 0 ? r.mine : kGolfWhite; };
  if (old_lead != lead && k > 0.0f && k < 1.0f) {
    const int off = (int) std::lround(k * hero.h);
    golf_spot_hero(hero, *old_lead, old_lead->was, -off, t, name(*old_lead), golf_score_rgb(old_lead->was.total));
    golf_spot_hero(hero, *lead, lead->now, hero.h - off, t, name(*lead), golf_score_rgb(lead->now.total));
  } else {
    const GolfSpotBigRow &r = old_lead != lead && k < 1.0f ? *old_lead : *lead;
    const GolfSpotSide &s = k < (old_lead != lead ? 1.0f : 0.5f) ? r.was : r.now;
    uint32_t name_rgb = name(r), score_rgb = golf_score_rgb(s.total);
    const int by = lead->now.total - lead->was.total;
    if (by != 0 && golf_spot_lit(t) && (old_lead == lead || k >= 1.0f)) {
      if (by > 0)
        score_rgb = golf_card_flash_rgb(score_rgb);
      else if (old_lead == lead)  // a new leader has the glint
        name_rgb = kGolfGold;
    }
    golf_spot_hero(hero, r, s, 0, t, name_rgb, score_rgb);
  }
  if (old_lead != lead)
    golf_card_glint(hero, hero.h, t - (::golf::kChangeStart + ::golf::kChangeLen), name(*lead));
}

}  // namespace espn
