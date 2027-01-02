// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The Clock page's looks, and the one call that draws whichever is picked
// (firmware/pages/clock_big.yaml).
// Pure, with no ESPHome includes, so the host tests compile it directly.
#pragma once

#include "clock_bulbs.h"
#include "clock_dials.h"
#include "clock_digital.h"
#include "clock_flip.h"
#include "clock_look.h"
#include "clock_nixie.h"
#include "clock_sky.h"

namespace espn {

// Draws the look into f and says how many milliseconds until it wants the
// next frame. f keeps its picture between frames.
inline uint32_t clk_draw(ClkFrame &f, ClkKeep &k, uint8_t look, const ClkNow &t) {
  if (k.look != look) {
    k.look = look;
    k.fresh = true;
  }
  // The weather arriving, changing or going moves words on every look and
  // the size of one's tubes: each draws itself again from nothing, as when it
  // comes up, so none keeps a part of the old layout.
  if (k.wx_key != t.wx_key()) {
    k.wx_key = t.wx_key();
    k.fresh = true;
  }
  if (k.fresh)
    k.back_key = -1;
  uint32_t next = 1000;
  switch ((ClkLook) look) {
    case ClkLook::DIGITAL:
      next = clk_digital(f, k, t);
      break;
    case ClkLook::NIXIE:
      next = clk_nixie(f, k, t);
      break;
    case ClkLook::WALL:
      next = clk_analog(f, k, t, false);
      break;
    case ClkLook::NIGHT:
      next = clk_analog(f, k, t, true);
      break;
    case ClkLook::FLIP:
      next = clk_flip(f, k, t);
      break;
    case ClkLook::BULBS:
      next = clk_bulbs(f, k, t);
      break;
    case ClkLook::SKY:
      next = clk_sky(f, k, t);
      break;
  }
  k.fresh = false;
  return next;
}

}  // namespace espn
