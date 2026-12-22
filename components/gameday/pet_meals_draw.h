// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// Draws Fed the dog (pet_meals.h) into one RGB565 frame the size of the
// screen: a bar with the name, green once the meal it is time for was given
// and amber while it wasn't, over a row for each meal with its time. A press
// on a meal already given turns the bar red with ALREADY FED. Uses Keep
// score's text (keep_score_draw.h). Nothing here allocates. Pure, with no
// ESPHome includes, so the host tests compile it directly.
#pragma once

#include "keep_score_draw.h"
#include "pet_meals.h"

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize("Os")
#endif

namespace espn {

constexpr uint32_t kPetGreen = 0x28C860, kPetAmber = 0xFFA800, kPetRed = 0xE8202A;
constexpr uint32_t kPetBlinkMs = 1200;  // the bar right after a press

// A paw print, 11 by 10.
constexpr uint16_t kPetPaw[10] = {0x198, 0x198, 0x59A, 0x603, 0x673, 0x0F8, 0x1FC, 0x3FE, 0x3FE, 0x1DC};
inline void pet_paw(CelebFrame &f, int x, int y, uint32_t rgb) {
  for (int r = 0; r < 10; r++)
    for (int c = 0; c < 11; c++)
      if ((kPetPaw[r] >> (10 - c)) & 1)
        f.put(x + c, y + r, rgb);
}

// A check mark 9 wide and 7 tall.
inline void pet_check(CelebFrame &f, int x, int y, uint32_t rgb) {
  for (int i = 0; i < 3; i++)
    f.vline(x + i, y + 3 + i, y + 4 + i, rgb);
  for (int i = 0; i < 6; i++)
    f.vline(x + 3 + i, y + 4 - i, y + 5 - i, rgb);
}

// What the picture depends on besides the meals, in one number, never 0.
inline uint32_t pet_picture_key(const PetClock &c, const PetMeals &g, PetSay say, uint32_t since_ms) {
  const uint32_t blink = say != PetSay::NONE && since_ms < kPetBlinkMs ? 1 + (since_ms / 200) % 2 : 0;
  return 0x80000000u | (uint32_t) say << 8 | blink << 4 | (c.ok ? 1 + pet_meal_now(g.meals, c.minute) : 0);
}

inline void pet_draw(CelebFrame &f, const PetMeals &g, const PetClock &c, PetSay say, uint32_t since_ms) {
  f.clear();
  const bool tall = f.h >= 128, wide = f.w >= 128;
  const KeepFont bf = tall || f.w >= 192 ? kKeepF16 : wide ? kKeepF12 : kKeepF8;
  const int bar = tall ? 20 : wide ? 15 : 11;
  const int now = c.ok ? pet_meal_now(g.meals, c.minute) : -1;
  const bool fed = say == PetSay::FED || (now >= 0 && g.at[now] != 0);
  uint32_t rgb = say == PetSay::ALREADY ? kPetRed : fed ? kPetGreen : kPetAmber;
  if (say != PetSay::NONE && since_ms < kPetBlinkMs && (since_ms / 200) % 2 == 1)
    rgb = kKeepWhite;
  const uint32_t ink = rgb == kPetRed ? kKeepWhite : 0x000000;
  f.rect(0, 0, f.w - 1, bar - 1, rgb);
  const int ty = (bar - bf.h + 1) / 2;
  if (say == PetSay::ALREADY) {
    keep_text_mid(f, 0, f.w - 1, ty, "ALREADY FED", bf, ink);
  } else if (!wide) {
    keep_text_mid(f, 0, f.w - 1, ty, g.name, bf, ink);
  } else {
    pet_paw(f, 3, (bar - 10) / 2, ink);
    keep_text(f, 17, ty, g.name, bf, ink);
    const char *s = fed ? "FED" : c.ok ? "NOT YET" : "";
    int right = f.w - 2;
    if (fed) {
      pet_check(f, right - 9, (bar - 7) / 2, ink);
      right -= 12;
    }
    // The bar's color says it as well, where a long name leaves no room.
    if (right - keep_text_w(s, bf) > 17 + keep_text_w(g.name, bf) + 1)
      keep_text(f, right - keep_text_w(s, bf), ty, s, bf, ink);
  }

  if (!c.ok) {
    const KeepFont tf = wide ? kKeepF12 : kKeepF8;
    const int mid = bar + (f.h - bar) / 2;
    keep_text_mid(f, 0, f.w - 1, mid - tf.h - 1, "Waiting for", tf, kKeepGrey);
    keep_text_mid(f, 0, f.w - 1, mid + 1, "the time", tf, kKeepGrey);
    return;
  }

  // Each meal's row: its name over its time where there is room, else beside it.
  const int row = (f.h - bar) / g.meals;
  const bool stacked = tall || !wide || g.meals == 1;
  KeepFont lf = kKeepF8, vf = kKeepF8;
  int scale = 1;
  if (tall) {
    lf = g.meals < 3 ? kKeepF16 : kKeepF8;
    vf = kKeepF12;
    scale = 2;
  } else if (!wide) {
    vf = g.meals < 3 ? kKeepF16 : kKeepF8;
  } else if (g.meals == 1) {
    lf = vf = kKeepF12;
    scale = 2;
  } else if (f.w >= 256) {
    lf = kKeepF16;
    vf = g.meals < 3 ? kKeepF12 : kKeepF16;
    scale = g.meals < 3 ? 2 : 1;
  } else {
    lf = f.w >= 192 && g.meals < 3 ? kKeepF16 : kKeepF12;
    vf = g.meals < 3 ? kKeepF16 : kKeepF12;
  }
  for (int i = 0; i < g.meals; i++) {
    const int y = bar + i * row;
    if (i > 0)
      f.hline(0, f.w - 1, y, kKeepDim);
    char label[12], value[12];
    size_t n = 0;
    for (const char *p = pet_meal_name(g.meals, i); *p != '\0' && n + 1 < sizeof(label); p++)
      label[n++] = *p >= 'a' && *p <= 'z' ? (char) (*p - 'a' + 'A') : *p;
    label[n] = '\0';
    uint32_t vc = kKeepWhite;
    if (g.at[i] != 0) {
      pet_time(value, sizeof(value), g.at[i] - 1);
    } else {
      snprintf(value, sizeof(value), i == now ? "not yet" : i > now ? "later" : "--");
      vc = i == now ? kPetAmber : kKeepGrey;
    }
    const uint32_t lc = i == now ? kKeepWhite : kKeepGrey;
    if (stacked) {
      const int top = y + (row - lf.h - vf.h * scale + 1) / 2;
      keep_text(f, (f.w + 1 - keep_text_w(label, lf)) / 2, top, label, lf, lc);
      keep_text(f, (f.w + scale - keep_text_w(value, vf, scale)) / 2, top + lf.h, value, vf, vc, scale);
    } else {
      keep_text(f, 4, y + (row - lf.h + 1) / 2, label, lf, lc);
      keep_text(f, f.w - 3 - keep_text_w(value, vf, scale), y + (row - vf.h * scale + 1) / 2, value, vf, vc, scale);
    }
  }
}

}  // namespace espn

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif
