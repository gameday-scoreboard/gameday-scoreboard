// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The media library on the picture card (media_lib.h, media_store.h): which
// of the owner's pictures comes up when, and GET/POST /gameday/library. In
// a file of its own so gameday.cpp's literal pool stays in range.

#include "gameday.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>

#include <esp_http_server.h>
#include <esp_ota_ops.h>
#include <esp_partition.h>
#include <nvs.h>

#include "esphome/core/application.h"

#include "esphome/core/hal.h"
#include "esphome/core/log.h"
#include "message.h"

namespace esphome::gameday {

static const char *const TAG = "gameday.library";

using ::espn::kLibMax;
using ::espn::LibItem;

namespace {

uint32_t hash_text(const std::string &s) {
  uint32_t h = 2166136261u;
  for (char c : s)
    h = (h ^ (uint8_t) c) * 16777619u;
  return h == 0 ? 1 : h;
}

::espn::PicInfo pic_info(const LibItem &it) {
  ::espn::PicInfo p;
  p.kind = it.kind;
  p.w = it.w;
  p.h = it.h;
  p.frames = it.frames;
  p.bytes = it.bytes;
  p.loop_ms = it.loop_ms;
  p.id = it.id;
  return p;
}

// A query value, "" when absent.
std::string arg(AsyncWebServerRequest *request, const char *name) {
  return request->hasParam(name) ? request->arg(name) : std::string();
}

}  // namespace

void GamedayComponent::library_setup_() {
  if (!this->media_.setup())
    return;
  this->lib_items_ = static_cast<LibItem *>(::espn::psram_alloc(sizeof(LibItem) * kLibMax));
  for (int i = 0; i < kLibMax; i++)
    new (&this->lib_items_[i]) LibItem();
  this->lib_fired_ = static_cast<uint16_t *>(::espn::psram_alloc(sizeof(uint16_t) * kLibMax));
  memset(this->lib_fired_, 0xFF, sizeof(uint16_t) * kLibMax);
}

::espn::LibNow GamedayComponent::library_now_() {
  ::espn::LibNow n;
  const ESPTime t = this->time_->now();
  if (!t.is_valid())
    return n;
  n.clock_ok = true;
  n.month = t.month;
  n.day = t.day_of_month;
  n.minute = t.hour * 60 + t.minute;
  const uint32_t ms = millis();
  if (this->lib_morning_until_ms_ != 0 && (int32_t) (this->lib_morning_until_ms_ - ms) > 0) {
    n.morning = true;
    return n;
  }
  // Game day morning: before noon, with a game today that hasn't started,
  // the board's own or a favorite's.
  if (t.hour < 6 || t.hour >= 12)
    return n;
  const int64_t now_epoch = (int64_t) t.timestamp;
  auto today = [&](const GameSnapshot &g) {
    if (!g.valid || g.state != GameState::PRE || g.kickoff_epoch <= now_epoch)
      return false;
    const ESPTime k = ESPTime::from_epoch_local((time_t) g.kickoff_epoch);
    return k.day_of_month == t.day_of_month && k.month == t.month;
  };
  if (today(this->game_)) {
    n.morning = true;
    return n;
  }
  if (this->favorites_mode_())
    for (const auto &e : this->fav_)
      if (!this->fav_off_(e) && today(e.game)) {
        n.morning = true;
        break;
      }
  return n;
}

bool GamedayComponent::library_show_(uint32_t id, LibMode mode) {
  LibItem it;
  ::espn::PsVector<uint8_t> file;
  if (!this->media_.find(id, it) || !this->media_.read(id, file)) {
    ESP_LOGW(TAG, "Picture %u didn't load", (unsigned) id);
    return false;
  }
  this->pic_since_ms_ = millis();
  const bool was = this->pic_shown_;
  this->pic_shown_ = this->pictures_.show_file(pic_info(it), file);
  this->lib_mode_ = this->pic_shown_ ? mode : LibMode::NONE;
  static const char *const kModes[] = {"", "its turn", "pinned", "a rule"};
  if (this->pic_shown_)
    ESP_LOGI(TAG, "Picture card: \"%s\" (%u), %ux%u, %u frames, for %s, up for %u s", it.name, (unsigned) id, it.w,
             it.h, it.frames, kModes[(int) mode], (unsigned) (this->pictures_.page_ms() / 1000));
  else
    ESP_LOGW(TAG, "Picture %u didn't decode", (unsigned) id);
  if (this->pic_shown_ || was)
    this->fire_action_("picture");  // gd_picture_card in firmware/pages/gameday-live.yaml
  return this->pic_shown_;
}

void GamedayComponent::library_hide_() {
  this->pic_since_ms_ = millis();
  this->lib_mode_ = LibMode::NONE;
  if (!this->pic_shown_)
    return;
  this->pictures_.hide();
  this->pic_shown_ = false;
  this->fire_action_("picture");
}

void GamedayComponent::library_won_(const std::string &event_id) {
  if (!this->media_.mounted())
    return;
  const uint32_t h = hash_text(event_id);
  if (h == this->lib_win_event_)
    return;  // emit_ runs again for redraws of the same final
  this->lib_win_event_ = h;
  // After the win screen has had its turn on the board.
  const uint32_t at = millis() + 20 * 1000;
  this->lib_win_due_ms_ = at == 0 ? 1 : at;
  ESP_LOGI(TAG, "Your team won: its pictures come up in 20 s");
}

// What keeps the turns from coming round right now, for the list's
// "waiting" ("" when nothing does). Read on the web server's task from flags
// the main loop writes; a stale answer only misnames a moment.
const char *GamedayComponent::library_waiting_(uint32_t now) const {
  if (this->standby_)
    return "screen off";
  if (this->showing_ == ::espn::Showing::PICKED)
    return "a page is picked";
  if (this->demo_playing_())
    return "demo";
  if (this->last_fields_.game_state == "IN")
    return "game on";
  if (::espn::msg_trouble(this->misses_, this->captive_,
                          ::espn::clock_late(this->clock_set_(), this->since_join_ms_())))
    return "no internet or no clock";
  if (this->splash_ms_ != 0 && now - this->splash_ms_ < this->splash_hold_ms_)
    return "splash";
  if (this->gdcard_shown_)
    return "game day card";
  if (this->msg_shown_ || now - this->msg_since_ms_ < ::espn::kMsgPageMs)
    return "message card";
  if (this->news_shown_ || now - this->news_since_ms_ < ::espn::kMsgPageMs)
    return "news card";
  if (this->list_card_up_())
    return "list card";
  if (this->season_shown_)
    return "season card";
  return "";
}

void GamedayComponent::library_tick_() {
  const uint32_t now = millis();
  // A GIF's frames keep their own time, checked every loop.
  if (this->pic_shown_ && this->pictures_.tick(now))
    this->fire_action_("picture_frame");
  if (now - this->pic_tick_ms_ < 250)
    return;
  this->pic_tick_ms_ = now;
  const uint32_t version = this->media_.version();
  if (version != this->lib_seen_version_) {
    this->lib_seen_version_ = version;
    // The time-of-day marks follow their pictures by id across the copy,
    // through a scratch list in PSRAM, only when the list changed.
    struct Mark {
      uint32_t id;
      uint16_t day;
    };
    const int was = this->lib_count_;
    Mark *marks = static_cast<Mark *>(::espn::psram_alloc(sizeof(Mark) * (was > 0 ? was : 1)));
    for (int i = 0; i < was; i++)
      marks[i] = Mark{this->lib_items_[i].id, this->lib_fired_[i]};
    this->lib_count_ = this->media_.list(this->lib_items_, kLibMax);
    for (int i = 0; i < this->lib_count_; i++) {
      this->lib_fired_[i] = 0xFFFF;
      for (int k = 0; k < was; k++)
        if (marks[k].id == this->lib_items_[i].id)
          this->lib_fired_[i] = marks[k].day;
    }
    ::espn::psram_free(marks);
    // The list's order moved under the turn's place: start the turns over.
    if (this->lib_last_ >= this->lib_count_)
      this->lib_last_ = -1;
  }
  const LibItem *items = this->lib_items_;
  const int n = this->lib_count_;
  int shown = -1;
  if (this->pic_shown_) {
    for (int i = 0; i < n; i++)
      if (items[i].id == this->pictures_.shown_id())
        shown = i;
    // Deleted while it was up, or its pin taken off.
    if (shown < 0 || (this->lib_mode_ == LibMode::PIN && !(items[shown].rules & ::espn::LIB_PIN))) {
      this->library_hide_();
      return;
    }
  }
  // A picture up for a rule, or Show now, stays for its time and goes.
  if (this->lib_mode_ == LibMode::EVENT) {
    if (now - this->pic_since_ms_ >= this->pictures_.page_ms())
      this->library_hide_();
    return;
  }
  const ::espn::LibNow ln = this->library_now_();
  const bool live = this->board_live_();
  // After your team wins.
  if (this->lib_win_due_ms_ != 0 && (int32_t) (now - this->lib_win_due_ms_) >= 0) {
    this->lib_win_due_ms_ = 0;
    const int k = ::espn::lib_next_with(items, n, this->lib_win_last_, ::espn::LIB_WIN);
    if (k >= 0) {
      this->lib_win_last_ = k;
      this->library_show_(items[k].id, LibMode::EVENT);
      return;
    }
  }
  // A time of day, once a day, never over a live game.
  const uint16_t today = (uint16_t) (ln.month * 32 + ln.day);
  const int due = live ? -1 : ::espn::lib_time_due(items, n, ln, this->lib_fired_, today);
  if (due >= 0) {
    this->lib_fired_[due] = today;
    this->library_show_(items[due].id, LibMode::EVENT);
    return;
  }
  // Between games: a pinned picture stays up; otherwise the pictures take
  // turns as the picture card does. Nor over the message or news card (or
  // 10 s after either), the Top 25 card or the season card.
  const bool between = this->card_between_(now) && !this->msg_shown_ &&
                       now - this->msg_since_ms_ >= ::espn::kMsgPageMs && !this->news_shown_ &&
                       now - this->news_since_ms_ >= ::espn::kMsgPageMs && !this->list_card_up_() &&
                       !this->season_shown_;
  const int pin = ::espn::lib_pinned(items, n);
  if (pin >= 0 && this->card_between_(now)) {
    if (!(this->lib_mode_ == LibMode::PIN && shown == pin))
      this->library_show_(items[pin].id, LibMode::PIN);
    return;
  }
  if (this->lib_mode_ == LibMode::PIN) {
    this->library_hide_();  // a game came on
    return;
  }
  const int next = ::espn::lib_next_turn(items, n, this->lib_last_, ln);
  ::espn::MsgTurn turn = ::espn::msg_turn(next >= 0, between, this->pic_shown_, now - this->pic_since_ms_,
                                          ::espn::kPicEveryMin, this->pictures_.page_ms());
  if (turn == ::espn::MsgTurn::NONE)
    return;
  if (turn == ::espn::MsgTurn::SHOW) {
    this->lib_last_ = next;
    if (!this->library_show_(items[next].id, LibMode::TURN))
      this->pic_since_ms_ = now;  // a file that won't load waits for the next turn, which tries the next one
  } else {
    this->library_hide_();
  }
}

// GET: the list. GET ?file=ID: a file as uploaded, sent in pieces. GET
// ?map=1: the partition table. POST a PNG or GIF body (name, r, t, m, d,
// keep in the query): add it. POST delete=ID[,ID...], set=ID (n, r, t, m,
// d, keep), play=ID, or test=win, morning or time (bench: fire that rule
// now) or reset (bench: restart as after a factory reset).
void GamedayComponent::handle_library_(AsyncWebServerRequest *request) {
  if (request->method() == HTTP_GET && request->hasParam("file")) {
    const uint32_t id = strtoul(request->arg("file").c_str(), nullptr, 10);
    LibItem it;
    if (!this->media_.find(id, it)) {
      request->send(404, "application/json", "{\"error\":\"no picture there\"}");
      return;
    }
    ::espn::PsVector<uint8_t> file;
    if (!this->media_.read(id, file)) {
      request->send(500, "application/json", "{\"error\":\"couldn't read it\"}");
      return;
    }
    httpd_req_t *req = *request;
    httpd_resp_set_type(req, ::espn::pic_mime((::espn::PicKind) it.kind));
    // Ids are never reused while the library lives, and a fresh library
    // starts from a random one.
    httpd_resp_set_hdr(req, "Cache-Control", "max-age=86400");
    for (size_t at = 0; at < file.size();) {
      const size_t len = file.size() - at < 4096 ? file.size() - at : 4096;
      if (httpd_resp_send_chunk(req, reinterpret_cast<const char *>(file.data() + at), len) != ESP_OK)
        return;
      at += len;
    }
    httpd_resp_send_chunk(req, nullptr, 0);
    return;
  }
  if (request->method() == HTTP_GET && request->hasParam("map")) {
    // The partition table as the panel reads it, and the slot it runs from,
    // so a bench can check a panel's map without a USB cable.
    PsString out;
    out.reserve(1024);
    char buf[160];
    const esp_partition_t *running = esp_ota_get_running_partition();
    snprintf(buf, sizeof(buf), "{\"running\":\"%s\",\"partitions\":[", running != nullptr ? running->label : "");
    out += buf;
    esp_partition_iterator_t it = esp_partition_find(ESP_PARTITION_TYPE_ANY, ESP_PARTITION_SUBTYPE_ANY, nullptr);
    bool first = true;
    for (; it != nullptr; it = esp_partition_next(it)) {
      const esp_partition_t *p = esp_partition_get(it);
      snprintf(buf, sizeof(buf), "%s{\"label\":\"%s\",\"type\":%d,\"subtype\":%d,\"offset\":%u,\"size\":%u}",
               first ? "" : ",", p->label, (int) p->type, (int) p->subtype, (unsigned) p->address, (unsigned) p->size);
      out += buf;
      first = false;
    }
    esp_partition_iterator_release(it);
    out += "]}";
    request->send(request->beginResponse(200, "application/json", reinterpret_cast<const uint8_t *>(out.data()),
                                          out.size()));
    return;
  }
  if (request->method() == HTTP_GET) {
    // Built into PSRAM: up to 200 items of about 150 bytes.
    PsString out;
    out.reserve(256 + (size_t) this->media_.count() * 160);
    char buf[256];
    snprintf(buf, sizeof(buf),
             "{\"mounted\":%s,\"used\":%u,\"total\":%u,\"max\":%u,\"w\":%d,\"h\":%d,\"frames\":%u,\"showing\":%u,"
             "\"waiting\":\"%s\",\"items\":[",
             this->media_.mounted() ? "true" : "false", (unsigned) this->media_.used(),
             (unsigned) this->media_.total(), (unsigned) ::espn::kLibMaxBytes, ::espn::kPicMaxW, ::espn::kPicMaxH,
             (unsigned) ::espn::kLibMaxFrames,
             (unsigned) (this->pictures_.shown_slot() == ::espn::kPicSlots ? this->pictures_.shown_id() : 0),
             this->library_waiting_(millis()));
    out += buf;
    ::espn::LibItem *items = static_cast<LibItem *>(::espn::psram_alloc(sizeof(LibItem) * kLibMax));
    const int n = this->media_.list(items, kLibMax);
    for (int i = 0; i < n; i++) {
      const LibItem &it = items[i];
      snprintf(buf, sizeof(buf),
               "%s{\"id\":%u,\"n\":\"%s\",\"k\":\"%s\",\"w\":%u,\"h\":%u,\"f\":%u,\"b\":%u,\"ms\":%u,\"r\":%u,\"t\":%u,"
               "\"m\":%u,\"d\":%u,\"keep\":%u}",
               i ? "," : "", (unsigned) it.id, it.name, ::espn::pic_kind_name((::espn::PicKind) it.kind), it.w, it.h,
               it.frames, (unsigned) it.bytes, (unsigned) it.loop_ms, it.rules, it.tod, it.month, it.day, it.keep);
      out += buf;
    }
    ::espn::psram_free(items);
    out += "]}";
    request->send(request->beginResponse(200, "application/json", reinterpret_cast<const uint8_t *>(out.data()),
                                          out.size()));
    return;
  }
  if (request->method() != HTTP_POST) {
    request->send(400, "application/json", "{\"error\":\"GET or POST\"}");
    return;
  }
  if (!this->media_.mounted()) {
    this->media_.abort();
    request->send(404, "application/json", "{\"error\":\"This panel has no room set aside for a picture library.\"}");
    return;
  }
  // The rule fields a request may carry, and which it carried.
  LibItem fields;
  uint8_t mask = 0;
  const std::string name = arg(request, "name").empty() ? arg(request, "n") : arg(request, "name");
  if (!name.empty()) {
    ::espn::lib_set_name(fields, name.c_str());
    mask |= 1;
  }
  if (request->hasParam("r")) {
    fields.rules = (uint8_t) atoi(request->arg("r").c_str());
    mask |= 2;
  }
  if (request->hasParam("t")) {
    fields.tod = (uint16_t) atoi(request->arg("t").c_str());
    mask |= 4;
  }
  if (request->hasParam("m") || request->hasParam("d")) {
    fields.month = (uint8_t) atoi(arg(request, "m").c_str());
    fields.day = (uint8_t) atoi(arg(request, "d").c_str());
    mask |= 8;
  }
  if (request->hasParam("keep")) {
    fields.keep = atoi(request->arg("keep").c_str()) ? 1 : 0;
    mask |= 16;
  }
  if (request->hasParam("delete")) {
    const std::string list = request->arg("delete");
    int deleted = 0;
    for (const char *p = list.c_str(); *p != '\0';) {
      char *end = nullptr;
      const uint32_t id = strtoul(p, &end, 10);
      if (end == p)
        break;
      if (this->media_.remove(id))
        deleted++;
      p = *end == ',' ? end + 1 : end;
    }
    char buf[48];
    snprintf(buf, sizeof(buf), "{\"ok\":true,\"deleted\":%d}", deleted);
    request->send(200, "application/json", buf);
    return;
  }
  if (request->hasParam("set")) {
    const uint32_t id = strtoul(request->arg("set").c_str(), nullptr, 10);
    if (!this->media_.update(id, fields, mask)) {
      request->send(404, "application/json", "{\"error\":\"no picture there\"}");
      return;
    }
    request->send(200, "application/json", "{\"ok\":true}");
    return;
  }
  if (request->hasParam("play")) {
    const uint32_t id = strtoul(request->arg("play").c_str(), nullptr, 10);
    LibItem it;
    if (!this->media_.find(id, it)) {
      request->send(404, "application/json", "{\"error\":\"no picture there\"}");
      return;
    }
    this->defer([this, id]() { this->library_show_(id, LibMode::EVENT); });
    request->send(200, "application/json", "{\"ok\":true}");
    return;
  }
  if (request->hasParam("test")) {
    // Bench: the rules tied to a game or the clock, fired now.
    const std::string what = request->arg("test");
    if (what == "win") {
      static uint32_t n = 0;
      const std::string event = "bench-win-" + std::to_string(++n);
      this->defer([this, event]() {
        this->library_won_(event);
        this->lib_win_due_ms_ = millis() | 1;
      });
    } else if (what == "morning") {
      this->defer([this]() { this->lib_morning_until_ms_ = (millis() + 10u * 60u * 1000u) | 1; });
    } else if (what == "time") {
      // Every time-of-day picture fires again today, at its minute.
      this->defer([this]() {
        if (this->lib_fired_ != nullptr)
          memset(this->lib_fired_, 0xFF, sizeof(uint16_t) * kLibMax);
      });
    } else if (what == "reset") {
      // What the next boot after a factory reset sees: the store's marker in
      // the settings flash gone, the media area as it was. Only the marker
      // goes, so the panel keeps its Wi-Fi and settings for the bench.
      this->defer([]() {
        nvs_handle_t h;
        if (nvs_open("gd_media", NVS_READWRITE, &h) == ESP_OK) {
          nvs_erase_key(h, "mark");
          nvs_commit(h);
          nvs_close(h);
        }
        ESP_LOGI(TAG, "Bench: the media marker is erased; restarting as after a factory reset");
        App.safe_reboot();
      });
    } else {
      request->send(400, "application/json", "{\"error\":\"test is win, morning, time or reset\"}");
      return;
    }
    request->send(200, "application/json", "{\"ok\":true}");
    return;
  }
  // An upload: handleBody wrote it to a file as it arrived.
  if (!(mask & 2))
    fields.rules = ::espn::LIB_BETWEEN;
  uint32_t id = 0;
  const std::string error = this->media_.commit(fields, id);
  if (!error.empty()) {
    ESP_LOGW(TAG, "Picture refused: %s", error.c_str());
    request->send(400, "application/json", ("{\"error\":\"" + error + "\"}").c_str());
    return;
  }
  // Up now, so the owner sees it on the panel.
  this->defer([this, id]() { this->library_show_(id, LibMode::EVENT); });
  char buf[48];
  snprintf(buf, sizeof(buf), "{\"ok\":true,\"id\":%u}", (unsigned) id);
  request->send(200, "application/json", buf);
}

}  // namespace esphome::gameday
