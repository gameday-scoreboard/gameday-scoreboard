// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#include "gameday.h"

#include "hook_send.h"

#include "esphome/components/network/util.h"
#include "esphome/core/hal.h"
#include "esphome/core/log.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <utility>

#if defined(USE_API) && defined(USE_API_HOMEASSISTANT_SERVICES)
#include "esphome/components/api/api_server.h"
#define GAMEDAY_HA_EVENTS
#endif

#include <esp_heap_caps.h>
#include <esp_http_client.h>
#ifdef USE_MDNS
#include <mdns.h>  // the webhook looks .local names up itself
#endif
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

namespace esphome {
namespace gameday {

static const char *const TAG = "gameday";

// ---- Game events (ha_events.h) and the webhook (hook.h) --------------------

void GamedayComponent::load_hook_() {
  this->hook_pref_ = global_preferences->make_preference<PrefsHook>(fnv1_hash("gameday_hook_v1"));
  PrefsHook p{};
  if (!this->hook_pref_.load(&p))
    return;  // never set: no webhook, the default reminder
  p.url[sizeof(p.url) - 1] = '\0';
  this->hook_url_ = ::espn::hook_url_ok(p.url) ? p.url : "";
  this->pregame_min_ = (uint8_t) ::espn::clamp_pregame_minutes(p.pregame);
}

void GamedayComponent::set_hook_(const std::string *url, int pregame) {
  bool changed = false;
  if (url != nullptr && *url != this->hook_url_) {
    this->hook_url_ = *url;
    this->hook_queue_.clear();  // nothing meant for the old address goes to the new one
    this->hook_posts_ = {};
    changed = true;
  }
  if (pregame >= 0 && pregame != this->pregame_min_) {
    this->pregame_min_ = (uint8_t) pregame;
    changed = true;
  }
  if (!changed && this->hook_saved_)
    return;  // the same values again are another try at a save that failed
  this->save_hook_();
  // "set", never the address: a Home Assistant webhook's address is all it
  // takes to post to it, and the log is streamed to the network.
  ESP_LOGI(TAG, "Game events: webhook %s, reminder %u min before the start",
           this->hook_url_.empty() ? "off" : "set", (unsigned) this->pregame_min_);
  this->rebuild_state_(&this->last_fields_);
}

void GamedayComponent::save_hook_() {
  PrefsHook p{};
  strncpy(p.url, this->hook_url_.c_str(), sizeof(p.url) - 1);
  p.pregame = this->pregame_min_;
  // This record alone: the sync of them all doesn't say which write failed.
  this->hook_saved_ = this->hook_pref_.save(&p) && this->hook_pref_.sync();
  if (!this->hook_saved_)
    ESP_LOGW(TAG, "Game events: couldn't save the webhook and the reminder, a restart brings the old ones back");
}

std::string GamedayComponent::ha_league_() const {
#ifdef GAMEDAY_DEMO
  if (this->demo_playing_())
    return ::espn::league_key((League) this->demo_league_());
#endif
  if (this->favorites_mode_() && !this->fav_.empty()) {
    int i = this->fav_locked_ ? this->fav_shown_ : ::espn::followed_favorite(this->fav_games_());
    if (i < 0)
      i = this->fav_shown_;
    if (i >= 0 && i < (int) this->fav_.size())
      return ::espn::league_key(this->fav_[i].team->league);
  }
  if (this->live_mode_() && this->schedule_.valid)
    return ::espn::league_key((League) this->schedule_.league);
  const ::espn::Team *first = this->fallback_team_();
  return first != nullptr ? ::espn::league_key(first->league) : "";
}

// From every board update and every so often from loop(): the reminder
// before the start goes by the clock, not by a read.
void GamedayComponent::ha_track_() {
  // Off the Scoreboard nothing goes to Home Assistant (showing.h). Back on
  // it from a picked page, the tracker starts fresh (showing_tick_), so a
  // score from while it was away never fires.
  if (this->showing_ != ::espn::Showing::BOARD || this->standby_)
    return;
  // The finals rotation turns through other games' cards, none of them followed.
  if (this->recap_on_ && !this->demo_playing_())
    return;
  ::espn::HaContext ctx;
  ctx.neutral = this->live_mode_() && !this->live_fallback_ && !this->demo_playing_();
  if (this->favorites_mode_() && this->fav_locked_ && this->fav_shown_ >= 0 && !this->demo_playing_())
    ctx.both_ours = this->fav_rival_(this->fav_[this->fav_shown_]);
  ctx.league = this->ha_league_();
  ctx.now_epoch = this->clock_set_() ? (int64_t) this->time_->timestamp_now() : 0;
  ctx.pregame_minutes = this->pregame_min_;
  ctx.mono_ms = millis();
#ifdef GAMEDAY_DEMO
  // The scripted game: each run has an id of its own (demo.cpp), so it
  // starts, scores and ends like a real one, once. Demo builds are never
  // released, so these reach only a bench or a show floor's automations.
  if (this->demo_playing_()) {
    for (const auto &e : this->ha_tracker_.update(this->game_, ctx))
      this->send_game_event_(e);
    return;
  }
#endif
  for (const auto &e : this->ha_tracker_.update(this->ha_game_(), ctx))
    this->send_game_event_(e);
}

bool GamedayComponent::send_game_event_(const ::espn::HaEvent &e) {
  bool ha = false;
  const char *kind = ::espn::ha_kind_name(e.kind);
  const char *what = e.kind == ::espn::HaKind::LEAD     ? e.change.c_str()
                     : e.kind == ::espn::HaKind::PERIOD ? e.period_name.c_str()
                                                        : e.play.c_str();
  ESP_LOGI(TAG, "Game event %s: %s %s %d-%d", kind, e.team.c_str(), what, e.team_score, e.opponent_score);
  for (auto &cb : this->ha_event_callbacks_)
    cb(e);
  const std::string panel = this->hostname();
#ifdef GAMEDAY_HA_EVENTS
  // Home Assistant takes events from any ESPHome device; only actions need
  // "Allow the device to perform Home Assistant actions". Nothing is sent,
  // and nothing logged, with no Home Assistant connected.
  auto *api = api::global_api_server;
  if (api != nullptr && api->is_connected()) {
    ::espn::HaFields fields = ::espn::ha_event_fields(e);
    fields.emplace_back("panel", ::espn::ha_text(panel));
    const std::string name = std::string("esphome.gameday_") + kind;
    api::HomeassistantActionRequest req;
    // ESPHome 2026.11 turned these fields into ProgmemStringRef, which takes a
    // StringRef only explicitly. Naming each field's own type builds on both.
    using Service = decltype(req.service);
    using Field = decltype(api::HomeassistantServiceMap::key);
    req.service = Service(StringRef(name));
    req.is_event = true;
    req.data.init(fields.size());
    for (const auto &kv : fields) {
      auto &m = req.data.emplace_back();
      m.key = Field(StringRef(kv.first));
      m.value = Field(StringRef(kv.second.data(), kv.second.size()));
    }
    // False with only a log viewer connected: it doesn't take events.
    ha = api->send_homeassistant_action(req);
  }
#endif
  if (!this->hook_url_.empty())
    this->queue_hook_(::espn::ha_webhook_json(e, panel));
  return ha;
}

// The device page's "Send a test event": a made-up score for the game Home
// Assistant follows, or for favorite #1 when there is none, so the owner
// can watch their automation or webhook run.
void GamedayComponent::send_test_event_() {
  ::espn::HaEvent e;
  e.kind = ::espn::HaKind::TEST;
  e.league = this->ha_league_();
  const GameSnapshot *g = &this->ha_game_();
  if ((!g->valid || g->team_abbr.empty()) && !this->fav_.empty() && this->fav_[0].game.valid)
    g = &this->fav_[0].game;
  if (g->valid && !g->team_abbr.empty()) {
    e.event_id = g->event_id;
    e.team = g->team_abbr;
    e.opponent = g->opp_abbr;
    e.team_rgb = ::espn::ha_rgb(g->team_color);
    e.opponent_rgb = ::espn::ha_rgb(g->opp_color);
    e.sport = ::espn::ha_sport(g->sport);
    e.team_score = g->state == GameState::PRE ? 0 : g->team_score;
    e.opponent_score = g->state == GameState::PRE ? 0 : g->opp_score;
    switch (g->sport) {
      case ::espn::Sport::BASEBALL:
        e.play = "home_run";
        e.points = 1;
        break;
      case ::espn::Sport::HOCKEY:
      case ::espn::Sport::SOCCER:
#if SPORT_LACROSSE()
      case ::espn::Sport::LACROSSE:
#endif
        e.play = "goal";
        e.points = 1;
        break;
      case ::espn::Sport::BASKETBALL:
        e.play = "score";
        e.points = 3;
        break;
      case ::espn::Sport::VOLLEYBALL:
        e.play = "set";
        e.points = 1;
        break;
      default:
        e.play = "touchdown";
        e.points = 7;
        break;
    }
  } else {
    const ::espn::Team *first = this->fallback_team_();
    e.team = first != nullptr ? first->abbr : "HOME";
    e.opponent = "AWAY";
    e.sport = ::espn::ha_sport(first != nullptr ? ::espn::league_sport(first->league) : ::espn::Sport::FOOTBALL);
    e.play = "touchdown";
    e.points = 7;
  }
  e.team_score += e.points;
  e.my_team = true;
  this->event_test_ha_ = this->send_game_event_(e);
  this->event_tests_++;
  this->rebuild_state_(&this->last_fields_);  // the page shows whether Home Assistant got it
}

void GamedayComponent::queue_hook_(PsString body) {
  this->hook_queue_.reserve(kHookQueueMax);  // once: the queue never grows past it
  if (this->hook_queue_.size() >= kHookQueueMax) {
    this->hook_queue_.erase(this->hook_queue_.begin());
    this->hook_posts_.dropped++;
  }
  this->hook_queue_.push_back(std::move(body));
}

void GamedayComponent::hook_tick_() {
  if (this->hook_running_) {
    if (!this->hook_task_done_)
      return;
    this->hook_running_ = false;
    const int status = this->hook_task_status_;
    this->hook_posts_.result(this->hook_task_url_, this->hook_url_, status);
    unsigned stack_left = (unsigned) this->hook_task_stack_.load();
    if (status >= 200 && status < 300) {
      ESP_LOGD(TAG, "Webhook: HTTP %d (%u bytes of the post's stack unused)", status, stack_left);
    } else if (status == 0) {
      ESP_LOGW(TAG, "Webhook: no answer from the webhook address (%u bytes of the post's stack unused)", stack_left);
    } else {
      ESP_LOGW(TAG, "Webhook: HTTP %d from the webhook address (%u bytes of the post's stack unused)", status,
               stack_left);
    }
    PsString().swap(this->hook_task_body_);
    this->rebuild_state_(&this->last_fields_);  // the page shows how the last post went
  }
  if (this->hook_queue_.empty())
    return;
  if (this->hook_url_.empty()) {
    this->hook_queue_.clear();
    return;
  }
  if (!network::is_connected())
    return;  // waits for Wi-Fi; the queue's cap keeps it short
  this->hook_task_url_ = this->hook_url_;
  this->hook_task_body_ = std::move(this->hook_queue_.front());
  this->hook_queue_.erase(this->hook_queue_.begin());
  this->hook_task_done_ = false;
  this->hook_running_ = true;
  if (this->hook_task_.is_created()) {
    xTaskNotifyGive(this->hook_task_.get_handle());
    return;
  }
  // Plain HTTP and no response body: the Wi-Fi check's stack size, kept in
  // PSRAM like the logo task's. The new task makes this first post at once.
  if (!this->hook_task_.create(&GamedayComponent::hook_task_fn_, "gameday_hook", 6144, this, 1, true)) {
    ESP_LOGW(TAG, "Webhook: could not start the post task (largest free PSRAM block %u bytes)",
             (unsigned) heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM));
    PsString().swap(this->hook_task_body_);
    this->hook_running_ = false;
    this->hook_posts_.not_started();
    this->rebuild_state_(&this->last_fields_);  // the page says the event was lost
  }
}

void GamedayComponent::hook_task_fn_(void *arg) {
  auto *self = static_cast<GamedayComponent *>(arg);
  while (true) {
    self->hook_post_();
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
  }
}

// The post itself, on the hook task: one try, kHookLimitMs at most for all
// of it. Only the answer's status is kept (hook_send).
void GamedayComponent::hook_post_() {
  const uint32_t since = millis();
  std::string url = this->hook_task_url_;
  std::string host;
#ifdef USE_MDNS
  // homeassistant.local and the like: lwIP would hand the name to the
  // router's DNS, which doesn't know it. Ask mDNS, post to the address it
  // gives, and keep the name in the Host header.
  std::string name = ::espn::hook_mdns_name(url);
  if (!name.empty()) {
    esp_ip4_addr_t addr{};
    size_t b, e;
    if (mdns_query_a(name.c_str(), 2000, &addr) == ESP_OK && ::espn::hook_host_span(url, b, e)) {
      char ip[16];
      snprintf(ip, sizeof(ip), IPSTR, IP2STR(&addr));
      host = url.substr(b, e - b);
      url.replace(b, e - b, ip);
    }
  }
#endif
  esp_http_client_config_t cfg = {};
  cfg.url = url.c_str();
  cfg.method = HTTP_METHOD_POST;
  cfg.disable_auto_redirect = true;
  cfg.user_agent = "GameDayScoreboard";
  cfg.buffer_size = 512;
  cfg.buffer_size_tx = 512;
  int status = 0;
  esp_http_client_handle_t client = esp_http_client_init(&cfg);
  if (client != nullptr) {
    esp_http_client_set_header(client, "Content-Type", "application/json");
    if (!host.empty())
      esp_http_client_set_header(client, "Host", host.c_str());
    status = ::espn::hook_send(client, this->hook_task_body_.data(), (int) this->hook_task_body_.size(), since,
                               ::espn::kHookLimitMs, []() { return millis(); });
    esp_http_client_cleanup(client);
  }
  this->hook_task_status_ = status;
  this->hook_task_stack_ = (uint32_t) uxTaskGetStackHighWaterMark(nullptr) * sizeof(StackType_t);
  this->hook_task_done_ = true;
}

}  // namespace gameday
}  // namespace esphome
