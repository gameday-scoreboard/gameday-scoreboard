// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
//
// The setup screen's drawing (walk.h): while a phone's setup walkthrough is
// open (/gameday/set walk=1) the panel answers each choice here, over
// whatever is on. A heading in gold with a rule under it, and below it:
// - before any answer, a line saying the choices show here;
// - each team added or taken off, the favorites as a row of logos, the
//   newest underlined, with its name under the row;
// - the brightness slider moving, the level as a number and a white bar,
//   back 3 s after the last move.
// What's this panel for steps it aside, so the real screen shows. It is on
// LVGL's top layer, so no page changes and nothing under it has to come
// back; the Display light still decides whether anything lights up.
//
// Drawn here rather than as YAML widgets and a script: every widget id,
// script and action in YAML is an object in static internal RAM, and its
// budget had 16 bytes left. These objects are made at the first draw.
#include "gameday.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace esphome::gameday {

namespace {

constexpr uint32_t kGold = 0xFFB000, kGoldDim = 0x664600, kGrey = 0x909090, kGreen = 0x30D050;

lv_obj_t *walk_rect(lv_obj_t *parent, uint32_t color) {
  lv_obj_t *o = lv_obj_create(parent);
  lv_obj_remove_style_all(o);
  lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(o, lv_color_hex(color), 0);
  lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
  return o;
}

lv_obj_t *walk_label(lv_obj_t *parent, const lv_font_t *font, uint32_t color) {
  lv_obj_t *l = lv_label_create(parent);
  lv_label_set_long_mode(l, LV_LABEL_LONG_CLIP);
  lv_label_set_text_static(l, "");
  lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_style_text_font(l, font, 0);
  lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
  return l;
}

void walk_src(lv_obj_t *img, image::Image *image) { lv_image_set_src(img, image->get_lv_image_dsc()); }

}  // namespace

void GamedayComponent::walk_draw(bool logo, const lv_font_t *small, const lv_font_t *mid, const lv_font_t *big,
                                 image::Image *blank, bool qc) {
  WalkScreen &w = this->walk_;
  const ::espn::WalkView view = w.walk.view;
  // Not over the QC screen, which a technician is reading.
  const bool show = ::espn::walk_shown(w.walk) && !qc;
  const bool teams = show && view == ::espn::WalkView::TEAMS && w.n > 0;
  // A logo came: only the row waits on one.
  if (logo && !teams)
    return;
  if (w.box == nullptr) {
    if (!show)
      return;  // never drawn, nothing to hide
    w.box = walk_rect(lv_layer_top(), 0x000000);
    lv_obj_add_flag(w.box, LV_OBJ_FLAG_HIDDEN);
    w.head = walk_label(w.box, small, kGold);
    w.rule = walk_rect(w.box, kGoldDim);
    w.body = walk_label(w.box, small, kGrey);
    // The brightness bar: grey track, white fill from the left.
    w.bar_bg = walk_rect(w.box, 0x303030);
    w.bar = walk_rect(w.bar_bg, 0xFFFFFF);
    // The gold line under the team just added.
    w.mark = walk_rect(w.box, kGold);
    w.line = walk_label(w.box, small, kGrey);
  }
  // Not drawn, the row's logos let go of their images, so none points at one
  // the cache drops.
  if (!teams)
    for (lv_obj_t *img : w.imgs)
      if (img != nullptr) {
        walk_src(img, blank);
        lv_obj_add_flag(img, LV_OBJ_FLAG_HIDDEN);
      }
  if (!show) {
    lv_obj_add_flag(w.box, LV_OBJ_FLAG_HIDDEN);
    return;
  }
  const int32_t W = lv_display_get_horizontal_resolution(lv_display_get_default());
  const bool wide = W >= 128;
  const bool bright = view == ::espn::WalkView::BRIGHT;
  lv_obj_set_size(w.box, W, 64);
  lv_obj_set_pos(w.head, 0, 0);
  lv_obj_set_width(w.head, W);
  lv_obj_set_pos(w.rule, 4, 10);
  lv_obj_set_size(w.rule, W - 8, 1);
  lv_obj_set_x(w.body, 1);
  lv_obj_set_width(w.body, W - 2);
  lv_obj_set_pos(w.line, 0, 55);
  lv_obj_set_width(w.line, W);
  lv_label_set_text_static(w.head, bright                                ? (wide ? "BRIGHTNESS" : "BRIGHT")
                                   : view == ::espn::WalkView::TEAMS ? (wide ? "YOUR TEAMS" : "TEAMS")
                                                                     : (wide ? "SETTING UP" : "SETUP"));
  if (bright)
    lv_obj_remove_flag(w.bar_bg, LV_OBJ_FLAG_HIDDEN);
  else
    lv_obj_add_flag(w.bar_bg, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(w.mark, LV_OBJ_FLAG_HIDDEN);
  lv_obj_set_style_text_color(w.line, lv_color_hex(kGrey), 0);
  lv_label_set_text_static(w.line, "");
  lv_obj_set_style_text_color(w.body, lv_color_hex(kGrey), 0);
  lv_obj_set_style_text_font(w.body, small, 0);
  char text[48];
  if (bright) {
    // The level and a bar, as the phone's slider says it.
    const int pct = ::espn::walk_bright_pct(this->display_level());
    snprintf(text, sizeof(text), "%d%%", pct);
    lv_obj_set_style_text_color(w.body, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_text_font(w.body, wide ? big : mid, 0);
    lv_label_set_text(w.body, text);
    lv_obj_set_y(w.body, wide ? 12 : 16);
    const int32_t bx = wide ? 16 : 4, bw = W - 2 * bx, by = wide ? 46 : 38;
    lv_obj_set_pos(w.bar_bg, bx, by);
    lv_obj_set_size(w.bar_bg, bw, 6);
    lv_obj_set_pos(w.bar, 0, 0);
    lv_obj_set_size(w.bar, pct == 0 ? 1 : bw * pct / 100, 6);
    lv_label_set_text_static(w.line, wide ? "slide on your phone" : "slide");
  } else if (teams) {
    lv_label_set_text_static(w.body, "");
    const int n = w.n;
    // The area under the rule, less three rows for the underline.
    const int32_t top = 12, H = 40;
    const ::espn::WalkGrid g = ::espn::walk_grid(n, W - 2, H - 3);
    const int shown = n - g.first;
    const int32_t grid_h = g.rows * g.size + (g.rows - 1) * ::espn::kWalkLogoGap;
    const int32_t y0 = top + (H - 3 - grid_h) / 2;
    for (int k = 0; k < FAV_MAX; k++) {
      if (w.imgs[k] == nullptr) {
        w.imgs[k] = lv_image_create(w.box);
        lv_image_set_pivot(w.imgs[k], 0, 0);
      }
      lv_obj_t *img = w.imgs[k];
      if (k >= shown) {
        walk_src(img, blank);
        lv_obj_add_flag(img, LV_OBJ_FLAG_HIDDEN);
        continue;
      }
      const int i = g.first + k;
      const int row = k / g.per_row, col = k % g.per_row;
      // Each row centered, the last one too when it is shorter.
      const int in_row = std::min(g.per_row, shown - row * g.per_row);
      const int32_t row_w = in_row * g.size + (in_row - 1) * ::espn::kWalkLogoGap;
      const int32_t x = (W - row_w) / 2 + col * (g.size + ::espn::kWalkLogoGap);
      const int32_t y = y0 + row * (g.size + ::espn::kWalkLogoGap);
      image::Image *got = this->logos_.get(w.urls[i]);  // nullptr while it downloads: logo_ready redraws
      walk_src(img, got != nullptr ? got : blank);
      lv_image_set_scale(img, g.size * 256 / ::espn::kWalkLogo);
      lv_obj_set_pos(img, x, y);
      lv_obj_remove_flag(img, LV_OBJ_FLAG_HIDDEN);
      if (i == w.newest) {
        lv_obj_set_pos(w.mark, x, y + g.size + 1);
        lv_obj_set_size(w.mark, g.size, 1);
        lv_obj_remove_flag(w.mark, LV_OBJ_FLAG_HIDDEN);
      }
    }
    if (w.changed != nullptr) {
      // "FC Dallas added" on a wide board, "+FC Dallas" on 64; the name
      // without its city when the whole one doesn't fit.
      for (int pass = 0; pass < 2; pass++) {
        const char *nm = w.changed;
        if (pass == 1 && strchr(nm, ' ') != nullptr)
          nm = strchr(nm, ' ') + 1;
        if (wide)
          snprintf(text, sizeof(text), "%s %s", nm, w.added ? "added" : "taken off");
        else
          snprintf(text, sizeof(text), "%s%s", w.added ? "+" : "-", nm);
        lv_point_t sz{};
        lv_text_get_size(&sz, text, small, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
        if (sz.x <= W + 1)
          break;
      }
      lv_obj_set_style_text_color(w.line, lv_color_hex(w.added ? kGreen : kGrey), 0);
      lv_label_set_text(w.line, text);
    }
  } else {
    // No answer yet, or a row with every team taken off.
    const bool none = view == ::espn::WalkView::TEAMS;
    lv_label_set_text_static(w.body, none ? "No teams yet" : "Your choices\nshow up here");
    lv_obj_set_y(w.body, none ? 28 : 24);
  }
  if (lv_obj_has_flag(w.box, LV_OBJ_FLAG_HIDDEN)) {
    lv_obj_move_foreground(w.box);
    lv_obj_remove_flag(w.box, LV_OBJ_FLAG_HIDDEN);
  }
}

}  // namespace esphome::gameday
