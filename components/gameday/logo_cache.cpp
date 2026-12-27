// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#include "logo_cache.h"

#include "esphome/components/runtime_image/image_decoder.h"
#include "esphome/core/hal.h"
#include "esphome/core/helpers.h"
#include "esphome/core/log.h"
#include "cert_trust.h"
#include "logo_lru.h"
#include "png_lock.h"

namespace esphome::gameday {

static const char *const TAG = "gameday.logo";
static const char *const USER_AGENT = "curl/8.0";
// About four logos per team on screen at once in the busiest playlist, times
// a full favorites list plus live games, with room to spare. Each is ~3 KB.
static const size_t MAX_LOGOS = 48;
// ESPN's PNGs are a few KB; anything far bigger is not a logo.
static const size_t MAX_BODY = 128 * 1024;

class Locked {
 public:
  explicit Locked(SemaphoreHandle_t lock) : lock_(lock) { xSemaphoreTake(lock_, portMAX_DELAY); }
  ~Locked() { xSemaphoreGive(lock_); }

 private:
  SemaphoreHandle_t lock_;
};

void LogoCache::setup() {
  this->lock_ = xSemaphoreCreateMutex();
  this->entries_.reserve(MAX_LOGOS);
}

image::Image *LogoCache::get(std::string_view url, bool own_size) {
  if (url.empty() || this->lock_ == nullptr)
    return nullptr;
  Locked guard(this->lock_);
  uint32_t now = millis();
  for (auto &e : this->entries_) {
    if (std::string_view(e->url) != url)
      continue;
    e->used_ms = now;
    if (e->state == State::READY)
      return &*e->image;
    if (e->state == State::FAILED && ::espn::logo_retry_due(e->failed_ms, e->wait_ms, now)) {
      e->state = State::QUEUED;
      this->start_task_();
    }
    return nullptr;
  }
  this->make_room_();
  auto e = std::make_unique<Entry>();
  e->url.assign(url.data(), url.size());
  e->own_size = own_size;
  e->used_ms = now;
  this->entries_.push_back(std::move(e));
  this->start_task_();
  return nullptr;
}

bool LogoCache::waiting(const std::string &url) {
  if (url.empty() || this->lock_ == nullptr || this->get(url) != nullptr)
    return false;
  Locked guard(this->lock_);
  for (auto &e : this->entries_) {
    if (std::string_view(e->url) == url)
      return e->state != State::FAILED;
  }
  return false;
}

bool LogoCache::downloading() {
  if (this->lock_ == nullptr)
    return false;
  Locked guard(this->lock_);
  for (auto &e : this->entries_) {
    if (e->state == State::QUEUED || e->state == State::LOADING)
      return true;
  }
  return false;
}

bool LogoCache::missing(std::string_view url) {
  if (url.empty() || this->lock_ == nullptr)
    return false;
  Locked guard(this->lock_);
  for (auto &e : this->entries_) {
    if (std::string_view(e->url) == url)
      return e->fails > 0 && e->state != State::READY;
  }
  return false;
}

// Never drops a logo to make room, since only the main loop knows what LVGL
// is drawing; a full cache skips the head start and get() fetches it later.
void LogoCache::prefetch(const std::string &url) {
  if (url.empty() || this->lock_ == nullptr)
    return;
  Locked guard(this->lock_);
  for (auto &e : this->entries_) {
    if (std::string_view(e->url) == url)
      return;
  }
  if (this->entries_.size() >= MAX_LOGOS)
    return;
  auto e = std::make_unique<Entry>();
  e->url.assign(url.data(), url.size());
  e->used_ms = millis();
  this->entries_.push_back(std::move(e));
  this->start_task_();
}

void LogoCache::pin(const std::string &team, const std::string &opponent) {
  if (this->lock_ == nullptr || (team == this->pinned_[0] && opponent == this->pinned_[1]))
    return;
  Locked guard(this->lock_);
  this->pinned_[2] = std::move(this->pinned_[0]);
  this->pinned_[3] = std::move(this->pinned_[1]);
  this->pinned_[0] = team;
  this->pinned_[1] = opponent;
}

bool LogoCache::pinned_url_(std::string_view url) const {
  for (const auto &p : this->pinned_) {
    if (!p.empty() && p == url)
      return true;
  }
  return false;
}

// Main loop, once a second. Asks again for a failed logo that is still on
// screen, and starts the logo task again for anything still queued after it
// could not start, so neither waits for the next board update, which can be
// hours away.
void LogoCache::retry_(uint32_t now) {
  if (now - this->retry_check_ms_ < 1000)
    return;
  this->retry_check_ms_ = now;
  Locked guard(this->lock_);
  bool queued = false;
  for (auto &e : this->entries_) {
    if (e->state == State::FAILED && this->pinned_url_(e->url) &&
        ::espn::logo_retry_due(e->failed_ms, e->wait_ms, now))
      e->state = State::QUEUED;
    queued |= e->state == State::QUEUED;
  }
  if (queued)
    this->start_task_();
}

// Caller holds the lock. Drops the least recently used logo that is idle and
// off screen, so the image it frees is not one LVGL is drawing.
void LogoCache::make_room_() {
  if (this->entries_.size() < MAX_LOGOS)
    return;
  std::vector<::espn::LogoSlot> slots;
  slots.reserve(this->entries_.size());
  for (auto &e : this->entries_) {
    bool busy = e->state == State::QUEUED || e->state == State::LOADING || e->state == State::DOWNLOADED;
    bool pinned = this->pinned_url_(e->url);
    slots.push_back({e->used_ms, busy, pinned});
  }
  int i = ::espn::pick_evict(slots, millis());
  if (i >= 0)
    this->entries_.erase(this->entries_.begin() + i);
}

// Caller holds the lock. Wakes the logo task, starting it the first time.
// When it can't start (no PSRAM left for its stack), retry_() tries again a
// second later.
void LogoCache::start_task_() {
  if (this->task_.is_created()) {
    xTaskNotifyGive(this->task_.get_handle());
    return;
  }
  // Same stack as the ESPN worker: the TLS handshake needs it.
  if (!this->task_.create(&LogoCache::task_fn_, "gameday_logo", 16384, this, 1, true)) {
    if (this->start_fails_ == 0)
      ESP_LOGW(TAG, "Could not start the logo task (largest free PSRAM block %u bytes)",
               (unsigned) heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM));
    if (this->start_fails_ < UINT16_MAX)
      this->start_fails_++;
    return;
  }
  if (this->start_fails_ > 0)
    ESP_LOGI(TAG, "Started the logo task after %u failed tries", (unsigned) this->start_fails_);
  this->start_fails_ = 0;
}

void LogoCache::task_fn_(void *arg) {
  auto *self = static_cast<LogoCache *>(arg);
  while (true) {
    self->run_();
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
  }
}

// Logo task: works through queued logos one at a time, then goes back to
// waiting. It only touches an entry while it is LOADING, and nothing drops a
// busy entry. A logo queued while it works wakes it again, so none waits.
void LogoCache::run_() {
  while (true) {
    Entry *job = nullptr;
    std::string url;
    bool no_dark = false;
    {
      Locked guard(this->lock_);
      for (auto &e : this->entries_) {
        if (e->state == State::QUEUED) {
          job = e.get();
          break;
        }
      }
      if (job == nullptr)
        return;
      job->state = State::LOADING;
      url.assign(job->url.data(), job->url.size());
      no_dark = job->no_dark;
    }
    Bytes body;
    bool throttled = false;
    uint32_t retry_after_ms = 0;
    uint32_t start = millis();
    // Kept under the dark URL, so the next lookup finds it and nothing asks
    // for the missing one again and again. no_dark (the dark address answered
    // 404 and the plain one answered too) skips the dark address from then on;
    // a plain read that got no answer leaves both in play.
    std::string plain;
    int status = 0;
    bool ok = !no_dark && this->download_(url, body, throttled, retry_after_ms, status);
    if (!ok && (no_dark || status == 404)) {
      plain = ::espn::plain_logo_url(url);
      if (!plain.empty()) {
        if (!no_dark)
          ESP_LOGD(TAG, "No dark logo, using %s", plain.c_str());
        ok = this->download_(plain, body, throttled, retry_after_ms, status);
        no_dark = no_dark || ok || status == 404;
      }
    }
    const bool missing = !ok && status == 404;
    size_t bytes = body.size();
    uint32_t wait_ms = 0;
    {
      Locked guard(this->lock_);
      job->no_dark = no_dark;
      if (ok) {
        job->body = std::move(body);
        job->state = State::DOWNLOADED;
      } else {
        job->state = State::FAILED;
        job->failed_ms = millis();
        ::espn::logo_failed(job->fails, job->wait_ms, throttled, retry_after_ms, random_uint32(), missing);
        if (job->fails == 1)
          this->missed_ = true;
        wait_ms = job->wait_ms;
      }
    }
    if (ok) {
      ESP_LOGD(TAG, "Downloaded %s (%u bytes, %u ms)", url.c_str(), (unsigned) bytes, (unsigned) (millis() - start));
    } else if (missing) {
      ESP_LOGW(TAG, "ESPN has no logo at %s, asking again in %u min", (no_dark ? plain : url).c_str(),
               (unsigned) (wait_ms / 60000));
    } else {
      ESP_LOGW(TAG, "Logo download failed after %u ms: %s", (unsigned) (millis() - start), url.c_str());
    }
    this->downloaded_ = true;
  }
}

// One address. On a refusal (403 or 429) sets throttled, and retry_after_ms
// when the reply carried a plain Retry-After. status is the reply's HTTP
// status, 0 with no answer.
bool LogoCache::download_(const std::string &url, Bytes &body, bool &throttled, uint32_t &retry_after_ms,
                          int &status) {
  std::vector<http_request::Header> headers = {
      {"User-Agent", USER_AGENT},
      {"Accept", "image/png,*/*;q=0.8"},
  };
  status = 0;
  ::espn::UnverifiedOk unverified_ok(::espn::Source::LOGOS);
  auto container = this->http_->get(url, headers, {"retry-after"});
  if (container == nullptr)
    return false;
  status = container->status_code;
  if (container->status_code != 200) {
    int code = container->status_code;
    throttled = ::espn::is_throttle_status(code);
    if (throttled)
      retry_after_ms = ::espn::parse_retry_after_ms(container->get_response_header("retry-after"));
    container->end();
    if (code != 404)
      ESP_LOGW(TAG, "HTTP %d for %s", code, url.c_str());
    return false;
  }
  if (container->content_length > 0 && container->content_length <= MAX_BODY)
    body.reserve(container->content_length);
  uint8_t buf[1024];
  while (body.size() < MAX_BODY) {
    int n = container->read(buf, sizeof(buf));
    if (n <= 0)
      break;
    body.insert(body.end(), buf, buf + n);
  }
  container->end();
  this->bytes_downloaded_ += body.size();
  if (body.empty() || (container->content_length > 0 && body.size() < container->content_length))
    return false;
  return true;
}

// Decodes into the entry itself, so the image object lives in PSRAM with it.
// Safe without the lock: the entry is DOWNLOADED until the caller marks it
// READY, so nothing draws it and nothing drops it. px is the side it is
// scaled to fit, 0 for the PNG's own size.
bool LogoCache::decode_(std::optional<Logo> &image, const Bytes &body, int px) {
  std::lock_guard<std::mutex> one(png_lock());
  image.emplace(runtime_image::PNG, image::IMAGE_TYPE_RGB565, image::TRANSPARENCY_ALPHA_CHANNEL, nullptr, false,
                px, px);
  bool ok = image->begin_decode(body.size());
  size_t offset = 0;
  while (ok && offset < body.size()) {
    // feed_data takes a non-const pointer but only reads it.
    int used = image->feed_data(const_cast<uint8_t *>(body.data()) + offset, body.size() - offset);
    if (used < 0) {
      ESP_LOGW(TAG, "Logo decode error: %s", runtime_image::decode_error_to_string(used));
      ok = false;
    }
    if (used <= 0)
      break;
    offset += (size_t) used;
  }
  if (ok)
    ok = image->end_decode();
  if (ok) {
    image->drop_decoder();
  } else {
    image.reset();
  }
  return ok;
}

bool LogoCache::loop() {
  if (this->lock_ == nullptr)
    return false;
  this->retry_(millis());
  if (!this->downloaded_.exchange(false))
    return false;
  bool ready = false;
  while (true) {
    Entry *job = nullptr;
    Bytes body;
    {
      Locked guard(this->lock_);
      for (auto &e : this->entries_) {
        if (e->state == State::DOWNLOADED) {
          job = e.get();
          body = std::move(e->body);
          e->body = {};
          break;
        }
      }
    }
    if (job == nullptr)
      return ready;
    // Only the main loop drops entries, so job stays valid without the lock.
    bool ok = this->decode_(job->image, body, job->own_size ? 0 : this->px_);
    Locked guard(this->lock_);
    if (ok) {
      job->state = State::READY;
      ::espn::logo_loaded(job->fails, job->wait_ms);
      ready = true;
    } else {
      job->state = State::FAILED;
      job->failed_ms = millis();
      ::espn::logo_failed(job->fails, job->wait_ms, false, 0, random_uint32());
      if (job->fails == 1)
        this->missed_ = true;
    }
  }
}

}  // namespace esphome::gameday
