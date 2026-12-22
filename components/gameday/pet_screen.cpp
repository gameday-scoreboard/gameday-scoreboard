// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
//
// Fed the dog on the panel: the rules are pet_meals.h's and the drawing
// pet_meals_draw.h's. A press or a tap puts it over whatever is showing for a
// few seconds, on a dark panel too, which goes dark again after. Between games
// it has a turn as the other cards do (cards.h).
//
// The meals change on two tasks: the web server's, so a phone's answer is what
// its tap did, and the main loop's (the remote, the new day). PetScreen's
// mutex guards them, and only the main loop draws and saves.
#include "gameday.h"

#include "pet_meals_draw.h"

namespace esphome::gameday {

using ::espn::PetClock;
using ::espn::PetMeals;
using ::espn::PetSay;

namespace {
const char *const TAG = "gameday.pet";
constexpr uint32_t kPetTickMs = 100;
}  // namespace

// From either task: now() reads the system's clock and nothing of ours.
PetClock GamedayComponent::pet_clock_() const {
  PetClock c;
  if (this->time_ == nullptr)
    return c;
  const ESPTime now = this->time_->now();
  if (!now.is_valid())
    return c;
  c.ok = true;
  c.minute = now.hour * 60 + now.minute;
  const ESPTime day = ESPTime::from_epoch_local(now.timestamp - ::espn::kPetDayStart * 60);
  c.day = day.year * 10000u + day.month * 100u + day.day_of_month;
  return c;
}

void GamedayComponent::load_pet_() {
  PetScreen &p = this->pet_;
  p.pref = global_preferences->make_preference<PetMeals>(fnv1_hash("gameday_pet_v1"));
  if (!p.pref.load(&p.g) || !::espn::pet_valid(p.g))
    ::espn::pet_defaults(p.g);
  p.on.store(p.g.on != 0);
}

size_t GamedayComponent::pet_json_(char *out, size_t size) {
  PetMeals g;
  {
    std::lock_guard<std::mutex> lock(this->pet_.mutex);
    g = this->pet_.g;
  }
  return ::espn::pet_json(out, size, g, this->pet_clock_());
}

// Every change ends here, on either task: the next loop saves and draws.
void GamedayComponent::pet_changed_(PetSay say) {
  if (say != PetSay::NONE)
    this->pet_.say.store((uint8_t) say);
  this->pet_.changed.store(true);
}

void GamedayComponent::handle_pet_(AsyncWebServerRequest *request) {
  PetScreen &p = this->pet_;
  char body[::espn::kPetJsonMax];
  if (request->method() == HTTP_POST) {
    static const char *const kNames[] = {"do", "name", "meals", "meal"};
    std::string v[4];
    const char *a[4];
    for (int i = 0; i < 4; i++) {
      v[i] = request->arg(kNames[i]);
      a[i] = v[i].empty() ? nullptr : v[i].c_str();
    }
    PetSay say;
    const char *why;
    {
      std::lock_guard<std::mutex> lock(p.mutex);
      why = ::espn::pet_request(p.g, {a[0], a[1], a[2], a[3]}, this->pet_clock_(), say);
      p.on.store(p.g.on != 0);
    }
    if (why != nullptr) {
      snprintf(body, sizeof(body), "{\"error\":\"%s\"}", why);
      request->send(400, "application/json", body);
      return;
    }
    this->pet_changed_(say);
  }
  this->pet_json_(body, sizeof(body));
  request->send(200, "application/json", body);
}

void GamedayComponent::pet_press_remote_() {
  PetSay say;
  {
    std::lock_guard<std::mutex> lock(this->pet_.mutex);
    say = ::espn::pet_feed(this->pet_.g, -1, this->pet_clock_());
    this->pet_.on.store(true);
  }
  this->pet_changed_(say);
}

void GamedayComponent::pet_tick_() {
  PetScreen &p = this->pet_;
  const uint32_t now = millis();
  bool changed = p.changed.exchange(false);
  if (!changed && now - p.tick_ms < kPetTickMs)
    return;
  p.tick_ms = now;
  if (!p.on.load() && !changed && !p.up)
    return;
  const PetClock c = this->pet_clock_();
  PetMeals g;
  {
    std::lock_guard<std::mutex> lock(p.mutex);
    changed = ::espn::pet_roll(p.g, c) || changed;
    g = p.g;
  }
  if (changed) {
    p.pref.save(&g);
    this->sync_prefs_();
    p.drawn = 0;
  }
  const PetSay say = (PetSay) p.say.exchange(0);
  if (say != PetSay::NONE && !this->keep_up()) {  // a game being scored keeps its screen
    ESP_LOGI(TAG, "%s: %s", g.name,
             say == PetSay::FED ? "fed" : say == PetSay::ALREADY ? "already fed" : "no time yet");
    p.said = say;
    p.since_ms = now;
    p.drawn = 0;
    if (!p.up)
      this->light_panel_(p.lit);
    p.up = true;
  }
  // Its turn between games, by the message card's rules (message.h).
  if (p.said == PetSay::NONE) {
    const bool between = this->house_turn_(now) && !this->groceries_.up &&
                         now - this->groceries_.since_ms >= ::espn::kMsgPageMs;
    const bool on = g.on && c.ok && this->card_on(::espn::Card::PET);
    const ::espn::MsgTurn turn =
        ::espn::msg_turn(on, between, p.up, now - p.since_ms, ::espn::kPetEveryMin, ::espn::kMsgPageMs);
    if (turn == ::espn::MsgTurn::SHOW) {
      p.up = true;
      p.since_ms = now;
      p.drawn = 0;
    } else if (turn == ::espn::MsgTurn::HIDE) {
      this->pet_down_(now);
    }
  } else if (now - p.since_ms >= ::espn::kPetShowMs || this->keep_up()) {
    this->pet_down_(now);
  }
  if (p.up)
    this->pet_draw_(g, c, now);
}

// Lights a dark panel for something somebody asked to see, and notes how it
// was, for unlight_panel_ to put back. Fed the dog's and the timers'.
void GamedayComponent::light_panel_(PanelLit &l) {
  if (this->display_on())
    return;
  l.lit = true;
  l.night = this->night_holding();
  l.night_dark = this->night_light_.off;
  l.asleep = this->wake_state_.asleep;
  this->fire_action_("wake_on");  // gameday-common.yaml lights the panel
}

void GamedayComponent::unlight_panel_(PanelLit &l) {
  if (!l.lit)
    return;
  l.lit = false;
  if (this->own_screen_up_())
    return;  // somebody started a game or a timer meanwhile
  if (l.night)
    this->night_resume();
  if (!l.night_dark && this->display_on())
    this->fire_action_("wake_off");
  if (l.asleep && this->wake_loaded_ && !this->display_on()) {
    // After the game had it dark, and still does (set_power took the mark).
    this->wake_state_.asleep = true;
    this->save_wake_state_();
    this->rebuild_state_(&this->last_fields_);
  }
}

bool GamedayComponent::house_turn_(uint32_t now) {
  auto gone = [now](uint32_t since) { return now - since >= ::espn::kMsgPageMs; };
  return this->board_between_(now) && !this->screen_dark() && !this->over_up_but_house_() && !this->gdcard_shown_ &&
         !this->msg_shown_ && gone(this->msg_since_ms_) && !this->news_shown_ && gone(this->news_since_ms_) &&
         !this->list_card_up_() && !this->pic_shown_ && gone(this->pic_since_ms_) && !this->season_shown_;
}

void GamedayComponent::pet_down_(uint32_t now) {
  PetScreen &p = this->pet_;
  p.up = false;
  p.said = PetSay::NONE;
  p.since_ms = now;
#ifdef USE_LVGL
  if (p.top.box != nullptr) {
    p.top.down();
    if (!this->over_up())
      this->fire_action_("show_now_done");
  }
#endif
  this->unlight_panel_(p.lit);
}

void GamedayComponent::pet_draw_(const PetMeals &g, const PetClock &c, uint32_t now) {
#ifdef USE_LVGL
  PetScreen &p = this->pet_;
  if (p.top.box == nullptr) {
    if (!p.top.up())
      return;  // no room in PSRAM now: the next tick tries again
    // Over the Effects page the effect draws with LVGL paused, so it pauses,
    // as it does for a Show now picture (pages/effects.yaml gd_fx_hold).
    this->fire_action_("show_now");
  }
  this->fire_action_("keep");  // is a held button, the FCC information or setup up?
  p.top.hide(this->keep_.busy);
  const uint32_t key = ::espn::pet_picture_key(c, g, p.said, now - p.since_ms);
  if (key == p.drawn)
    return;
  p.drawn = key;
  ::espn::CelebFrame f = p.top.frame();
  ::espn::pet_draw(f, g, c, p.said, now - p.since_ms);
  p.top.drawn();
#endif
}

}  // namespace esphome::gameday
