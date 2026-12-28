// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#pragma once

#include <atomic>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <esp_heap_caps.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

#include "esphome/components/http_request/http_request.h"
#include "esphome/components/runtime_image/runtime_image.h"
#include "esphome/core/static_task.h"
#include "psram.h"

namespace esphome::gameday {

using ::espn::psram_alloc;
using ::espn::psram_free;
using ::espn::PsramAllocator;

// Team logos, downloaded and decoded once, then kept in PSRAM until the
// panel restarts. Downloads run on their own task so a slow logo server can
// only delay a logo, never the main loop. Decoding stays on the main loop
// because ESPHome's PNG decoder feeds the main loop's watchdog.
//
// The logo task starts with the first logo and then waits for the next one,
// its stack in PSRAM. A list of 16 favorites queues 30 or more logos while
// the ESPN worker reads one favorite after another, so with its stack in
// internal RAM the two 16 KB stacks were up at once for the whole rescan and
// left too small a block for the next worker. The task only downloads into
// PSRAM, and a task that never writes flash may keep its stack there.
//
// Everything a logo allocates goes to PSRAM, not just its pixels. Plain new
// and malloc only use internal RAM in this build, so the PNG download and
// each entry's small objects used to land there, and a full cache broke
// internal RAM into pieces too small for the 16 KB fetch task stack it then
// held.
class LogoCache {
 public:
  void set_http(http_request::HttpRequestComponent *http) { this->http_ = http; }
  // The size logos are kept at, 32 px a side unless set before setup().
  // ESPN sends 64 px, so 64 keeps every pixel and 32 halves them.
  void set_px(int px) { this->px_ = px; }
  int px() const { return this->px_; }
  void setup();
  // Any task. Starts downloading a logo the board is about to ask for.
  void prefetch(const std::string &url);

  // The rest is main loop only.

  // The decoded logo, or nullptr while it is still missing; a miss starts a download.
  // own_size keeps a picture at the size it arrives in, for one asked for at
  // the size it is drawn; the first get() of a URL decides.
  image::Image *get(std::string_view url, bool own_size = false);
  // True for a picture that failed and hasn't loaded since, also while it is
  // asked for again. False for one never asked for.
  bool missing(std::string_view url);
  // True while the logo is still on its way. A miss starts it, as get() does;
  // a failed logo is not on its way.
  bool waiting(const std::string &url);
  // True while any logo is queued or downloading.
  bool downloading();
  // The two URLs about to be shown. They and the two before them are never
  // dropped, so nothing LVGL may still point at is freed.
  void pin(const std::string &team, const std::string &opponent);
  // Decodes finished downloads, retries failed logos that are on screen and
  // starts the logo task again if it could not start.
  // True when at least one logo became ready.
  bool loop();
  // True once after a logo that had not failed before couldn't be loaded:
  // time for the board to show that team's letters (missing()).
  bool take_missed() { return this->missed_.exchange(false); }
  // Logo bytes downloaded since boot, any task.
  uint32_t bytes_downloaded() const { return this->bytes_downloaded_.load(); }

 protected:
  using Bytes = std::vector<uint8_t, PsramAllocator<uint8_t>>;
  using Url = std::basic_string<char, std::char_traits<char>, PsramAllocator<char>>;

  // ESPHome's RuntimeImage (2026.10) keeps its decoder after a decode so the
  // next one can reuse it. A cached logo is decoded once, and a PNG decoder
  // holds about 44 KB of PSRAM (pngle's inflate dictionary), so it goes with
  // the decode.
  struct Logo : runtime_image::RuntimeImage {
    using RuntimeImage::RuntimeImage;
    void drop_decoder() { this->decoder_.reset(); }
  };

  enum class State : uint8_t { QUEUED, LOADING, DOWNLOADED, READY, FAILED };
  struct Entry {
    static void *operator new(size_t size) { return psram_alloc(size); }
    static void operator delete(void *p) { psram_free(p); }

    Url url;
    Bytes body;  // the PNG, from the task to the main loop
    std::optional<Logo> image;
    State state{State::QUEUED};
    bool own_size{false};  // decoded at the PNG's size, not px_
    uint8_t fails{0};  // failures in a row, for the wait
    // ESPN answered 404 for the dark logo: ask for the plain one alone.
    bool no_dark{false};
    uint32_t used_ms{0};
    uint32_t failed_ms{0};
    uint32_t wait_ms{0};  // how long after failed_ms to ask again
  };

  static void task_fn_(void *arg);
  void run_();
  bool download_(const std::string &url, Bytes &body, bool &throttled, uint32_t &retry_after_ms, int &status);
  bool decode_(std::optional<Logo> &image, const Bytes &body, int px);
  void make_room_();
  void start_task_();
  bool pinned_url_(std::string_view url) const;
  void retry_(uint32_t now);

  http_request::HttpRequestComponent *http_{nullptr};
  int px_{32};
  // Guards entries_ and every Entry's state and body.
  SemaphoreHandle_t lock_{nullptr};
  std::vector<std::unique_ptr<Entry>> entries_;
  std::string pinned_[4];  // current pair, then the pair before
  uint32_t retry_check_ms_{0};
  StaticTask task_;
  uint16_t start_fails_{0};  // failed task starts in a row
  std::atomic<bool> downloaded_{false};
  std::atomic<bool> missed_{false};  // a logo's first failure in a row
  std::atomic<uint32_t> bytes_downloaded_{0};
};

}  // namespace esphome::gameday
