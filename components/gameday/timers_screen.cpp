// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
//
// Timers on the panel: the rules are timers.h's and the drawing
// timers_draw.h's. One has the screen from its start to its end, over every
// page, or comes up for its last minute when it was started that way. It
// lights a dark panel, also one turned off while it ran, and puts it back
// after. Keep score keeps the screen from it until it is done.
//
// The timer changes on two tasks: the web server's, so a phone's answer is
// what its tap did, and the main loop's (the remote, its end). TimerScreen's
// mutex guards it, and only the main loop draws and saves. It is saved when
// somebody starts, pauses or changes it, never as it counts: the time of day
// it began is what brings it back after a power cut.
#include "gameday.h"

#include "timers_draw.h"

namespace esphome::gameday {

using ::espn::TimerNow;
using ::espn::TimerPhase;
using ::espn::TimerRun;
using ::espn::TimerSet;

namespace {
const char *const TAG = "gameday.timer";
constexpr uint32_t kTimerTickMs = 50;
// How often it asks the pages whether something somebody asked for by hand
// (a held button, the FCC information, setup) needs the screen.
constexpr uint32_t kTimerAskPagesMs = 250;
}  // namespace

// The time of day in seconds, 0 while the panel doesn't know it. From either
// task: now() reads the system's clock and nothing of ours.
uint32_t GamedayComponent::timer_epoch_() const {
  if (this->time_ == nullptr)
    return 0;
  const ESPTime now = this->time_->now();
  return now.is_valid() ? (uint32_t) now.timestamp : 0;
}

void GamedayComponent::load_timer_() {
  TimerScreen &s = this->timer_;
  s.pref = global_preferences->make_preference<TimerSet>(fnv1_hash("gameday_timer_v1"));
  if (!s.pref.load(&s.t) || !::espn::timer_valid(s.t))
    s.t = TimerSet{};
  s.on.store(s.t.on != 0);
}

size_t GamedayComponent::timer_json_(char *out, size_t size) {
  std::lock_guard<std::mutex> lock(this->timer_.mutex);
  return ::espn::timer_json(out, size, this->timer_.t, this->timer_.r, millis());
}

// The timer read from flash, once the time of day it goes by is known. A press
// or a tap can't wait for that: the timer then goes on from where it was last
// started. Under the mutex.
bool GamedayComponent::timer_settle_(bool must) {
  TimerScreen &s = this->timer_;
  if (s.settled)
    return false;
  const uint32_t epoch = this->timer_epoch_();
  if (must && epoch == 0)
    s.t.began = 0;
  s.settled = ::espn::timer_restore(s.t, s.r, millis(), epoch);
  return s.settled;
}

// Every change ends here, on either task: the next loop saves and draws.
void GamedayComponent::timer_changed_() { this->timer_.changed.store(true); }

void GamedayComponent::handle_timer_(AsyncWebServerRequest *request) {
  TimerScreen &s = this->timer_;
  char body[::espn::kTimerJsonMax];
  if (request->method() == HTTP_POST) {
    static const char *const kNames[] = {"do",   "kind", "secs",  "work", "rest", "rounds",
                                         "mins", "chip", "quiet", "name", "n"};
    constexpr int kCount = sizeof(kNames) / sizeof(kNames[0]);
    std::string v[kCount];
    const char *a[kCount];
    for (int i = 0; i < kCount; i++) {
      v[i] = request->arg(kNames[i]);
      // A name sent empty means no name; anything else empty was left out.
      a[i] = v[i].empty() && !(i == 9 && request->hasArg(kNames[i])) ? nullptr : v[i].c_str();
    }
    const char *why;
    {
      std::lock_guard<std::mutex> lock(s.mutex);
      this->timer_settle_(true);
      why = ::espn::timer_request(s.t, s.r, {a[0], a[1], a[2], a[3], a[4], a[5], a[6], a[7], a[8], a[9], a[10]},
                                  millis(), this->timer_epoch_());
      s.on.store(s.t.on != 0);
    }
    if (why != nullptr) {
      snprintf(body, sizeof(body), "{\"error\":\"%s\"}", why);
      request->send(400, "application/json", body);
      return;
    }
    this->timer_changed_();
  }
  this->timer_json_(body, sizeof(body));
  request->send(200, "application/json", body);
}

void GamedayComponent::timer_press_remote_() {
  {
    std::lock_guard<std::mutex> lock(this->timer_.mutex);
    this->timer_settle_(true);
    ::espn::timer_press(this->timer_.t, this->timer_.r, millis(), this->timer_epoch_());
    this->timer_.on.store(this->timer_.t.on != 0);
  }
  this->timer_changed_();
}

bool GamedayComponent::timer_remote(uint8_t button) {
  TimerScreen &s = this->timer_;
  if (!s.up || this->screen_dark() || button < ::espn::KEEP_ONE || button > ::espn::KEEP_FOUR)
    return false;
  {
    std::lock_guard<std::mutex> lock(s.mutex);
    if (!s.t.on || ::espn::timer_now(s.t, s.r, millis()).phase != TimerPhase::DONE)
      return false;
    ::espn::timer_end(s.t, s.r);
    s.on.store(false);
  }
  this->timer_changed_();
  return true;
}

void GamedayComponent::timer_tick_() {
  TimerScreen &s = this->timer_;
  bool changed = s.changed.exchange(false);
  if (!changed && !s.on.load() && !s.up)
    return;
  const uint32_t tick = millis();
  if (!changed && tick - s.tick_ms < kTimerTickMs)
    return;
  s.tick_ms = tick;
  TimerSet t;
  TimerRun r;
  uint32_t now;
  {
    std::lock_guard<std::mutex> lock(s.mutex);
    now = millis();  // under the lock: never before a tap it can already see
    changed = this->timer_settle_(false) || changed;
    if (!s.settled)
      return;
    changed = ::espn::timer_tick(s.t, s.r, now) || changed;
    s.on.store(s.t.on != 0);
    t = s.t;
    r = s.r;
  }
  if (changed) {
    s.pref.save(&t);
    this->sync_prefs_();
    s.drawn = 0;
  }
  const TimerNow n = ::espn::timer_now(t, r, now);
  const bool done = t.on && n.phase == TimerPhase::DONE;
  // A game being scored keeps the screen until the timer is done.
  const bool show = ::espn::timer_shows(t, r, now) && (done || !this->keep_up());
  if (show != s.up)
    this->timer_show_(show);
  if (done && !s.rang) {
    ESP_LOGI(TAG, "%s: done", t.name[0] != '\0' ? t.name : ::espn::kTimerKinds[t.kind]);
    this->light_panel_(s.lit);  // somebody turned it off meanwhile
  }
  s.rang = done;
#ifdef USE_LVGL
  if (!s.up)
    return;
  if (s.top.box == nullptr) {
    if (!s.top.up())
      return;  // no room in PSRAM now: the next tick tries again
    s.drawn = 0;
    // Over the Effects page the effect draws with LVGL paused, so it pauses,
    // as it does for a Show now picture (pages/effects.yaml gd_fx_hold).
    this->fire_action_("show_now");
  }
  if (changed || now - s.asked_ms >= kTimerAskPagesMs) {
    s.asked_ms = now;
    this->fire_action_("keep");
    s.top.hide(this->keep_.busy);
  }
  const uint32_t key = ::espn::timer_picture_key(t, n);
  if (key == s.drawn)
    return;
  s.drawn = key;
  ::espn::CelebFrame f = s.top.frame();
  ::espn::timer_draw(f, t, n);
  s.top.drawn();
#endif
}

// Takes the screen, or gives it back.
void GamedayComponent::timer_show_(bool show) {
  TimerScreen &s = this->timer_;
  s.up = show;
  s.drawn = 0;
  if (show) {
    this->light_panel_(s.lit);
    return;
  }
#ifdef USE_LVGL
  if (s.top.box != nullptr) {
    s.top.down();
    if (!this->over_up())
      this->fire_action_("show_now_done");
  }
#endif
  this->unlight_panel_(s.lit);
}

}  // namespace esphome::gameday
