// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
//
// Reads the map of the area around the owner's town (area_map.h) as soon as
// the panel has Wi-Fi and a town, on the fetch task like every other read,
// and keeps a copy where there is a storage area (area_map_keep.h). The file
// asked for names the half degree the town is in, never the town.
#include "gameday.h"

#include "esphome/core/defines.h"
#ifdef USE_STORAGE_AREA
#include "esphome/components/storage_area/storage.h"
#endif

namespace esphome::gameday {

static const char *const TAG = "gameday.map";

#ifndef GAMEDAY_AREA_MAP_URL
#define GAMEDAY_AREA_MAP_URL "https://maps.gameday-scoreboard.com/v1/"
#endif
#ifdef ESPHOME_PROJECT_VERSION
static const char *const USER_AGENT = "GameDayScoreboard/" ESPHOME_PROJECT_VERSION;
#else
static const char *const USER_AGENT = "GameDayScoreboard";
#endif

// Main loop, every pass: the town's area, and a piece of the copy to flash.
void GamedayComponent::area_tick_() {
  const uint32_t now = millis();
  if (now - this->area_tick_ms_ < 250)
    return;
  this->area_tick_ms_ = now;
  if (!this->area_ready_) {
    this->area_ready_ = true;
    char dir[32]{};
#ifdef USE_STORAGE_AREA
    if (!storage_area::present() || !storage_area::folder("maps", dir, sizeof(dir)))
      dir[0] = '\0';
#endif
    this->area_.setup(dir);
  }
  const ::espn::AreaId id =
      this->wx_place_known_() ? ::espn::area_of(this->wx_.lat, this->wx_.lon) : ::espn::AreaId{};
  if (this->area_.want(id))
    ESP_LOGI(TAG, "Using the kept map, made %u", (unsigned) this->area_.map()->made());
  const int saved = this->area_.save_piece();
  if (saved > 0)
    ESP_LOGI(TAG, "Map kept for the next start");
  else if (saved < 0)
    ESP_LOGW(TAG, "The map couldn't be kept; the next start reads it again");
}

bool GamedayComponent::area_due_() const {
  return !this->busy_ && !this->demo_playing_() && this->area_.due(millis());
}

void GamedayComponent::start_area_job_() {
  ::espn::reset_in_place(this->job_);
  this->job_.generation = this->generation_;
  this->job_.need_area = true;
  this->job_.area = this->area_.wanted();
  this->start_worker_();
  if (!this->busy_)  // no task could start: wait as after a failed read
    this->area_failed_();
}

// Worker task.
void GamedayComponent::run_area_job_() {
  Job &j = this->job_;
  char name[::espn::kAreaNameMax];
  if (!::espn::area_name(j.area, name))
    return;
  const std::vector<http_request::Header> headers{{"User-Agent", USER_AGENT}};
  auto container = this->http_->get(std::string(GAMEDAY_AREA_MAP_URL) + name, headers, {"retry-after"});
  if (container == nullptr) {
    ESP_LOGW(TAG, "No answer for the map");
    return;
  }
  j.area_status = container->status_code;
  const size_t size = container->content_length;
  if (container->status_code != 200) {
    if (::espn::is_throttle_status(container->status_code))
      j.area_wait_ms = ::espn::parse_retry_after_ms(container->get_response_header("retry-after"));
  } else if (size < ::espn::kAreaHead || size > ::espn::kAreaMaxBytes) {
    ESP_LOGW(TAG, "Not a map: %u bytes", (unsigned) size);
  } else if (!j.area_bytes.alloc(size)) {
    ESP_LOGW(TAG, "No memory for a map of %u bytes", (unsigned) size);
  } else {
    ::espn::ReadPace pace(millis());
    this->bound_read_(pace);
    size_t got = 0;
    while (got < size) {
      const size_t ask = pace.ask(millis(), std::min<size_t>(size - got, 1024));
      const int n = ask == 0 ? 0 : container->read(j.area_bytes.data() + got, ask);
      if (n <= 0)
        break;
      pace.got(n, millis());
      got += (size_t) n;
    }
    j.area_ok = got == size;
    if (!j.area_ok)
      ESP_LOGW(TAG, "The map stopped at %u of %u bytes", (unsigned) got, (unsigned) size);
  }
  container->end();
}

void GamedayComponent::apply_area_job_() {
  Job &j = this->job_;
  const bool ok = j.area_ok && this->area_.take(j.area, j.area_bytes, millis());
  j.area_bytes.reset();
  if (!ok) {
    this->area_failed_();
    return;
  }
  if (const ::espn::AreaMap *m = this->area_.map())
    ESP_LOGI(TAG, "Map read, made %u", (unsigned) m->made());
}

void GamedayComponent::area_failed_() {
  const Job &j = this->job_;
  const uint32_t wait = this->area_.failed(j.area, j.area_status, ::espn::is_throttle_status(j.area_status),
                                           j.area_wait_ms, millis(), random_uint32());
  if (wait != 0)
    ESP_LOGW(TAG, "No map yet (HTTP %d), next try in %us", j.area_status, (unsigned) (wait / 1000));
}

}  // namespace esphome::gameday
