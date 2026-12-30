// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The Golf page's race on a 128 x 64 or 64 x 64 screen, in the Spotlight
// look: the leader on the golf card's strip of course (golf_card_look.h),
// and second and third racing in two lanes under it, each ball as far from
// the pin as its golfer is strokes behind. When scores change between two
// reads, a new leader rolls up into the strip and the old one drops into a
// lane, on golf_race.h's clock. golf_page.h says who stands where; nothing
// here decides that. The bigger screens are golf_spotlight_big.h's.
// Pure, with no ESPHome includes, so the host tests compile it directly.
#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>

#include "golf_card_look.h"
#include "golf_race_draw.h"

namespace espn {

// A golfer in the race: as the read before had them and as this one does,
// with their slot in each (0 the leader's strip, 1 and 2 the lanes, 3 below
// them). The same twice when there is no change to play.
constexpr uint8_t kGolfSpotBelow = kGolfCardLines;
struct GolfSpotRow {
  GolfCardRow was, now;
  uint8_t slot_was{kGolfSpotBelow}, slot_now{kGolfSpotBelow};
};

// The two lanes: words and mowed lane side by side at 128 wide, the mowed
// lane under the words on a single panel.
struct GolfSpotLayout {
  int16_t strip_h;           // the leader's strip; the gold line is under it
  int16_t lane_top, lane_h;  // the first lane, and the pitch
  int16_t text_y;            // the words, from the lane's top
  int16_t track_x, track_end, track_y, track_h;
  int16_t cup;               // the ball of a golfer level with the lead
  int16_t step;              // pixels a stroke
  int16_t ball;
};
inline GolfSpotLayout golf_spot_layout(bool wide) {
  return wide ? GolfSpotLayout{34, 36, 14, 1, 44, 107, 1, 11, 99, 6, 3}
              : GolfSpotLayout{30, 31, 16, 0, 0, 64, 10, 5, 56, 6, 2};
}

// Whether a golfer whose total changed is lit now: the name gold for a
// better score, the score in its flash colour for a worse one.
inline bool golf_spot_lit(float t) {
  return t > ::golf::kChangeStart && t < ::golf::kLitEnd && (int) (t * 4) % 2 == 0;
}

// A lane's mowed grass from ty down with its pin, and the ball as far from it
// as its golfer is `behind`: waiting at the lane's start when they're further
// back than the lane is long. moving: a new total is on its way.
inline void golf_spot_track(GolfCardCanvas &c, const GolfSpotLayout &l, int ty, int slot_was, float behind, bool moving,
                            float t) {
  const int shift = (int) (t * 4.0f);  // the stripes, 4 px a second
  for (int x = l.track_x; x < l.track_end; x++) {
    const bool light = ::golf::race_mod(::golf::race_floordiv(x - shift, 5), 2) == 0;
    c.rect(x, ty, 1, l.track_h,
           x >= l.cup - 4 ? ::golf::kRaceGreen : light ? ::golf::kRaceFairway2 : ::golf::kRaceFairway);
  }
  // The pin just past a ball at the cup; a single panel has no room for its flag
  const int pole = l.cup + l.ball + 1;
  c.rect(pole, ty, 1, l.track_h - 1, ::golf::kRacePole);
  for (int i = 0; i < 3 && c.w >= 128; i++)
    c.rect(pole + 1 + i, ty + ((i + (int) (t * 6.0f)) % 4 >= 2 ? 1 : 0), 1, 3, ::golf::kRaceFlag);
  const float arrive =
      ::golf::clamp01((t - ::golf::kArriveStart - (slot_was - 1) * ::golf::kArriveStagger) / ::golf::kArriveLen);
  const float at = ::golf::lerp(l.track_x, l.cup - behind * l.step, ::golf::ease_out(arrive));
  const int x = at > l.track_x ? (int) at : l.track_x, by = ty + (l.track_h - l.ball + 1) / 2;
  if (arrive < 1.0f || moving) {
    static constexpr uint32_t kTrail[4] = {0x9A9A9A, 0x707070, 0x4C4C4C, 0x303030};
    for (int j = 1; j <= 4 && x - j * l.ball >= l.track_x; j++)
      c.put(x - j * l.ball, by + l.ball - 1, kTrail[j - 1]);
  }
  c.rect(x, by, l.ball, l.ball, ::golf::kRaceBall);
}

// One lane at `slot` (1 or 2, between them and past them while the change
// plays); lead is the best total at this moment.
inline void golf_spot_lane(GolfCardCanvas &c, const GolfSpotLayout &l, const GolfSpotRow &r, float slot, float lead,
                           float t, float k) {
  const int y = l.lane_top + (int) std::lround((slot - 1) * l.lane_h), ty = y + l.track_y;
  c.rect(0, y, c.w, l.lane_h, 0x000000);  // over a lane it is passing
  const bool moved = r.was.to_par != r.now.to_par, worse = r.now.to_par > r.was.to_par;
  const float total = ::golf::lerp(r.was.to_par, r.now.to_par, k);
  golf_spot_track(c, l, ty, r.slot_was, total > lead ? total - lead : 0.0f, k > 0.0f && k < 1.0f && moved, t);
  const bool lit = moved && golf_spot_lit(t);
  const GolfCardRow &n = k < 0.5f ? r.was : r.now;
  golf_card_text(c, 0, y + l.text_y, n.text.name, lit && !worse ? kGolfGold : n.text.name_rgb, GolfCardFont::F12);
  golf_card_text_r(c, c.w, y + l.text_y, n.text.score,
                   lit && worse ? golf_card_flash_rgb(n.text.score_rgb) : n.text.score_rgb, GolfCardFont::F12);
}

// One frame, t seconds into the race. rows: at most the top three of both
// reads.
inline void golf_spotlight_draw(GolfCardCanvas &c, const GolfSpotRow *rows, size_t n, float t) {
  const bool wide = c.w >= 128;
  const GolfSpotLayout l = golf_spot_layout(wide);
  const float k = ::golf::change_progress(t);
  const GolfSpotRow *old_lead = nullptr, *lead = nullptr;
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
  // The lanes, cut off at the gold line, so the old leader comes out from
  // under the strip. The golfers going down first: one coming up passes over.
  c.clip(0, l.strip_h + 1, c.w, c.h);
  const float best = ::golf::lerp(old_lead->was.to_par, lead->now.to_par, k);
  for (int up = 0; up < 2; up++)
    for (size_t i = 0; i < n; i++) {
      const float slot = ::golf::lerp(rows[i].slot_was, rows[i].slot_now, k);
      if ((rows[i].slot_now < rows[i].slot_was) == (up == 1) && slot > 0.0f && slot < kGolfSpotBelow)
        golf_spot_lane(c, l, rows[i], slot, best, t, k);
    }
  // The leader's strip
  c.clip(0, 0, c.w, l.strip_h);
  c.rect(0, 0, c.w, l.strip_h, kGolfCardGround);
  if (old_lead != lead && k > 0.0f && k < 1.0f) {
    const int off = (int) std::lround(k * l.strip_h);
    golf_card_strip(c, old_lead->was, -off, t, wide, old_lead->was.text.score_rgb);
    golf_card_strip(c, lead->now, l.strip_h - off, t, wide, lead->now.text.score_rgb);
  } else {
    GolfCardRow r = old_lead != lead ? (k < 1.0f ? old_lead->was : lead->now) : (k < 0.5f ? lead->was : lead->now);
    const int by = lead->now.to_par - lead->was.to_par;
    if (by != 0 && golf_spot_lit(t) && (old_lead == lead || k >= 1.0f)) {
      if (by > 0)
        r.text.score_rgb = golf_card_flash_rgb(r.text.score_rgb);
      else if (old_lead == lead)  // a new leader has the glint
        r.text.name_rgb = kGolfGold;
    }
    golf_card_strip(c, r, 0, t, wide, r.text.score_rgb);
  }
  if (old_lead != lead)
    golf_card_glint(c, l.strip_h, t - (::golf::kChangeStart + ::golf::kChangeLen), lead->now.text.name_rgb);
  c.unclip();
  c.rect(0, l.strip_h, c.w, 1, kGolfGold);
}

}  // namespace espn
