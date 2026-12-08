// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#include "esphome/core/defines.h"
#ifdef USE_GAMEDAY_CRASH_REPORT

// The problem report page, in a file of its own: with it in gameday.cpp,
// that file's literal pool overflowed and the link failed ("l32r: literal
// target out of range", xtensa GCC 14.2 in ESPHome 2026.11.2).

#include "gameday.h"

#include <cstring>
#include <ctime>

#include "esphome/components/crash_report/crash_report.h"
#include "esphome/core/application.h"
#include "esphome/core/log.h"
#include <esp_heap_caps.h>

#ifdef USE_LOGGER
#include "esphome/components/logger/logger.h"
#endif

#ifdef USE_GAMEDAY_SAVED_NETWORKS
#include "esphome/components/saved_networks/saved_networks.h"
#endif

#include "report.h"

namespace esphome {
namespace gameday {

static const char *const TAG = "gameday";

using ::espn::League;

// Room for the reply: about 6 KB of facts, health, Wi-Fi and crash report,
// and the recent log, which escaping makes at most twice as long.
static constexpr size_t REPORT_BUF_SIZE = 2 * crash_report::LOG_SIZE + 8192;

// GET /gameday/report: what a problem report sends, for the device page or
// the app to show the owner and post on only when they press Send. The
// panel never sends it anywhere itself. It leaves out the network names,
// addresses, location, nickname, message, webhook and pictures, and the log
// lines are scrubbed of names, addresses and links (report.h).
//
// On the HTTP task, whose stack is small: the reply is built in report_buf_
// and the log copied into report_log_, both PSRAM and kept, so nothing is
// allocated per request beyond the health and Wi-Fi strings /gameday/state
// also makes. Mode and favorites are read without a lock, as single bytes
// and words the main loop writes: a change landing mid-read shows at worst
// one slot's old team.
void GamedayComponent::handle_report_(AsyncWebServerRequest *request) {
  auto *crash = crash_report::global_crash_report;
  if (this->report_buf_ == nullptr || this->report_log_ == nullptr) {
    // PSRAM only, and kept: falling back to internal RAM would take 56 KB
    // from it for good. With no room the page says so and tries again on
    // the next read.
    if (this->report_buf_ == nullptr)
      this->report_buf_ = static_cast<char *>(heap_caps_malloc(REPORT_BUF_SIZE, MALLOC_CAP_SPIRAM));
    if (this->report_log_ == nullptr)
      this->report_log_ = static_cast<char *>(heap_caps_malloc(crash_report::LOG_SIZE, MALLOC_CAP_SPIRAM));
    if (this->report_buf_ == nullptr || this->report_log_ == nullptr) {
      ESP_LOGE(TAG, "No PSRAM for the problem report");
      request->send(500, "application/json", "{\"error\":\"no room for the report\"}");
      return;
    }
  }
  ::espn::ReportWriter out(this->report_buf_, REPORT_BUF_SIZE);
  out.add("{\"v\":1,\"panel\":\"");
  {
    const std::string &name = App.get_name();
    out.add_escaped(name.data(), name.size());
  }
  out.add("\",\"board\":\"");
  out.add_escaped(crash->variant(), strlen(crash->variant()));
  const time_t now = ::time(nullptr);
  out.addf("\",\"panels\":%u,\"now\":%lld,\"min_kb\":%.1f,\"mode\":%u,\"favs\":[",
           this->panels_ != nullptr ? (unsigned) this->panels_->cols() : 0u, now >= 1700000000 ? (long long) now : 0LL,
           heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL) / 1024.0, (unsigned) this->prefs2_.mode);
  // The four remote slots always, then the rest up to the last one set, as
  // in the settings backup; "" for an empty slot.
  uint8_t fav_n = 4;
  for (uint8_t i = 4; i < FAV_MAX; i++)
    if (this->fav_id_(i) != 0)
      fav_n = i + 1;
  for (uint8_t i = 0; i < fav_n; i++) {
    const uint32_t id = this->fav_id_(i);
    if (id != 0)
      out.addf("%s\"%s:%u\"", i > 0 ? "," : "", ::espn::league_key((League) this->fav_league_(i)), (unsigned) id);
    else
      out.add(i > 0 ? ",\"\"" : "\"\"");
  }
  {
    const std::string health = this->health_json_();
    out.add("],\"health\":");
    out.add(health.data(), health.size());
  }
  {
    const std::string wifi = this->wifi_json_();
    out.add(",\"wifi\":");
    out.add(wifi.data(), wifi.size());
  }
  out.add(",\"crash\":");
  crash->with_record([&out](const crash_report::Record *r) {
    if (r == nullptr) {
      out.add("{\"count\":0}");
      return;
    }
    out.addf("{\"count\":%u,\"reason\":\"%s\",\"time\":%u,\"build_time\":%u,\"version\":\"", (unsigned) r->count,
             crash_report::reason_name(r->reason), (unsigned) r->time, (unsigned) r->build_time);
    out.add_escaped(r->version, strnlen(r->version, crash_report::VERSION_SIZE));
    out.add("\",\"report\":\"");
    out.add_escaped(r->report, strnlen(r->report, crash_report::REPORT_SIZE));
    out.add("\"}");
  });
  uint32_t dropped = 0;
  char *log = this->report_log_;
  size_t n = crash->copy_log(log, crash_report::LOG_SIZE, &dropped);
#ifdef USE_GAMEDAY_SAVED_NETWORKS
  if (auto *nets = saved_networks::global_saved_networks) {
    nets->each_saved([&](const char *ssid) { n = ::espn::scrub_name(log, n, ssid); });
    nets->each_nearby([&](const saved_networks::Nearby &x) { n = ::espn::scrub_name(log, n, x.ssid); });
  }
#endif
  n = ::espn::scrub_patterns(log, n);
  out.addf(",\"log\":{\"ring\":%s,\"dropped\":%u,", crash->log_on() ? "true" : "false", (unsigned) dropped);
#ifdef USE_LOGGER
  // The Log Level select's setting, as ESPHome's number (0 NONE, 1 ERROR,
  // 2 WARN, 3 INFO, up to 7 VERY_VERBOSE). Below WARN the logger drops
  // warnings before the ring sees them, so an empty log then says nothing
  // about how the panel is doing.
  if (logger::global_logger != nullptr)
    out.addf("\"level\":%u,", (unsigned) logger::global_logger->get_log_level());
#endif
  out.add("\"lines\":\"");
  out.add_escaped(log, n);
  out.add("\"}}");
  if (!out.ok()) {
    request->send(500, "application/json", "{\"error\":\"the report did not fit\"}");
    return;
  }
  request->send(200, "application/json", out.c_str());
}

}  // namespace gameday
}  // namespace esphome

#endif  // USE_GAMEDAY_CRASH_REPORT
