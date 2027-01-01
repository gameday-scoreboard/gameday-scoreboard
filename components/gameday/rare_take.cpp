// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
//
// Rare planes on Take the panel (the flrare setting, off until somebody picks
// it): with Flights down the planes near home are read in the background
// (fl_due_), and a rare one goes over whatever page is up for 20 seconds,
// drawn as the Flights page draws it. The rules are rare_take_step's
// (wake.h). It is a picture at the bottom of LVGL's top layer, so the page
// under it carries on unchanged and is simply there again after, and the
// screens that tell the owner something (Wi-Fi, a banner, the heat and power
// marks) are over it. An effect draws with LVGL paused, so it pauses for this
// as it does for Show now (pages/effects.yaml gd_fx_hold).
#include "gameday.h"

#ifdef USE_LVGL

#include "esphome/components/network/util.h"
#include "esphome/components/saved_networks/saved_networks.h"
#include "esphome/core/hal.h"
#include "esphome/core/log.h"

namespace esphome::gameday {

static const char *const TAG = "gameday.rare";

// Main loop only, in PSRAM: made the first time the setting is on.
struct GamedayComponent::RareView {
  ::espn::RareTake take;
  ::espn::Plane plane;   // the plane up, as it was read
  uint32_t read_ms{0};   // when that was
  uint32_t drawn_ms{0};
  ::espn::Sky sky;       // and alone, where it is now, for the drawing
  ::espn::F1Frame frame;
  lv_draw_buf_t buf{};
  lv_obj_t *canvas{nullptr};
};

bool GamedayComponent::rare_up_() const { return this->fl_data_.rare != nullptr && this->fl_data_.rare->take.up; }

// Looked at on each of fl_tick_()'s turns, not the wake's every 10 s, so no
// plane goes up as a game's time starts. With no team picked, Live games has
// no game of the owner's to wait for.
::espn::RareHold GamedayComponent::rare_hold_() {
  if (!this->rare_takes_())
    return ::espn::RareHold::NONE;
  if (!this->wake_loaded_)
    return ::espn::RareHold::UNREAD;
  const ::espn::WakeInputs in = this->wake_inputs_();
  ::espn::RareHoldInputs h;
  h.live = this->live_mode_();
  h.team = this->fallback_team_() != nullptr;
  h.dark = this->standby_ || this->screen_dark();
  // Or the driver, golfer or fighter they follow is on the Scoreboard now
  h.game = in.owner_live || ::espn::take_game_time(this->wake_, this->wake_state_, in) ||
           (this->sport_.turn.up != ::espn::SportUp::NONE && !this->sport_live_());
  h.known = in.clock_valid && (!this->favorites_mode_() || this->favs_known_(in.now));
  return ::espn::rare_hold(h);
}

void GamedayComponent::rare_tick_() {
  FlData &d = this->fl_data_;
  if (d.rare == nullptr) {
    if (!this->rare_takes_()) {
      d.bannered[0] = '\0';  // so it isn't counted from the day this is turned on
      return;
    }
    d.rare = new (::espn::psram_alloc(sizeof(RareView))) RareView();
  }
  RareView &v = *d.rare;
  const uint32_t now = millis();
  const uint64_t now64 = millis_64();
  const auto kind = (::espn::FlRareKind) this->fl_.kind;
  const bool fresh = this->fl_read_ms_ != 0 && now - this->fl_read_ms_ < this->fl_stale_ms_();
  // On the Flights page a rare plane has its banner there: that was its turn.
  // Also when the page closed since it was drawn.
  if (d.bannered[0] != '\0') {
    ::espn::rare_saw(v.take, d.bannered, now64);
    d.bannered[0] = '\0';
  }

  const auto *nets = saved_networks::global_saved_networks;
  const uint32_t misses = ::espn::misses_now(
      this->misses_, ::espn::misses_old(this->reads_paused_(), this->games_watch_(), this->fail_run_.streak),
      this->net_.net());
  ::espn::RareTakeInputs in;
  in.on = this->rare_takes_() && !this->demo_playing_();
  in.hold = d.hold;
  in.message = this->msg_shown_;
  in.banner = this->say_up_(now) || this->night_bye_up();
  in.wifi = !network::is_connected() || (nets != nullptr && nets->in_setup()) ||
            ::espn::msg_trouble(misses, this->captive_,
                                ::espn::clock_late(this->clock_set_(), this->since_join_ms_()));
  in.busy = this->fl_on_ || this->keep_up() || this->preview_on() || ::espn::walk_shown(this->walk_.walk) ||
            (this->splash_ms_ != 0 && now - this->splash_ms_ < this->splash_hold_ms_);
#ifdef USE_STORAGE_AREA
  in.busy = in.busy || this->library_tapped_();  // a picture row of the owner's list is a page like any other
#endif
  // Taking the panel says a plane is near now, so it starts only on a read
  // as new as the receiver's stale time, however long the page keeps one.
  const bool newly = fresh && now - this->fl_read_ms_ < ::espn::kFlStaleMs;
  const int near = in.on && newly && !v.take.up
                       ? ::espn::fl_rare_near(d.sky, kind, this->fl_radius_km_(),
                                              (float) (now - this->fl_read_ms_) / 1000.0f, this->wx_.lat, this->wx_.lon,
                                              [&](const char *hex) { return ::espn::rare_seen(v.take, hex, now64); })
                       : -1;
  if (near >= 0)
    in.plane = d.sky.p[near].hex;

  switch (::espn::rare_take_step(v.take, in, now64)) {
    case ::espn::RareStep::TAKE:
      v.plane = d.sky.p[near];
      v.read_ms = this->fl_read_ms_;
      ESP_LOGI(TAG, "Rare plane: %s (%s) takes the panel for %u s", ::espn::plane_label(v.plane), v.plane.type,
               (unsigned) (::espn::kRareUpMs / 1000));
      this->rare_draw_();
      lv_obj_move_background(v.canvas);
      this->rot_picture_back_();
      this->fire_action_("show_now");  // an effect pauses under it
      break;
    case ::espn::RareStep::GIVE_BACK:
      ESP_LOGI(TAG, "Rare plane: done after %u ms%s", (unsigned) (now64 - v.take.up_at),
               !in.on                              ? ", turned off"
               : in.hold == ::espn::RareHold::DARK ? ", the screen is dark"
               : in.hold == ::espn::RareHold::LIVE ? ", Live games with a favorite team"
               : in.hold != ::espn::RareHold::NONE ? ", a game of yours is near or on"
               : in.message                        ? ", a message"
               : in.banner                         ? ", a banner"
               : in.wifi                           ? ", Wi-Fi"
               : in.busy                           ? ", another picture"
                                                   : "");
      lv_obj_add_flag(v.canvas, LV_OBJ_FLAG_HIDDEN);
      if (!this->show_now_up() && !this->keep_up())
        this->fire_action_("show_now_done");
      break;
    case ::espn::RareStep::NONE:
      if (!v.take.up || now - v.drawn_ms < 1000)
        break;
      // A newer read of the plane (the receiver's, every 10 s), else where it
      // has flown to since.
      for (uint8_t i = 0; fresh && i < d.sky.n; i++)
        if (strcmp(d.sky.p[i].hex, v.plane.hex) == 0) {
          v.plane = d.sky.p[i];
          v.read_ms = this->fl_read_ms_;
        }
      this->rare_draw_();
      break;
  }
}

// The Flights page's banner for the plane, words and all, into a picture of
// its own: the pages share theirs (screen_picture.h), and one of them can be
// drawing under this.
void GamedayComponent::rare_draw_() {
  RareView &v = *this->fl_data_.rare;
  if (v.canvas == nullptr) {
    lv_display_t *disp = lv_display_get_default();
    const int32_t w = lv_display_get_horizontal_resolution(disp), h = lv_display_get_vertical_resolution(disp);
    const uint32_t size = LV_DRAW_BUF_SIZE(w, h, LV_COLOR_FORMAT_RGB565);
    lv_draw_buf_init(&v.buf, w, h, LV_COLOR_FORMAT_RGB565, 0, ::espn::psram_alloc(size), size);
    lv_draw_buf_set_flag(&v.buf, LV_IMAGE_FLAGS_MODIFIABLE);
    v.frame.px = reinterpret_cast<uint16_t *>(v.buf.data);
    v.frame.stride = (int) (v.buf.header.stride / 2);
    v.frame.w = (int) w;
    v.frame.h = (int) h;
    v.canvas = lv_canvas_create(lv_layer_top());
    lv_canvas_set_draw_buf(v.canvas, &v.buf);
    lv_obj_set_pos(v.canvas, 0, 0);
  }
  v.drawn_ms = millis();
  ::espn::Plane &p = v.sky.p[0];
  p = v.plane;
  v.sky.n = 1;
  ::espn::plane_advance(p, (float) (v.drawn_ms - v.read_ms) / 1000.0f, this->wx_.lat, this->wx_.lon);
  const FlRouteSlot *r = this->fl_route_slot_(p.call);
  ::espn::FlScene s;
  s.sky = &v.sky;
  s.card = 0;
  s.route = r != nullptr && ::espn::route_fits(r->route, p) ? &r->route : nullptr;
  s.metric = this->fl_metric_();
  s.rare = ::espn::plane_rare(p, (::espn::FlRareKind) this->fl_.kind);
  ::espn::fl_rare(v.frame, s);

  lv_layer_t layer;
  lv_canvas_init_layer(v.canvas, &layer);
  for (uint8_t i = 0; i < v.frame.nt; i++) {
    const ::espn::F1Text &t = v.frame.t[i];
    lv_draw_label_dsc_t l;
    lv_draw_label_dsc_init(&l);
    l.font = this->fl_data_.fonts[(uint8_t) t.font & 3];
    l.color = lv_color_hex(t.rgb);
    l.letter_space = t.space;
    l.text = t.s;
    l.flag = LV_TEXT_FLAG_EXPAND;
    const lv_area_t a = {t.x, t.y, t.x + (int32_t) strlen(t.s) * (::espn::f1_cell_w(t.font) + t.space),
                         t.y + ::espn::f1_cell_h(t.font) - 1};
    lv_draw_label(&layer, &l, &a);
  }
  lv_canvas_finish_layer(v.canvas, &layer);  // and marks it to be sent
  lv_obj_remove_flag(v.canvas, LV_OBJ_FLAG_HIDDEN);
}

}  // namespace esphome::gameday

#endif  // USE_LVGL
