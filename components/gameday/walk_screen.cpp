// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
//
// The setup screen's drawing (walk.h): while a phone's setup walkthrough is
// open (/gameday/set walk=1) the panel answers each choice here, over
// whatever is on. A heading in gold with a rule under it, and below it:
// - before any answer, a line saying the choices show here;
// - Where is this scoreboard?: "This panel is" and the name under it;
// - Where's home: the town, its weather and how many home teams setup offers,
//   or with a phone's Use my location the home teams' logos, dim, offered
//   until the owner adds them, then sliding into the row;
// - each team added or taken off, the favorites as a row of logos, the
//   newest underlined, with its name under the row;
// - the brightness slider moving, the level as a number and a white bar,
//   back 3 s after the last move;
// - Between games picked as Nothing, dark until a game: that, and the next
//   game's logo and start.
// Without the heading:
// - each Celebrations tap, a sample: the show a score of the first team
//   plays, from the same plan and the same player as the board's, or "No
//   celebrations";
// - You're all set: ALL SET over every team's logo and confetti, then the
//   next game, or dark until it.
// What's this panel for steps it aside, so the real screen shows. It is on
// LVGL's top layer, so no page changes and nothing under it has to come
// back; the Display light still decides whether anything lights up.
//
// Drawn here rather than as YAML widgets and a script: every widget id,
// script and action in YAML is an object in static internal RAM, and its
// budget had 16 bytes left. These objects are made at the first draw, the
// show's canvas buffer in PSRAM.
#include "gameday.h"

#include <esp_heap_caps.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace esphome::gameday {

namespace {

constexpr uint32_t kGold = 0xFFB000, kGoldDim = 0x664600, kGrey = 0x909090, kGreen = 0x30D050;
constexpr uint32_t kRuleGrey = 0x505050, kSky = 0x3CC8E6;
constexpr int32_t kCanvasW = 128, kCanvasH = 64;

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

void walk_hide(lv_obj_t *o, bool hide) {
  if (hide)
    lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
  else
    lv_obj_remove_flag(o, LV_OBJ_FLAG_HIDDEN);
}

// The k-th logo of the row or the offer, made at its first use.
lv_obj_t *walk_img(lv_obj_t *box, std::array<lv_obj_t *, FAV_MAX> &imgs, int k) {
  if (imgs[k] == nullptr) {
    imgs[k] = lv_image_create(box);
    lv_image_set_pivot(imgs[k], 0, 0);
  }
  return imgs[k];
}

// A logo dimmed toward black by opa: an offered team not added yet.
constexpr lv_opa_t kOfferDim = 166;
void walk_dim(lv_obj_t *img, lv_opa_t opa) {
  lv_obj_set_style_image_recolor(img, lv_color_hex(0x000000), 0);
  lv_obj_set_style_image_recolor_opa(img, opa, 0);
}

int32_t walk_text_w(const char *text, const lv_font_t *font) {
  lv_point_t sz{};
  lv_text_get_size(&sz, text, font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
  return sz.x;
}

}  // namespace

void GamedayComponent::walk_draw(bool logo, const lv_font_t *small, const lv_font_t *f12, const lv_font_t *mid,
                                 const lv_font_t *big, image::Image *blank, bool qc) {
  using ::espn::WalkView;
  WalkScreen &w = this->walk_;
  const WalkView view = w.walk.view;
  // Not over the QC screen, which a technician is reading.
  const bool show = ::espn::walk_shown(w.walk) && !qc;
  // The row of logos: each team added, and You're all set's.
  const bool grid = show && (view == WalkView::TEAMS || view == WalkView::ALLSET) && w.n > 0;
  // Where's home's offer: the home teams Use my location found, dim.
  const bool offer = show && view == WalkView::HOME && w.offer_n > 0;
  // One logo: the next game's team.
  const bool one = show && (view == WalkView::DARK || view == WalkView::NEXT) && w.next >= 0 && w.next < w.n;
  // A show on the canvas: a celebration's sample, or You're all set's confetti.
  const bool fx = show && (view == WalkView::SAMPLE || view == WalkView::ALLSET) && ::espn::celeb_animated(w.plan.kind);
  // A logo came: only the views with logos wait on one.
  if (logo && !grid && !one && !offer)
    return;
  if (w.box == nullptr) {
    if (!show)
      return;  // never drawn, nothing to hide
    w.box = walk_rect(lv_layer_top(), 0x000000);
    lv_obj_add_flag(w.box, LV_OBJ_FLAG_HIDDEN);
    // The show's canvas first, so everything else is drawn over it.
    w.canvas = lv_canvas_create(w.box);
    w.px = (uint16_t *) heap_caps_calloc(kCanvasW * kCanvasH, sizeof(uint16_t), MALLOC_CAP_SPIRAM);
    if (w.px != nullptr)
      lv_canvas_set_buffer(w.canvas, w.px, kCanvasW, kCanvasH, LV_COLOR_FORMAT_RGB565);
    lv_obj_add_flag(w.canvas, LV_OBJ_FLAG_HIDDEN);
    w.head = walk_label(w.box, small, kGold);
    w.rule = walk_rect(w.box, kGoldDim);
    w.body = walk_label(w.box, small, kGrey);
    // The brightness bar: grey track, white fill from the left.
    w.bar_bg = walk_rect(w.box, 0x303030);
    w.bar = walk_rect(w.bar_bg, 0xFFFFFF);
    // The gold line under the team just added.
    w.mark = walk_rect(w.box, kGold);
    w.line = walk_label(w.box, small, kGrey);
    // The big words (a show's, ALL SET, dark until a game), the next game's
    // logo and its start.
    w.words = walk_label(w.box, mid, 0xFFFFFF);
    lv_obj_set_style_text_line_space(w.words, 2, 0);
    w.one = lv_image_create(w.box);
    lv_image_set_pivot(w.one, 0, 0);
    w.when = walk_label(w.box, small, kGrey);
    lv_obj_set_style_text_align(w.when, LV_TEXT_ALIGN_LEFT, 0);
  }
  // Not drawn, the logos let go of their images, so none points at one the
  // cache drops.
  if (!grid && !offer)
    for (lv_obj_t *img : w.imgs)
      if (img != nullptr) {
        walk_src(img, blank);
        lv_obj_add_flag(img, LV_OBJ_FLAG_HIDDEN);
      }
  if (!one) {
    walk_src(w.one, blank);
    lv_obj_add_flag(w.one, LV_OBJ_FLAG_HIDDEN);
  }
  // A show not up any more stops; the same one isn't started over by a redraw.
  if (!fx) {
    celebration_player().stop_on(w.canvas);
    lv_obj_add_flag(w.canvas, LV_OBJ_FLAG_HIDDEN);
    w.started = 0;
  }
  if (!show) {
    lv_obj_add_flag(w.box, LV_OBJ_FLAG_HIDDEN);
    return;
  }
  const int32_t W = lv_display_get_horizontal_resolution(lv_display_get_default());
  const bool wide = W >= 128;
  const bool bright = view == WalkView::BRIGHT;
  // The heading and its rule: the answers to a choice. The sample and You're
  // all set fill the screen themselves.
  const bool headed = view == WalkView::START || view == WalkView::TEAMS || bright || view == WalkView::DARK ||
                      view == WalkView::NAME || view == WalkView::HOME;
  lv_obj_set_size(w.box, W, 64);
  lv_obj_set_style_bg_color(w.box, lv_color_hex(0x000000), 0);
  lv_obj_set_pos(w.head, 0, 0);
  lv_obj_set_width(w.head, W);
  lv_obj_set_pos(w.rule, 4, 10);
  lv_obj_set_size(w.rule, W - 8, 1);
  lv_obj_set_style_bg_color(w.rule, lv_color_hex(kGoldDim), 0);
  walk_hide(w.head, !headed);
  walk_hide(w.rule, !headed);
  lv_obj_set_x(w.body, 1);
  lv_obj_set_width(w.body, W - 2);
  lv_obj_set_style_text_align(w.body, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_pos(w.line, 0, 55);
  lv_obj_set_width(w.line, W);
  lv_label_set_text_static(w.head, bright                    ? (wide ? "BRIGHTNESS" : "BRIGHT")
                                   : view == WalkView::TEAMS ? (wide ? "YOUR TEAMS" : "TEAMS")
                                   : view == WalkView::DARK  ? (wide ? "BETWEEN GAMES" : "BETWEEN")
                                                             : (wide ? "SETTING UP" : "SETUP"));
  walk_hide(w.bar_bg, !bright);
  lv_obj_add_flag(w.mark, LV_OBJ_FLAG_HIDDEN);
  lv_obj_set_style_text_color(w.line, lv_color_hex(kGrey), 0);
  lv_label_set_text_static(w.line, "");
  lv_obj_set_style_text_color(w.body, lv_color_hex(kGrey), 0);
  lv_obj_set_style_text_font(w.body, small, 0);
  lv_label_set_text_static(w.body, "");
  lv_label_set_text_static(w.words, "");
  lv_obj_set_width(w.words, W);
  lv_obj_set_style_text_line_space(w.words, view == WalkView::NAME || view == WalkView::HOME ? 1 : 2, 0);
  lv_obj_set_style_text_line_space(w.body, 0, 0);
  lv_obj_set_style_text_color(w.when, lv_color_hex(kGrey), 0);
  lv_label_set_text_static(w.when, "");
  lv_obj_set_style_text_align(w.when, LV_TEXT_ALIGN_LEFT, 0);
  char text[48];
  // The next game's start, "Sun 3:25 PM", for DARK and NEXT.
  char when[32] = "";
  if (one && this->clock_set_()) {
    const int64_t at = w.tbd ? ::espn::tbd_day_epoch(w.kick) : w.kick;
    const struct tm kick = ESPTime::from_epoch_local((time_t) at).to_c_tm();
    const struct tm now = this->time_->now().to_c_tm();
    ::espn::kickoff_label(when, sizeof(when), kick, now, w.tbd);
  }
  // The next game's logo at size px, from x, y.
  auto put_one = [&](int32_t size, int32_t x, int32_t y) {
    image::Image *got = this->logos_.get(w.urls[w.next]);  // nullptr while it downloads: logo_ready redraws
    walk_src(w.one, got != nullptr ? got : blank);
    lv_image_set_scale(w.one, size * 256 / ::espn::kWalkLogo);
    lv_obj_set_pos(w.one, x, y);
    lv_obj_remove_flag(w.one, LV_OBJ_FLAG_HIDDEN);
  };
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
  } else if (view == WalkView::NAME) {
    // Where is this scoreboard?: "This panel is" in grey, the name under it
    // in the biggest letters that fit (walk.h walk_name).
    char name[48];
    const ::espn::WalkName nm = ::espn::walk_name(this->nick_.c_str(), W, name, sizeof(name));
    if (nm.lead) {
      lv_label_set_text_static(w.body, wide ? "This panel is" : "This is");
      lv_obj_set_y(w.body, nm.lead_y);
    }
    lv_obj_set_style_text_font(w.words, nm.fit.px >= 16 ? mid : nm.fit.px >= 12 ? f12 : small, 0);
    lv_obj_set_style_text_color(w.words, lv_color_hex(0xFFFFFF), 0);
    lv_label_set_text(w.words, name);
    lv_obj_set_y(w.words, nm.name_y);
  } else if (view == WalkView::HOME) {
    this->walk_home_draw_(wide, W, small, f12, mid, blank);
  } else if (view == WalkView::SAMPLE) {
    // What a score of the first team plays, where the board puts its words.
    const ::espn::CelebPlan &p = w.plan;
    if (p.kind == ::espn::CelebKind::NONE) {
      lv_obj_set_style_text_font(w.words, wide ? f12 : small, 0);
      lv_obj_set_style_text_color(w.words, lv_color_hex(kGrey), 0);
      lv_label_set_text_static(w.words, wide ? "No celebrations" : "No\ncelebrations");
      lv_obj_set_y(w.words, wide ? 26 : 23);
    } else {
      const ::espn::CelebTextPlace place = ::espn::celeb_text_place(p.kind, W, 64);
      lv_obj_set_style_text_font(w.words, place.font == 16 ? mid : place.font == 12 ? f12 : small, 0);
      lv_obj_set_style_text_color(w.words, lv_color_hex(::espn::celeb_words_rgb(p.kind, p.color)), 0);
      lv_label_set_text(w.words, p.text.c_str());
      lv_obj_set_y(w.words, place.y);
      // A quick flash: the team's color, solid.
      if (!::espn::celeb_animated(p.kind))
        lv_obj_set_style_bg_color(w.box, lv_color_hex(p.color), 0);
    }
  } else if (grid) {
    const int n = w.n;
    // TEAMS: the area under the rule, less three rows for the underline.
    // ALLSET: under the words.
    const bool all = view == WalkView::ALLSET;
    const int32_t top = all ? 19 : 12, H = all ? 44 : 40, under = all ? 0 : 3;
    const ::espn::WalkGrid g = ::espn::walk_grid(n, W - 2, H - under);
    const int shown = n - g.first;
    // Offered teams just added come from their places in the offer, lighting
    // up as they go; the gold line waits for them to land.
    const bool sliding = !all && w.slide_ms != 0;
    const uint32_t t = sliding ? millis() - w.slide_ms : ::espn::kWalkSlideMs;
    char town_out[8], wx_out[8];  // only the layout is wanted
    const ::espn::WalkOffer o = ::espn::walk_offer("", "", W, town_out, sizeof(town_out), wx_out, sizeof(wx_out));
    const ::espn::WalkGrid og = ::espn::walk_offer_grid(w.offer_n, W, o);
    for (int k = 0; k < FAV_MAX; k++) {
      lv_obj_t *img = walk_img(w.box, w.imgs, k);
      if (k >= shown) {
        walk_src(img, blank);
        lv_obj_add_flag(img, LV_OBJ_FLAG_HIDDEN);
        continue;
      }
      const int i = g.first + k;
      const ::espn::WalkAt at = ::espn::walk_grid_at(g, k, shown, W, top, H - under);
      int32_t x = at.x, y = at.y, size = g.size;
      lv_opa_t dim = 0;
      for (int j = 0; sliding && j < w.offer_n; j++) {
        if (!(w.offer[j] == w.teams[i]))
          continue;
        const ::espn::WalkAt from = ::espn::walk_grid_at(og, j, w.offer_n, W, o.logo_y, o.logo_h);
        x = ::espn::walk_slide(from.x, at.x, t);
        y = ::espn::walk_slide(from.y, at.y, t);
        size = ::espn::walk_slide(og.size, g.size, t);
        dim = (lv_opa_t) ::espn::walk_slide(kOfferDim, 0, t);
        break;
      }
      image::Image *got = this->logos_.get(w.urls[i]);  // nullptr while it downloads: logo_ready redraws
      walk_src(img, got != nullptr ? got : blank);
      lv_image_set_scale(img, size * 256 / ::espn::kWalkLogo);
      lv_obj_set_pos(img, x, y);
      walk_dim(img, dim);
      lv_obj_remove_flag(img, LV_OBJ_FLAG_HIDDEN);
      if (!all && i == w.newest && t >= ::espn::kWalkSlideMs) {
        lv_obj_set_pos(w.mark, at.x, at.y + g.size + 1);
        lv_obj_set_size(w.mark, g.size, 1);
        lv_obj_remove_flag(w.mark, LV_OBJ_FLAG_HIDDEN);
      }
    }
    if (all) {
      lv_obj_set_style_text_font(w.words, mid, 0);
      lv_obj_set_style_text_color(w.words, lv_color_hex(0xFFFFFF), 0);
      lv_label_set_text_static(w.words, "ALL SET");
      lv_obj_set_y(w.words, 1);
    } else if (w.added_n > 1) {
      // Several at once (Add all): "5 teams added", "+5 teams" on 64.
      ::espn::walk_added_n(w.added_n, W, text, sizeof(text));
      lv_obj_set_style_text_color(w.line, lv_color_hex(kGreen), 0);
      lv_label_set_text(w.line, text);
    } else if (w.changed != nullptr) {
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
        if (walk_text_w(text, small) <= W + 1)
          break;
      }
      lv_obj_set_style_text_color(w.line, lv_color_hex(w.added ? kGreen : kGrey), 0);
      lv_label_set_text(w.line, text);
    }
  } else if (view == WalkView::ALLSET) {
    // You're all set with no team: the words alone.
    lv_obj_set_style_text_font(w.words, mid, 0);
    lv_obj_set_style_text_color(w.words, lv_color_hex(0xFFFFFF), 0);
    lv_label_set_text_static(w.words, "ALL SET");
    lv_obj_set_y(w.words, 24);
  } else if (view == WalkView::DARK) {
    // Nothing, dark until a game: what the panel will do, and when it wakes.
    lv_obj_set_style_text_font(w.words, wide ? mid : f12, 0);
    lv_obj_set_style_text_color(w.words, lv_color_hex(0xFFFFFF), 0);
    lv_label_set_text_static(w.words, wide ? "Dark until\nyour next game" : "Dark until\nnext game");
    lv_obj_set_y(w.words, 13);
    if (one) {
      // The logo, 16 px, and the start beside it, centered together; on 64
      // a start too wide for one line takes two.
      const lv_font_t *font = wide ? f12 : small;
      lv_obj_set_style_text_font(w.when, font, 0);
      int32_t tw = walk_text_w(when, font);
      if (!wide && tw > W - 19) {
        char *sp = strchr(when, ' ');
        if (sp != nullptr)
          *sp = '\n';
        tw = walk_text_w(when, font);
      }
      lv_label_set_text(w.when, when);
      lv_obj_set_width(w.when, tw + 1);
      const int32_t x0 = std::max<int32_t>(0, (W - (16 + 3 + tw)) / 2);
      put_one(16, x0, wide ? 47 : 46);
      lv_obj_set_pos(w.when, x0 + 19, wide ? 49 : (strchr(when, '\n') != nullptr ? 45 : 50));
    }
  } else if (view == WalkView::NEXT) {
    // Then the next game: YOU'RE ALL SET over a rule, the team's logo, the
    // other side and the start.
    lv_obj_set_style_text_font(w.words, mid, 0);
    lv_obj_set_style_text_color(w.words, lv_color_hex(0xFFFFFF), 0);
    lv_label_set_text_static(w.words, wide ? "YOU'RE ALL SET" : "ALL SET");
    lv_obj_set_y(w.words, 0);
    lv_obj_set_pos(w.rule, 4, 17);
    lv_obj_set_style_bg_color(w.rule, lv_color_hex(kRuleGrey), 0);
    lv_obj_remove_flag(w.rule, LV_OBJ_FLAG_HIDDEN);
    // "Next: vs PHI" (at home), "Next: at PHI" (away), "Next: PHI" when the
    // team endpoint didn't say; on 64 without "Next: ".
    const char *vs = w.home == 1 ? "vs " : w.home == 0 ? "at " : "";
    if (w.opp[0] == 0)
      snprintf(text, sizeof(text), "%s", wide ? "Next game" : "Next");
    else
      snprintf(text, sizeof(text), "%s%s%s", wide ? "Next: " : "", vs, w.opp);
    lv_obj_set_style_text_color(w.body, lv_color_hex(0xFFFFFF), 0);
    lv_label_set_text(w.body, text);
    lv_label_set_text(w.when, when);
    if (wide) {
      if (one)
        put_one(32, 6, 23);
      lv_obj_set_style_text_font(w.body, f12, 0);
      lv_obj_set_style_text_align(w.body, LV_TEXT_ALIGN_LEFT, 0);
      lv_obj_set_pos(w.body, 44, 25);
      lv_obj_set_width(w.body, W - 44);
      lv_obj_set_style_text_font(w.when, f12, 0);
      lv_obj_set_pos(w.when, 44, 42);
      lv_obj_set_width(w.when, W - 44);
    } else {
      if (one)
        put_one(24, (W - 24) / 2, 20);
      lv_obj_set_y(w.body, 45);
      lv_obj_set_style_text_font(w.when, small, 0);
      lv_obj_set_style_text_align(w.when, LV_TEXT_ALIGN_CENTER, 0);
      lv_obj_set_pos(w.when, 0, 55);
      lv_obj_set_width(w.when, W);
    }
    if (!one)
      lv_label_set_text_static(w.when, "");
  } else {
    // No answer yet, or a row with every team taken off.
    const bool none = view == WalkView::TEAMS;
    lv_label_set_text_static(w.body, none ? "No teams yet" : "Your choices\nshow up here");
    lv_obj_set_y(w.body, none ? 28 : 24);
  }
  // The show starts once a view: a logo coming in redraws, and mustn't
  // start it over.
  if (fx && w.px != nullptr && w.started != w.walk.view_ms + 1) {
    w.started = w.walk.view_ms + 1;
    lv_obj_set_size(w.canvas, kCanvasW, kCanvasH);
    lv_obj_set_pos(w.canvas, 0, 0);
    lv_obj_remove_flag(w.canvas, LV_OBJ_FLAG_HIDDEN);
    celebration_player().start(w.canvas, w.plan);
  }
  if (lv_obj_has_flag(w.box, LV_OBJ_FLAG_HIDDEN)) {
    lv_obj_move_foreground(w.box);
    lv_obj_remove_flag(w.box, LV_OBJ_FLAG_HIDDEN);
  }
}

// Where's home: the town big, its weather, and the home teams setup's Add all
// offers (walk.h walk_home). The town as the owner typed it, unless that has
// no letters (a ZIP code): then the place the lookup found. 64x64 drops what
// follows the first comma ("Coppell, TX" is "Coppell").
void GamedayComponent::walk_home_draw_(bool wide, int32_t W, const lv_font_t *small, const lv_font_t *f12,
                                       const lv_font_t *mid, image::Image *blank) {
  WalkScreen &w = this->walk_;
  const char *typed = this->wx_.town;
  bool letters = false;
  for (const char *c = typed; *c != 0 && !letters; c++)
    letters = (*c >= 'A' && *c <= 'Z') || (*c >= 'a' && *c <= 'z') || ((unsigned char) *c & 0x80) != 0;
  const char *src = letters || !this->wx_place_known_() ? typed : this->wx_.place;
  char town[48];
  snprintf(town, sizeof(town), "%s", src);
  if (!wide) {
    char *comma = strchr(town, ',');
    if (comma != nullptr)
      *comma = 0;
  }
  // The weather as it is now, "54° Cloudy", or what the panel is doing about it.
  char wx[48];
  uint32_t wx_rgb = kSky;
  if (this->wx_forecast_.valid) {
    const int t = ::espn::wx_deg(this->wx_forecast_.t10, this->wx_fahrenheit_());
    snprintf(wx, sizeof(wx), "%d\xC2\xB0 %s", t, ::espn::wx_words(this->wx_forecast_.code, wide));
  } else {
    wx_rgb = kGrey;
    const bool not_found = this->wx_lookup_status_ == 200 && !this->wx_place_known_();
    snprintf(wx, sizeof(wx), "%s", not_found ? (wide ? "Town not found" : "Not found") : "Looking it up");
  }
  char town_out[56], wx_out[56];
  if (w.offer_n > 0) {
    // Use my location's offer: the town on one line, the home teams' logos
    // dim under it, the weather, and the phone's question.
    const ::espn::WalkOffer o = ::espn::walk_offer(town, wx, W, town_out, sizeof(town_out), wx_out, sizeof(wx_out));
    lv_obj_set_style_text_font(w.words, o.town.px >= 12 ? f12 : small, 0);
    lv_obj_set_style_text_color(w.words, lv_color_hex(0xFFFFFF), 0);
    lv_label_set_text(w.words, town_out);
    lv_obj_set_y(w.words, o.town_y);
    const ::espn::WalkGrid g = ::espn::walk_offer_grid(w.offer_n, W, o);
    for (int k = 0; k < FAV_MAX; k++) {
      lv_obj_t *img = walk_img(w.box, w.imgs, k);
      if (k >= w.offer_n) {
        walk_src(img, blank);
        lv_obj_add_flag(img, LV_OBJ_FLAG_HIDDEN);
        continue;
      }
      const ::espn::WalkAt at = ::espn::walk_grid_at(g, k, w.offer_n, W, o.logo_y, o.logo_h);
      image::Image *got = this->logos_.get(w.offer_urls[k]);  // nullptr while it downloads: logo_ready redraws
      walk_src(img, got != nullptr ? got : blank);
      lv_image_set_scale(img, g.size * 256 / ::espn::kWalkLogo);
      lv_obj_set_pos(img, at.x, at.y);
      walk_dim(img, kOfferDim);
      lv_obj_remove_flag(img, LV_OBJ_FLAG_HIDDEN);
    }
    lv_obj_set_style_text_color(w.body, lv_color_hex(wx_rgb), 0);
    lv_label_set_text(w.body, wx_out);
    lv_obj_set_y(w.body, o.wx_y);
    char ask[32];
    ::espn::walk_offer_ask(w.offer_n, W, ask, sizeof(ask));
    lv_obj_set_style_text_color(w.line, lv_color_hex(kGreen), 0);
    lv_label_set_text(w.line, ask);
    lv_obj_set_y(w.line, o.ask_y);
    return;
  }
  const ::espn::WalkHome h = ::espn::walk_home(town, wx, W, town_out, sizeof(town_out), wx_out, sizeof(wx_out));
  lv_obj_set_style_text_font(w.words, h.town.px >= 16 ? mid : h.town.px >= 12 ? f12 : small, 0);
  lv_obj_set_style_text_color(w.words, lv_color_hex(0xFFFFFF), 0);
  lv_label_set_text(w.words, town_out);
  lv_obj_set_y(w.words, h.town_y);
  // The weather in the body label, the count in the bottom one, and on 64x64
  // "nearby" in the start's label, all 8 px.
  lv_obj_set_style_text_color(w.body, lv_color_hex(wx_rgb), 0);
  lv_label_set_text(w.body, wx_out);
  lv_obj_set_style_text_line_space(w.body, 1, 0);
  lv_obj_set_y(w.body, h.wx_y);
  if (w.home_n < 0)
    return;  // the walkthrough hasn't said how many yet
  char count[32];
  ::espn::walk_home_count(w.home_n, count, sizeof(count));
  if (wide)
    strncat(count, " nearby", sizeof(count) - strlen(count) - 1);
  const uint32_t rgb = w.home_n > 0 ? kGreen : kGrey;
  lv_obj_set_style_text_color(w.line, lv_color_hex(rgb), 0);
  lv_label_set_text(w.line, count);
  lv_obj_set_y(w.line, h.count_y);
  if (h.nearby_y >= 0) {
    lv_obj_set_style_text_font(w.when, small, 0);
    lv_obj_set_style_text_align(w.when, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_color(w.when, lv_color_hex(rgb), 0);
    lv_obj_set_pos(w.when, 0, h.nearby_y);
    lv_obj_set_width(w.when, W);
    lv_label_set_text_static(w.when, "nearby");
  }
}

}  // namespace esphome::gameday
