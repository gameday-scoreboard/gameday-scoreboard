// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
//
// The grocery list on the panel: the rules are groceries.h's and the drawing
// groceries_draw.h's. A press of the remote or Show on the panel puts it over
// whatever is showing for a few seconds, a page at a time, on a dark panel
// too, which goes dark again after. Between games it has a turn as the other
// cards do (cards.h).
//
// The list changes on the web server's task only, so a phone's answer is what
// its tap did. GroceryScreen's mutex guards it, and only the main loop draws
// and saves.
#include "gameday.h"

#include "groceries_draw.h"

namespace esphome::gameday {

using ::espn::Groceries;

namespace {
const char *const TAG = "gameday.groceries";
constexpr uint32_t kGroceryTickMs = 100;
}  // namespace

void GamedayComponent::load_groceries_() {
  GroceryScreen &s = this->groceries_;
  s.pref = global_preferences->make_preference<Groceries>(fnv1_hash("gameday_groceries_v1"));
  if (!s.pref.load(&s.g) || !::espn::grocery_valid(s.g))
    ::espn::grocery_defaults(s.g);
  s.left.store((uint8_t)::espn::grocery_left(s.g));
}

void GamedayComponent::groceries_state_(char *out, size_t size) {
  std::lock_guard<std::mutex> lock(this->groceries_.mutex);
  ::espn::grocery_state_json(out, size, this->groceries_.g);
}

void GamedayComponent::handle_groceries_(AsyncWebServerRequest *request) {
  GroceryScreen &s = this->groceries_;
  if (request->method() == HTTP_POST) {
    const std::string act = request->arg("do"), text = request->arg("text"), id = request->arg("id"),
                      title = request->arg("title");
    const ::espn::GroceryArgs a{act.c_str(), text.c_str(), id.empty() ? nullptr : id.c_str(),
                                title.empty() ? nullptr : title.c_str()};
    const char *why;
    bool show = false;
    {
      std::lock_guard<std::mutex> lock(s.mutex);
      if (::espn::grocery_adds(a.act)) {
        why = ::espn::grocery_change(s.g, s.next, a);
        if (why == nullptr)
          s.g = s.next;
      } else {
        why = ::espn::grocery_request(s.g, a, show);
      }
      s.left.store((uint8_t)::espn::grocery_left(s.g));
    }
    if (why != nullptr) {
      char body[96];
      snprintf(body, sizeof(body), "{\"error\":\"%s\"}", why);
      request->send(400, "application/json", body);
      return;
    }
    if (show)
      s.asked.store(true);
    else
      s.changed.store(true);
  }
  char *body = (char *) ::espn::psram_alloc(::espn::kGroceryJsonMax);
  {
    std::lock_guard<std::mutex> lock(s.mutex);
    ::espn::grocery_json(body, ::espn::kGroceryJsonMax, s.g);
  }
  request->send(200, "application/json", body);
  heap_caps_free(body);
}

void GamedayComponent::groceries_tick_() {
  GroceryScreen &s = this->groceries_;
  const bool changed = s.changed.exchange(false), asked = s.asked.exchange(false);
  if (!changed && !asked && !s.up && s.left.load() == 0)
    return;
  const uint32_t now = millis();
  if (!changed && !asked && now - s.tick_ms < kGroceryTickMs)
    return;
  s.tick_ms = now;
  if (changed || asked || !s.up) {
    std::lock_guard<std::mutex> lock(s.mutex);
    s.drawing = s.g;
  }
  if (changed) {
    s.pref.save(&s.drawing);
    this->sync_prefs_();
  }
  bool fresh = changed;
  if (asked && !this->own_screen_up_()) {  // a game being scored and a timer keep their screen
    ESP_LOGI(TAG, "%s: %d left", s.drawing.title, (int) s.left.load());
    // A press while it is up turns the page; the first press starts at the first.
    s.page = s.up ? s.page + 1 : 0;
    if (!s.up)
      this->light_panel_(s.lit);
    s.up = s.by_hand = true;
    s.since_ms = s.page_ms = now;
    fresh = true;
  }
#ifdef USE_LVGL
  const int pages = ::espn::grocery_pages(
      s.drawing, ::espn::grocery_rows(lv_display_get_horizontal_resolution(nullptr), lv_display_get_vertical_resolution(nullptr)));
#else
  const int pages = 1;
#endif
  if (s.by_hand) {
    // Up long enough for every page, from the last press.
    const uint32_t hold = std::max(::espn::kGroceryShowMs, (uint32_t) pages * ::espn::kGroceryPageMs);
    if (now - s.since_ms >= hold || this->own_screen_up_())
      this->groceries_down_(now);
  } else {
    // Its turn between games, by the message card's rules (message.h).
    const bool between = this->house_turn_(now) && !this->pet_.up && now - this->pet_.since_ms >= ::espn::kMsgPageMs;
    const bool on = s.left.load() != 0 && this->card_on(::espn::Card::GROCERIES);
    const ::espn::MsgTurn turn =
        ::espn::msg_turn(on, between, s.up, now - s.since_ms, ::espn::kGroceryEveryMin, ::espn::kMsgPageMs);
    if (turn == ::espn::MsgTurn::SHOW) {
      s.up = true;
      s.since_ms = s.page_ms = now;
      s.page++;  // on from where the last turn stopped
      fresh = true;
    } else if (turn == ::espn::MsgTurn::HIDE) {
      this->groceries_down_(now);
    }
  }
  if (!s.up)
    return;
  if (pages > 1 && now - s.page_ms >= ::espn::kGroceryPageMs) {
    s.page++;
    s.page_ms = now;
    fresh = true;
  }
  s.page %= pages;
  this->groceries_draw_(fresh);
}

void GamedayComponent::groceries_draw_(bool fresh) {
#ifdef USE_LVGL
  GroceryScreen &s = this->groceries_;
  if (s.top.box == nullptr) {
    if (!s.top.up())
      return;  // no room in PSRAM now: the next tick tries again
    fresh = true;
    // Over the Effects page the effect draws with LVGL paused, so it pauses,
    // as it does for a Show now picture (pages/effects.yaml gd_fx_hold).
    this->fire_action_("show_now");
  }
  this->fire_action_("keep");  // is a held button, the FCC information or setup up?
  s.top.hide(this->keep_.busy);
  if (!fresh)
    return;
  ::espn::CelebFrame f = s.top.frame();
  ::espn::grocery_draw(f, s.drawing, s.page);
  s.top.drawn();
#endif
}

void GamedayComponent::groceries_down_(uint32_t now) {
  GroceryScreen &s = this->groceries_;
  s.up = s.by_hand = false;
  s.since_ms = now;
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
