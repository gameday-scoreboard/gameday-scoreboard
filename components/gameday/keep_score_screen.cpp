// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
//
// Keep score on the panel: the rules are keep_score.h's and the drawing
// keep_score_draw.h's. It is a box over every page on LVGL's top layer, as a
// Show now picture is, so nothing under it stops or has to come back, and
// Showing stays what the owner picked. The box, its canvas (2 bytes a pixel in
// PSRAM: 16 KB on 128x64, 32 KB on the biggest screens) and the win's confetti
// are made when they go up and freed when they come down, so a panel nobody
// keeps score on spends nothing on it.
//
// The game changes on two tasks: the web server's, so a phone's answer is the
// score its tap made, and the main loop's (the remote, the clock). KeepScreen's
// mutex guards it, and only the main loop draws and saves.
#include "gameday.h"

#include <cstring>

#include "keep_score_draw.h"

namespace esphome::gameday {

using ::espn::KeepClock;
using ::espn::KeepGame;
using ::espn::KeepRun;

namespace {
const char *const TAG = "gameday.keep";
// A game being played is saved this long after its last change, so a run of
// points is one write to flash.
constexpr uint32_t kKeepSaveMs = 4000;
// A running clock is saved this often, so a power cut costs it a minute at most.
constexpr uint32_t kKeepClockSaveMs = 60000;
constexpr uint32_t kKeepFrameMs = 33;
// How often the main loop asks the pages whether something somebody asked
// for by hand (a held button, the FCC information, setup) needs the screen.
constexpr uint32_t kKeepAskPagesMs = 250;
// KeepScreen::drawn while the win's flash is on the canvas: keep_picture_key never gives it.
constexpr uint32_t kKeepFlashDrawn = 1;
}  // namespace

void GamedayComponent::load_keep_() {
  KeepScreen &k = this->keep_;
  k.pref = global_preferences->make_preference<KeepGame>(fnv1_hash("gameday_keep_v2"));
  if (!k.pref.load(&k.g) || !::espn::keep_valid(k.g))
    ::espn::keep_defaults(k.g);
  // A game a power cut or an update broke off comes back as it was saved,
  // with its clock stopped.
  k.saved = k.g;
  k.run.touched_ms = millis();
  k.up.store(k.g.on != 0);
}

// The score as it is now, its clock included, into flash when it changed.
void GamedayComponent::save_keep_() {
  KeepScreen &k = this->keep_;
  KeepGame g;
  {
    std::lock_guard<std::mutex> lock(k.mutex);
    g = k.g;
    g.clock_s = (uint16_t) ::espn::keep_clock_s(k.g, k.run, millis());
  }
  k.saved_ms = millis();
  if (memcmp(&g, &k.saved, sizeof(g)) == 0)
    return;
  // A write that fails stays queued for ESPHome's own next one, and k.saved
  // stays old, so the next change and a clean restart write it again.
  if (k.pref.save(&g) && k.pref.sync())
    k.saved = g;
}

// Every change ends here, on either task: the next loop lights a dark panel
// for a new game, and draws.
void GamedayComponent::keep_changed_() {
  this->keep_.changed_ms.store(millis());
  this->keep_.changed.store(true);
}

void GamedayComponent::handle_keep_(AsyncWebServerRequest *request) {
  KeepScreen &k = this->keep_;
  const char *why = nullptr;
  if (request->method() == HTTP_POST) {
    // Only arg() reads a value, and it hands out a string: on the heap past 15
    // characters, which here only a title is. One tap, one request, then freed.
    std::string v[::espn::kKeepArgCount];
    const char *p[::espn::kKeepArgCount];
    for (size_t i = 0; i < ::espn::kKeepArgCount; i++) {
      v[i] = request->arg(::espn::kKeepArgNames[i]);
      p[i] = v[i].empty() ? nullptr : v[i].c_str();
    }
    const ::espn::KeepArgs a = ::espn::keep_args(p);
    std::lock_guard<std::mutex> lock(k.mutex);
    const bool was_on = k.g.on;
    why = ::espn::keep_request(k.g, k.run, k.undo, a, millis());
    if (why == nullptr && k.g.on && (!was_on || v[0] == "start"))
      k.light.store(true);
  }
  if (why != nullptr) {
    snprintf(k.json, sizeof(k.json), "{\"error\":\"%s\"}", why);
    request->send(400, "application/json", k.json);
    return;
  }
  {
    std::lock_guard<std::mutex> lock(k.mutex);
    ::espn::keep_json(k.json, sizeof(k.json), k.g, k.run, k.undo, millis());
  }
  if (request->method() == HTTP_POST)
    this->keep_changed_();
  request->send(200, "application/json", k.json);
}

void GamedayComponent::keep_start_remote_() {
  KeepScreen &k = this->keep_;
  {
    std::lock_guard<std::mutex> lock(k.mutex);
    const uint32_t now = millis();
    ::espn::keep_start_again(k.g, k.run, now);
    k.undo.n = 0;
    k.run.help_ms = now == 0 ? 1 : now;
  }
  k.light.store(true);
  this->keep_changed_();
}

bool GamedayComponent::keep_remote(uint8_t button) {
  KeepScreen &k = this->keep_;
  {
    // The game itself, not k.up: that one turns a loop after a phone starts it.
    std::lock_guard<std::mutex> lock(k.mutex);
    if (!k.g.on)
      return false;
  }
  if (this->screen_dark()) {
    // Nobody can see the score: a numbered button lights the panel and
    // scores nothing. ON, OFF, NIGHT and the brightness do what they always do.
    if (button < ::espn::KEEP_ONE || button > ::espn::KEEP_FOUR)
      return false;
    k.light.store(true);
    this->keep_changed_();
    return true;
  }
  std::lock_guard<std::mutex> lock(k.mutex);
  if (!::espn::keep_press(k.g, k.run, k.undo, button, millis()))
    return false;
  this->keep_changed_();
  return true;
}

void GamedayComponent::keep_end_() {
  std::lock_guard<std::mutex> lock(this->keep_.mutex);
  if (!this->keep_.g.on)
    return;
  ::espn::keep_clock_stop(this->keep_.g, this->keep_.run, millis());
  this->keep_.g.on = 0;
  ::espn::KeepFound found = this->keep_.found;
  found.lit = false;  // what ended it needs the panel on
  this->keep_found_set_(found);
  this->keep_changed_();
}

void GamedayComponent::keep_tick_() {
  KeepScreen &k = this->keep_;
  bool changed = k.changed.exchange(false);
  if (!k.up.load() && !changed && !k.unsaved)
    return;
  uint32_t now;
  KeepGame g;
  KeepRun r;
  {
    std::lock_guard<std::mutex> lock(k.mutex);
    now = millis();  // under the lock: never before a tap it can already see
    if (::espn::keep_tick(k.g, k.run, now)) {
      k.changed_ms.store(now);
      changed = true;
    }
    g = k.g;
    r = k.run;
  }
  k.unsaved = k.unsaved || changed;
  if ((k.unsaved && (!g.on || now - k.changed_ms.load() >= kKeepSaveMs)) ||
      (r.running && now - k.saved_ms >= kKeepClockSaveMs)) {
    k.unsaved = false;
    this->save_keep_();
  }
  // The night schedule waits while the game is up on a lit panel (wake.h).
  // Turning a panel on in the night hours skips the rest of the night
  // (set_power), so that is taken back when the game ends. One that somebody
  // had off, not the schedule, goes back off as well, unless a game of theirs
  // is live by then and the night isn't a dark one (keep_back_off). A turn off
  // by hand during the game clears both (set_power): the panel is theirs from
  // then on.
  if (::espn::keep_light_due(k.light, g) && !this->display_on()) {
    const ::espn::NightBorrow b = this->night_borrow();
    const bool asleep = this->wake_state_.asleep;
    this->fire_action_("wake_on");  // gameday-common.yaml lights the panel
    this->keep_found_set_({b.skips, b.theirs, asleep});
  }
  k.running = r.running;
  if (g.on != 0 && !k.up.exchange(true)) {
    ESP_LOGI(TAG, "Keep score: %s", g.rules().name);
  } else if (g.on == 0 && k.up.exchange(false)) {
    ESP_LOGI(TAG, "Keep score: done, %s %u, %s %u", g.name[0], (unsigned) g.score[0], g.name[1],
             (unsigned) g.score[1]);
    this->keep_down_();
    // Off before the night is back, so the schedule finds the panel off and
    // doesn't turn it on in the morning. wake_off clears k.found.
    const ::espn::KeepFound found = k.found;
    if (found.lit && ::espn::keep_back_off(this->night_, this->wake_inputs_(), this->wake_facts_().minute,
                                           this->night_skip_until_ != 0 && !found.night)) {
      // Nobody turned the panel off: a race, round or bout that came due
      // during the game still wakes it, at the wake's next look.
      const uint8_t sport_woke = this->wake_state_.sport_woke;
      this->fire_action_("wake_off");
      this->wake_state_.asleep = found.asleep;
      this->wake_state_.sport_woke = sport_woke;
      this->save_wake_state_();
    }
    if (found.night)
      this->night_resume();
    this->keep_found_set_({});
    if (!this->show_now_up())
      this->fire_action_("show_now_done");
    return;
  }
  if (g.on)
    this->keep_draw_(g, r, now, changed);
}

#ifdef USE_LVGL
void GamedayComponent::keep_down_() {
  KeepScreen &k = this->keep_;
  if (k.box != nullptr)
    lv_obj_delete(k.box);  // and its canvas
  k.box = k.canvas = nullptr;
  heap_caps_free(k.px);
  k.px = nullptr;
  this->keep_show_end_();
  k.flash_ms = 0;
}

void GamedayComponent::keep_show_end_() {
  KeepScreen &k = this->keep_;
  if (k.show != nullptr) {
    k.show->~Celebration();
    heap_caps_free(k.show);
    k.show = nullptr;
  }
}

void GamedayComponent::keep_draw_(const KeepGame &g, const KeepRun &r, uint32_t now, bool changed) {
  KeepScreen &k = this->keep_;
  const int w = lv_display_get_horizontal_resolution(nullptr), h = lv_display_get_vertical_resolution(nullptr);
  if (k.box == nullptr) {
    // Tried again each second while PSRAM has no room; the game goes on.
    if (k.px_tried_ms != 0 && now - k.px_tried_ms < 1000)
      return;
    k.px_tried_ms = now == 0 ? 1 : now;
    k.px = (uint16_t *) heap_caps_calloc((size_t) w * h, sizeof(uint16_t), MALLOC_CAP_SPIRAM);
    if (k.px == nullptr) {
      ESP_LOGW(TAG, "Keep score: no room for a %dx%d picture", w, h);
      return;
    }
    k.px_tried_ms = 0;
    k.box = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(k.box);
    lv_obj_set_size(k.box, w, h);
    lv_obj_remove_flag(k.box, LV_OBJ_FLAG_SCROLLABLE);
    k.canvas = lv_canvas_create(k.box);
    lv_canvas_set_buffer(k.canvas, k.px, w, h, LV_COLOR_FORMAT_RGB565);
    k.was_won = g.over ? g.winner + 1 : 0;  // a game restored already won has had its confetti
    k.drawn = 0;
    // Over the Effects page the effect draws with LVGL paused, so it pauses,
    // as it does for a Show now picture (pages/effects.yaml gd_fx_hold).
    this->fire_action_("show_now");
  }
  // What the pages put up because somebody asked (gameday-common.yaml).
  if (now - k.asked_ms >= kKeepAskPagesMs || changed) {
    k.asked_ms = now;
    this->fire_action_("keep");
    const bool hidden = lv_obj_has_flag(k.box, LV_OBJ_FLAG_HIDDEN);
    if (k.busy != hidden) {
      if (k.busy)
        lv_obj_add_flag(k.box, LV_OBJ_FLAG_HIDDEN);
      else
        lv_obj_remove_flag(k.box, LV_OBJ_FLAG_HIDDEN);
    }
  }
  if (k.busy || this->screen_dark()) {
    k.drawn = 0;  // drawn afresh once it shows again
    return;
  }

  // Points at the buzzer can hand a won game to the other side: its confetti then.
  const uint8_t won = g.over ? g.winner + 1 : 0;
  if (won != 0 && won != k.was_won) {
    const ::espn::CelebPlan plan = ::espn::keep_win_plan(g, this->celebrations());
    const ::espn::KeepWinShow what = ::espn::keep_win_show(plan);
    k.flash_ms = 0;
    if (what == ::espn::KeepWinShow::CONFETTI) {
      if (k.show == nullptr) {
        void *room = heap_caps_malloc(sizeof(::espn::Celebration), MALLOC_CAP_SPIRAM);
        if (room != nullptr)
          k.show = new (room)::espn::Celebration();
      }
      if (k.show != nullptr) {
        k.show->start(plan, w, h, now * 2654435761u + 1);
        k.frame_ms = now;
      }
    } else {
      this->keep_show_end_();  // the setting changed since the other side's confetti began
      if (what == ::espn::KeepWinShow::FLASH) {
        k.flash_ms = now == 0 ? 1 : now;
        k.flash_rgb = plan.color;
      }
    }
  } else if (!g.over) {
    // The winning point was taken back, or the next game started.
    k.flash_ms = 0;
    if (k.show != nullptr)
      this->keep_show_end_();
  }
  k.was_won = won;

  ::espn::CelebFrame f;
  f.px = k.px;
  f.w = w;
  f.h = h;
  f.stride = (int) (lv_canvas_get_draw_buf(k.canvas)->header.stride / 2);
  if (k.show != nullptr && r.ask_ms == 0) {
    if (now - k.frame_ms < kKeepFrameMs)
      return;
    const bool more = k.show->step((now - k.frame_ms) / 1000.0f);
    k.frame_ms = now;
    if (more) {
      k.show->render(f);
      ::espn::keep_draw_win(f, g);
      lv_obj_invalidate(k.canvas);
      k.drawn = 0;
      return;
    }
    this->keep_show_end_();
  }
  if (k.flash_ms != 0 && r.ask_ms == 0) {
    if (::espn::keep_flash_up(now - k.flash_ms)) {
      // One picture for the whole flash, drawn again when the score under it changed.
      if (k.drawn != kKeepFlashDrawn || changed) {
        k.drawn = kKeepFlashDrawn;
        ::espn::keep_draw_flash(f, g, k.flash_rgb);
        lv_obj_invalidate(k.canvas);
      }
      return;
    }
    k.flash_ms = 0;
  }
  // Drawn only when it would look different.
  const uint32_t key = ::espn::keep_picture_key(g, r, now);
  if (key == k.drawn && !changed)
    return;
  k.drawn = key;
  ::espn::keep_draw(f, g, r, now);
  lv_obj_invalidate(k.canvas);
}
#else
void GamedayComponent::keep_down_() {}
void GamedayComponent::keep_show_end_() {}
void GamedayComponent::keep_draw_(const KeepGame &, const KeepRun &, uint32_t, bool) {}
#endif

}  // namespace esphome::gameday
