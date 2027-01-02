// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#include "gameday.h"

#include "esphome/components/json/json_util.h"
#include "in_place.h"

#include <utility>
#include "esphome/components/network/util.h"
#include "esphome/core/application.h"
#include "esphome/core/hal.h"
#include "esphome/core/helpers.h"
#include "esphome/core/log.h"

#include <cstring>
#include <new>
#include <optional>
#include <type_traits>
#include <strings.h>
#include <vector>

#include "cert_trust.h"
#include "f1_circuits.h"
#include "forwarded_read.h"
#include "gzip_stream.h"
#include "logo_lru.h"
#include "panel_text.h"
#include "racing_big.h"
#include "reply_end.h"
#include "timezones.h"
#include "timezones_parsed.h"

// A panel's zone is a position in kTimezones that also indexes the parsed
// table, so the two must have a row for every zone.
static_assert(::espn::kTimezonesParsedCount == ::espn::kTimezoneCount,
              "timezones_parsed.h is out of date; run scripts/build_timezones.py");

#ifdef GAMEDAY_TZ_PARSED
#include "esphome/components/time/posix_tz.h"
#endif
#ifdef USE_STORAGE_AREA
#include "esphome/components/storage_area/storage.h"
#endif
#ifdef USE_UPDATE
#include "esphome/components/update/update_entity.h"
#include <esp_ota_ops.h>
#include <esp_system.h>
#endif
#ifdef USE_GAMEDAY_SAVED_NETWORKS
#include "esphome/components/saved_networks/saved_networks.h"
#endif
#ifdef USE_GAMEDAY_CRASH_REPORT
#include "esphome/components/crash_report/crash_report.h"
#endif
#ifdef USE_WIFI
#include "esphome/components/wifi/wifi_component.h"
#include <esp_event.h>
#include <esp_wifi.h>
#endif

#include <esp_attr.h>
#include <esp_heap_caps.h>
#include <esp_http_client.h>
#if CONFIG_MBEDTLS_CERTIFICATE_BUNDLE
#include <esp_crt_bundle.h>
#endif
#include <esp_sntp.h>
#include <lwip/netdb.h>
#include <lwip/sockets.h>
#include <esp_system.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <sys/time.h>

namespace esphome {
namespace gameday {

static const char *const TAG = "gameday";

static_assert(::espn::kResetPowerOn == ESP_RST_POWERON && ::espn::kResetSoftware == ESP_RST_SW &&
                  ::espn::kResetPanic == ESP_RST_PANIC && ::espn::kResetWdt == ESP_RST_WDT &&
                  ::espn::kResetBrownout == ESP_RST_BROWNOUT && ::espn::kResetUsb == ESP_RST_USB &&
                  ::espn::kResetPowerGlitch == ESP_RST_PWR_GLITCH && ::espn::kResetCpuLockup == ESP_RST_CPU_LOCKUP,
              "health.h reset reasons no longer match esp_reset_reason_t");

// How a game of Keep score found the panel (keep_score.h, keep_found_word), kept
// over a restart but not a power cut, as night_rtc below is. Main loop only.
// It stays above the other records: GCC 14.2 and 15.2 put the first one declared
// last in RTC memory (seen in the ELF), so the update that brings it leaves the
// rest where the last build wrote them, and a panel that was off stays off.
RTC_NOINIT_ATTR static uint32_t keep_found_rtc;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables)

// Survives a restart, a crash and a watchdog (health.h)
RTC_NOINIT_ATTR static ::espn::BootLog boot_log;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables)
// Set by forget_dark(), for the restart it comes before: setup needs the screen.
static bool light_next_start = false;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables)
// asleep_at_boot() left the panel off as it was when it restarted itself.
static bool still_dark = false;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables)

// A skipped night, the night's light and the wake's state, over the panel's
// own restart (kept_rtc.h).
RTC_NOINIT_ATTR static ::espn::NightRtc night_rtc;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables)
RTC_NOINIT_ATTR static ::espn::WakeRtc wake_rtc;    // NOLINT(cppcoreguidelines-avoid-non-const-global-variables)

// The panel's UTC offset at an epoch, from its timezone: the local time
// there read as if it were UTC, less the epoch.
static int32_t utc_offset_at(int64_t epoch) {
  ESPTime t = ESPTime::from_epoch_local((time_t) epoch);
  t.recalc_timestamp_utc();
  return (int32_t) ((int64_t) t.timestamp - epoch);
}

// ESPN's edge returns 403 to most unfamiliar agents, ESPHome's own among
// them, but accepts curl.
static const char *const USER_AGENT = "curl/8.0";
// What every ESPN read accepts, and the reply headers it keeps (lower case,
// as the readers ask for them).
static const char *const ESPN_ACCEPT = "application/json";
static const char *const ESPN_KEEP[] = {"retry-after", "content-encoding"};
// adsb.lol and adsbdb ask callers to say who they are.
#ifdef ESPHOME_PROJECT_VERSION
static const char *const FL_USER_AGENT = "GameDayScoreboard/" ESPHOME_PROJECT_VERSION " (+https://gameday-scoreboard.com)";
#else
static const char *const FL_USER_AGENT = "GameDayScoreboard (+https://gameday-scoreboard.com)";
#endif

static const uint32_t MINUTE = 60 * 1000;
static const uint32_t SCHEDULE_INTERVAL = 6 * 60 * MINUTE;
static const uint32_t PRE_FAR_INTERVAL = 15 * MINUTE;
static const uint32_t PRE_NEAR_INTERVAL = MINUTE;
// ESPN's day scoreboard changes about every 10 s (its cache-control max-age
// counts down from 10) and its clock once a play, so the single-game read
// (max-age 1) gains little from going faster.
static const uint32_t IN_INTERVAL = 10 * 1000;
static const uint32_t POST_INTERVAL = MINUTE;
static const uint32_t POST_LINGER = 30 * MINUTE;
// For the panel's own trouble (a fetch task that never finished or could not
// start). A failed ESPN read backs off instead (back_off_).
static const uint32_t RETRY_INTERVAL = MINUTE;
// The longest one message list read keeps reading (run_msg_job_).
static const uint32_t MSG_READ_LIMIT = 30 * 1000;
// Wi-Fi and the clock are re-checked this often at boot: every second waited
// here is a second of boot screen.
static const uint32_t NOT_READY_INTERVAL = 500;
// With Wi-Fi up and the clock still unset, the time server is asked again this
// often. lwIP's own wait for a reply is 15 s, so a slow answer is never cut off.
static const uint32_t SNTP_ASK_INTERVAL = 15 * 1000;
// A time server usually answers within about a second of Wi-Fi. With none
// this long after (a network that blocks NTP, or a slow one), the clock is set
// from the Date header of an ESPN reply instead, and a failed read is tried
// again this often. Any ESPN URL will do: only the headers are read.
static const uint32_t HTTP_CLOCK_WAIT = 5 * 1000;
static const uint32_t HTTP_CLOCK_RETRY = 30 * 1000;
static const char *const HTTP_CLOCK_URL = "https://site.api.espn.com/apis/site/v2/sports/football/nfl/scoreboard";
static const int64_t PRE_NEAR_SECONDS = 60 * 60;
static const uint32_t NO_LIVE_RESCAN = 2 * MINUTE;
// Install updates automatically: how often loop() looks.
static const uint32_t AUTO_UPDATE_TICK = 10 * 1000;
// After an install, how long the new firmware runs before the update counts
// as taken: past safe_mode's one minute, when the bootloader can no longer
// roll it back.
static const uint32_t UPDATE_GOOD_BOOT = 2 * MINUTE;
// The Wi-Fi signal is read this often; each minute keeps the mean.
static const uint32_t WIFI_SAMPLE_INTERVAL = 10 * 1000;
// A college scan is ~750KB on a Saturday. With nothing live it waits for the
// next kickoff instead of re-reading every 2 minutes, but never longer than
// this, so a moved kickoff is still picked up, nor past the change of day
// (no_live_rescan_ms).
static const uint32_t NO_GAMES_RESCAN = 3 * 60 * MINUTE;
// How long the loop waits on a worker task before writing it off. Most jobs
// chain at most two requests (schedule then game, or the NFL then the NCAA
// scoreboard); loop() gives the ones that chain more 60s for each.
// http_request in gameday-common.yaml allows each one 20s, with a 30s
// watchdog_timeout as the hard ceiling, so two requests can legitimately spend
// 60s on the network alone. Add the TLS handshakes and the streamed parse of a
// Saturday NCAA scoreboard and the old 60s deadline was under the worst honest
// case, not over it. 2 x watchdog_timeout for the network plus 60s for
// handshakes and parsing leaves only a genuinely wedged worker here.
static const uint32_t WORKER_DEADLINE = 120 * 1000;
// Days of league scoreboards read to find a team's next game when ESPN's team
// endpoint still names a finished one (leagues without a season list).
static const int LOOKAHEAD_DAYS = 3;

// Home Assistant's Mode select (select.py). The older live modes 1 to 3
// show as Live games.
static const char *const MODE_FAVORITES = "Favorite teams";
static const char *const MODE_LIVE = "Live games";
static const char *mode_option(uint8_t m) { return m == (uint8_t) Mode::FAVORITES ? MODE_FAVORITES : MODE_LIVE; }
static const uint32_t FAV_TICK = 1000;  // playlist / lock decisions re-run this often
static const uint32_t FINAL_TICK = 500;  // reads held back by a plain final look again this often
// A live favorite that is not on the board is polled this often, for Jump to
// the action and the score banner. One game's read is 8 to 20 KB.
static const uint32_t FAV_SIDE_INTERVAL = 30 * 1000;
// A fetch task's kept ESPN connection (kept_conn_()) closes after this long
// without a read: past a live game's 10 s poll and a 5 s Switch every, under
// the 30 s ESPN keeps an idle connection, and it gives the 5 to 12 KB of
// internal heap back soon after the game ends.
static const uint32_t KEPT_CONN_IDLE_MS = 15 * 1000;

// One ESPN read's gzip state, made before the request goes out. It takes the
// inflater's 44 KB (gz::Work: a 32 KB window, the decompressor, 1 KB of
// input) from PSRAM for this read only and frees it when it goes out of
// scope, so nothing new stays in internal RAM between reads. open_() asks
// ESPN for gzip only when that allocation worked. A build with
// GAMEDAY_NO_GZIP defined reads ESPN uncompressed, for bench comparisons.
class EspnFetch {
 public:
  EspnFetch() : start_ms_(millis()) {
#if defined(USE_PSRAM) && !defined(GAMEDAY_NO_GZIP)
    this->work_ = static_cast<gz::Work *>(heap_caps_malloc(sizeof(gz::Work), MALLOC_CAP_SPIRAM));
#endif
  }
  ~EspnFetch() { heap_caps_free(this->work_); }
  EspnFetch(const EspnFetch &) = delete;
  EspnFetch &operator=(const EspnFetch &) = delete;

  gz::Work *work() const { return this->work_; }
  uint32_t start_ms() const { return this->start_ms_; }

 private:
  gz::Work *work_{nullptr};
  uint32_t start_ms_;
};

// One connection kept open across several reads of one host (a new TLS
// handshake costs about 0.7 s, a read on an open connection about 50 ms).
// An F1 round reads its order, its status and up to 22 drivers' statistics
// on one, closed at the end of the round. Each fetch task keeps another for
// the scoreboard, schedule, game and score strip reads (kept_conn_()),
// closed after KEPT_CONN_IDLE_MS without a read. open_() sends a read over
// it when given one, so its status, a refusal and its Retry-After are
// handled exactly as for every other ESPN read. Fetch task only. ESPN drops
// an idle connection within 30 s anyway, and an open one holds 5 to 12 KB
// of internal heap.
class EspnConn {
 public:
  EspnConn() = default;
  ~EspnConn() { this->close(); }
  EspnConn(const EspnConn &) = delete;
  EspnConn &operator=(const EspnConn &) = delete;

  // Sends a GET, asking for gzip when gzip is set, with open_()'s headers
  // (ESPN_ACCEPT, the client's USER_AGENT) and keeping the reply headers
  // ESPN_KEEP names. Returns the reply once its headers are in, whatever its
  // status, or nullptr when no answer came. A request on a connection the
  // server had already closed gets one more try on a new connection.
  std::shared_ptr<http_request::HttpContainer> get(const std::string &url, bool gzip, uint32_t timeout_ms);
  // Connections opened so far.
  uint32_t connects() const { return this->connects_; }
  // The job's stop, for the replies get() makes from now on: once it is
  // up, a reply's end() closes without reading the rest of the body.
  void set_stop(const ::espn::ReadStop &stop) { this->stop_ = stop; }
  // A client is set up, open or not: its buffers are held.
  bool is_open() const { return this->client_ != nullptr; }
  // The open connection's server is one the panel could verify, or a bench's
  // plain http one. False for one it reads anyway (cert_trust.h).
  bool vouched() const { return this->vouched_; }
  // Frees the client, its buffers and its socket. The next get() opens anew.
  void close() {
    if (this->client_ != nullptr)
      esp_http_client_cleanup(this->client_);
    this->client_ = nullptr;
    this->live_ = false;
  }

 private:
  class Reply;
  static esp_err_t event_(esp_http_client_event_t *evt);

  esp_http_client_handle_t client_{nullptr};
  // While a reply's headers come in, the reply that keeps them.
  Reply *reply_{nullptr};
  // Whether client_ asks for gzip now; set with the client, changed only when
  // a read wants the other (setting a header frees and copies its value).
  bool gzip_set_{false};
  bool live_{false};  // a connection is open from an earlier read
  bool https_{false};  // the client was set up for https (its certificates)
  bool vouched_{true};  // set at each connect
  uint32_t connects_{0};
  ::espn::ReadStop stop_;
};

// A reply on an EspnConn. end() reads what's left of a short body so the
// connection can carry the next read, or closes it.
class EspnConn::Reply : public http_request::HttpContainer {
 public:
  Reply(esp_http_client_handle_t client, bool *live, const ::espn::ReadStop &stop)
      : client_(client), live_(live), stop_(stop) {}
  ~Reply() override { this->end(); }

  int read(uint8_t *buf, size_t max_len) override {
    if (this->client_ == nullptr || HttpContainer::is_read_complete())
      return 0;
    int n = esp_http_client_read(this->client_, (char *) buf, (int) max_len);
    if (n > 0)
      this->bytes_read_ += (size_t) n;
    return n;
  }
  bool is_read_complete() const override {
    if (HttpContainer::is_read_complete())
      return true;
    return this->is_chunked_ && this->client_ != nullptr && esp_http_client_is_complete_data_received(this->client_);
  }
  void end() override {
    if (this->client_ == nullptr)
      return;
    // A parse stops at the document's end, and the inflater before gzip's
    // trailer: the few bytes after it come off here. More than that, a
    // reply that would close the connection anyway, or a read the job's
    // time limit or abort stopped, closes it now: one more read off a link
    // that trickles can take minutes (read_pace.h, drain_ask).
    uint8_t buf[128];
    const uint32_t start = millis();
    size_t drained = 0;
    while (!this->is_read_complete() && drained < 4096 && millis() - start < 500) {
      const size_t left = this->content_length > this->bytes_read_ ? this->content_length - this->bytes_read_ : 0;
      const size_t ask = ::espn::drain_ask(this->stop_.up(millis()), sizeof(buf),
                                           !this->is_chunked_ && this->content_length > 0, left);
      if (ask == 0)
        break;
      int n = this->read(buf, ask);
      if (n <= 0)
        break;
      drained += (size_t) n;
    }
    if (!::espn::end_reply(this->client_, this->is_read_complete()))
      *this->live_ = false;
    this->client_ = nullptr;
  }
  void add_header(std::string name, const char *value) { this->response_headers_.push_back({std::move(name), value}); }
  void set_reply(int status, int64_t length) {
    this->status_code = status;
    this->content_length = length > 0 ? (size_t) length : 0;
    this->set_chunked(esp_http_client_is_chunked_response(this->client_));
  }

 private:
  esp_http_client_handle_t client_;
  bool *live_;
  ::espn::ReadStop stop_;  // the job's stop when the read was sent
};

esp_err_t EspnConn::event_(esp_http_client_event_t *evt) {
  auto *self = static_cast<EspnConn *>(evt->user_data);
  if (self == nullptr)
    return ESP_OK;
  if (evt->event_id == HTTP_EVENT_ON_CONNECTED) {
    self->connects_++;
    // The handshake just ran on this task (esp_http_client_open).
    self->vouched_ = !self->https_ || !::espn::handshake_unverified();
  } else if (evt->event_id == HTTP_EVENT_ON_HEADER && self->reply_ != nullptr && evt->header_key != nullptr &&
           evt->header_value != nullptr) {
    for (const char *keep : ESPN_KEEP)
      if (strcasecmp(evt->header_key, keep) == 0) {
        self->reply_->add_header(keep, evt->header_value);
        break;
      }
  }
  return ESP_OK;
}

std::shared_ptr<http_request::HttpContainer> EspnConn::get(const std::string &url, bool gzip, uint32_t timeout_ms) {
  if (!network::is_connected())
    return nullptr;
  // The client changes host by itself (esp_http_client_set_url closes the
  // old connection), but its certificates were set up for the first URL's
  // scheme: a bench's http root, then ESPN's https one, needs a new client.
  const bool https = strncasecmp(url.c_str(), "https:", 6) == 0;
  if (this->client_ != nullptr && https != this->https_)
    this->close();
  for (int attempt = 0; attempt < 2; attempt++) {
    if (this->client_ == nullptr) {
      esp_http_client_config_t cfg = {};
      cfg.url = url.c_str();
      cfg.method = HTTP_METHOD_GET;
      cfg.timeout_ms = (int) timeout_ms;
      cfg.disable_auto_redirect = true;
#if CONFIG_MBEDTLS_CERTIFICATE_BUNDLE
      if (https)
        cfg.crt_bundle_attach = esp_crt_bundle_attach;
#endif
      cfg.buffer_size = 2048;  // http_request's buffer_size_rx (gameday-common.yaml)
      cfg.user_agent = USER_AGENT;
      cfg.event_handler = &EspnConn::event_;
      cfg.user_data = this;
      this->client_ = esp_http_client_init(&cfg);
      if (this->client_ == nullptr)
        return nullptr;
      this->https_ = https;
      esp_http_client_set_header(this->client_, "Accept", ESPN_ACCEPT);
      this->gzip_set_ = false;
    } else if (esp_http_client_set_url(this->client_, url.c_str()) != ESP_OK) {
      return nullptr;
    }
    // Headers stay set on the client from one read to the next, so only a
    // change of gzip touches them: setting one frees its value and copies it
    // anew (IDF's http_header_set), in internal RAM.
    if (gzip != this->gzip_set_) {
      if (gzip)
        esp_http_client_set_header(this->client_, "Accept-Encoding", "gzip");
      else
        esp_http_client_delete_header(this->client_, "Accept-Encoding");
      this->gzip_set_ = gzip;
    }
    esp_http_client_set_timeout_ms(this->client_, (int) timeout_ms);
    auto reply = std::make_shared<Reply>(this->client_, &this->live_, this->stop_);
    this->reply_ = reply.get();
    const bool reused = this->live_;
    int64_t length = -1;
    if (esp_http_client_open(this->client_, 0) == ESP_OK)
      length = esp_http_client_fetch_headers(this->client_);
    this->reply_ = nullptr;
    const int status = esp_http_client_get_status_code(this->client_);
    if (length >= 0 && status > 0) {
      this->live_ = true;
      reply->set_reply(status, length);
      return reply;
    }
    // No answer. On a connection already open the server may have closed it
    // meanwhile: try once more on a new one. On a new one, give up.
    esp_http_client_close(this->client_);
    this->live_ = false;
    if (!reused)
      return nullptr;
  }
  return nullptr;
}

// Feeds ArduinoJson straight from the HTTP socket so a scoreboard document
// never has to sit in RAM as a whole, inflating it on the way when the reply
// is gzip. Adds the bytes it took off the wire to `counter` when done.
class ContainerReader final : public ::espn::ByteSource {
 public:
  // abort: a flag the main loop sets to stop the read (the main loop's
  // job_moot_), as at the end of the body; nullptr reads to the end.
  // fetch: the read's EspnFetch, for a gzip reply; nullptr reads the body as
  // it is.
  ContainerReader(std::shared_ptr<http_request::HttpContainer> container, std::atomic<uint64_t> &counter,
                  const std::atomic<bool> *abort = nullptr, const EspnFetch *fetch = nullptr)
      : container_(std::move(container)),
        counter_(counter),
        pace_(millis()),
        start_ms_(fetch != nullptr ? fetch->start_ms() : millis()) {
    this->pace_.add_abort(abort);
    if (fetch != nullptr && fetch->work() != nullptr &&
        gz::is_gzip_encoding(this->container_->get_response_header("content-encoding").c_str()))
      this->inflate_.emplace(this->wire_, fetch->work());
  }
  ~ContainerReader() { this->counter_ += this->total_; }
  ContainerReader(const ContainerReader &) = delete;
  ContainerReader &operator=(const ContainerReader &) = delete;

  // The one reader type the parse templates are built for (byte_source.h).
  ::espn::ByteSource &source() { return *this; }

  size_t total() const { return this->total_; }  // bytes on the wire

  // For the log: bytes on the wire, the JSON bytes when the reply was gzip,
  // and the time since the request.
  const char *stats() {
    unsigned ms = (unsigned) (millis() - this->start_ms_);
    if (this->inflate_)
      snprintf(this->stats_, sizeof(this->stats_), "%u bytes gzip, %u JSON, %u ms", (unsigned) this->total_,
               (unsigned) this->json_total_, ms);
    else
      snprintf(this->stats_, sizeof(this->stats_), "%u bytes, %u ms", (unsigned) this->total_, ms);
    return this->stats_;
  }

  // The read's stops (read_pace.h): GamedayComponent::bound_read_ adds the
  // job's time limit and its fetch slot's abort.
  ::espn::ReadPace &pace() { return this->pace_; }
  bool timed_out() const { return this->pace_.timed_out(); }
  bool aborted() const { return this->pace_.aborted(); }
  bool cut() const { return this->pace_.cut(); }

 private:
  // The socket, for gz::Inflate.
  struct Wire {
    ContainerReader *r;
    int read(uint8_t *buf, size_t max) { return this->r->wire_read_(buf, max); }
  };

  // Bytes off the socket, stopping at the time limit or an abort flag.
  int wire_read_(uint8_t *buf, size_t max) {
    const size_t ask = this->pace_.ask(millis(), max);
    if (ask == 0)
      return 0;
    int n = this->container_->read(buf, ask);
    this->pace_.got(n, millis());
    if (n > 0)
      this->total_ += (size_t) n;
    else if (!this->container_->is_read_complete())
      this->pace_.lost();
    return n;
  }

  // A gzip body that is corrupt or cut short reads as ended there, so the
  // parse fails on it.
  size_t next_block(char *buf, size_t max) override {
    const int n = this->inflate_ ? this->inflate_->read((uint8_t *) buf, max) : this->wire_read_((uint8_t *) buf, max);
    if (n <= 0)
      return 0;
    this->json_total_ += (size_t) n;
    return (size_t) n;
  }

  std::shared_ptr<http_request::HttpContainer> container_;
  std::atomic<uint64_t> &counter_;
  ::espn::ReadPace pace_;
  Wire wire_{this};
  std::optional<gz::Inflate<Wire>> inflate_;
  size_t total_{0};
  size_t json_total_{0};
  uint32_t start_ms_;
  char stats_[64];
};

// ---- GamedaySelect ---------------------------------------------------------

void GamedaySelect::control(const std::string &value) {
  this->publish_state(value);
  if (this->parent_ == nullptr)
    return;
  if (this->type_ == SelectType::MODE)
    this->parent_->select_mode(value);
  else if (this->type_ == SelectType::PLAYLIST)
    this->parent_->select_playlist(value);
  else if (this->type_ == SelectType::FX_PLAYLIST)
    this->parent_->select_fx_playlist(value);
  else
    this->parent_->select_timezone(value);
}

// ---- GamedayComponent ------------------------------------------------------

#ifdef USE_PSRAM
// Keep ESPN parsing and /gameday/state in PSRAM because internal RAM is the
// heap that runs out
static json::SpiRamAllocator json_psram;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables)
#endif

#ifdef USE_WIFI
// The reason the connection ended, set on the event task. ESPHome's own
// handler logs it but keeps nothing; wifi_tick_() reads it when the link goes
// down, and the sequence says whether one came since the link was up.
static std::atomic<int> wifi_reason{0};           // NOLINT(cppcoreguidelines-avoid-non-const-global-variables)
static std::atomic<uint32_t> wifi_reason_seq{0};  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables)

static void on_wifi_disconnected(void *, esp_event_base_t, int32_t, void *data) {
  // ESPHome marks the link down when its main loop handles this same event,
  // so the one that ended a connection still finds it up. The retries after
  // it (no AP found, a failed sign-in) don't, and keep the first reason.
  auto *w = wifi::global_wifi_component;
  if (w != nullptr && !w->is_connected())
    return;
  wifi_reason.store(((wifi_event_sta_disconnected_t *) data)->reason);
  wifi_reason_seq.fetch_add(1);
}
#endif

void GamedayComponent::setup() {
  this->loop_task_ = xTaskGetCurrentTaskHandle();  // setup() runs on the loop task
#ifdef USE_PSRAM
  ::espn::set_json_allocator(&json_psram);
#endif
  // A restart keeps the wall clock, so a crash a moment ago has its time now.
  this->start_reason_ = ::espn::boot_log_start(boot_log, (int) esp_reset_reason(), (uint32_t) App.get_build_time(),
                                               (int64_t) ::time(nullptr));
  ESP_LOGI(TAG, "Started by %s, start %u since the power came on", ::espn::restart_key(this->start_reason_),
           (unsigned) boot_log.boots);
  if (boot_log.fault != 0 && boot_log.fault_boot != boot_log.boots)
    ESP_LOGW(TAG, "Last trouble: %s, %u start(s) ago", ::espn::restart_key((::espn::Restart) boot_log.fault),
             (unsigned) (boot_log.boots - boot_log.fault_boot));
  this->load_power_log_();  // on_boot has normally done it already
#ifdef USE_WIFI
  // About 2 KB: a day of minutes and the last drops. Without PSRAM (or with
  // it full) there is no history and the "wifi" object only has the total.
  auto *rssi = (int8_t *) heap_caps_calloc(::espn::kWifiMinutes, 1, MALLOC_CAP_SPIRAM);
  auto *drops = (::espn::WifiDrop *) heap_caps_calloc(::espn::kWifiDrops, sizeof(::espn::WifiDrop), MALLOC_CAP_SPIRAM);
  if (rssi != nullptr && drops != nullptr) {
    this->wifi_hist_.attach(rssi, drops);
  } else {
    heap_caps_free(rssi);
    heap_caps_free(drops);
  }
  if (esp_event_handler_instance_register(WIFI_EVENT, WIFI_EVENT_STA_DISCONNECTED, &on_wifi_disconnected, nullptr,
                                          nullptr) != ESP_OK)
    ESP_LOGW(TAG, "Can't follow Wi-Fi disconnects; drops will show no cause");
#endif
  this->logos_.set_px(this->logo_px());
  this->logos_.setup();
  this->pictures_.setup();
  this->library_setup_();  // media_http.cpp; nothing on a board without a storage area
  this->pref_ = global_preferences->make_preference<Prefs>(fnv1_hash("gameday_prefs_v1"));
  if (!this->pref_.load(&this->prefs_)) {
    this->prefs_ = Prefs{};
    this->prefs_.tz_index = ::espn::kDefaultTimezone;
    this->prefs_.flags = FLAGS_DEFAULT;
  }
  if (this->prefs_.tz_index >= ::espn::kTimezoneCount)
    this->prefs_.tz_index = ::espn::kDefaultTimezone;
  this->pref2_ = global_preferences->make_preference<Prefs2>(fnv1_hash("gameday_prefs2_v1"));
  // A fresh panel is in Favorites with none set, so it follows live games
  // (no_team_default) until a team is picked. My team's saved 0 loads as
  // Favorites (read_mode).
  if (!this->pref2_.load(&this->prefs2_) || ::espn::read_mode(this->prefs2_.mode) < 0 ||
      !::espn::rotate_minutes_valid(this->prefs2_.rotate_minutes)) {
    this->prefs2_.mode = (uint8_t) Mode::FAVORITES;
    this->prefs2_.rotate_minutes = ::espn::kRotateDefaultMinutes;
  }
  this->prefs2_.mode = (uint8_t) ::espn::read_mode(this->prefs2_.mode);
  this->rot_.pref = global_preferences->make_preference<PrefsRot>(fnv1_hash("gameday_rotsec_v1"));
  if (!this->rot_.pref.load(&this->rot_.prefs)) {
    this->rot_.prefs = PrefsRot{};  // none saved: the minutes rule
  } else if (::espn::rotate_saved_seconds(this->rot_.prefs.seconds, this->prefs2_.rotate_minutes) == 0 &&
             this->rot_.prefs.seconds != 0) {
    // Not a step, or older firmware set other minutes since: the minutes rule.
    this->rot_.prefs = PrefsRot{};
    this->rot_.pref.save(&this->rot_.prefs);
  }
  this->pref3_ = global_preferences->make_preference<Prefs3>(fnv1_hash("gameday_prefs3_v1"));
  if (!this->pref3_.load(&this->prefs3_))
    this->prefs3_ = Prefs3{};
  this->pref4_ = global_preferences->make_preference<Prefs4>(fnv1_hash("gameday_prefs4_v1"));
  if (!this->pref4_.load(&this->prefs4_) || this->prefs4_.lockon_minutes < 5 || this->prefs4_.lockon_minutes > 120 ||
      this->prefs4_.release_seconds < 30 || this->prefs4_.release_seconds > 3600 || this->prefs4_.collide > 1) {
    this->prefs4_.lockon_minutes = 15;
    this->prefs4_.release_seconds = 30;
    // With several sports, two favorites playing at once is common: a new
    // panel alternates. One that was set up before keeps sticking.
    this->prefs4_.collide = this->flag_(FLAG_SETUP) ? 0 : 1;
    // Saved now: the choice depends on FLAG_SETUP, which the first team pick
    // sets, so recomputing it at the next boot would flip it.
    this->pref4_.save(&this->prefs4_);
  }
  this->pref7_ = global_preferences->make_preference<Prefs7>(fnv1_hash("gameday_prefs7_v1"));
  if (!this->pref7_.load(&this->prefs7_)) {
    this->prefs7_ = Prefs7{};
    // Only today's games in the playlist, for new panels; an existing one
    // keeps cycling every favorite until its owner turns this on.
    if (!this->flag_(FLAG_SETUP))
      this->prefs7_.flags |= FAV7_TODAY;
    this->pref7_.save(&this->prefs7_);  // same reason as Prefs4 above
  }
  this->pref8_ = global_preferences->make_preference<Prefs8>(fnv1_hash("gameday_prefs8_v1"));
  if (!this->pref8_.load(&this->prefs8_)) {
    // Firmware before this had one switch for every sport: start baseball
    // and soccer where football's is, so an update changes nothing.
    this->prefs8_ = Prefs8{};
    if (this->flag_(FLAG_DOWN))
      this->prefs8_.ticker = TICK8_COUNT | TICK8_MATCH;
    this->pref8_.save(&this->prefs8_);
  }
  this->countdown_pref_ = global_preferences->make_preference<CountdownPrefs>(fnv1_hash("gameday_countdown_v1"));
  uint32_t cd_ymd = 0;
  if (!this->countdown_pref_.load(&this->countdown_) || this->countdown_.off > 1 ||
      !::espn::parse_countdown_date(::espn::countdown_date_text(this->countdown_.ymd), cd_ymd) ||
      cd_ymd != this->countdown_.ymd)
    this->countdown_ = CountdownPrefs{};
  this->countdown_.name[::espn::kCountdownNameMax] = '\0';
  this->countdown_.cards_off &= ::espn::kCardsOffBits;
  if (this->countdown_.news > 1)
    this->countdown_.news = 0;
  this->pref9_ = global_preferences->make_preference<Prefs9>(fnv1_hash("gameday_prefs9_v1"));
  if (!this->pref9_.load(&this->prefs9_) || this->prefs9_.count > ::espn::kListMax ||
      this->prefs9_.active > this->prefs9_.count)
    this->prefs9_ = Prefs9{};  // no playlists: Favorite teams plays every favorite
  if (this->prefs9_.sport > ::espn::kSportCount || this->prefs9_.active != 0)
    this->prefs9_.sport = 0;
  this->pref_tourney_ = global_preferences->make_preference<PrefsTourney>(fnv1_hash("gameday_tourney_v1"));
  if (!this->pref_tourney_.load(&this->prefs_tourney_))
    this->prefs_tourney_ = PrefsTourney{};
  for (uint8_t t = 0; t < ::espn::kTourneyCount; t++)
    this->tourney_end_[t] = this->prefs_tourney_.ended[t];
  if (::espn::tourney_info(this->prefs_tourney_.tourney) == nullptr || this->prefs9_.active != 0 ||
      this->prefs9_.sport != 0)
    this->prefs_tourney_.tourney = 0;  // tourney_tick_ stops one whose time is over once the clock is set
  this->pref10_ = global_preferences->make_preference<Prefs10>(fnv1_hash("gameday_prefs10_v1"));
  if (!this->pref10_.load(&this->prefs10_)) {
    this->prefs10_ = Prefs10{};  // no options, no schedule under way
  } else if (this->prefs10_.sched_applied > this->prefs9_.count || this->prefs10_.sched_applied < 0 ||
             this->prefs10_.sched_before > this->prefs9_.count || this->prefs10_.sched_before < 0 ||
             this->prefs10_.sched_sport > ::espn::kSportCount) {
    // A schedule state that doesn't fit the playlists: drop only that, so
    // every playlist keeps its days, hours and options.
    this->prefs10_.sched_applied = this->prefs10_.sched_before = 0;
    this->prefs10_.sched_sport = this->prefs10_.sched_mode = this->prefs10_.sched_tourney = 0;
    this->prefs10_.sched_pending = 0;
  }
  if (this->prefs10_.sched_applied == 0 || (this->prefs10_.sched_pending != (uint8_t) ::espn::SchedDo::START &&
                                            this->prefs10_.sched_pending != (uint8_t) ::espn::SchedDo::GO_BACK))
    this->prefs10_.sched_pending = 0;
  if (::espn::tourney_info(this->prefs10_.sched_tourney) == nullptr)
    this->prefs10_.sched_tourney = 0;  // none, or a row this firmware doesn't have
  this->load_leaderboards_();
  this->load_fav_names_();
  this->pref11_ = global_preferences->make_preference<Prefs11>(fnv1_hash("gameday_prefs11_v1"));
  if (!this->pref11_.load(&this->prefs11_))
    this->prefs11_ = Prefs11{};  // each button on its own favorite
  this->pref12_ = global_preferences->make_preference<Prefs12>(fnv1_hash("gameday_prefs12_v1"));
  if (!this->pref12_.load(&this->prefs12_))
    this->prefs12_ = Prefs12{};  // no colors or icons
  this->load_leagues_();
  this->load_fx_();
  this->load_rotation_();
  for (auto &b : this->prefs11_.btn)
    if (b.kind > ::espn::kRemoteKindLast)
      b = ::espn::RemoteTarget{};
  if (this->prefs11_.held > 4 ||
      ::espn::held_team_gone(this->prefs11_.held, this->prefs11_.btn, 4, this->fav_refs_all_(), this->prefs11_.solo))
    this->prefs11_.held = 0;
  this->load_msg_();
  this->load_keep_();
  if (!::espn::rtc_state_kept((int) esp_reset_reason()))
    keep_found_rtc = 0;  // a start from power, as rtc_after_start
  this->keep_found_set_(::espn::keep_found(keep_found_rtc, this->keep_.g.on));
  this->load_nick_();
  this->load_addr_();
  this->load_hook_();
  this->load_wx_();
  this->load_wx_src_();
  this->load_fl_();
  this->load_f1_();
#if RACING_BOARDS()
  this->load_boards_();
#endif
  this->load_golf_page_();
  this->load_ufc_();
  this->load_sport_();
  this->load_team_();
  this->load_tv_();
  this->pref_boot_ = global_preferences->make_preference<PrefsBoot>(fnv1_hash("gameday_prefs_boot_v1"));
  if (!this->pref_boot_.load(&this->prefs_boot_) || this->prefs_boot_.addr > 1)
    this->prefs_boot_ = PrefsBoot{};
  this->pref6_ = global_preferences->make_preference<Prefs6>(fnv1_hash("gameday_prefs6_v1"));
  if (!this->pref6_.load(&this->prefs6_) || this->prefs6_.auto_update > 1)
    this->prefs6_ = Prefs6{};
#ifdef GAMEDAY_BETA_CHANNEL
  // Before the update entity's first check, which waits for the main loop.
  this->beta_pref_ = global_preferences->make_preference<uint8_t>(fnv1_hash("gameday_beta_v1"));
  if (!this->beta_pref_.load(&this->follow_beta_) || this->follow_beta_ > 1)
    this->follow_beta_ = 0;
  this->apply_channel_();
#endif
  this->settle_update_mark_();
  this->move_scroll_scale_();
  this->team_cache_pref_ =
      global_preferences->make_preference<::espn::TeamCache>(fnv1_hash("gameday_team_cache_v1"));
  this->live_cache_pref_ =
      global_preferences->make_preference<::espn::LiveCache>(fnv1_hash("gameday_live_cache_v1"));
  if (!this->live_cache_pref_.load(&this->live_saved_))
    this->live_saved_ = ::espn::LiveCache{};
  this->load_wake_();
  this->rebuild_favorites_(false);
  this->apply_timezone_();
  if (this->time_ != nullptr)
    this->time_->add_on_time_sync_callback([this]() {
      // After a power cut the clock starts here: the night schedule
      // applies now, not at the next tick.
      this->night_tick_();
#ifdef USE_ESP32
      // ESPHome 2026.11's SNTP also calls this from its first loop when a
      // restart kept the clock, with no server asked (sntp_component.cpp,
      // loop()); seen on a bench with the time server at an address that
      // never answers. Only a server's answer leaves ESP-IDF's status
      // COMPLETED (lwip/apps/sntp/sntp.c, sntp_sync_time()).
      if (sntp_get_sync_status() != SNTP_SYNC_STATUS_COMPLETED)
        return;
#endif
      this->time_server_answered_ = true;  // the Date header is no longer read again (clock_reread_due_)
      if (!this->clock_approx_)
        return;
      ESP_LOGI(TAG, "Time server answered: clock no longer approximate");
      this->clock_approx_ = false;
      this->rebuild_state_(&this->last_fields_);  // drops clock_approx
    });
  this->publish_selects_();
#ifdef GAMEDAY_DEMO
  this->demo_setup_();
#endif
  this->rebuild_state_(nullptr);
  if (this->base_ != nullptr) {
    this->add_panels_handler_();  // first: it has two routes other panels' pages use
    this->base_->add_handler(this);
  }
  this->schedule_next_(3000);
  // A restart keeps the clock, and the nightly update restarts inside the
  // default hours: the boot screen goes to the night's brightness on the
  // first loop rather than at full brightness until the first tick, 10 s on.
  ::espn::rtc_after_start(night_rtc, wake_rtc, (int) esp_reset_reason());
  this->night_skip_until_ = ::espn::rtc_skip(night_rtc);
  ::espn::rtc_load_light(night_rtc, this->night_light_, this->night_boot_, still_dark);
  this->defer([this]() { this->night_tick_(); });
  if (::espn::rtc_load_wake(wake_rtc, this->wake_state_) && this->wake_state_.asleep)
    ESP_LOGI(TAG, "Game-day wake: off since the last game, as After the game asks");
  this->wake_loaded_ = true;
}

std::string GamedayComponent::hostname() const { return std::string(App.get_name().c_str()); }

uint8_t GamedayComponent::fav_league_(uint8_t i) const {
  return i < 4 ? this->prefs3_.fav_league[i] : i < FAV_MAX ? this->prefs7_.fav_league[i - 4] : 0;
}

uint32_t GamedayComponent::fav_id_(uint8_t i) const {
  return i < 4 ? this->prefs3_.fav_id[i] : i < FAV_MAX ? this->prefs7_.fav_id[i - 4] : 0;
}

void GamedayComponent::put_fav_(uint8_t i, uint8_t league, uint32_t id) {
  if (i < 4) {
    this->prefs3_.fav_league[i] = league;
    this->prefs3_.fav_id[i] = id;
  } else if (i < FAV_MAX) {
    this->prefs7_.fav_league[i - 4] = league;
    this->prefs7_.fav_id[i - 4] = id;
  }
}

bool GamedayComponent::no_team_default() const {
  return ::espn::no_team_default(this->prefs2_.mode, this->fav_any_());
}

std::string GamedayComponent::favorite_option_(uint8_t slot) const {
  if (slot < 1 || slot > FAV_MAX || this->fav_id_(slot - 1) == 0)
    return "None";
  for (size_t i = 0; i < ::espn::kTeamCount; i++) {
    const auto &t = ::espn::kTeams[i];
    if ((uint8_t) t.league == this->fav_league_(slot - 1) && t.espn_id == this->fav_id_(slot - 1))
      return ::espn::team_option(t);
  }
  return "None";
}

void GamedayComponent::set_favorite_(uint8_t slot, uint8_t league, uint32_t id) {
  if (slot < 1 || slot > FAV_MAX)
    return;
  ::espn::LiveReads live_before = this->live_reads_();
  std::vector<::espn::TeamRef> before = this->fav_refs_all_();
  // One team in two slots plays twice, and makes a backup only the import's
  // duplicate check can take back. favs= removes repeats on its own.
  if (id != 0)
    for (uint8_t i = 0; i < FAV_MAX; i++)
      if (i != slot - 1 && before[i] == ::espn::TeamRef{league, id}) {
        ESP_LOGW(TAG, "Favorite %u: that team is already favorite %u", (unsigned) slot, (unsigned) (i + 1));
        return;
      }
  this->put_fav_(slot - 1, league, id);
  if (slot <= 4)
    this->pref3_.save(&this->prefs3_);
  else
    this->pref7_.save(&this->prefs7_);
  this->remap_lists_(before);
  bool first_pick = id != 0 && this->mark_setup_done_();
  this->sync_prefs_();
  ESP_LOGI(TAG, "Favorite %u: %s", (unsigned) slot, this->favorite_option_(slot).c_str());
  this->favorites_changed_(first_pick, live_before);
}

void GamedayComponent::set_favorites_(const std::vector<std::pair<uint8_t, uint32_t>> &list, bool restore) {
  ::espn::LiveReads live_before = this->live_reads_();
  std::vector<::espn::TeamRef> before = this->fav_refs_all_();
  bool any = false;
  for (uint8_t i = 0; i < FAV_MAX; i++) {
    bool set = i < list.size();
    this->put_fav_(i, set ? list[i].first : 0, set ? list[i].second : 0);
    any = any || (set && list[i].second != 0);
  }
  this->pref3_.save(&this->prefs3_);
  this->pref7_.save(&this->prefs7_);
  this->remap_lists_(before, restore);
  bool first_pick = any && this->mark_setup_done_();
  this->sync_prefs_();
  ESP_LOGI(TAG, "Favorites: %u team(s)", (unsigned) list.size());
  this->favorites_changed_(first_pick, live_before);
}

void GamedayComponent::favorites_changed_(bool first_pick, const ::espn::LiveReads &live_before) {
  this->wake_owner_pick_();
  bool was_fav_mode = this->favorites_mode_();
  const ::espn::Team *fallback_before = this->fallback_team_();
  this->fx_between_end_("the favorites changed");
  this->rebuild_favorites_(true);
  this->strip_remark_();
  // Every tour on reads again, so a golfer followed or dropped is on the next
  // turn, not at the next read (up to 6 hours away after a final).
  if (this->golf_ != nullptr)
    for (uint32_t &ms : this->golf_->read_ms)
      ms = 0;
  if (this->prefs2_.mode == (uint8_t) Mode::FAVORITES && (was_fav_mode || this->favorites_mode_())) {
    // The list changed under the mode: drop the board and let the next
    // cycle refresh what is missing and re-pick.
    this->generation_++;
    this->board_changed_(true);
    ::espn::reset_in_place(this->game_);
    ::espn::reset_in_place(this->prev_);
    this->no_game_confirmed_ = false;  // ESPN has not answered for the new list
    // With no favorites the mode ran as Live games and may have had the
    // finals rotation up; the first team added ends it, or loop() keeps
    // turning the finals over the team's game until the mode changes.
    this->recap_on_ = false;
    this->recap_cards_.clear();
    this->recap_step_ = 0;
    this->recap_step_ms_ = 0;
    this->emit_({});
    this->end_backoff_wait_();
    this->schedule_next_(0);
    return;
  }
  // Favorites take over looks for the new list now (below), or after the
  // job in flight (take_scan_now_after_job).
  this->live_fav_ = -1;
  this->take_scan_at_ = 1;
  this->take_asks_++;
  // Live games on auto reads the favorites' leagues too.
  if (this->live_leagues_changed_(live_before))
    return;
  if (this->live_mode_() && this->live_fallback_ && this->fallback_team_() != fallback_before) {
    // Nothing is live and the board shows favorite #1, which is another
    // team now (or none): show the new one, or say nothing is live.
    ESP_LOGI(TAG, "Favorite #1 changed: scanning again");
    this->restart_board_();
    return;
  }
  if (this->take_over_()) {
    // A favorite live now takes the board within seconds, not at the next
    // scheduled read (minutes away while nothing is live).
    this->board_changed_(false);
    this->schedule_next_(0);
  }
  if (first_pick)
    this->emit_({});  // redraw the ticker without the setup prompt
  else
    this->rebuild_state_(&this->last_fields_);
}

// ---- Playlists (playlists.h) -------------------------------------------------

std::vector<::espn::TeamRef> GamedayComponent::fav_refs_all_() const {
  std::vector<::espn::TeamRef> out;
  out.reserve(FAV_MAX);
  for (uint8_t i = 0; i < FAV_MAX; i++)
    out.push_back({this->fav_league_(i), this->fav_id_(i)});
  return out;
}

void GamedayComponent::remap_lists_(const std::vector<::espn::TeamRef> &before, bool restore) {
  std::vector<::espn::TeamRef> after = this->fav_refs_all_();
  uint16_t solo = ::espn::solo_after_favs(this->prefs11_.solo, before, after, restore);
  if (solo != this->prefs11_.solo) {
    this->prefs11_.solo = solo;
    this->pref11_.save(&this->prefs11_);
    this->sync_prefs_();
  }
  this->clear_held_gone_();
  // A sport row whose sport left the favorites, or the only sport left in
  // them, has no row now: Favorite teams plays every favorite.
  bool sport_gone = this->prefs9_.sport != 0 && this->sport_playing_() == 0;
  if (sport_gone) {
    ESP_LOGI(TAG, "Playlist: every favorite (no %s row now)", ::espn::kSportKeys[this->prefs9_.sport - 1]);
    this->prefs9_.sport = 0;
  }
  // Sport rows come and go with the favorites.
  this->publish_playlist_select_();
  if (this->prefs9_.count == 0 && !sport_gone)
    return;
  for (uint8_t n = 0; n < this->prefs9_.count; n++)
    this->prefs9_.mask[n] = ::espn::remap_mask(this->prefs9_.mask[n], before, after);
  this->pref9_.save(&this->prefs9_);
  this->sync_prefs_();
}

uint8_t GamedayComponent::sport_rows_() const {
  uint8_t sports = 0;
  for (uint8_t i = 0; i < FAV_MAX; i++)
    if (this->fav_counts_(i))
      sports |= ::espn::sport_bit(this->fav_league_(i));
  return ::espn::sport_rows(sports);
}

uint8_t GamedayComponent::sport_playing_() const {
  uint8_t row = this->prefs9_.sport;
  return row != 0 && ::espn::sport_row_has(this->sport_rows_(), row) ? row : 0;
}

std::string GamedayComponent::list_name_(uint8_t n) const {
  if (n < 1 || n > this->prefs9_.count)
    return "";
  const char *name = this->prefs9_.name[n - 1];
  return std::string(name, strnlen(name, ::espn::kListNameMax));
}

bool GamedayComponent::fav_in_list_(size_t i) const {
  // A button-only team plays only while its button is in use, and then on its own.
  int held = this->held_fav_();
  if (held >= 0)
    return (int) i == held;
  if (this->fav_solo_((uint8_t) i))
    return false;
  uint8_t row = this->sport_playing_();
  if (row != 0)
    return i < FAV_MAX && this->fav_id_(i) != 0 && ::espn::sport_row_has(::espn::sport_bit(this->fav_league_(i)), row);
  uint8_t a = this->prefs9_.active;
  return ::espn::list_has(a != 0 ? this->prefs9_.mask[a - 1] : 0, a != 0, i);
}

void GamedayComponent::load_leagues_() {
  this->pref13_ = global_preferences->make_preference<Prefs13>(fnv1_hash("gameday_prefs13_v1"));
  Prefs13 old{};
  const bool old_lists =
      this->pref13_.load(&old) && old.names == ::espn::list_names_sum(this->prefs9_.name, this->prefs9_.count);
  this->league_pref_ = global_preferences->make_preference<::espn::LeaguePrefs>(fnv1_hash("gameday_leagues_v1"));
  if (!this->league_pref_.load(&this->leagues_))
    this->leagues_ = ::espn::LeaguePrefs{};
  const bool save =
      ::espn::league_prefs_load(this->leagues_, this->prefs7_.live_mask, old_lists ? old.leagues : nullptr,
                                this->prefs9_.name, this->prefs9_.count);
  this->prefs7_.live_mask = (uint16_t) this->leagues_.live;
  if (!save)
    return;
  // Now: left queued, these would go to flash ahead of the playlists of a
  // change made before the next write.
  this->leagues_changed_ = this->leagues_mark_ = true;
  this->write_prefs_();
}

void GamedayComponent::change_leagues_(const ::espn::LeaguePrefs &to) {
  this->leagues_mark_ = this->leagues_mark_ || ::espn::league_prefs_mark(this->leagues_, to);
  this->leagues_changed_ = true;
  this->leagues_ = to;
}

void GamedayComponent::save_old_live_() {
  this->prefs7_.live_mask = (uint16_t) this->leagues_.live;
  this->pref7_.save(&this->prefs7_);
}

void GamedayComponent::save_old_lists_() {
  Prefs13 old{};
  for (uint8_t n = 0; n < ::espn::kListMax; n++)
    old.leagues[n] = (uint16_t) this->leagues_.lists[n];
  old.names = ::espn::list_names_sum(this->prefs9_.name, this->prefs9_.count);
  this->pref13_.save(&old);
}

void GamedayComponent::write_prefs_() {
  if (!this->hook_saved_) {
    this->save_hook_();
    if (this->hook_saved_)
      this->rebuild_state_(&this->last_fields_);
  }
  // sync() writes in the order each setting was first saved, and saving one
  // again keeps its place. Read in ESPHome 2026.12.2; look again when the
  // version changes.
  if (this->leagues_mark_) {
    this->leagues_.pending = 1;
    this->league_pref_.save(&this->leagues_);
    this->league_pref_.sync();  // this one alone, ahead of the rest
    this->save_old_live_();
    this->save_old_lists_();
    this->leagues_.pending = 0;
    this->league_pref_.save(&this->leagues_);
  }
  if (global_preferences->sync()) {
    this->leagues_changed_ = this->leagues_mark_ = false;
    return;
  }
  ESP_LOGW(TAG, "A setting wasn't saved, so a restart may bring back the one before");
  if (!this->leagues_changed_)
    return;
  // sync() doesn't say which write failed. If it was an old copy, the next
  // start would read the picks before this change from it, so the new one is
  // saved marked. The next write tries all of them again.
  this->leagues_mark_ = true;
  this->leagues_.pending = 1;
  this->league_pref_.save(&this->leagues_);
  this->league_pref_.sync();
}

::espn::ListOpt GamedayComponent::list_opt_(uint8_t n) const {
  return n >= 1 && n <= this->prefs9_.count ? this->prefs10_.opt[n - 1] : ::espn::ListOpt{};
}

int GamedayComponent::scheduled_now_() const {
  const ESPTime now = this->time_ != nullptr ? this->time_->now() : ESPTime{};
  if (!now.is_valid())
    return this->prefs10_.sched_applied;  // nobody can tell: as it was
  return ::espn::scheduled_list(this->prefs10_.opt, this->prefs9_.count, now.day_of_week - 1,
                                now.hour * 60 + now.minute);
}

void GamedayComponent::schedule_tick_() {
  if (this->time_ == nullptr || this->demo_playing_() || !this->time_->now().is_valid())
    return;
  const int want = this->scheduled_now_();
  ::espn::SchedPanel panel;
  panel.active = this->prefs9_.active;
  panel.sport = this->sport_playing_();
  panel.tourney = this->prefs_tourney_.tourney;
  panel.mode = this->prefs2_.mode;
  panel.locked = this->favorites_mode_() && this->fav_locked_;
  panel.other = this->sched_other_();
  panel.sport_rows = this->sport_rows_();
  panel.tourney_rows = this->tourney_rows_();
  const ::espn::SchedTick t = ::espn::schedule_tick(want, sched_saved_(this->prefs10_), panel);
  if (t.what == ::espn::SchedDo::NOTHING)
    return;
  const ::espn::SchedBack &back = t.back;
  if (t.what == ::espn::SchedDo::LET_GO) {
    // The owner picked something else meanwhile: it stays.
    if (t.settle)
      this->save_playing_(back.list, back.sport, back.tourney);
  } else {
    // Each of the writes below goes to flash on its own. The mark first: a
    // power cut before the schedule's fields are saved again leaves it, and
    // the next tick plays the same again (playlists.h, schedule_tick).
    if (this->prefs10_.sched_pending != 0)
      ESP_LOGI(TAG, "Schedule: the panel restarted halfway through, doing it again");
    put_sched_(this->prefs10_, t.mark);
    this->pref10_.save(&this->prefs10_);
    this->sync_prefs_();
    if (t.what == ::espn::SchedDo::START) {
      ESP_LOGI(TAG, "Schedule: playing %s", this->list_name_((uint8_t) t.list).c_str());
      this->set_active_list_((uint8_t) t.list, false, t.owner_pick);  // a panel that is off stays off
    } else {
      ESP_LOGI(TAG, "Schedule: over, back to %s",
               back.tourney != 0 ? ::espn::kTourneys[back.tourney - 1].name
               : back.sport != 0 ? ::espn::kSportRowNames[back.sport - 1]
               : back.list == 0  ? "every favorite"
                                 : this->list_name_(back.list).c_str());
      this->play_list_(back.list, back.sport, false, back.tourney, t.owner_pick);
      if (t.mode >= 0 && this->prefs2_.mode == (uint8_t) Mode::FAVORITES)
        this->set_mode_((uint8_t) t.mode, t.owner_pick);
    }
  }
  put_sched_(this->prefs10_, t.saved);
  this->pref10_.save(&this->prefs10_);
  this->sync_prefs_();
  if (t.what != ::espn::SchedDo::START)
    this->rebuild_state_(&this->last_fields_);  // the state's sched, 0 now
}

void GamedayComponent::set_lists_(const std::vector<::espn::ListDef> &lists, int keep, bool restore) {
  // A sport playlist playing: its sports and its teams, to see below whether
  // the board follows something else now.
  const ::espn::LeagueMask sport_was = this->sport_list_();
  const std::vector<::espn::TeamRef> sport_teams_was = this->sport_list_teams_();
  std::string active_name = this->list_name_(this->prefs9_.active);
  const uint8_t active_was = this->prefs9_.active;
  bool was_active = active_was != 0;
  uint16_t active_mask = was_active ? this->prefs9_.mask[this->prefs9_.active - 1] : 0;
  std::vector<::espn::TeamRef> favs = this->fav_refs_all_();
  std::vector<std::string> old_names;
  for (uint8_t n = 1; n <= this->prefs9_.count; n++)
    old_names.push_back(this->list_name_(n));
  const std::vector<::espn::ListName> new_names = ::espn::lists_posted(lists);
  // A WizMote button set to a renamed playlist follows it to its new name.
  bool btn_moved = false;
  for (auto &b : this->prefs11_.btn) {
    if (restore || b.kind != (uint8_t) ::espn::RemoteKind::LIST)
      continue;
    std::string to = ::espn::list_renamed(old_names, new_names, ::espn::remote_name(b));
    if (to.empty())
      continue;
    memset(b.name, 0, sizeof(b.name));
    memcpy(b.name, to.data(), std::min(to.size(), sizeof(b.name)));
    btn_moved = true;
  }
  if (btn_moved)
    this->pref11_.save(&this->prefs11_);
  Prefs9 p{};
  p.count = (uint8_t) std::min(lists.size(), (size_t) ::espn::kListMax);
  Prefs10 p10 = this->prefs10_;
  Prefs12 p12{};
  ::espn::LeaguePrefs leagues = this->leagues_;
  for (uint8_t n = 0; n < ::espn::kListMax; n++) {
    p10.opt[n] = n < p.count ? lists[n].opt : ::espn::ListOpt{};
    p12.mark[n] = n < p.count ? lists[n].mark : 0;
    leagues.lists[n] =
        n < p.count ? ::espn::list_leagues_after(lists[n], old_names, new_names, this->leagues_.lists, restore) : 0;
  }
  for (uint8_t n = 0; n < p.count; n++) {
    strncpy(p.name[n], lists[n].name.c_str(), ::espn::kListNameMax);
    p.mask[n] = ::espn::list_mask(lists[n].teams, favs);
  }
  ::espn::league_prefs_name(leagues, p.name, p.count);
  if (memcmp(&leagues, &this->leagues_, sizeof(leagues)) != 0)
    this->change_leagues_(leagues);
  // The playlist being played stays chosen by its name; with that name gone
  // it is every favorite. keep (list= in the same request, as a rename sends
  // it) names it instead.
  // A sport row playing goes on playing, unless list= names what plays.
  uint8_t sport_before = this->prefs9_.sport, tourney_before = this->prefs_tourney_.tourney;
  p.sport = keep >= 0 && keep <= p.count ? 0 : sport_before;
  this->prefs9_ = p;
  this->save_tourney_(keep >= 0 && keep <= p.count ? 0 : tourney_before);  // as a sport row does
  uint8_t active = 0;
  if (keep >= 0 && keep <= p.count) {
    active = (uint8_t) keep;
  } else {
    for (uint8_t n = 1; n <= p.count && !active_name.empty(); n++)
      if (this->list_name_(n) == active_name)
        active = n;
  }
  this->prefs9_.active = active;
  this->pref9_.save(&this->prefs9_);
  // The playlist a schedule put on, and the one to go back to, follow their
  // names (sched_after_lists).
  put_sched_(p10, ::espn::sched_after_lists(old_names, new_names, sched_saved_(p10), restore));
  this->prefs10_ = p10;
  this->pref10_.save(&this->prefs10_);
  this->prefs12_ = p12;
  this->pref12_.save(&this->prefs12_);
  this->save_old_lists_();
  this->sync_prefs_();
  ESP_LOGI(TAG, "Playlists: %u", (unsigned) p.count);
  this->publish_playlist_select_();
  uint16_t mask = active != 0 ? this->prefs9_.mask[active - 1] : 0;
  // A sport playlist playing that gained or lost a sport or a team, or a
  // playlist that became one or stopped being one: it plays again.
  const ::espn::LeagueMask sport_now = this->sport_list_();
  const bool row_was = sport_before != 0 || tourney_before != 0;
  const bool pick = ::espn::lists_pick(old_names, new_names, row_was ? -1 : active_was, keep, restore);
  if (sport_was != 0 && sport_now == 0) {
    // play_list_ asks what was playing, and by now that is no sport: it would
    // leave Live games' finals turning over the favorites' games. So the board
    // starts over here.
    this->wake_owner_pick_();
    this->board_ready_ = false;
    this->board_pending_ms_ = millis() == 0 ? 1 : millis();
    this->restart_board_(true, pick);
    return;
  }
  if ((sport_was != 0 || sport_now != 0) &&
      (sport_was != sport_now || this->sport_list_teams_() != sport_teams_was || (active != 0) != was_active)) {
    this->wake_owner_pick_();
    this->set_active_list_(active, false, pick);
    return;
  }
  // A rename alone plays the same teams, so the board stays as it is.
  if (this->favorites_mode_() &&
      ((active != 0) != was_active || mask != active_mask || p.sport != sport_before ||
       this->prefs_tourney_.tourney != tourney_before)) {
    // Other teams play now: pick again. With a button-only team in use the
    // playlist's sports come back here, which restarts the board.
    this->wake_owner_pick_();
    this->set_active_list_(active, false, pick);
  } else {
    this->rebuild_state_(&this->last_fields_);
  }
}

// From the page, Home Assistant or the remote (announce: the name goes up on
// the board, so a press in the dark says what it picked). Favorite teams
// starts playing it, from its first card.
void GamedayComponent::play_list_(uint8_t n, uint8_t row, bool announce, uint8_t tourney, bool owner_pick) {
  this->clear_held_(false);  // the pick below plays the list from its first card
  if (owner_pick)
    this->wake_owner_pick_();
  const ::espn::LeagueMask sport_was = this->sport_list_();
  if (n > this->prefs9_.count)
    n = 0;
  if (n != 0)
    row = 0;
  const ::espn::TourneyInfo *ti = ::espn::tourney_info(tourney);
  if (n != 0 || row != 0)
    ti = nullptr;
  tourney = ti != nullptr ? tourney : 0;
  if (n != this->prefs9_.active || row != this->prefs9_.sport || tourney != this->prefs_tourney_.tourney) {
    this->prefs9_.active = n;
    this->prefs9_.sport = row;
    this->pref9_.save(&this->prefs9_);
    this->save_tourney_(tourney);
    this->sync_prefs_();
    ESP_LOGI(TAG, "Playlist: %s",
             ti != nullptr ? ti->name
             : row != 0    ? ::espn::kSportRowNames[row - 1]
             : n == 0      ? "every favorite"
                           : this->list_name_(n).c_str());
  }
  this->publish_playlist_select_();
  if (announce)  // in the playlist's color and icon, if it has them
    this->say(ti != nullptr ? std::string(ti->name)
              : row != 0    ? ::espn::kSportRowNames[row - 1]
              : n == 0      ? "All favorites"
                            : this->list_name_(n),
              3, this->list_mark_(n));
  if (this->prefs2_.mode != (uint8_t) Mode::FAVORITES) {
    this->set_mode_((uint8_t) Mode::FAVORITES, owner_pick);
    return;
  }
  if (sport_was != 0 || this->sport_list_() != 0) {
    // To or from a sport playlist: the board scans its sports, or picks
    // from the favorites again, from nothing, as a mode change does.
    if (ti != nullptr && this->sport_list_() != 0)
      ESP_LOGI(TAG, "%s: %s, and every favorite while it plays", ti->name, ti->what);
    else if (this->sport_list_() != 0)
      ESP_LOGI(TAG, "Playlist %s: live games over%s, and its teams take over",
               this->list_name_(n).c_str(), ::espn::list_leagues_text(this->sport_list_()).c_str());
    this->board_ready_ = false;
    this->board_pending_ms_ = millis() == 0 ? 1 : millis();
    this->restart_board_(true, owner_pick);
    return;
  }
  // As a change to the favorites list: drop the board and pick again from
  // the cards the panel already has.
  this->rebuild_favorites_(true);
  this->generation_++;
  this->board_changed_(true);
  ::espn::reset_in_place(this->game_);
  ::espn::reset_in_place(this->prev_);
  this->emit_({});
  this->end_backoff_wait_();
  this->schedule_next_(0);
}

// sport=none in a post that also set a mode other than Favorite teams: the
// row stops and the post's mode stays (sport_stop_keeps_mode).
void GamedayComponent::stop_sport_row_() { this->save_playing_(0, 0, 0); }

void GamedayComponent::save_playing_(uint8_t n, uint8_t row, uint8_t tourney) {
  this->prefs9_.active = n;
  this->prefs9_.sport = row;
  this->pref9_.save(&this->prefs9_);
  this->save_tourney_(tourney);
  this->sync_prefs_();
  ESP_LOGI(TAG, "Playlist: %s",
           tourney != 0 ? ::espn::kTourneys[tourney - 1].name
           : row != 0   ? ::espn::kSportRowNames[row - 1]
           : n == 0     ? "every favorite"
                        : this->list_name_(n).c_str());
  this->publish_playlist_select_();
}

void GamedayComponent::set_sport_row_(uint8_t row, bool announce) {
  if (row != 0 && !::espn::sport_row_has(this->sport_rows_(), row)) {
    ESP_LOGW(TAG, "No %s row: the favorites need it and another sport", ::espn::kSportKeys[row - 1]);
    this->publish_playlist_select_();
    return;
  }
  this->play_list_(0, row, announce);
}

void GamedayComponent::save_tourney_(uint8_t t) {
  if (t == this->prefs_tourney_.tourney)
    return;
  this->prefs_tourney_.tourney = t;
  this->pref_tourney_.save(&this->prefs_tourney_);
}

void GamedayComponent::set_tourney_row_(uint8_t t, bool announce) {
  const ::espn::TourneyInfo *ti = ::espn::tourney_info(t);
  if (ti == nullptr || !((this->tourney_rows_() >> (t - 1)) & 1u)) {
    ESP_LOGW(TAG, "No %s row now: it is only offered while the tournament is on",
             ti != nullptr ? ti->name : "such tournament");
    this->publish_playlist_select_();
    return;
  }
  this->play_list_(0, 0, announce, t);
}

uint8_t GamedayComponent::tourney_rows_() const {
  if (this->time_ == nullptr || !this->clock_set_())
    return 0;
  ESPTime now = this->time_->now();
  if (!now.is_valid())
    return 0;
  return ::espn::tourney_rows(now.month, now.day_of_month, (int64_t) now.timestamp, this->tourney_end_);
}

void GamedayComponent::tourney_tick_() {
  if (this->time_ == nullptr || !this->clock_set_())
    return;
  const uint8_t rows = this->tourney_rows_();
  const uint8_t t = this->prefs_tourney_.tourney;
  const bool over = t != 0 && !((rows >> (t - 1)) & 1u);
  if (over) {
    // Its time is over: Favorite teams plays every favorite again, from a
    // fresh board, as a playlist's schedule ending does. A panel in another
    // mode, or on a held remote button, keeps it: only the saved row goes
    // (play_list_ would switch to Favorite teams and drop the hold).
    ESP_LOGI(TAG, "%s is over: back to every favorite", ::espn::kTourneys[t - 1].name);
    if (this->prefs2_.mode == (uint8_t) Mode::FAVORITES && this->prefs11_.held == 0) {
      this->play_list_(0, 0, false, 0, false);
      this->say(std::string(::espn::kTourneys[t - 1].name) + " is over", 3);
    } else {
      this->stop_sport_row_();
    }
  }
  // The rows on offer changed, or the saved row went: the select and the
  // state say so (stop_sport_row_ alone leaves the state as it was).
  if (rows == this->tourney_rows_was_ && !over)
    return;
  this->tourney_rows_was_ = rows;
  this->publish_playlist_select_();
  this->rebuild_state_(&this->last_fields_);
}

void GamedayComponent::select_playlist(const std::string &option) {
  if (option == "All favorites") {
    this->set_active_list_(0, false);
    return;
  }
  uint8_t rows = this->sport_rows_();
  for (uint8_t row = 1; row <= ::espn::kSportCount; row++)
    if (::espn::sport_row_has(rows, row) && option == ::espn::kSportRowNames[row - 1]) {
      this->set_sport_row_(row, false);
      return;
    }
  const uint8_t trows = this->tourney_rows_();
  for (uint8_t t = 1; t <= ::espn::kTourneyCount; t++)
    if (((trows >> (t - 1)) & 1u) && option == ::espn::kTourneys[t - 1].name) {
      this->set_tourney_row_(t, false);
      return;
    }
  for (uint8_t n = 1; n <= this->prefs9_.count; n++)
    if (::espn::list_is_option(this->list_name_(n), option)) {
      this->set_active_list_(n, false);
      return;
    }
  // The name in an info line only: it's the owner's text, and warnings go
  // into the problem report.
  ESP_LOGW(TAG, "Unknown playlist picked");
  ESP_LOGI(TAG, "Unknown playlist '%s'", option.c_str());
  this->publish_playlist_select_();
}

// Home Assistant reads the options when it connects, so a playlist added or
// renamed shows there after its next reconnect.
void GamedayComponent::publish_playlist_select_() {
  if (this->playlist_select_ == nullptr)
    return;
  // All favorites, the sport rows, then the owner's playlists, as Playing on
  // the device page lists them.
  this->playlist_options_.clear();
  this->playlist_options_.push_back("All favorites");
  uint8_t rows = this->sport_rows_(), playing = this->sport_playing_();
  size_t current = 0;
  for (uint8_t row = 1; row <= ::espn::kSportCount; row++)
    if (::espn::sport_row_has(rows, row)) {
      if (row == playing)
        current = this->playlist_options_.size();
      this->playlist_options_.push_back(::espn::kSportRowNames[row - 1]);
    }
  // The tournament rows on offer now (tourney.h), after the sport rows.
  const uint8_t trows = this->tourney_rows_();
  for (uint8_t t = 1; t <= ::espn::kTourneyCount; t++)
    if ((trows >> (t - 1)) & 1u) {
      if (t == this->prefs_tourney_.tourney)
        current = this->playlist_options_.size();
      this->playlist_options_.push_back(::espn::kTourneys[t - 1].name);
    }
  size_t first_list = this->playlist_options_.size();
  for (uint8_t n = 1; n <= this->prefs9_.count; n++)
    this->playlist_options_.push_back(::espn::list_option_name(this->list_name_(n), rows, trows));
  if (playing == 0 && this->prefs9_.active != 0)
    current = first_list + this->prefs9_.active - 1;
  FixedVector<const char *> options;
  options.init(this->playlist_options_.size());
  for (const auto &o : this->playlist_options_)
    options.push_back(o.c_str());
  this->playlist_select_->traits.set_options(options);
  this->playlist_select_->publish_state(this->playlist_options_[current]);
}

std::vector<std::string> GamedayComponent::list_names_() const {
  std::vector<std::string> names;
  names.reserve(this->prefs9_.count);
  for (uint8_t n = 1; n <= this->prefs9_.count; n++)
    names.push_back(this->list_name_(n));
  return names;
}

// The effect playlists' names in order, "" for one with no effects, for a
// remote button set to one (remote_resolve).
std::vector<std::string> GamedayComponent::fx_list_names_() const {
  std::vector<std::string> names;
  const FxState *f = this->fx_state_;
  if (f == nullptr)
    return names;
  names.reserve(f->store.count);
  for (uint8_t n = 0; n < f->store.count && n < ::espn::kFxListMax; n++)
    names.push_back(f->store.list[n].count > 0 ? f->store.list[n].name : "");
  return names;
}

// ---- Effect playlists (fx_playlists.h) -----------------------------------------

GamedayComponent::FxState &GamedayComponent::fx_() {
  if (this->fx_state_ == nullptr) {
    // PSRAM, zeroed by the value-initialization: no playlists yet.
    this->fx_state_ = new (::espn::psram_alloc(sizeof(FxState))) FxState();
    this->fx_state_->store.version = ::espn::kFxStoreVersion;
  }
  return *this->fx_state_;
}

void GamedayComponent::load_fx_() {
  FxState &f = this->fx_();
  f.pref = global_preferences->make_preference<::espn::FxStore>(fnv1_hash("gameday_fxlists_v1"));
  ::espn::FxStore &st = f.store;
  if (!f.pref.load(&st) || st.version != ::espn::kFxStoreVersion || st.count > ::espn::kFxListMax) {
    memset(&st, 0, sizeof(st));
    st.version = ::espn::kFxStoreVersion;
  }
  for (auto &l : st.list) {
    l.name[::espn::kListNameMax] = '\0';
    if (l.count > ::espn::kFxEntryMax)
      l.count = ::espn::kFxEntryMax;
    for (auto &e : l.fx) {
      e.effect[::espn::kFxEffectNameMax] = '\0';
      if (e.wait >= ::espn::kFxWaitCount)
        e.wait = ::espn::kFxWaitDefault;
    }
  }
}

void GamedayComponent::set_fx_controls(select::Select *effect, select::Select *palette, number::Number *speed,
                                       number::Number *intensity, select::Select *page) {
  FxState &f = this->fx_();
  f.effect = effect;
  f.palette = palette;
  f.speed = speed;
  f.intensity = intensity;
  f.page = page;
  // Before the callbacks below, which would take it for a hand pick.
  this->fx_kept_back_();
  // Any of the four changing while a playlist plays is somebody picking by
  // hand (the device page, the app, Home Assistant), unless the player is
  // writing them itself (the guard flag, fx_playlists.h fx_hand_pick).
  // palette: the pick was the palette itself.
  auto hand = [this](bool palette) {
    // The panel's own team palette and holiday writes aren't a pick.
    if (this->fx_theme_writing_)
      return;
    if (::espn::holiday_hand_pick(this->fx_hol_)) {
      ESP_LOGI(TAG, "Holiday effect off: an effect setting was picked by hand, so it stays until the next stretch "
                    "between games");
      // The holiday's palette on the screen isn't the owner's pick: unless
      // the pick was the palette, the team palette goes back on next tick.
      if (palette)
        this->fx_pal_auto_ = false;
      else if (this->fx_pal_auto_)
        this->fx_pal_set_ = false;
    }
    if (::espn::fx_hand_pick(this->fx_player_)) {
      ESP_LOGI(TAG, "Effect playlist off: an effect setting was picked by hand");
      this->fx_changed_();
    }
  };
  effect->add_on_state_callback([hand](size_t) { hand(false); });
  palette->add_on_state_callback([hand](size_t) { hand(true); });
  speed->add_on_state_callback([hand](float) { hand(false); });
  intensity->add_on_state_callback([hand](float) { hand(false); });
  // Showing left Effects, whoever moved it (a hand pick, or the panel taking
  // the screen back for a banner, the night or Wi-Fi): the playlist ends
  // with the effect, which never comes back on its own.
  page->add_on_state_callback([this](size_t i) {
    const FxState *f = this->fx_state_;
    if (f != nullptr && f->page != nullptr && strcmp(f->page->option_at(i), "Effects") != 0)
      this->stop_fx_list_("Showing left Effects");
    // Effects between games: the panel's own change, a yield (the effect
    // comes back when its reason ends), or somebody picking a page, which
    // ends the effect between games until after the next game's final.
    if (this->fx_own_change_)
      return;
    if (!this->fx_yielding_ && !this->sport_.after_moving)
      this->sport_unhold_();
    if (!this->fx_yielding_)
      this->rot_hand_pick_("a page was picked under Showing", this->fx_page_is_("Scoreboard"), true);
    this->fx_ours_ = false;
    if (this->fx_yielding_ || !this->wake_fx_ || this->wake_state_.held)
      return;
    ESP_LOGI(TAG, "After the game: %s picked under Showing, so no effects until the next game's final",
             f != nullptr && f->page != nullptr ? f->page->option_at(i) : "a page");
    this->wake_state_.held = true;
    this->defer([this]() { this->wake_tick_(); });
  });
  this->fx_changed_();
}

// ---- The effect kept through a restart (fx_kept.h) --------------------------------

::espn::FxKept GamedayComponent::fx_now_() const {
  const FxState *f = this->fx_state_;
  if (f == nullptr || f->effect == nullptr || !f->speed->has_state() || !f->intensity->has_state())
    return {};
  auto at = f->effect->active_index();
  return ::espn::fx_kept(at.has_value() ? f->effect->option_at(*at) : "", (int) f->speed->state,
                         (int) f->intensity->state);
}

void GamedayComponent::fx_kept_back_() {
  FxState &f = this->fx_();
  f.kept_pref = global_preferences->make_preference<::espn::FxKept>(fnv1_hash("gameday_fxkept_v1"));
  ::espn::FxKept saved{};
  if (f.kept_pref.load(&saved)) {
    saved.effect[::espn::kFxEffectNameMax] = '\0';
    if (!::espn::fx_kept_comes_back(saved, this->start_reason_)) {
      ESP_LOGW(TAG, "Effects: not back on %s, the panel restarted from a crash or a freeze", saved.effect);
    } else if (::espn::fx_kept_restore(
                   saved,
                   [&f](const char *e) {
                     if (!f.effect->has_option(e))
                       return false;
                     f.effect->make_call().set_option(e).perform();
                     return true;
                   },
                   [&f]() { return (int) f.speed->state; },
                   [&f](int v) { f.speed->make_call().set_value(v).perform(); },
                   [&f]() { return (int) f.intensity->state; },
                   [&f](int v) { f.intensity->make_call().set_value(v).perform(); })) {
      ESP_LOGI(TAG, "Effects: %s, speed %u, intensity %u, as before the restart", saved.effect,
               (unsigned) saved.speed, (unsigned) saved.intensity);
    } else {
      ESP_LOGW(TAG, "Effects: %s isn't in this firmware", saved.effect);
    }
  }
  f.keeper.last = this->fx_now_();
}

void GamedayComponent::fx_keep_tick_(uint32_t now) {
  FxState &f = this->fx_();
  const ::espn::FxKept cur = this->fx_now_();
  if (!::espn::fx_keep_step(f.keeper, cur, this->fx_player_.list != 0 || this->fx_hol_.up >= 0, now))
    return;
  ESP_LOGD(TAG, "Effects: %s, speed %u, intensity %u saved", cur.effect, (unsigned) cur.speed,
           (unsigned) cur.intensity);
  f.kept_pref.save(&cur);
  this->sync_prefs_();
}

// ---- Effects between games (wake.h, After::EFFECTS) -----------------------------

bool GamedayComponent::fx_page_is_(const char *name) const {
  const FxState *f = this->fx_state_;
  if (f == nullptr || f->page == nullptr)
    return false;
  auto at = f->page->active_index();
  return at.has_value() && strcmp(f->page->option_at(*at), name) == 0;
}

// The page manager publishes the new page before this returns, so the page
// callbacks see fx_own_change_.
void GamedayComponent::fx_set_page_(const char *name) {
  this->fx_own_change_ = true;
  this->fx_().page->make_call().set_option(name).perform();
  this->fx_own_change_ = false;
}

// Puts the Effects page up over the Scoreboard when an effect should play
// between games, and takes it down when not. Only over the Scoreboard: a
// Clock, Smart board or Effects somebody picked under Showing stays. Only
// the page the panel put up comes down by itself.
void GamedayComponent::fx_between_tick_() {
  const uint32_t now = millis();
  if (now - this->fx_between_ms_ < 250)
    return;
  this->fx_between_ms_ = now;
  this->say_up_(now);  // ends a banner whose time is over, clock or not (message.h say_up)
  this->fx_between_check_(now);
  // After the check, so a holiday is on an effect the panel just put up
  // before its first frame.
  this->fx_theme_tick_();
  // After the holiday's step, which puts the owner's effect back.
  this->fx_keep_tick_(now);
}

void GamedayComponent::fx_between_check_(uint32_t now) {
  const FxState *f = this->fx_state_;
  if (f == nullptr || f->page == nullptr || !this->clock_set_())
    return;  // before pages/effects.yaml set up, or no clock to say what is between games
  ::espn::FxBetween in;
  in.between = this->wake_fx_;
  in.board_ready = this->board_ready_;
  in.power_on = (this->power_on_ && this->display_on()) || this->night_light_.off;
  in.screen_on = this->guard_brightness(255) != 0;
  in.wifi = network::is_connected();
  in.trouble = ::espn::msg_trouble(this->misses_, this->captive_,
                                   ::espn::clock_late(this->clock_set_(), this->since_join_ms_()));
  in.mark = this->guard_mark() != 0;
  in.banner = this->say_up_(now) || this->night_bye_up();
  in.card_turn = this->msg_shown_ || this->pic_shown_ ||
                 this->countdown_card_((int64_t) this->time_->timestamp_now()) != ::espn::CountdownCard::NONE;
  const bool want = ::espn::fx_between_want(in);
  if (want == this->fx_want_)
    return;
  this->fx_want_ = want;
  if (want) {
    if (!this->fx_page_is_("Scoreboard"))
      return;
    ESP_LOGI(TAG, "After the game: an effect between games");
    this->fx_ours_ = true;
    this->fx_set_page_("Effects");
    // The page's own checks (pages/effects.yaml gd_fx_start) can still
    // send it back, which clears fx_ours_ through the page callback.
    return;
  }
  if (this->fx_ours_ && this->fx_page_is_("Effects")) {
    const char *why = !in.between       ? "the next game is near or one is live"
                      : in.card_turn    ? "a card's turn"
                      : in.banner       ? "a banner"
                      : !in.screen_on   ? "the night schedule's screen-off"
                      : !in.power_on    ? "the panel is off"
                      : in.mark         ? "the heat or power mark"
                      : !in.wifi        ? "Wi-Fi lost"
                      : in.trouble      ? "the board's trouble line"
                                        : "the board isn't ready";
    ESP_LOGI(TAG, "After the game: effects off for %s", why);
    this->fx_set_page_("Scoreboard");
  }
  this->fx_ours_ = false;
}

// ---- Team colors and holiday effects (fx_theme.h) ---------------------------------

// Writes the Effects page's own entities, so Home Assistant and the device
// page follow, inside the guard that keeps them from counting as a pick.
void GamedayComponent::fx_theme_write_(const char *effect, const char *palette, int palette_index, int speed,
                                       int intensity) {
  FxState &f = this->fx_();
  this->fx_theme_writing_ = true;
  if (effect != nullptr && f.effect != nullptr && f.effect->has_option(effect))
    f.effect->make_call().set_option(effect).perform();
  if (f.palette != nullptr) {
    if (palette != nullptr && f.palette->has_option(palette))
      f.palette->make_call().set_option(palette).perform();
    else if (palette_index >= 0 && (size_t) palette_index < f.palette->size())
      f.palette->make_call().set_index(palette_index).perform();
  }
  if (speed >= 0 && f.speed != nullptr)
    f.speed->make_call().set_value(speed).perform();
  if (intensity >= 0 && f.intensity != nullptr)
    f.intensity->make_call().set_value(intensity).perform();
  this->fx_theme_writing_ = false;
}

void GamedayComponent::fx_theme_tick_() {
  const FxState *f = this->fx_state_;
  const ::espn::FxHooks &h = ::espn::fx_hooks();
  if (f == nullptr || f->effect == nullptr || f->palette == nullptr || h.slots == nullptr)
    return;  // before pages/effects.yaml set up, or a build without effects
  // The holiday: only on the Effects page After the game put up between games.
  int today = -1;
  if (this->clock_set_()) {
    ESPTime t = this->time_->now();
    if (t.is_valid())
      today = ::espn::holiday_on(t.month, t.day_of_month);
  }
  int to = -1;
  const bool ours = this->fx_ours_ && this->fx_page_is_("Effects");
  switch (::espn::holiday_step(this->fx_hol_, this->wake_.noholiday == 0, this->wake_fx_, ours, today, to)) {
    case ::espn::HolStep::START: {
      // What the owner had, to put back after
      auto e = f->effect->active_index(), p = f->palette->active_index();
      snprintf(this->fx_saved_effect_, sizeof(this->fx_saved_effect_), "%s",
               e.has_value() ? f->effect->option_at(*e) : "");
      this->fx_saved_palette_ = p.has_value() ? (int) *p : -1;
      this->fx_saved_speed_ = f->speed != nullptr && f->speed->has_state() ? (int) f->speed->state : -1;
      this->fx_saved_intensity_ =
          f->intensity != nullptr && f->intensity->has_state() ? (int) f->intensity->state : -1;
    }
      // fall through
    case ::espn::HolStep::SWITCH: {
      const ::espn::Holiday &hd = ::espn::kHolidays[to];
      ESP_LOGI(TAG, "Holiday effect: %s, %s", hd.name, hd.effect);
      this->fx_theme_write_(hd.effect, hd.palette, -1, hd.speed, hd.intensity);
      break;
    }
    case ::espn::HolStep::END:
      ESP_LOGI(TAG, "Holiday effect off: %s", ours ? "the day is over or Holiday effects was turned off"
                                                   : "the effect between games is down");
      this->fx_theme_write_(this->fx_saved_effect_[0] == '\0' ? nullptr : this->fx_saved_effect_, nullptr,
                            this->fx_saved_palette_, this->fx_saved_speed_, this->fx_saved_intensity_);
      break;
    default:
      break;
  }
  const bool team = this->fallback_team_() != nullptr;
  // Live games with a game on the board that isn't the owner's: that game's
  // colors are someone else's (the countdown screen goes neutral for it).
  const bool others = this->live_mode_() && !this->live_fallback_;
  // The team palette, until somebody picks another (it then stays theirs).
  if (this->fx_pal_auto_ && this->fx_hol_.up < 0) {
    auto p = f->palette->active_index();
    const char *now = p.has_value() ? f->palette->option_at(*p) : "";
    if (this->fx_pal_set_ && strcmp(now, ::espn::kFxTeamPalette) != 0) {
      ESP_LOGI(TAG, "Effects: palette %s picked, so the team palette no longer comes back on its own", now);
      this->fx_pal_auto_ = false;
    } else if (team && !this->fx_pal_set_ && this->fx_player_.list == 0) {
      ESP_LOGI(TAG, "Effects: the team's colors, on the %s palette", ::espn::kFxTeamPalette);
      this->fx_theme_write_(nullptr, ::espn::kFxTeamPalette, -1, -1, -1);
      this->fx_pal_set_ = true;
    } else if (!team && this->fx_pal_set_) {
      // The team was taken away: the effects' own palettes again.
      if (h.palette_unpin != nullptr) {
        this->fx_theme_writing_ = true;
        h.palette_unpin();
        this->fx_theme_writing_ = false;
      }
      this->fx_pal_set_ = false;
    }
  }
  // The color slots: the holiday's, the team's, or WLED's own with no team.
  ::espn::FxSlots want;
  if (this->fx_hol_.up >= 0) {
    for (int i = 0; i < 3; i++)
      want.c[i] = ::espn::kHolidays[this->fx_hol_.up].c[i];
  } else if (team) {
    const GameSnapshot &g = this->game_;
    const bool owners = g.valid && !others;
    const bool live = owners && g.state == GameState::IN;
    // The board's game, else the team's schedule, else (Favorites) the
    // favorite on the board, as the countdown screen picks it.
    const std::string *color = owners ? &g.team_color : &this->schedule_.team_color;
    if (!owners && this->favorites_mode_() && !this->fav_.empty())
      color = &this->fav_[this->fav_shown_ >= 0 && (size_t) this->fav_shown_ < this->fav_.size() ? this->fav_shown_ : 0]
                   .sched.team_color;
    // No color until ESPN's first read: keep what the slots have rather
    // than draw the team white for a moment.
    if (color->empty())
      want = this->fx_slots_;
    else
      want = ::espn::fx_team_slots(::espn::parse_color(*color), live, ::espn::parse_color(g.opp_color),
                                   h.bg_slot != nullptr && h.bg_slot());
  } else {
    want = ::espn::fx_wled_slots();
  }
  if (want != this->fx_slots_) {
    ESP_LOGD(TAG, "Effects colors: %06X %06X %06X", (unsigned) want.c[0], (unsigned) want.c[1], (unsigned) want.c[2]);
    h.slots(want.c);
    this->fx_slots_ = want;
  }
}

void GamedayComponent::fx_between_end_(const char *why) {
  if (this->rotating())
    return;  // an effect up now is a turn in the owner's list, not After the game's
  // While a race, round or bout holds the effect off, a pick ends it too
  const bool waits = this->wake_.after == (uint8_t) ::espn::After::EFFECTS &&
                     ::espn::wake_page_waits(this->wake_, this->wake_state_, this->wake_inputs_());
  if ((!this->wake_fx_ && !waits) || this->wake_state_.held)
    return;
  ESP_LOGI(TAG, "After the game: %s, so no effects until the next game's final", why);
  this->wake_state_.held = true;
  if (this->fx_ours_ && this->fx_page_is_("Effects"))
    this->fx_set_page_("Scoreboard");
  this->fx_ours_ = false;
  this->wake_tick_();
}

void GamedayComponent::set_fx_lists_(const std::string &text, bool restore) {
  FxState &f = this->fx_();
  ::espn::FxList before{};
  if (this->fx_player_.list >= 1 && this->fx_player_.list <= f.store.count)
    before = f.store.list[this->fx_player_.list - 1];
  std::vector<std::string> old_names;
  std::vector<::espn::ListName> new_names;
  for (uint8_t n = 0; n < f.store.count && n < ::espn::kFxListMax; n++)
    old_names.push_back(f.store.list[n].name);
  ::espn::parse_fx_lists(text, ::espn::fx_names(), f.store, &new_names);
  f.pref.save(&f.store);
  // A WizMote button set to a renamed effect playlist follows it, as one
  // set to a team playlist does (set_lists_).
  bool btn_moved = false;
  for (auto &b : this->prefs11_.btn) {
    if (restore || b.kind != (uint8_t) ::espn::RemoteKind::FXLIST)
      continue;
    std::string to = ::espn::list_renamed(old_names, new_names, ::espn::remote_name(b));
    if (to.empty())
      continue;
    memset(b.name, 0, sizeof(b.name));
    memcpy(b.name, to.data(), std::min(to.size(), sizeof(b.name)));
    btn_moved = true;
  }
  if (btn_moved)
    this->pref11_.save(&this->prefs11_);
  this->sync_prefs_();
  ESP_LOGI(TAG, "Effect playlists: %u", (unsigned) f.store.count);
  switch (::espn::fx_after_edit(f.store, this->fx_player_, before)) {
    case ::espn::FxEdit::SHOW:
      // The effect up now was changed or taken out: the one at its place
      // goes up, and the playlist carries on from there.
      this->fx_show_();
      break;
    case ::espn::FxEdit::STOP:
      ESP_LOGI(TAG, "Effect playlist off: it was deleted, renamed or emptied");
      break;
    default:
      break;
  }
  this->fx_changed_();
}

void GamedayComponent::play_fx_list_(uint8_t n) {
  if (n == 0) {
    this->stop_fx_list_("stopped");
    return;
  }
  FxState &f = this->fx_();
  if (!::espn::fx_start(f.store, this->fx_player_, n, random_uint32())) {
    ESP_LOGW(TAG, "Effect playlist %u has no effects", (unsigned) n);
    this->fx_changed_();
    return;
  }
  ESP_LOGI(TAG, "Effect playlist on: %s", f.store.list[n - 1].name);
  this->rot_hand_pick_("an effect playlist was picked");
  this->fx_show_();
  // Showing goes to Effects for it, as picking Effects there does; the
  // Effects page's own checks (the heat mark, a Wi-Fi sign-in) can still
  // send it back, which stops the playlist.
  if (f.page != nullptr) {
    auto at = f.page->active_index();
    if (!at.has_value() || strcmp(f.page->option_at(*at), "Effects") != 0)
      f.page->make_call().set_option("Effects").perform();
  }
  this->fx_changed_();
}

void GamedayComponent::stop_fx_list_(const char *why) {
  if (this->fx_player_.list == 0)
    return;
  ESP_LOGI(TAG, "Effect playlist off: %s", why);
  this->fx_player_ = ::espn::FxPlayer{};
  this->fx_changed_();
}

// Puts the effect up now on the panel through the Effects page's own
// entities, so Home Assistant and the device page follow it.
void GamedayComponent::fx_show_() {
  FxState &f = this->fx_();
  ::espn::fx_show(f.store, this->fx_player_, millis(), [&f](const ::espn::FxEntry &e) {
    if (f.effect != nullptr && f.effect->has_option(e.effect))
      f.effect->make_call().set_option(e.effect).perform();
    if (f.palette != nullptr && e.palette < f.palette->size())
      f.palette->make_call().set_index(e.palette).perform();
    if (f.speed != nullptr)
      f.speed->make_call().set_value(e.speed).perform();
    if (f.intensity != nullptr)
      f.intensity->make_call().set_value(e.intensity).perform();
  });
}

void GamedayComponent::set_fx_held(bool on) {
  FxState &f = this->fx_();
  if (on == f.held)
    return;
  f.held = on;
  const uint32_t now = millis();
  if (on) {
    f.held_ms = now;
    return;
  }
  // The effect up when Show now came keeps the rest of its time.
  if (this->fx_player_.list != 0)
    this->fx_player_.next_ms += now - f.held_ms;
}

void GamedayComponent::fx_tick_() {
  if (this->fx_held())
    return;  // paused under Show now (set_fx_held)
  if (!::espn::fx_due(this->fx_player_, millis()))
    return;
  ::espn::fx_advance(this->fx_().store, this->fx_player_, random_uint32());
  this->fx_show_();
}

void GamedayComponent::select_fx_playlist(const std::string &option) {
  const FxState &f = this->fx_();
  for (uint8_t n = 1; n <= f.store.count; n++)
    if (option == f.store.list[n - 1].name) {
      this->play_fx_list_(n);
      return;
    }
  if (option == ::espn::kFxListStop)
    this->stop_fx_list_("None picked");
  else {
    // As for playlists: the owner's name in an info line only.
    ESP_LOGW(TAG, "Unknown effect playlist picked");
    ESP_LOGI(TAG, "Unknown effect playlist '%s'", option.c_str());
  }
  this->fx_changed_();
}

// Home Assistant's select ("None", then the playlists by name, pointing at
// their names in PSRAM) and the state document follow a start, a stop or
// an edit. Home Assistant reads the options when it connects.
void GamedayComponent::fx_changed_() {
  const FxState &f = this->fx_();
  if (f.select != nullptr) {
    FixedVector<const char *> options;
    options.init(f.store.count + 1);
    options.push_back(::espn::kFxListStop);
    for (uint8_t n = 0; n < f.store.count; n++)
      options.push_back(f.store.list[n].name);
    f.select->traits.set_options(options);
    uint8_t p = this->fx_player_.list;
    f.select->publish_state(p >= 1 && p <= f.store.count ? f.store.list[p - 1].name : ::espn::kFxListStop);
  }
  this->rebuild_state_(&this->last_fields_);
}

GamedayComponent::RemoteNames GamedayComponent::remote_names_() const {
  bool team = false, list = false, fx = false;
  for (const auto &t : this->prefs11_.btn) {
    const auto kind = (::espn::RemoteKind) t.kind;
    team = team || kind == ::espn::RemoteKind::TEAM || kind == ::espn::RemoteKind::SPORT;
    list = list || kind == ::espn::RemoteKind::LIST;
    fx = fx || kind == ::espn::RemoteKind::FXLIST;
  }
  RemoteNames out;
  if (team)
    out.favs = this->fav_refs_all_();
  if (list)
    out.lists = this->list_names_();
  if (fx)
    out.fx_lists = this->fx_list_names_();
  return out;
}

::espn::RemoteAction GamedayComponent::remote_action_(uint8_t button, const RemoteNames &names) const {
  if (button < 1 || button > 4)
    return ::espn::RemoteAction{};
  return ::espn::remote_resolve(button, this->prefs11_.btn[button - 1], names.favs, names.lists, this->prefs11_.solo,
                                names.fx_lists);
}

int GamedayComponent::held_fav_() const {
  uint8_t b = this->prefs11_.held;
  if (b < 1 || b > 4 || this->prefs2_.mode != (uint8_t) Mode::FAVORITES)
    return -1;
  const ::espn::RemoteTarget &t = this->prefs11_.btn[b - 1];
  if (t.kind != (uint8_t) ::espn::RemoteKind::TEAM || ::espn::league_info((League) t.league) == nullptr)
    return -1;
  for (uint8_t i = 0; i < FAV_MAX; i++)
    if (this->fav_solo_(i) && this->fav_id_(i) == t.id && this->fav_league_(i) == t.league)
      return i;
  return -1;
}

int GamedayComponent::held_league_() const {
  uint8_t b = this->prefs11_.held;
  if (b < 1 || b > 4 || this->prefs2_.mode != (uint8_t) Mode::LIVE)
    return -1;
  const ::espn::RemoteTarget &t = this->prefs11_.btn[b - 1];
  if (t.kind != (uint8_t) ::espn::RemoteKind::LEAGUE || ::espn::league_info((League) t.league) == nullptr)
    return -1;
  return t.league;
}

void GamedayComponent::clear_held_(bool refresh) {
  if (this->prefs11_.held == 0)
    return;
  const bool team = this->held_fav_() >= 0, league = this->held_league_() >= 0;
  ::espn::LiveReads before = this->live_reads_();
  ESP_LOGI(TAG, "Remote button %u: no longer in use", (unsigned) this->prefs11_.held);
  this->prefs11_.held = 0;
  this->pref11_.save(&this->prefs11_);
  this->sync_prefs_();
  if (!refresh)
    return;
  if (league)
    this->live_leagues_changed_(before);
  else if (team)
    this->repick_favorites_();
}

void GamedayComponent::clear_held_gone_() {
  if (::espn::held_team_gone(this->prefs11_.held, this->prefs11_.btn, 4, this->fav_refs_all_(), this->prefs11_.solo))
    this->clear_held_(false);  // the caller picks the board again
}

void GamedayComponent::repick_favorites_() {
  if (this->prefs2_.mode != (uint8_t) Mode::FAVORITES)
    return;
  this->wake_owner_pick_();  // a remote button's team, or let go of
  if (!this->favorites_mode_()) {
    // Nothing left to play: the panel follows live games, as with no favorites.
    this->restart_board_();
    return;
  }
  this->rebuild_favorites_(true);
  this->generation_++;
  this->board_changed_(true);
  ::espn::reset_in_place(this->game_);
  ::espn::reset_in_place(this->prev_);
  this->emit_({});
  this->end_backoff_wait_();
  this->schedule_next_(0);
}

void GamedayComponent::set_remote_(uint8_t button, const ::espn::RemoteTarget &t) {
  if (button < 1 || button > 4)
    return;
  ::espn::RemoteTarget c = t;
  if (c.kind == (uint8_t) ::espn::RemoteKind::LIST || c.kind == (uint8_t) ::espn::RemoteKind::FXLIST) {
    // A playlist's or effect playlist's name as the playlists keep it.
    std::string name = ::espn::list_name_clean(::espn::remote_name(c));
    memset(c.name, 0, sizeof(c.name));
    memcpy(c.name, name.data(), name.size());
    if (name.empty())
      c = ::espn::RemoteTarget{};
  }
  std::vector<::espn::TeamRef> before = this->fav_refs_all_();
  // A team that isn't a favorite joins them as a button-only team, at the
  // end of the list; with all 16 taken the button stays as it was.
  int add = -1;
  if (c.kind == (uint8_t) ::espn::RemoteKind::TEAM) {
    bool fav = false;
    for (const auto &f : before)
      fav = fav || f == ::espn::TeamRef{c.league, c.id};
    if (!fav) {
      add = ::espn::solo_slot(before);
      if (add < 0) {
        ESP_LOGW(TAG, "Remote button %u: the favorites are full, so %s can't be added", (unsigned) button,
                 ::espn::remote_text(c).c_str());
        this->rebuild_state_(&this->last_fields_);
        return;
      }
    }
  }
  if (this->prefs11_.held == button && memcmp(&this->prefs11_.btn[button - 1], &c, sizeof(c)) != 0)
    this->clear_held_(true);
  ::espn::LiveReads live_before = this->live_reads_();
  this->prefs11_.btn[button - 1] = c;
  ESP_LOGI(TAG, "Remote button %u: %s", (unsigned) button, ::espn::remote_text(c).c_str());
  bool favs_changed = false;
  if (add >= 0) {
    this->put_fav_((uint8_t) add, c.league, c.id);
    this->prefs11_.solo |= (uint16_t) (1u << add);
    ESP_LOGI(TAG, "Favorite %d: %s, on a button only", add + 1, this->favorite_option_((uint8_t) (add + 1)).c_str());
    favs_changed = true;
  }
  // A button-only team no button is set to any more leaves the favorites.
  // The list as it is now, the new team in it: the remap below then keeps
  // its mark, and drops only a team that leaves.
  std::vector<::espn::TeamRef> now = this->fav_refs_all_();
  uint16_t unused = ::espn::solo_unused(this->prefs11_.solo, now, this->prefs11_.btn, 4);
  for (uint8_t i = 0; i < FAV_MAX && unused != 0; i++) {
    if (!((unused >> i) & 1u))
      continue;
    ESP_LOGI(TAG, "Favorite %u: %s leaves, no button is set to it", (unsigned) (i + 1),
             this->favorite_option_(i + 1).c_str());
    this->put_fav_(i, 0, 0);
    this->prefs11_.solo &= (uint16_t) ~(1u << i);
    favs_changed = true;
  }
  this->pref11_.save(&this->prefs11_);
  if (favs_changed) {
    this->pref3_.save(&this->prefs3_);
    this->pref7_.save(&this->prefs7_);
    this->remap_lists_(now);
    this->sync_prefs_();
    this->favorites_changed_(false, live_before);
    return;
  }
  this->sync_prefs_();
  this->rebuild_state_(&this->last_fields_);
}

void GamedayComponent::keep_favorite_(uint8_t league, uint32_t id) {
  for (uint8_t i = 0; i < FAV_MAX; i++) {
    if (!this->fav_solo_(i) || this->fav_id_(i) != id || this->fav_league_(i) != league)
      continue;
    ::espn::LiveReads live_before = this->live_reads_();
    this->prefs11_.solo &= (uint16_t) ~(1u << i);
    this->pref11_.save(&this->prefs11_);
    this->clear_held_gone_();
    this->sync_prefs_();
    ESP_LOGI(TAG, "Favorite %u: %s, a favorite now", (unsigned) (i + 1), this->favorite_option_(i + 1).c_str());
    this->publish_playlist_select_();  // a sport row may come with it
    this->favorites_changed_(false, live_before);
    return;
  }
  ESP_LOGW(TAG, "keepfav: %s:%u isn't on a button only", ::espn::league_key((League) league), (unsigned) id);
}

void GamedayComponent::remote_show_(::espn::RemoteKind page, const ::espn::RemoteTarget &fx) {
  const ::espn::WakeInputs in = this->wake_inputs_();
  // The page is down under the owner's rotation, a message that covers it and
  // a race, round or bout: the press ends it all the same
  const bool due = (this->rotating() || this->msg_covers_() || in.sport.on != 0) &&
                   ::espn::wake_page_due(this->wake_, this->wake_state_, in);
  this->rot_hand_pick_("the remote picked a page");
  if (page == ::espn::RemoteKind::SCOREBOARD && !this->wake_state_.held &&
      (due || this->wake_clock_ || this->wake_smart_ || this->wake_fx_ || this->wake_fl_ || this->wake_wxp_)) {
    ESP_LOGI(TAG, "After the game: the remote asked for the scoreboard, so no %s until the next game's final",
             ::espn::after_word(this->wake_.after));
    this->wake_state_.held = true;
    this->wake_tick_();
  }
  this->remote_page_ = (uint8_t) page;
  this->remote_fx_ = fx;
  this->fire_action_("remote_page");
}

#ifndef GAMEDAY_DEMO
// Each button does what the owner set it to; its own favorite until then,
// and again while what it was set to is gone. One that follows something
// also brings Showing back to the Scoreboard, so the press shows.
void GamedayComponent::remote_number(uint8_t n) {
  ::espn::RemoteAction a = this->remote_action_(n, this->remote_names_());
  if (a.gone)
    ESP_LOGI(TAG, "Remote button %u: %s is gone, so favorite %u", (unsigned) n,
             ::espn::remote_text(this->prefs11_.btn[n - 1]).c_str(), (unsigned) n);
  // A press that picks what the panel follows lets go of a button in use;
  // Nothing, Keep score and a page (it only changes what Showing shows) leave it.
  if (a.kind != ::espn::RemoteKind::NONE && a.kind != ::espn::RemoteKind::LIVE &&
      a.kind != ::espn::RemoteKind::KEEP && !::espn::remote_is_page((uint8_t) a.kind) &&
      !(a.kind == ::espn::RemoteKind::LEAGUE || (a.kind == ::espn::RemoteKind::TEAM && a.solo)))
    this->clear_held_(false);
  // A golfer's button leaves the round up; a team's puts its game up alone.
  const bool fav = a.kind == ::espn::RemoteKind::FAVORITE || a.kind == ::espn::RemoteKind::TEAM;
  const bool golf = fav && ::espn::golf_slot((League) this->fav_league_((uint8_t) (a.fav_slot - 1))) >= 0;
  switch (a.kind) {
    case ::espn::RemoteKind::NONE:
      ESP_LOGI(TAG, "Remote button %u: nothing", (unsigned) n);
      return;
    case ::espn::RemoteKind::KEEP:
      // Over whatever is showing, which stays as it is under it.
      ESP_LOGI(TAG, "Remote button %u: Keep score", (unsigned) n);
      this->keep_start_remote_();
      return;
    case ::espn::RemoteKind::SCOREBOARD:
    case ::espn::RemoteKind::CLOCK:
    case ::espn::RemoteKind::SMART:
    case ::espn::RemoteKind::EFFECTS:
      ESP_LOGI(TAG, "Remote button %u: Showing %s", (unsigned) n,
               ::espn::remote_text(this->prefs11_.btn[n - 1]).c_str());
      this->remote_show_(a.kind, this->prefs11_.btn[n - 1]);
      if (a.kind == ::espn::RemoteKind::SCOREBOARD)
        this->sport_press_(false, 0);
      return;
    case ::espn::RemoteKind::FXLIST:
      // Showing goes to Effects and the playlist plays from its start, as
      // picking it on the device page does; a hand pick stops it as ever.
      ESP_LOGI(TAG, "Remote button %u: Showing %s", (unsigned) n,
               ::espn::remote_text(this->prefs11_.btn[n - 1]).c_str());
      this->play_fx_list_((uint8_t) a.list);
      return;
    case ::espn::RemoteKind::LIVE:
      // Back to Live games with the leagues it had; already there, it stays put.
      ESP_LOGI(TAG, "Remote button %u: Live games", (unsigned) n);
      this->clear_held_(true);
      if (this->prefs2_.mode == (uint8_t) Mode::FAVORITES)
        this->set_mode_((uint8_t) Mode::LIVE);
      this->say("Live games", 3);  // a press in the dark says what it picked, as a playlist's does
      break;
    case ::espn::RemoteKind::LEAGUE: {
      // Live games in that league only, until something else is picked. The
      // owner's own Live games leagues stay as they are.
      ESP_LOGI(TAG, "Remote button %u: Live games, %s only", (unsigned) n,
               ::espn::league_info((League) a.league)->prefix);
      ::espn::LiveReads before = this->live_reads_();
      this->prefs11_.held = n;
      this->pref11_.save(&this->prefs11_);
      this->sync_prefs_();
      if (this->prefs2_.mode != (uint8_t) Mode::LIVE)
        this->set_mode_((uint8_t) Mode::LIVE);
      else if (!this->live_leagues_changed_(before))
        this->rebuild_state_(&this->last_fields_);
      this->say("All " + ::espn::league_live_name((League) a.league) + " live games", 3);
      break;
    }
    case ::espn::RemoteKind::TEAM:
      if (a.solo) {
        // A button-only team plays on its own while its button is in use.
        ESP_LOGI(TAG, "Remote button %u: %s, on its own", (unsigned) n,
                 this->favorite_option_((uint8_t) a.fav_slot).c_str());
        const bool sport_was = this->sport_list_() != 0;
        this->prefs11_.held = n;
        this->pref11_.save(&this->prefs11_);
        this->sync_prefs_();
        if (this->prefs2_.mode != (uint8_t) Mode::FAVORITES)
          this->set_mode_((uint8_t) Mode::FAVORITES);
        else if (sport_was)
          this->restart_board_();  // from a sport playlist's live games
        else
          this->repick_favorites_();
        break;
      }
      if (!this->press_favorite((uint8_t) a.fav_slot))
        return;
      break;
    case ::espn::RemoteKind::SPORT:
      ESP_LOGI(TAG, "Remote button %u: %s", (unsigned) n, ::espn::kSportRowNames[a.sport_row - 1]);
      this->set_sport_row_(a.sport_row, true);
      break;
    case ::espn::RemoteKind::LIST:
    case ::espn::RemoteKind::ALL:
      ESP_LOGI(TAG, "Remote button %u: %s", (unsigned) n, a.list == 0 ? "every favorite" : this->list_name_((uint8_t) a.list).c_str());
      this->set_active_list_((uint8_t) a.list, true);
      break;
    default:
      if (!this->press_favorite((uint8_t) a.fav_slot))
        return;
      break;
  }
  this->remote_show_(::espn::RemoteKind::SCOREBOARD);
  this->sport_press_(golf, fav && !a.solo && !golf ? (uint8_t) a.fav_slot : 0);
}

bool GamedayComponent::remote_does(uint8_t n) const {
  const ::espn::RemoteAction a = this->remote_action_(n, this->remote_names_());
  if (a.kind == ::espn::RemoteKind::NONE)
    return false;
  if (a.kind == ::espn::RemoteKind::FAVORITE || (a.kind == ::espn::RemoteKind::TEAM && !a.solo))
    return !this->fav_empty_((uint8_t) a.fav_slot);
  return true;
}
#endif

bool GamedayComponent::press_favorite(uint8_t slot) {
  if (this->fav_empty_(slot)) {
    ESP_LOGI(TAG, "Favorite %u is empty", (unsigned) slot);
    return false;
  }
  ESP_LOGI(TAG, "Remote button %u: %s", (unsigned) slot, this->favorite_option_(slot).c_str());
  this->clear_held_(false);
  this->wake_owner_pick_();
  // In Live games the button switches to Favorites, on that team.
  if (this->prefs2_.mode != (uint8_t) Mode::FAVORITES)
    this->set_mode_((uint8_t) Mode::FAVORITES);
  // Over a sport playlist, Favorite teams plays every favorite again, from that team.
  if (this->sport_list_() != 0)
    this->set_active_list_(0, false);
  if (this->favorites_mode_()) {
    // Jump to that favorite and pin it: a live game holds, a card seeds the playlist.
    for (size_t i = 0; i < this->fav_.size(); i++) {
      if (this->fav_[i].slot != slot)
        continue;
      this->fav_pinned_ = (int) i;
      this->fav_shown_ = (int) i;
      this->fav_shown_since_ = (int64_t) this->time_->timestamp_now();
      this->fav_base_ = (int) i;
      this->fav_base_since_ = this->fav_shown_since_;
      this->fav_poll_ms_ = 0;
      ::espn::reset_in_place(this->prev_);
      this->game_ = this->fav_[i].game;
      this->post_since_ms_ = 0;
      this->emit_(this->fav_final_up_(this->fav_shown_since_));
      if (this->game_.valid) {
        // Pressed on a dark panel or over a picked page, this card is the board
        // it comes back to. Left running, a long time away would start the
        // board over (back_on_board_), and that drops the pin.
        if (this->away_ms_ != 0) {
          this->away_ms_ = 0;
          this->ha_tracker_.clear();
        }
        // fav_choose_ sees this favorite up already, so it won't end the boot
        // screen hold a mode or playlist change above began.
        this->mark_board_ready_();
      }
      this->end_backoff_wait_();
      this->schedule_next_(0);
      return true;
    }
  }
  return true;
}

// Push the stored choices into the selects. Runs at setup and once more
// after the network is up, so the web page and the API always see them.
void GamedayComponent::publish_selects_() {
  ESP_LOGI(TAG, "Publishing selects: mode %u, timezone '%s'", (unsigned) this->prefs2_.mode,
           ::espn::kTimezones[this->prefs_.tz_index].name);
  if (this->timezone_select_ != nullptr)
    this->timezone_select_->publish_state(::espn::kTimezones[this->prefs_.tz_index].name);
  if (this->mode_select_ != nullptr)
    this->mode_select_->publish_state(mode_option(this->prefs2_.mode));
  this->publish_playlist_select_();
}

void GamedayComponent::select_mode(const std::string &option) {
  if (option == MODE_FAVORITES || option == MODE_LIVE)
    this->clear_held_(true);  // a mode picked lets go of a button in use
  if (option == MODE_FAVORITES)
    this->set_mode_((uint8_t) Mode::FAVORITES);
  else if (option == MODE_LIVE)
    this->set_mode_((uint8_t) Mode::LIVE);
  else
    ESP_LOGW(TAG, "Unknown mode '%s'", option.c_str());
}

void GamedayComponent::set_mode_(uint8_t m, bool owner_pick) {
  if (m == this->prefs2_.mode) {
    if (this->mark_setup_done_())
      this->emit_({});  // redraw the ticker without the setup prompt
    return;
  }
  this->keep_fallback_card_();  // before the mode changes, while the card is Live games'
  this->prefs2_.mode = m;
  this->pref2_.save(&this->prefs2_);
  ESP_LOGI(TAG, "Mode: %u", (unsigned) m);
  // The new mode's first scoreboard, not the mode switch itself, ends the
  // boot screen hold.
  this->board_ready_ = false;
  this->board_pending_ms_ = millis() == 0 ? 1 : millis();
  this->mark_setup_done_();
  this->sync_prefs_();
  if (this->mode_select_ != nullptr)
    this->mode_select_->publish_state(mode_option(m));
  this->restart_board_(true, owner_pick);
}

void GamedayComponent::set_rotate_minutes(int minutes) {
  minutes = ::espn::clamp_rotate_minutes(minutes);
  if (minutes == this->prefs2_.rotate_minutes && this->rot_.prefs.seconds == 0)
    return;
  if (this->rot_.prefs.seconds != 0) {
    this->rot_.prefs = PrefsRot{};
    this->rot_.pref.save(&this->rot_.prefs);
  }
  this->prefs2_.rotate_minutes = (uint8_t) minutes;
  this->pref2_.save(&this->prefs2_);
  this->sync_prefs_();
  this->rebuild_state_(&this->last_fields_);
}

void GamedayComponent::set_rotate_seconds(int seconds) {
  seconds = ::espn::snap_rotate_seconds(seconds);
  if (seconds >= 60) {
    this->set_rotate_minutes(seconds / 60);
    return;
  }
  if (seconds == this->rot_.prefs.seconds)
    return;
  this->rot_.prefs.seconds = (uint8_t) seconds;
  this->rot_.pref.save(&this->rot_.prefs);
  // Firmware without the seconds reads the minutes: the shortest it has.
  if (this->prefs2_.rotate_minutes != ::espn::kRotateMinMinutes) {
    this->prefs2_.rotate_minutes = ::espn::kRotateMinMinutes;
    this->pref2_.save(&this->prefs2_);
  }
  this->sync_prefs_();
  this->rebuild_state_(&this->last_fields_);
}

void GamedayComponent::set_lockon_minutes(int minutes) {
  minutes = ::espn::clamp_lockon_minutes(minutes);
  if (minutes == this->prefs4_.lockon_minutes)
    return;
  this->prefs4_.lockon_minutes = (uint8_t) minutes;
  this->pref4_.save(&this->prefs4_);
  this->sync_prefs_();
  this->rebuild_state_(&this->last_fields_);
}

void GamedayComponent::set_release_seconds(int seconds) {
  seconds = ::espn::clamp_release_seconds(seconds);
  if (seconds == this->prefs4_.release_seconds)
    return;
  this->prefs4_.release_seconds = (uint16_t) seconds;
  this->pref4_.save(&this->prefs4_);
  this->sync_prefs_();
  this->rebuild_state_(&this->last_fields_);
}

void GamedayComponent::set_today_only(bool on) { this->set_fav7_(FAV7_TODAY, on); }

void GamedayComponent::set_favorites_take_over(bool on) {
  if (on == this->favorites_take_over())
    return;
  // Scan now rather than at the next Switch every, so a favorite live right
  // now takes the board. Off, the game on the board stays until the rotation
  // moves on, as any other game would.
  this->take_scan_at_ = 1;
  this->take_asks_++;
  if (!on)
    this->live_fav_ = -1;
  this->set_fav7_(FAV7_TAKEOVER, on);
  if (this->take_over_()) {
    // The scan runs now: the flag alone waited for the next scheduled read,
    // three hours out in a quiet evening's "no live games" wait.
    this->board_changed_(false);
    this->schedule_next_(0);
  }
}

// In fav_ order (every entry has a team), so a rank is an index into fav_.
std::vector<::espn::FavRef> GamedayComponent::fav_refs_() const {
  std::vector<::espn::FavRef> out;
  // A sport playlist: only its own teams take over.
  // A tournament row: every favorite does.
  const bool sport = this->sport_list_() != 0 && this->prefs_tourney_.tourney == 0;
  const uint16_t mask = sport ? this->prefs9_.mask[this->prefs9_.active - 1] : 0;
  for (const auto &e : this->fav_) {  // a button-only team takes nothing over: no id to match
    bool takes = !e.solo && (!sport || (e.slot >= 1 && e.slot <= 16 && ((mask >> (e.slot - 1)) & 1u)));
    out.push_back({(uint8_t) e.team->league, takes ? e.team->espn_id : 0u});
  }
  return out;
}

void GamedayComponent::set_fav7_(uint8_t f, bool set) {
  uint8_t next = set ? (this->prefs7_.flags | f) : (this->prefs7_.flags & ~f);
  if (next == this->prefs7_.flags)
    return;
  this->prefs7_.flags = next;
  this->pref7_.save(&this->prefs7_);
  this->sync_prefs_();
  // The next pick follows the new rule; nothing on the board changes now.
  this->rebuild_state_(&this->last_fields_);
}

void GamedayComponent::set_live_leagues(const std::string &keys) { this->set_live_mask_(::espn::live_mask_from_keys(keys)); }

void GamedayComponent::set_live_mask_(::espn::LeagueMask mask) {
  mask = ::espn::live_mask_after(this->leagues_.live, mask);
  if (mask == this->leagues_.live)
    return;
  ::espn::LiveReads before = this->live_reads_();
  ::espn::LeaguePrefs leagues = this->leagues_;
  leagues.live = mask;
  this->change_leagues_(leagues);
  {
    // Before the flash writes: a backup asked for during them has the pick.
    std::lock_guard<std::mutex> lock(this->state_mutex_);
    this->live_backup_ = mask;
  }
  this->save_old_live_();
  this->sync_prefs_();
  if (!this->live_leagues_changed_(before))
    this->rebuild_state_(&this->last_fields_);
}

std::vector<League> GamedayComponent::live_leagues_() const {
  int held = this->held_league_();
  if (held >= 0)
    return {(League) held};
  // A sport playlist: its sports, and its teams' leagues for their games.
  ::espn::LeagueMask sport = this->sport_list_();
  if (sport != 0)
    return ::espn::sport_list_scan(sport, this->sport_list_teams_());
  return this->own_live_leagues_();
}

std::vector<::espn::TeamRef> GamedayComponent::sport_list_teams_() const {
  if (this->sport_list_() == 0)
    return {};
  // A tournament row: every favorite, so each still takes the panel near its kickoff.
  return ::espn::sport_list_teams(this->prefs_tourney_.tourney != 0 ? 0xFFFF : this->prefs9_.mask[this->prefs9_.active - 1],
                                  this->fav_refs_all_(), this->prefs11_.solo);
}

const ::espn::Team *GamedayComponent::live_team_() const {
  if (this->sport_list_() == 0)
    return this->fallback_team_();
  // A tournament row: the tournament's cards between games, never a
  // favorite's (its own game still takes the panel near its kickoff).
  if (this->prefs_tourney_.tourney != 0)
    return nullptr;
  std::vector<::espn::TeamRef> teams = this->sport_list_teams_();
  for (const auto &e : this->fav_)  // in the favorites' order, as favorite #1 is
    for (const auto &t : teams)
      if (!e.solo && (uint8_t) e.team->league == t.league && e.team->espn_id == t.id)
        return e.team;
  return nullptr;
}

std::vector<League> GamedayComponent::own_live_leagues_() const {
  if (this->no_team_default())
    return ::espn::no_team_leagues();
  std::vector<uint8_t> fav_leagues;
  for (uint8_t i = 0; i < FAV_MAX; i++)
    if (this->fav_counts_(i))
      fav_leagues.push_back(this->fav_league_(i));
  return ::espn::live_leagues(this->leagues_.live, fav_leagues);
}

bool GamedayComponent::every_league_() const {
  if (this->no_team_default())
    return true;
  if (this->effective_mode_() != (uint8_t) Mode::LIVE || this->held_league_() >= 0 || this->sport_list_() != 0)
    return false;
  // A mask, not a list: this runs every 250 ms (top25_slots_).
  return ::espn::live_every_league(this->leagues_.live, this->fav_league_bits_());
}

::espn::LeagueMask GamedayComponent::fav_league_bits_() const {
  ::espn::LeagueMask bits = 0;
  for (uint8_t i = 0; i < FAV_MAX; i++)
    if (this->fav_counts_(i))
      bits |= ::espn::league_bit(this->fav_league_(i));
  return bits;
}

void GamedayComponent::set_collision_alternate(bool alternate) {
  if ((alternate ? 1 : 0) == this->prefs4_.collide)
    return;
  this->prefs4_.collide = alternate ? 1 : 0;
  this->pref4_.save(&this->prefs4_);
  this->sync_prefs_();
  this->rebuild_state_(&this->last_fields_);
}

// ---- Favorite Teams mode ------------------------------------------------------

// Rebuilds the entry list from the four slots. keep_cards carries a slot's
// fetched game over when the same team is still in the list (reordering).
void GamedayComponent::rebuild_favorites_(bool keep_cards) {
  FavList old = std::move(this->fav_);
  this->fav_.clear();
  for (uint8_t i = 0; i < FAV_MAX; i++) {
    if (this->fav_id_(i) == 0)
      continue;
    const ::espn::Team *team = nullptr;
    for (size_t t = 0; t < ::espn::kTeamCount; t++) {
      if ((uint8_t) ::espn::kTeams[t].league == this->fav_league_(i) &&
          ::espn::kTeams[t].espn_id == this->fav_id_(i)) {
        team = &::espn::kTeams[t];
        break;
      }
    }
    if (team == nullptr)
      continue;
    FavEntry e;
    e.team = team;
    e.slot = i + 1;
    if (keep_cards) {
      for (auto &o : old) {
        if (o.team == team) {
          e = o;
          e.slot = i + 1;
          break;
        }
      }
    }
    e.solo = this->fav_solo_(i);
    this->fav_.push_back(e);
  }
  this->fav_shown_ = -1;
  this->fav_base_ = -1;
  this->fav_pinned_ = -1;
  this->fav_locked_ = false;
  this->fav_poll_ms_ = 0;
}

::espn::FavRules GamedayComponent::fav_rules_() const {
  ::espn::FavRules r;
  r.lockon_s = (int64_t) this->prefs4_.lockon_minutes * 60;
  r.release_s = this->prefs4_.release_seconds;
  r.alternate = this->prefs4_.collide == 1;
  r.rotate_s = this->turn_s_();
  r.dwell_s = ::espn::kCountdownTurnS;
  r.countdown_s = ::espn::kCountdownTurnS;
  ::espn::ListOpt opt = this->list_opt_(this->prefs9_.active);
  r.today_only = ::espn::list_today(opt, this->today_only());
  // A button-only team in use plays on its own, as Only this list's games.
  r.only_list = (opt.flags & ::espn::LISTOPT_ONLY) != 0 || this->held_fav_() >= 0;
  if (this->time_ != nullptr) {
    ESPTime t = this->time_->now();
    if (t.is_valid()) {
      r.day_start = (int64_t) t.timestamp - (t.hour * 3600 + t.minute * 60 + t.second);
      r.day_end = r.day_start + 24 * 3600;
    }
  }
  return r;
}

std::vector<::espn::FavGame> GamedayComponent::fav_games_() const {
  std::vector<::espn::FavGame> out;
  out.reserve(this->fav_.size());
  int64_t now = (int64_t) this->time_->timestamp_now();
  for (const auto &e : this->fav_)
    out.push_back(this->fav_game_(e, now));
  this->team_favorites_(out);  // Team up: not a game another panel has
  return out;
}

::espn::FavGame GamedayComponent::fav_game_(const FavEntry &e, int64_t now) const {
  ::espn::FavGame g;
  g.valid = e.game.valid && !this->fav_off_(e);
  g.state = e.game.state;
  g.kickoff_epoch = e.game.kickoff_epoch;
  g.time_tbd = e.game.time_tbd;
  g.final_epoch = e.final_epoch;
  g.final_new = e.final_new;
  // Out of season, a daily sport's next game is weeks away. Football has no
  // horizon: a bye week must not take a team out of the playlist.
  g.horizon_s = ::espn::season_horizon(::espn::league_sport(e.team->league));
  g.countdown = this->countdown_on() && e.game.valid && e.game.state == GameState::PRE && !e.game.time_tbd &&
                e.game.kickoff_epoch > 0;
  const bool jumped = this->fav_shown_ >= 0 && this->fav_shown_ != this->fav_base_ &&
                      &e == &this->fav_[this->fav_shown_];
  g.action = ::espn::action_holds(e.action_epoch, now, jumped ? this->fav_shown_since_ : 0, this->tv_delay());
  g.in_list = this->fav_in_list_(e.slot - 1);
  const uint64_t event = ::espn::event_number(e.game.event_id);
  g.event = event == 0 ? 0 : event << 8 | ::espn::club_group((uint8_t) e.team->league);
  return g;
}

bool GamedayComponent::fav_rival_(const FavEntry &e) const {
  for (const auto &o : this->fav_)
    if (::espn::same_clubs((uint8_t) o.team->league, (uint8_t) e.team->league) && o.team->espn_id == e.game.opp_id &&
        !this->fav_off_(o))
      return true;
  return false;
}

bool GamedayComponent::fav_rival_news_() const {
  return this->favorites_mode_() && !this->demo_playing_() && this->fav_shown_ >= 0 && this->game_.valid &&
         (this->game_.state == GameState::POST || this->game_.team_score <= this->prev_.team_score) &&
         this->fav_rival_(this->fav_[this->fav_shown_]);
}

// Favorite teams on Alternate: ms until fav_choose_ flips to another locked
// game (favorites.h alternate_flip_in_ms), UINT32_MAX when it won't. Called
// from the main loop while a ticker day read runs, so no list is built.
uint32_t GamedayComponent::alt_flip_in_ms_() const {
  if (!this->favorites_mode_() || this->prefs4_.collide != 1 || !this->fav_locked_ || this->demo_playing_() ||
      this->time_ == nullptr || this->sport_.turn.up != ::espn::SportUp::NONE)
    return UINT32_MAX;  // a sport on the board's screen holds the turn too
  const ::espn::FavRules r = this->fav_rules_();
  const int64_t now = (int64_t) this->time_->timestamp_now();
  ::espn::FavGame base;
  if (this->fav_base_ >= 0)
    base = this->fav_game_(this->fav_[this->fav_base_], now);
  bool pinned = false, other = false;
  for (size_t i = 0; i < this->fav_.size(); i++) {
    const ::espn::FavGame g = this->fav_game_(this->fav_[i], now);
    const bool locked = (!r.only_list || g.in_list) && ::espn::fav_locked(g, now, r);
    pinned = pinned || (locked && (int) i == this->fav_pinned_);
    other = other || (locked && (int) i != this->fav_base_ && !::espn::same_fav_game(g, base));
  }
  return ::espn::alternate_flip_in_ms(r, pinned, other, this->fav_base_since_, now);
}

// Another favorite's game takes the board within about two seconds, so the
// cards don't step for what is left (favorites.h fav_dwell_ending).
// Asked once a second, so no list is built.
bool GamedayComponent::fav_turn_ending_() const {
  if (!this->favorites_mode_() || this->fav_shown_ < 0 || this->fav_.size() < 2 || this->time_ == nullptr)
    return false;
  if (this->fav_locked_)
    return this->alt_flip_in_ms_() <= 2000;
  return ::espn::fav_dwell_ending(this->fav_shown_since_, ::espn::kCountdownTurnS,
                                  (int64_t) this->time_->timestamp_now());
}

// Favorite teams on Take turns, with the board's final in its first seconds and
// another favorite's game next (favorites.h). Asked by the cards' ticks, so no
// list is built.
bool GamedayComponent::fav_final_then_game_() const {
  if (!this->favorites_mode_() || this->prefs4_.collide != 1 || this->fav_shown_ < 0 || this->time_ == nullptr)
    return false;
  const int64_t now = (int64_t) this->time_->timestamp_now();
  const ::espn::FavGame board = this->fav_game_(this->fav_[this->fav_shown_], now);
  if (!::espn::fav_final_first(board, now))
    return false;
  const ::espn::FavRules r = this->fav_rules_();
  bool other = false;
  for (const auto &e : this->fav_) {
    const ::espn::FavGame g = this->fav_game_(e, now);
    other = other || ((!r.only_list || g.in_list) && ::espn::fav_locked(g, now, r) && !::espn::same_fav_game(g, board));
  }
  return ::espn::fav_final_then_game(board, other, now, r);
}

// Runs the pick and puts the chosen entry's card on the board when it differs
// from what is up. Returns true on a switch.
bool GamedayComponent::fav_choose_(int64_t now_epoch) {
  if (this->fav_shown_ >= 0 && this->final_up())
    return false;
  std::vector<::espn::FavGame> games = this->fav_games_();
  ::espn::FavChoice c = ::espn::pick_favorite(games, now_epoch, this->fav_rules_(), this->fav_base_,
                                              this->fav_turn_since_(now_epoch), this->fav_pinned_);
  bool was_locked = this->fav_locked_;
  this->fav_locked_ = c.locked;
  if (this->fav_pinned_ >= 0 && !c.locked && c.index != this->fav_pinned_)
    this->fav_pinned_ = -1;  // the playlist moved past the pinned card
  if (c.index != this->fav_base_ || c.again) {
    this->fav_base_ = c.index;
    this->fav_base_since_ = now_epoch;
  }
  // Jump to the action, except over a game picked with the remote or a final
  // that is just in.
  int board = c.index;
  const bool pinned = this->fav_pinned_ >= 0 && c.index == this->fav_pinned_;
  if (c.locked && !pinned && this->fav_shown_ >= 0 && this->fav_shown_ != c.index &&
      ::espn::fav_final_first(games[this->fav_shown_], now_epoch)) {
    board = this->fav_shown_;  // the game it jumped to just ended: its final first, then back
  } else if (this->jump_to_action() && c.locked && !pinned &&
             !::espn::fav_final_first(games[c.index], now_epoch)) {
    int action = ::espn::action_favorite(games, c.index, this->fav_shown_);
    if (action >= 0)
      board = action;
  }
  if (board == this->fav_shown_) {
    if (was_locked != c.locked)
      this->fav_poll_ms_ = 0;
    if (c.again)
      this->fav_shown_since_ = now_epoch;  // a new turn, so its countdown comes after the card again
    return false;
  }
  this->fav_shown_ = board;
  this->fav_shown_since_ = now_epoch;
  this->fav_poll_ms_ = 0;
  ::espn::reset_in_place(this->prev_);
  if (board >= 0)
    this->game_ = this->fav_[board].game;
  else
    ::espn::reset_in_place(this->game_);
  this->post_since_ms_ = 0;
  // Not while reads fail: Alternate under a minute switches before a third
  // miss, and the ticker's "no update for" would never show.
  if (this->fail_run_.streak == 0)
    this->misses_ = 0;
  if (board >= 0)
    ESP_LOGD(TAG, "Favorites: showing %s%s", this->fav_[board].team->abbr,
             board != c.index ? " (for the action)" : c.locked ? " (locked)" : "");
  this->emit_(this->fav_final_up_(now_epoch));
  if (this->fav_shown_ >= 0 && this->game_.valid)
    this->mark_board_ready_();  // a kept card counts as the first board too
  return true;
}

// The game that just took the board went final while another one had it: After
// the final counts from now, for the other favorite in the game too, and its
// win is celebrated now. No splash for any other game.
::espn::Splash GamedayComponent::fav_final_up_(int64_t now_epoch) {
  if (this->fav_shown_ < 0 || !this->fav_[this->fav_shown_].final_new)
    return {};
  const FavEntry &e = this->fav_[this->fav_shown_];
  const bool old = now_epoch - e.final_epoch >= ::espn::kFinalWaitS;
  for (auto &o : this->fav_) {
    if (!::espn::same_clubs((uint8_t) o.team->league, (uint8_t) e.team->league) || o.game.event_id != e.game.event_id)
      continue;
    o.final_new = false;
    if (!old)
      o.final_epoch = now_epoch;
  }
  if (old)
    return {};
  this->prev_ = this->game_;
  this->prev_.state = GameState::IN;
  const bool rival = this->fav_rival_news_();
  return ::espn::decide_splash(this->prev_, this->game_, rival || this->opponent_splashes(), rival);
}

// The board's game, except in the Favorites idle playlist, where the card on
// the board changes every 10 s and Home Assistant would log each one.
const GameSnapshot &GamedayComponent::ha_game_() const {
  if (!this->favorites_mode_() || this->fav_locked_ || this->demo_playing_())
    return this->game_;
  int i = ::espn::followed_favorite(this->fav_games_());
  return i >= 0 ? this->fav_[i].game : this->game_;
}

// A final whose time on the board is over, so the team endpoint should name
// the next game.
bool GamedayComponent::fav_released_(const FavEntry &e, uint32_t now, int64_t now_epoch) const {
  return e.game.valid && e.game.state == GameState::POST && e.final_epoch != 0 && !e.stale &&
         ::espn::fav_final_over(e.final_epoch, e.final_new, now_epoch, this->prefs4_.release_seconds) &&
         !(e.game.event_id == e.stuck_event && now - e.stuck_ms < e.stuck_for_ms);
}

bool GamedayComponent::fav_team_due_(const FavEntry &e, uint32_t now, bool released) const {
  return ::espn::fav_read_due(e.missing() || released, e.fetched_ms, now,
                              ::espn::fav_retry_ms(this->standby_, this->fav_picked_(), RETRY_INTERVAL, e.team_fails),
                              SCHEDULE_INTERVAL) ||
         this->fav_part_due_(e, now);
}

// A picked page is up, watched for rare planes: watch_owed_ says when it reads.
bool GamedayComponent::fav_picked_() const {
  return this->rare_takes_() && this->showing_ == ::espn::Showing::PICKED && !this->standby_;
}

// Rare planes stay off the panel until every favorite's game is known, so a
// team read that answered in part is made again sooner than in six hours.
bool GamedayComponent::fav_part_due_(const FavEntry &e, uint32_t now) const {
  return e.part_ms != 0 && this->rare_takes_() && !this->standby_ && now - e.part_ms >= ::espn::kFavDarkRetryMs;
}

// Main loop: refresh a stale entry, else poll the locked game when due, else tick.
void GamedayComponent::start_fav_job_(uint32_t now) {
  Job &j = this->job_;
  int64_t tnow = (int64_t) this->time_->timestamp_now();
  for (auto &e : this->fav_) {
    if (this->fav_released_(e, now, tnow))
      e.stale = true;  // released: the team endpoint now points at the next game
    // It waited too long for a turn: an old final, with no win to celebrate
    // and only what is left of its own After the final.
    if (e.final_new && tnow - e.final_epoch >= ::espn::kFinalWaitS)
      e.final_new = false;
  }
  // A read of the team, or of its next cup, may name its next game.
  const bool kept = this->fav_shown_ >= 0 && this->final_up();
  // The playlist's own teams first, so its cards come up before the rest. On
  // a picked page watched for rare planes, with a read a minute, the one
  // tried longest ago.
  const bool picked = this->fav_picked_();
  int refresh = -1;
  for (int pass = 0; pass < 2 && refresh < 0; pass++) {
    for (size_t i = 0; i < this->fav_.size(); i++) {
      const FavEntry &e = this->fav_[i];
      // A button-only team is read only while its button is in use.
      if (this->fav_off_(e) || (!picked && this->fav_in_list_(e.slot - 1) != (pass == 0)) ||
          (kept && (int) i == this->fav_shown_))
        continue;
      if (this->fav_team_due_(e, now, false) &&
          (refresh < 0 || ::espn::fav_tried_before(e.fetched_ms, this->fav_[refresh].fetched_ms, now))) {
        refresh = (int) i;
        if (!picked)
          break;
      }
    }
  }
  int cup = -1;
  for (size_t i = 0; cup < 0 && i < this->fav_.size(); i++) {
    const FavEntry &c = this->fav_[i];
    if (c.comp_next > 0 && c.comp_next < (int) c.comps.size() && !(kept && (int) i == this->fav_shown_))
      cup = (int) i;
  }
  if (refresh >= 0 && ::espn::fav_cup_first(picked, cup >= 0, this->fav_[refresh].fetched_ms, now))
    refresh = -1;
  bool forced = false;
  if (this->force_schedule_ && !kept) {
    // Refresh Now in Favorites mode. Re-read the team that is on the board,
    // since that is the one the owner is looking at, and it is one fetch
    // rather than the whole list. The others keep their own six hour cycle.
    // Spend the flag here, not on success: a failed favorites fetch
    // reschedules at once, so a flag left set would retry in a tight loop.
    this->force_schedule_ = false;
    forced = true;
    if (this->fav_shown_ >= 0)
      refresh = this->fav_shown_;
    else if (!this->fav_.empty())
      refresh = 0;
  }
  this->fav_choose_(tnow);
  if (this->fav_locked_ && this->fav_shown_ >= 0 && !forced) {
    uint32_t due = this->interval_for_phase_();
    // A live game's poll goes first; a waiting refresh runs in the gap before
    // the next one, so a long list of favorites never stalls the score.
    // After a failed read a waiting team read has every other turn, so a game
    // ESPN won't give can't hold back the other favorites' reads.
    if ((this->fav_poll_ms_ == 0 || now - this->fav_poll_ms_ >= due) &&
        !(refresh >= 0 && ::espn::team_read_first(this->fail_run_.streak, this->fav_polled_last_)))
      refresh = -2;  // poll the shown game
  }
  // In the gaps, the other live favorites' own polls, then (soccer) one
  // cup's team read per cycle.
  int side = refresh == -1 && !forced ? this->fav_side_due_(now, tnow) : -1;
  if (refresh == -1 && side < 0 && !forced)
    side = this->fav_look_due_(now, tnow);
  const int last = refresh == -1 && side < 0 && !forced && !this->standby_ ? this->fav_last_live_due_(now) : -1;
  if (refresh != -1 || side >= 0 || last >= 0)
    cup = -1;
  if ((refresh == -1 && side < 0 && last < 0 && cup < 0) || this->backing_off_()) {
    this->schedule_next_(FAV_TICK);
    return;
  }
  int index = cup >= 0 ? cup : refresh >= 0 ? refresh : side >= 0 ? side : last >= 0 ? last : this->fav_shown_;
  FavEntry &e = this->fav_[index];
  ::espn::reset_in_place(j);
  j.generation = this->generation_;
  j.team = e.team;
  j.our_id = e.team->espn_id;
  j.fav_index = index;
  j.need_schedule = refresh >= 0;
  j.schedule = e.sched;
  size_t cups = ::espn::league_cup_count(e.team->league);
  if ((refresh >= 0 || cup >= 0) && cups > 0) {
    j.comps = e.comps;
    j.comps.resize(cups + 1);
  }
  if ((refresh >= 0 || cup >= 0) && e.game.valid && e.game.state == GameState::POST)
    j.done_event = e.game.event_id;
  if (cup >= 0) {
    j.comp = e.comp_next;
    j.need_game = e.game.event_id.empty() || e.game.event_id != e.sched.event_id;
  }
  if (refresh >= 0)
    e.fetched_ms = now == 0 ? 1 : now;
  if (refresh != -1)
    this->fav_polled_last_ = refresh < 0;
  if (side >= 0) {
    e.side_ms = now == 0 ? 1 : now;
    j.fav_side = index == side;
  }
  if (last >= 0) {
    e.last.look_ms = now;
    j.last_live = true;
    j.schedule = e.last.game;
  }
  this->start_worker_();
}

// A favorite's team read that ended with no answer to apply: the task hung or
// never started.
void GamedayComponent::fav_read_lost_() {
  if (!this->job_.need_schedule || this->job_.fav_index < 0)
    return;
  for (auto &e : this->fav_)
    if (e.team == this->job_.team)
      e.part_ms = ::espn::ms_stamp(millis());
}

// The board's own game and one known to be live have their polls.
int GamedayComponent::fav_last_live_due_(uint32_t now) {
  int due = -1;
  for (size_t i = 0; i < this->fav_.size(); i++) {
    FavEntry &e = this->fav_[i];
    const bool polled = e.game.valid && e.game.event_id == e.last.game.event_id &&
                        (e.game.state == GameState::IN || (this->fav_locked_ && (int) i == this->fav_shown_));
    if (e.last.due(now) && due < 0 && !polled && !this->fav_off_(e))
      due = (int) i;
  }
  return due;
}

int GamedayComponent::fav_side_due_(uint32_t now, int64_t now_epoch) const {
  if (!this->fav_locked_ || this->fav_shown_ < 0)
    return -1;
  const bool extras = this->jump_to_action() || this->score_banner();
  const bool stick = this->prefs4_.collide != 1;
  int due = -1;
  uint32_t oldest = 0;
  for (size_t i = 0; i < this->fav_.size(); i++) {
    const FavEntry &e = this->fav_[i];
    if ((int) i == this->fav_shown_ || !e.sched.valid || e.stale || this->fav_off_(e) ||
        !::espn::fav_side_polled(e.game, this->game_, extras, stick, now_epoch))
      continue;
    uint32_t age = e.side_ms == 0 ? UINT32_MAX : now - e.side_ms;
    if (age < ::espn::side_poll_wait_ms(e.side_fails, FAV_SIDE_INTERVAL) || (due >= 0 && age <= oldest))
      continue;
    due = (int) i;
    oldest = age;
  }
  return due;
}

// A favorite's game that hasn't started, due a look at its start
// (fav_look_every_ms). It reads the one game, as a side poll does, not the
// team and its league's day. The board's own game has its poll.
int GamedayComponent::fav_look_due_(uint32_t now, int64_t now_epoch) const {
  int due = -1;
  uint32_t oldest = 0;
  for (size_t i = 0; i < this->fav_.size(); i++) {
    const FavEntry &e = this->fav_[i];
    if ((this->fav_locked_ && (int) i == this->fav_shown_) || !e.game.valid || !e.sched.valid || e.stale ||
        e.game.event_id != e.sched.event_id || this->fav_off_(e))
      continue;
    const uint32_t every =
        ::espn::fav_look_every_ms(e.game.state, e.game.kickoff_epoch, e.game.time_tbd, now_epoch);
    // The team's read reads the game too.
    uint32_t age = now - e.fetched_ms;
    if (e.side_ms != 0)
      age = std::min(age, now - e.side_ms);
    if (every == 0 || age < ::espn::side_poll_wait_ms(e.side_fails, every) || (due >= 0 && age <= oldest))
      continue;
    due = (int) i;
    oldest = age;
  }
  return due;
}

// A team read (the league's or a cup's) that named no game: forget the one
// the card had and let another favorite take the board.
void GamedayComponent::fav_no_event_(FavEntry &e, bool shown, int64_t now_epoch) {
  ESP_LOGI(TAG, "No upcoming game for %s", e.team->abbr);
  this->no_game_confirmed_ = true;
  // The board's read answered, so its run of failures is over. Nothing is
  // polled with no game, so nothing else would clear the count, and the
  // ticker's "no update" and the hidden message card would stay.
  if (shown || this->fav_shown_ < 0)
    this->misses_ = 0;
  ::espn::reset_in_place(e.game);
  e.final_epoch = 0;
  e.final_new = false;
  if (shown)
    ::espn::reset_in_place(this->game_);
  bool switched = this->fav_choose_(now_epoch);
  if (!switched && this->fav_shown_ < 0) {
    // No favorite has a card: once the last one is read, the off-season
    // clock's turn, and the boot screen can stop waiting for a game.
    this->emit_({});
    if (this->last_fields_.clock)
      this->mark_board_ready_();
  } else if (!switched) {
    this->rebuild_state_(&this->last_fields_);
  }
  this->schedule_next_(0);
}

void GamedayComponent::apply_fav_job_(uint32_t now) {
  Job &j = this->job_;
  if (j.fav_index < 0 || j.fav_index >= (int) this->fav_.size() || this->fav_[j.fav_index].team != j.team) {
    // The list changed while the worker ran: the team's place now, if it
    // is still a favorite.
    j.fav_index = -1;
    for (size_t i = 0; i < this->fav_.size(); i++)
      if (this->fav_[i].team == j.team)
        j.fav_index = (int) i;
    if (j.fav_index < 0) {
      this->schedule_next_(0);
      return;
    }
  }
  FavEntry &e = this->fav_[j.fav_index];
  int64_t tnow = (int64_t) this->time_->timestamp_now();
  // The favorites changed while this read ran: pick first, so the game that
  // waits for the TV is the board's again and this read of it waits too.
  if (this->tv_delay() != 0 && this->tv_between_picks_())
    this->fav_choose_(tnow);
  if (j.last_live) {
    if (!j.game_ok || j.game.state != GameState::IN) {
      if (j.game_ok)
        e.last.read(j.game);
      else if (j.throttled)
        this->back_off_();  // start_fav_job_ waits it out
      this->schedule_next_(0);
      return;
    }
    ESP_LOGI(TAG, "ESPN has %s's game %s live again", e.team->abbr, j.schedule.event_id.c_str());
    e.sched = j.schedule;
    e.stale = false;
    e.gone = false;
    e.stuck_event.clear();
    e.side_fails = 0;
    j.fav_side = j.fav_index != this->fav_shown_;  // the board's own read when its card is up
  }
  bool shown = j.fav_index == this->fav_shown_;
  bool board = shown || this->fav_shown_ < 0;
  // A cup read that did not poll the game leaves the poll timer alone.
  if (shown && (j.comp < 0 || j.polled))
    this->fav_poll_ms_ = now == 0 ? 1 : now;
  if (j.need_schedule) {
    if (!j.schedule_ok) {
      if (e.part_ms != 0)
        e.part_ms = ::espn::ms_stamp(now);
      e.team_fails = e.team_fails < 255 ? e.team_fails + 1 : 255;
      // Another favorite's failed team read retries on its own clock
      // (RETRY_INTERVAL, or 15 minutes for a team with its game), not the
      // board's. While the board's reads fail too it had their turn
      // (team_read_first), so it counts as one of them.
      const bool failing = this->fail_run_.streak != 0;
      e.fetched_ms =
          ::espn::fav_stamp_after_fail(e.fetched_ms, e.missing(), now, PRE_FAR_INTERVAL, SCHEDULE_INTERVAL);
      ::espn::FavPollEffect fx = ::espn::fav_poll_effect(false, false, j.throttled, board || failing);
      if (fx.count_miss) {
        this->count_miss_();
        this->emit_({});  // the miss shows on the ticker and the page
      }
      if (fx.back_off)
        this->back_off_();  // start_fav_job_ waits it out and keeps the playlist ticking
      this->schedule_next_(0);
      return;
    }
    if (::espn::team_read_ends_run(board, j.game_ok, j.no_event, j.throttled))
      this->clear_backoff_();
    e.answered_ms = ::espn::ms_stamp(now);
    e.part_ms = j.lookahead < 0 ? e.answered_ms : 0;
    e.sched = j.schedule;
    ::espn::adopt_league(e.sched, e.team->league);
    e.stale = false;
    e.side_fails = 0;  // a fresh team read: the side polls start over
    e.poll_fails = 0;
    if (!j.comps.empty()) {
      e.comps = j.comps;
      e.comp_next = 1;
    }
    e.team_fails = j.no_event || j.game_ok ? 0 : e.team_fails < 255 ? e.team_fails + 1 : 255;
    if (j.no_event) {
      this->fav_no_event_(e, shown, tnow);
      return;
    }
  }
  if (j.comp > 0) {
    if (!j.cup_ok)
      e.part_ms = ::espn::ms_stamp(now);
    e.comps = j.comps;
    e.comp_next = j.comp + 1 < (int) j.comps.size() ? j.comp + 1 : -1;
    e.sched = j.schedule;
    // A failed poll backs off below with the other failed polls; another
    // favorite's failed cup read backs off only on a refusal.
    if (!j.polled && ::espn::cup_read_backs_off(j.cup_ok, false, false, j.throttled) && (board || j.throttled))
      this->back_off_();  // start_fav_job_ waits it out
    if (j.no_event) {
      this->fav_no_event_(e, shown, tnow);
      return;
    }
    if (!j.polled) {
      this->schedule_next_(0);
      return;
    }
  }
  ::espn::FavPollEffect fx = ::espn::fav_poll_effect(j.game_ok, j.fav_side, j.throttled, board);
  if (j.fav_side)
    e.side_fails = j.game_ok ? 0 : e.side_fails < 255 ? e.side_fails + 1 : 255;
  e.poll_fails = j.game_ok ? 0 : e.poll_fails < 255 ? e.poll_fails + 1 : 255;
  if (!j.game_ok) {
    if (j.need_schedule)  // the team answered and its game didn't: the same retry
      e.fetched_ms =
          ::espn::fav_stamp_after_fail(e.fetched_ms, e.missing(), now, PRE_FAR_INTERVAL, SCHEDULE_INTERVAL);
    if (fx.count_miss) {
      this->count_miss_();
      this->emit_({});
    }
    // ESPN no longer serves the card's game under its id (a rescheduled game
    // it renumbered): read the team now, not after a back-off that would keep
    // asking for the same game for hours. The card stays up until that read
    // names another game, so a wrong 404 changes nothing on the board.
    if (!j.need_schedule && e.game.event_id == e.sched.event_id &&
        ::espn::reread_fav_after_poll(j.game_gone, j.throttled, e.gone, e.game.state, e.poll_fails)) {
      ESP_LOGI(TAG, "ESPN didn't serve %s's game %s: reading the team again", e.team->abbr, e.sched.event_id.c_str());
      e.gone = true;
      e.stale = true;
      e.fetched_ms = 0;
      this->schedule_next_(0);
      return;
    }
    if (fx.back_off)
      this->back_off_();
    this->schedule_next_(0);
    return;
  }
  e.gone = false;
  if (j.game.state == GameState::IN)
    e.last.live(j.schedule, j.our_id, now);
  else
    e.last.read(j.game);
  if (shown && this->tv_.hold.read(this->game_, j.game, now, j.need_schedule, j.lookahead)) {
    // The board's game waits out the owner's delay (tv_tick_). The read
    // itself is good now.
    if (fx.mark_good)
      this->tv_read_good_();
    else if (fx.clear_backoff)
      this->clear_backoff_();
  } else {
    this->take_fav_read_(j.fav_index, j.game, j.need_schedule, j.lookahead, fx);
  }
  this->schedule_next_(0);
}

// A read of a favorite's game, onto its entry and, when it is the one up, the
// board. From apply_fav_job_, or once its delay is over from tv_tick_.
void GamedayComponent::take_fav_read_(int index, GameSnapshot &g, bool team_read, int lookahead,
                                      const ::espn::FavPollEffect &fx) {
  FavEntry &e = this->fav_[index];
  const uint32_t now = millis();
  const int64_t tnow = (int64_t) this->time_->timestamp_now();
  const bool shown = index == this->fav_shown_;
  // The read's snapshot is spent once it is on the entry, so it takes the old
  // one for the comparisons below instead of a 1.2 KB copy on the stack.
  std::swap(e.game, g);
  const GameSnapshot &old = g;
  ::espn::read_try(old, e.game);
  const bool old_news = ::espn::fav_old_news(old, e.read_ms, now);
  auto read_at = [&](uint32_t ms) { return tnow - (int64_t) ((now - ms) / 1000); };
  const int64_t last_read = read_at(e.read_ms);
  if (old_news) {
    ESP_LOGI(TAG, "%s's game was last read %u min ago: no celebration or game events for what changed since",
             e.team->abbr, (unsigned) ((now - e.read_ms) / MINUTE));
    this->ha_tracker_.forget(e.game.event_id);
  }
  e.read_ms = now;
  this->goal_holds_.update(e.game);
  this->stories_.read(e.game, millis());
  // A refresh that came back with the same final backs off instead of
  // retrying every minute (fav_same_final_ms).
  if (team_read && old.valid && old.event_id == e.game.event_id && e.game.state == GameState::POST) {
    e.stuck_event = e.game.event_id;
    e.stuck_ms = now == 0 ? 1 : now;
    e.stuck_for_ms = ::espn::fav_same_final_ms(::espn::league_sport(e.team->league) == ::espn::Sport::FOOTBALL,
                                               lookahead, tnow - e.game.kickoff_epoch, SCHEDULE_INTERVAL);
  }
  if (!old.valid || old.event_id != e.game.event_id) {
    e.final_epoch = 0;
    e.final_new = false;
  }
  // When it went final: now, or its last read when nothing has read it since
  // (fav_final_epoch).
  auto ended = [&](int64_t read) {
    const bool unread = this->prefs4_.collide == 0 && !this->score_banner() && !this->jump_to_action();
    const bool on_board = this->fav_shown_ >= 0 && this->game_.event_id == e.game.event_id &&
                          this->fav_shown_since_ <= read;
    const bool pinned = this->fav_pinned_ >= 0 && this->fav_[this->fav_pinned_].game.event_id == e.game.event_id;
    return unread ? ::espn::fav_final_epoch(tnow, read, on_board || pinned) : tnow;
  };
  const bool saw_end = e.game.state == GameState::POST && old.valid && old.event_id == e.game.event_id &&
                       old.state != GameState::POST;
  this->fav_base_since_ =
      ::espn::fav_turn_after_read(this->fav_base_since_, saw_end && index == this->fav_base_, tnow);
  if (saw_end) {
    e.final_epoch = ended(last_read);
    // Seen while another game has the board: it still has its turn coming.
    // Not a game that was stopped, which has no winner, one never seen under
    // way, nor one that another teamed-up panel is showing, nor old news.
    e.final_new = e.final_epoch == tnow && !old_news && e.game.completed && old.state == GameState::IN &&
                  this->fav_locked_ && this->fav_shown_ >= 0 && e.game.event_id != this->game_.event_id &&
                  !(this->team_splits_() && this->team_taken_((uint8_t) e.team->league, e.game.event_id,
                                                              ::espn::ClaimRank::FAVORITE));
  }
  if (::espn::in_action(e.game, e.team->league))
    e.action_epoch = tnow;
  if (fx.mark_good)
    this->mark_good_poll_();
  else if (fx.clear_backoff)
    this->clear_backoff_();
  // Two favorites playing each other: this read is the other one's too. Not
  // the board's while the owner's delay is on: that one gets its own reads
  // when they are due (tv_tick_).
  const FavEntry *held = shown || this->fav_shown_ < 0 || this->tv_delay() == 0 ? &e : &this->fav_[this->fav_shown_];
  for (auto &o : this->fav_) {
    if (&o == &e || &o == held || !::espn::same_clubs((uint8_t) o.team->league, (uint8_t) e.team->league) ||
        !o.game.valid || o.game.event_id != e.game.event_id)
      continue;
    if (e.game.state == GameState::POST && o.game.state != GameState::POST) {
      o.final_epoch = ended(read_at(o.read_ms));
      o.final_new = e.final_new;
    }
    ::espn::read_other_side(e.game, o.game);
    o.action_epoch = e.action_epoch;
    o.side_ms = e.side_ms;
    o.read_ms = e.read_ms;
  }
  std::string banner =
      shown || old_news || !this->score_banner() ? "" : ::espn::fav_score_banner(old, e.game, this->fav_rival_(e));
  // The read that ends the board's game is drawn before another game may take
  // its place, or nobody would see how it ended. The next tick picks.
  bool switched = !(shown && ::espn::ends_game(old, e.game)) && this->fav_choose_(tnow);
  if (switched && index == this->fav_shown_) {
    // This read's game just took the board (Jump to the action): it was the
    // board's poll, so the board is fresh and its next poll waits the interval.
    this->mark_good_poll_();
    this->fav_poll_ms_ = now == 0 ? 1 : now;
    this->tv_.hold.start(this->game_);
  }
  // Not when that game just took the board, or is the one on it already.
  if (!banner.empty() && index != this->fav_shown_ && e.game.event_id != this->game_.event_id) {
    this->fav_banner_text_ = banner;
    this->fav_banner_color_ =
        ::espn::parse_color(e.game.team_score > old.team_score ? e.game.team_color : e.game.opp_color);
    ESP_LOGI(TAG, "Score banner: %s", banner.c_str());
    this->catchup_splash_(0);
    this->fire_action_("fav_banner");  // gd_fav_banner in firmware/pages/gameday-live.yaml
  }
  if (!switched && shown) {
    // Same game on the board: render the new poll with its splash.
    if (old_news)
      ::espn::reset_in_place(this->prev_);
    else
      this->prev_ = this->game_;
    this->game_ = e.game;
    this->celeb_hold_.read(this->prev_, this->game_, millis());
    const bool rival = this->fav_rival_news_();
    ::espn::Splash splash =
        ::espn::decide_splash(this->prev_, this->game_, rival || this->opponent_splashes(), rival);
    this->emit_(splash);
  } else if (!switched && this->fav_shown_ < 0) {
    // No favorite has a card (every game past the season horizon): the
    // off-season clock's turn once the last one is read, as fav_no_event_.
    this->emit_({});
    if (this->last_fields_.clock)
      this->mark_board_ready_();
  } else if (!switched) {
    this->rebuild_state_(&this->last_fields_);  // the page's list of favorites' games
  }
  if (this->fav_shown_ >= 0 && this->game_.valid)
    this->mark_board_ready_();
}

// Worker task: only the job's own copy, set by the job's starter on the main
// loop. fav_, live_fallback_ and live_away_id_ belong to the main loop, which
// can rebuild fav_ while a read is under way.
uint32_t GamedayComponent::our_id_() const { return this->job_.our_id; }

// Main loop, from start_job_: the team a My team, cup or Live games read is
// oriented around.
uint32_t GamedayComponent::orient_id_() const {
  // In the fallback the panel is showing favorite #1's own game, so the
  // snapshot is oriented around that team.
  uint8_t m = this->job_.mode;
  if (is_live_mode_(m) && !this->live_fallback_)
    return this->live_away_id_;
  const ::espn::Team *t = is_live_mode_(m) ? this->live_team_() : this->fallback_team_();
  return t ? t->espn_id : 0;
}

void GamedayComponent::dump_config() {
  ESP_LOGCONFIG(TAG, "Game Day Scoreboard:");
  const ::espn::Team *t = this->fallback_team_();
  ESP_LOGCONFIG(TAG, "  Mode: %u, %u favorite(s), #1 %s", (unsigned) this->prefs2_.mode, (unsigned) this->fav_.size(),
                t ? t->abbr : "none");
  ESP_LOGCONFIG(TAG, "  Timezone: %s", ::espn::kTimezones[this->prefs_.tz_index].name);
  ESP_LOGCONFIG(TAG, "  Flags: 0x%02X", this->prefs_.flags);
  ESP_LOGCONFIG(TAG, "  Game-day wake: %s, %u min before; after the game: %s%s", this->wake_.on ? "on" : "off",
                (unsigned) this->wake_.lead, ::espn::after_word(this->wake_.after),
                this->wake_state_.asleep ? " (off since the last game)" : "");
  ESP_LOGCONFIG(TAG, "  Team up: %s%s", ::espn::team_up_word(this->team_.mode),
                this->team_.word_set ? ", with a team word" : "");
  ESP_LOGCONFIG(TAG, "  Weather: %s, town %s, place %s", this->weather_on() ? "on" : "off",
                this->wx_.town[0] ? this->wx_.town : "(none)", this->wx_.place[0] ? this->wx_.place : "(none)");
#ifdef GAMEDAY_BETA_CHANNEL
  ESP_LOGCONFIG(TAG, "  Follow beta: %s", this->follow_beta() ? "on" : "off");
#endif
}

void GamedayComponent::on_shutdown() {
  ::espn::boot_log_planned(boot_log, this->display_ != nullptr && !this->display_on() && !light_next_start);
  this->team_leave_();  // another panel can have this one's game now
  bool sync = false;
  // An effect picked just before Reboot or an install, still waiting out
  // kFxKeepMs (fx_kept.h), is kept too. Factory Reset stops every save
  // until the restart, so there the save fails and the log says so.
  ::espn::FxKept fx{};
  bool fx_flushed = false, fx_ok = false;
  if (this->fx_state_ != nullptr) {
    fx = this->fx_now_();
    fx_flushed = ::espn::fx_keep_flush(this->fx_state_->keeper, fx,
                                       this->fx_player_.list != 0 || this->fx_hol_.up >= 0);
    if (fx_flushed) {
      fx_ok = this->fx_state_->kept_pref.save(&fx);
      sync = true;
    }
  }
#if defined(USE_UPDATE) && defined(ESPHOME_PROJECT_VERSION)
  // An install that gets to a clean restart has written the new image (the
  // update restarts the panel with App.safe_reboot() once it is in place).
  // A crash or power cut partway through never gets here.
  if (this->update_installing_) {
    this->update_mark_.written = 1;
    this->update_mark_pref_.save(&this->update_mark_);
    sync = true;
  }
#endif
  this->save_keep_();  // a score from the last few seconds
  sync = this->keep_addr_try_() || sync;
  if (sync && !global_preferences->sync())
    fx_ok = false;
  if (fx_ok) {
    ESP_LOGI(TAG, "Effects: %s, speed %u, intensity %u saved for the restart", fx.effect, (unsigned) fx.speed,
             (unsigned) fx.intensity);
  } else if (fx_flushed) {
    ESP_LOGW(TAG, "Effects: couldn't save %s for the restart", fx.effect);
  }
}

void GamedayComponent::loop() {
  if (this->power_dip_.tick(millis()))
    this->fire_action_("guard");  // the dim start is over: pages/guard.yaml applies the owner's brightness
  const bool logo_came = this->logos_.loop();
  if (this->logos_.take_missed() || logo_came)
    this->fire_action_("logo_ready");  // gameday-common.yaml redraws the logos
  this->walk_loop_();  // the setup screen's brightness moves and give-up (walk.h)
  this->fx_tick_();  // the effect playlist's next effect, when one is due
  this->showing_tick_();  // a picked page stops the reads below (showing.h)
  this->standby_tick_();  // a dark screen stops them too, but for what could light it
  this->celeb_now_block_.store((uint8_t) this->celeb_now_block_now_());
  this->panels_tick_();  // the other panels on the network (panels_near.cpp)
  this->addr_tick_();  // the owner's own address (own_address.cpp)
  if (this->logo_held_ && this->logo_hold_done_())
    this->draw_(this->last_fields_);
#ifdef USE_LVGL
  PageChanger::get().tick(millis());  // a page change held too long goes ahead
  this->mirror_.tick(millis());  // GET /gameday/screen starts and stops the copying
#endif
#ifdef GAMEDAY_BETA_CHANNEL
  if (this->update_check_ == ::espn::UpdateCheck::RUNNING)
    this->set_update_check_(::espn::update_check_next(this->update_check_, this->beta_update_->status_has_error(),
                                                      millis() - this->update_check_ms_));
  this->update_schedule_tick_();
#endif
  if (millis() - this->auto_update_ms_ >= AUTO_UPDATE_TICK) {
    this->auto_update_ms_ = millis();
    this->auto_update_tick_();
    this->night_tick_();
    this->wake_tick_();
    this->update_nudge_tick_();
    this->schedule_tick_();
    this->tourney_tick_();  // Playing's tournament rows follow the date
    if (!this->power_settled_ && millis() >= ::espn::kPowerSettledMs) {
      // A settled run: the plug from this start's brownout comes down
      this->power_settled_ = true;
      if (this->power_dipped_) {
        this->power_dipped_ = false;
        this->fire_action_("guard");
      }
    }
    if (!this->boot_clock_noted_ && this->time_ != nullptr && this->time_->now().is_valid()) {
      // A fault at a start with no clock yet: when it happened
      this->boot_clock_noted_ = true;
      ::espn::boot_log_clock(boot_log, (int64_t) this->time_->now().timestamp - esp_timer_get_time() / 1000000);
    }
  }
  if (this->walk_off_win_ms_ != 0 && (int32_t) (millis() - this->walk_off_win_ms_) >= 0) {
    this->walk_off_win_ms_ = 0;
    this->walk_off_release_ = true;
    this->emit_({});  // the win screen the walk-off held back
    this->walk_off_release_ = false;  // even when emit_ returned before using it
  }
  this->captive_tick_();
  this->trouble_tick_();
  this->wifi_tick_();
  // Before the demo's early return, so the scripted game takes the cards down.
  this->msg_tick_();
  this->gdcard_tick_();
  this->top25_tick_();
  this->golf_tick_();
  this->news_tick_();
  this->season_tick_();
  this->catchup_tick_();
  this->champ_tick_();
#ifdef USE_STORAGE_AREA
  // A panel moving to the flash map with the storage area (storage_move.cpp).
  // Said again if another banner took its place or its time ran out. It waits
  // for a lit screen with no factory check or FCC information on it, and for
  // setup, somebody fixing its Wi-Fi, a change of network or a game somebody
  // keeps score of to end: it restarts the panel, and that gives the hotspot a
  // new password.
  if (storage_area::move_waiting()) {
    auto *nets = saved_networks::global_saved_networks;
    storage_area::hold_move(
        this->screen_dark() || this->covered_ || this->keep_playing() ||
        (nets != nullptr && (nets->count() == 0 || nets->in_setup() || nets->switching())) ||
        saved_networks::at_setup().any());
  }
  if (storage_area::moving()) {
    if (!this->storage_move_said_ || this->say_ms_ != this->storage_move_ms_ || !this->say_up_(millis())) {
      this->say("Adding picture storage. Keep me plugged in", ::espn::kSaySecsMax);
      this->storage_move_said_ = true;
      this->storage_move_ms_ = this->say_ms_;
    }
  } else if (this->storage_move_said_) {
    this->storage_move_said_ = false;
    const storage_area::MoveStopped stopped = storage_area::move_stopped();
    if (stopped == storage_area::MoveStopped::NO) {
      this->say("", ::espn::kSaySecsMax);
    } else {
      this->say(stopped == storage_area::MoveStopped::NEXT_START
                    ? "Picture storage not added. Restart me to try again"
                    : "Picture storage not added. The next update tries again",
                ::espn::kSaySecsMax);
      this->rebuild_state_(&this->last_fields_);  // "storage_move", for the device page
    }
  }
  if (this->library_playing_())
    this->library_tick_();  // media_card.cpp
  else
#endif
    this->picture_tick_();
  this->rotation_tick_();  // the owner's rotation (rotation_screen.cpp)
  this->preview_tick_();  // before the demo's early return, so a preview plays in the demo build too
  this->keep_tick_();
  this->fx_between_tick_();  // after the cards' ticks, so a card's turn takes the screen at once
  this->fl_tick_();
  this->area_tick_();
  this->sport_tick_();
  this->f1_tick_(this->f1_data_, ::espn::SportUp::F1);
#if RACING_BOARDS()
  for (BoardData &d : this->boards_.of)
    this->f1_tick_(d, d.series().up);
#endif
  this->golf_page_tick_();
  this->ufc_tick_();
  this->games_frame_();
  this->wxp_tick_();
  this->team_tick_();
  this->tv_tick_();  // before the demo's early return: its game drops what waits
  // The game events' clock-driven part (the reminder before the start), and
  // the webhook's posts. Before the demo's early return too.
  if (millis() - this->ha_tick_ms_ >= 15000) {
    this->ha_tick_ms_ = millis();
    this->ha_track_();
  }
  this->hook_tick_();
  this->ticker_cover_();
#ifdef GAMEDAY_DEMO
  // While the scripted game plays, nothing new is fetched. A fetch already
  // running still finishes below, and is discarded as belonging to before.
  if (this->demo_loop_() && !this->busy_)
    return;
#endif
  // The finals rotation turns its cards on its own clock, fetch or no fetch.
  // Under a sport's page, the games' or Keep score they wait, where nobody would see them
  // turn, and the card that was up has its full time after.
  if (this->recap_on_ && !this->demo_playing_() && !this->standby_ && this->showing_ != ::espn::Showing::PICKED) {
    if (this->sport_page_() == ::espn::SportUp::NONE && !this->keep_up())
      this->recap_tick_();
    else if (this->recap_step_ms_ != 0)
      this->recap_step_ms_ = millis() == 0 ? 1 : millis();
  }
  this->countdown_tick_();
  this->strip_tick_();
  if (this->busy_) {
    // A day read for the ticker's other games never holds up the board's own
    // read, or Alternate's flip in Favorite teams.
    if (!this->job_done_ && this->job_.need_strip && !this->job_moot_) {
      ::espn::StripStop stop = ::espn::strip_stop(this->strip_quiet_ms_(), this->alt_flip_in_ms_());
      if (stop != ::espn::StripStop::NONE) {
        this->strip_cut_switch_ = stop == ::espn::StripStop::SWITCH;
        this->job_moot_ = true;
      }
    }
    // A tour's read the same way, for the board's read.
    if (!this->job_done_ && this->job_.need_golf && !this->job_moot_ &&
        ::espn::golf_read_stop(this->golf_stop_decided_, this->strip_quiet_ms_(), this->job_.golf_page,
                               this->golf_cut_, this->golf_body_))
      this->job_moot_ = true;
    // The scores for What did I miss: stopped once nobody is owed them, and
    // when slow, since the board's own game waits for them.
    if (!this->job_done_ && this->job_.need_catchup && !this->job_moot_ &&
        (this->catch_.step != CatchPage::Step::READING || millis() - this->busy_since_ms_ >= ::espn::kCatchReadMs))
      this->job_moot_ = true;
    if (!this->job_done_) {
      // A worker that died without setting job_done_ would block the loop
      // forever and Refresh Now could never clear it. Give up eventually, but
      // not before a slow-but-honest job could have finished.
      // The job's reads stop kReadStopMarginMs before this (bound_read_),
      // so only a task stuck outside a read gets here.
      const uint32_t deadline = this->deadline_ms_;
      if (this->busy_since_ms_ != 0 && (millis() - this->busy_since_ms_) >= deadline) {
        ESP_LOGW(TAG, "Fetch task did not finish in %us, giving up on it", (unsigned) (deadline / 1000));
        // Its reads stop at the next one, and no job starts while it runs
        // (hold_for_written_off), so it never writes into the next job.
        for (auto &s : this->fetch_slots_)
          if (s.task.is_created() && !s.idle.load())
            s.abort = true;
        this->job_moot_ = true;
        this->busy_ = false;
        this->busy_since_ms_ = 0;
        this->worker_seq_++;  // a late finisher must not signal job_done_
        this->gave_up_ms_ = millis() == 0 ? 1 : millis();
        if (this->job_.need_msg)
          this->msg_fail_ms_ = this->gave_up_ms_;
        if (this->job_.need_clock)
          this->clock_check_ = false;  // apply_clock_job_ won't run for it
        if (this->job_.need_top25)
          this->top25_fail_ms_[this->job_.top25_slot] = this->gave_up_ms_;
        if (this->job_.need_strip) {
          uint8_t lg[::espn::kStripKept];
          const size_t n = this->strip_leagues_(lg);
          ::espn::StripRead *r =
              ::espn::strip_read_entry(this->strip_.reads, lg, n, this->job_.strip_league, this->gave_up_ms_);
          if (r != nullptr)
            ::espn::strip_failed(*r, this->gave_up_ms_, false, 0, random_uint32());
        }
        if (this->job_.need_games)
          this->sport_.games.feed.read_failed(this->job_.games_event, this->gave_up_ms_);
        if (this->job_.need_golf)
          this->golf_card_().fail_ms[this->job_.golf_slot] = this->gave_up_ms_;
        if (this->job_.need_news)
          this->news_fail_ms_ = this->gave_up_ms_;
        if (this->job_.need_season)
          this->season_entry_(this->job_.season_league, this->job_.season_id, true)->fail_ms = this->gave_up_ms_;
        if (this->job_.need_champ && this->champ_ != nullptr)
          this->champ_->fail_ms = this->gave_up_ms_;
        if (this->job_.need_area)
          this->area_failed_();
        if (this->job_.need_fl == 2) {
          this->fl_fail_ms_ = this->gave_up_ms_;
          this->fl_backoff_ms_ = this->fl_fail_.fail(false, 0, random_uint32());
          this->fl_err_ = ::espn::FlErr::NET;
        } else if (this->job_.need_fl == 1) {
          if (::espn::fl_receiver_error_counts(this->fl_rx_fails_, this->fl_lol_at_ != 0, this->fl_fail_ms_ != 0))
            this->fl_err_ = ::espn::FlErr::NET;
          this->fl_rx_fails_ = ::espn::miss_count_after(this->fl_rx_fails_);
        } else if (this->job_.need_fl == 3) {
          this->fl_route_fail_ms_ = this->gave_up_ms_;
          this->fl_route_backoff_ms_ = this->fl_route_fail_.fail(false, 0, random_uint32());
        } else if (this->job_.need_fl == 4) {
          this->fl_data_.iss_fail_ms = this->gave_up_ms_;
          this->fl_data_.iss_backoff_ms = this->fl_data_.iss_fail.fail(false, 0, random_uint32());
        }
        if (this->job_.need_f1 != 0) {
          F1Data &d = *this->job_.f1_data;
#if RACING_BOARDS()
          F1Data::Fail &f = this->job_.need_f1 == 3   ? static_cast<BoardData &>(d).points_fail
                            : this->job_.need_f1 == 1 ? d.week_fail
                                                      : d.fail;
#else
          F1Data::Fail &f = this->job_.need_f1 == 1 ? d.week_fail : d.fail;
#endif
          f.ms = this->gave_up_ms_;
          f.backoff_ms = f.b.fail(false, 0, random_uint32());
          this->rebuild_state_(&this->last_fields_);  // the device page reads fails from the cached state
        }
        if (this->job_.need_ufc) {
          // The device page reads fails and read_s from the cached state
          this->ufc_fail_(this->gave_up_ms_, false, 0);
          ESP_LOGW(TAG, "UFC: read given up, %u in a row, next in %us", (unsigned) this->ufc_job_feed_().fail.b.streak,
                   (unsigned) (this->ufc_job_feed_().fail.backoff_ms / 1000));
          this->rebuild_state_(&this->last_fields_);
        }
        if (this->job_.need_wx == 11) {
          if (this->wx_own_job_current_())
            this->wx_own_failed_(0, 0, this->gave_up_ms_);
        } else if (this->job_.need_wx == 3 || this->job_.need_wx == 4) {
          this->kick_fail_ms_ = this->gave_up_ms_;
          this->kick_backoff_ms_ = this->kick_fail_.fail(false, 0, random_uint32());
        } else if (this->job_.need_wx == 6) {
          if (this->wx_job_current_())
            this->wx_station_.failed(this->gave_up_ms_, false, 0, random_uint32());
        } else if (this->job_.need_wx >= 9) {
          this->kicks_.nws_failed(this->job_.wx_town, 0, this->gave_up_ms_);
        } else if (this->job_.need_wx >= 7) {
          if (this->wx_job_current_())
            this->nws_failed_(0, 0);
        } else if (this->job_.need_wx != 0) {
          this->wx_failed_(this->gave_up_ms_, 0, 0);
          // start_wx_job_ took the lookup; it is due again after the wait,
          // like a lookup that failed (apply_wx_job_).
          if (this->job_.need_wx == 1 && this->job_.wx_town == this->wx_.town) {
            this->wx_lookup_status_ = 0;
            this->wx_lookup_due_ = true;
          }
          if (this->job_.need_wx == 5 && ++this->wx_where_tries_ < 3 && this->wx_.town[0] == '\0' &&
              this->wx_page_.town_by != kTownByOwner)
            this->wx_where_due_ = true;
        }
        this->fav_read_lost_();
        // need_scan, like need_msg, was set before the task started, so the
        // abandoned task can't have changed it.
        if (this->job_.need_scan)
          this->live_started_ms_ =
              ::espn::live_clock_after_failed_scan(this->live_started_ms_, this->live_fallback_, this->recap_on_);
        // A look for the two or four games' list alone waits as one that failed
        // (apply_job_), unless the board follows something else now.
        if (this->job_.scan_look && this->job_.generation == this->generation_) {
          SportPick::Games &games = this->sport_.games;
          ::espn::games_look_over(false, this->gave_up_ms_, games.live_ms, games.look_ms);
          games.own_first = true;
        }
        // One of the list's tries, unless the board follows another team now.
        if (this->job_.need_upcoming && this->job_.generation == this->generation_)
          this->upcoming_ended_(true, this->gave_up_ms_);
        // The look for a game in place of one ESPN stopped serving is still
        // owed, as after one that failed (apply_job_).
        if (this->job_.scan_lost)
          this->force_schedule_ = true;
        // Wait a full retry before starting another worker rather than
        // stacking a second one on top of a task that may still be alive.
        this->schedule_next_(RETRY_INTERVAL);
      }
      return;
    }
    this->busy_ = false;
    this->busy_since_ms_ = 0;
    this->job_done_ = false;
    const uint32_t asks = this->job_.take_asks;
    this->apply_job_();
    this->keep_scan_rest_();
    if (::espn::take_scan_now_after_job(asks, this->take_asks_, this->take_over_())) {
      // Take-over or the favorites changed while the job ran: the scan they
      // asked for, now, whatever the job's own answer scheduled.
      this->take_scan_at_ = 1;
      this->schedule_next_(0);
    }
    return;
  }
  // Every start below rebuilds job_ in place, so none starts while a task
  // written off at its deadline may still be writing into it.
  const bool written_off = this->written_off_running_();
  if (::espn::hold_for_written_off(written_off, millis(), this->gave_up_ms_)) {
    if (this->hold_logged_ != this->gave_up_ms_) {
      ESP_LOGW(TAG, "Waiting for the fetch task given up on to end before the next read");
      this->hold_logged_ = this->gave_up_ms_;
    }
    return;
  }
  if (written_off && this->hold_logged_ == this->gave_up_ms_ && this->gave_up_ms_ != 0) {
    ESP_LOGW(TAG, "The fetch task given up on is still running after %us: the next read starts on another task",
             (unsigned) (::espn::kWrittenOffWaitMs / 1000));
    this->hold_logged_ = 0;
  }
  // After a settings change the board's reads go first (board_first): a
  // 1 MB season read used to start between the first favorite's read and
  // the rest, and the new pick waited behind it.
  const bool board_due = (int32_t) (millis() - this->next_fetch_ms_) >= 0;
  const bool side_wait = ::espn::board_first(millis(), this->board_first_ms_, board_due);
  // A page somebody picked under Showing has nothing from ESPN on it: no
  // reads at all until the Scoreboard is back (showing.h), but the clock
  // the Clock page needs still comes from ESPN when the time servers fail.
  // A dark screen reads no cards either, and only the game reads that could
  // light it again (standby_read_due_()).
  const bool picked = this->showing_ == ::espn::Showing::PICKED;
  const bool paused = this->reads_paused_();
  if (this->board_first_ms_ != 0 && millis() - this->board_first_ms_ >= ::espn::kBoardFirstMs)
    this->board_first_ms_ = 0;
  // The scores for What did I miss, once for each replay: the owner is
  // waiting in front of the board, so it goes ahead of the cards' reads.
  if (this->catch_.step == CatchPage::Step::READ && !paused && !side_wait && network::is_connected() &&
      (this->gave_up_ms_ == 0 || millis() - this->gave_up_ms_ >= RETRY_INTERVAL)) {
    this->start_catchup_job_();
    return;
  }
  // The message card's list, between ESPN reads and outside their timing,
  // but never sooner after a written-off worker than the next ESPN read is.
  if (this->msg_read_due_ && !paused && !side_wait && network::is_connected() &&
      (this->gave_up_ms_ == 0 || millis() - this->gave_up_ms_ >= RETRY_INTERVAL)) {
    this->start_msg_job_();
    return;
  }
  // The Top 25 card's poll, the same way.
  if (this->top25_read_due_ && !paused && !side_wait && network::is_connected() && this->clock_set_() &&
      (this->gave_up_ms_ == 0 || millis() - this->gave_up_ms_ >= RETRY_INTERVAL)) {
    this->start_top25_job_();
    return;
  }
  // A followed league's day for the ticker's other games, the same way, and
  // only with kStripGapMs to go before the board's next read, and not with
  // Alternate's flip due (it would be stopped at once).
  if (!paused && !side_wait && network::is_connected() && this->strip_quiet_ms_() >= ::espn::kStripGapMs &&
      this->alt_flip_in_ms_() != 0 && (this->gave_up_ms_ == 0 || millis() - this->gave_up_ms_ >= RETRY_INTERVAL)) {
    const int lg = this->strip_due_();
    if (lg >= 0) {
      this->start_strip_job_((uint8_t) lg);
      return;
    }
    // One of two or four games on the screen, in the same gap.
    SportPick::Games &games = this->sport_.games;
    if (this->games_spots_() > 1 && this->sport_board_() && !games.refused.waiting(millis())) {
      const ::espn::GamesRead *r = games.feed.due(::espn::spot_event(this->game_.event_id), millis(),
                                                  (int64_t) this->time_->timestamp_now());
      if (r != nullptr) {
        this->start_games_job_(*r);
        return;
      }
    }
  }
  // The golf card's leaderboard and the followed golfers' tours, the same
  // way, with kStripGapMs to go before the board's next read like the
  // ticker's day read. For the golf page, as the F1 page's reads.
  // On a dark screen the followed golfers' tours have no board read to wait
  // for, so they go at once too: Game-day wake turns the panel on for them.
  const bool golf_page_reads =
      (this->golf_page_.on && (paused || (!side_wait && ::espn::wx_gap_ok(this->espn_quiet_ms_())))) ||
      (this->standby_ && this->sport_look_() && this->golf_watch_slots_() != 0);
  if (this->golf_read_due_ &&
      ::espn::golf_read_may_start(golf_page_reads, paused, side_wait, this->strip_quiet_ms_()) &&
      network::is_connected() &&
      this->clock_set_() && (this->gave_up_ms_ == 0 || millis() - this->gave_up_ms_ >= RETRY_INTERVAL)) {
    this->start_golf_job_(golf_page_reads);
    return;
  }
  // The news card's headlines, the same way.
  if (this->news_read_due_ && !paused && !side_wait && network::is_connected() &&
      (this->gave_up_ms_ == 0 || millis() - this->gave_up_ms_ >= RETRY_INTERVAL)) {
    this->start_news_job_();
    return;
  }
  // A team's season schedule for the schedule and recap cards, the same way.
  if (this->season_read_due_ && !paused && !side_wait && network::is_connected() &&
      (this->gave_up_ms_ == 0 || millis() - this->gave_up_ms_ >= RETRY_INTERVAL)) {
    this->start_season_job_();
    return;
  }
  // A champion's playoff games for the Champions card, the same way.
  if (this->champ_ != nullptr && this->champ_->read_due && !paused && !side_wait && network::is_connected() &&
      (this->gave_up_ms_ == 0 || millis() - this->gave_up_ms_ >= RETRY_INTERVAL)) {
    this->start_champ_job_();
    return;
  }
  // The map of the owner's area, once a start: in the gaps between the
  // board's polls, before the pages that draw it ask for their own reads.
  if (this->area_due_() && network::is_connected() &&
      ::espn::sport_read_may_start(paused, side_wait, this->strip_quiet_ms_()) &&
      (this->gave_up_ms_ == 0 || millis() - this->gave_up_ms_ >= RETRY_INTERVAL)) {
    this->start_area_job_();
    return;
  }
  // The Flights page's reads, only while it is up on a lit screen, one at a
  // time like the rest. On a picked page there are no ESPN reads to keep out
  // of the way of; up in the owner's list or After the game, they go between
  // the board's polls (sport_read_may_start): Live games polls every 10 s, so
  // the weather's longer gap never came and no plane was ever read. Watching
  // for a rare plane to take the panel, they go in the same gaps.
  if ((this->fl_on_ || this->fl_data_.watch) && network::is_connected() &&
      ::espn::sport_read_may_start(paused, side_wait, this->strip_quiet_ms_()) &&
      (this->gave_up_ms_ == 0 || millis() - this->gave_up_ms_ >= RETRY_INTERVAL)) {
    const uint8_t fl = this->fl_due_();
    if (fl != 0) {
      this->start_fl_job_(fl);
      return;
    }
  }
  // The F1 page's reads: while it is up on a lit screen, and with a driver
  // followed, the weekend alone with the page down, so the Scoreboard knows
  // when a session is on (sport_turn.h). Up on the Scoreboard they take
  // turns with a team's live game, so they go in the gaps between its polls
  // (sport_read_may_start), not only in the weather's longer gap.
  const bool f1_reads = this->f1_data_.on || this->f1_watch_();
  const bool ufc_reads = this->ufc_.on || this->ufc_watch_();
  const bool sport_gap =
      (f1_reads || ufc_reads) && ::espn::sport_read_may_start(paused, side_wait, this->strip_quiet_ms_());
  if (f1_reads && network::is_connected() && sport_gap &&
      (this->gave_up_ms_ == 0 || millis() - this->gave_up_ms_ >= RETRY_INTERVAL)) {
    const uint8_t f1 = this->f1_due_(this->f1_data_);
    if (f1 != 0) {
      this->start_f1_job_(this->f1_data_, f1);
      return;
    }
  }
#if RACING_BOARDS()
  if (network::is_connected() && ::espn::sport_read_may_start(paused, side_wait, this->strip_quiet_ms_()) &&
      (this->gave_up_ms_ == 0 || millis() - this->gave_up_ms_ >= RETRY_INTERVAL) && this->start_board_job_())
    return;
#endif
  // The UFC page's reads, the same way, and with a fighter followed the
  // card with the page down, so the Scoreboard knows when their bout is on.
  if (ufc_reads && network::is_connected() && sport_gap &&
      (this->gave_up_ms_ == 0 || millis() - this->gave_up_ms_ >= RETRY_INTERVAL) && this->ufc_due_()) {
    this->start_ufc_job_();
    return;
  }
  // The weather's lookup and forecast reads, the same way: between ESPN
  // reads, never alongside one, and not while a game the panel follows is
  // live. They also wait while the next ESPN read is near, so even a read
  // that runs to its timeout is done before ESPN's turn (wx_gap_).
  // A town typed on the device page is looked up on a picked page too, and
  // the Weather page has its forecast read whatever has it up. A new town's
  // lookup and first forecast don't wait for the gap (wx_read_may_start):
  // during a live game none comes, and setup needs the place and its weather.
  // Flights up with the weather picked for an empty sky reads it the way the
  // Weather page does, or a picked page's forecast runs out of date; it also
  // reads it until it has the town's height, which one reply gives.
  const bool wx_new = this->wx_new_town_due_();
  // The Clock reads it too: for its Weather switch, and Ballpark sky for
  // the sunrise and sunset.
  const bool page_wx = this->fl_wants_wx_() || this->clock_wants_wx_();
  if ((!paused || wx_new || this->wxp_on_ || page_wx) && network::is_connected() &&
      (this->gave_up_ms_ == 0 || millis() - this->gave_up_ms_ >= RETRY_INTERVAL)) {
    // A page showing the weather reads it between two polls, as Flights does.
    const bool gap = this->wxp_on_ || page_wx
                         ? ::espn::sport_read_may_start(paused, side_wait, this->strip_quiet_ms_())
                         : paused || (!side_wait && ::espn::wx_gap_ok(this->espn_quiet_ms_()));
    const bool wx_waits = millis() - this->wx_unstarted_ms_ < this->wx_unstarted_wait_ms_;
    const uint8_t nws = gap && !wx_waits ? this->nws_due_() : 0;
    if (nws != 0) {
      this->start_nws_job_(nws);
      return;
    }
    const bool wx = !wx_waits && this->wx_due_();
    if (wx && ::espn::wx_read_may_start(gap, side_wait, wx_new)) {
      this->start_wx_job_();
      return;
    }
    // The next game's kickoff forecast, when ESPN's event has none.
    uint8_t kick = paused || !gap || wx_waits ? 0 : this->kick_due_();
    if (kick != 0) {
      this->start_kick_job_(kick);
      return;
    }
  }
  // The clock checked against ESPN's Date header while no time server has
  // answered this boot, the same way, whatever page is up: the clock is on
  // every one, and the board's next read can be hours off.
  if (!side_wait && network::is_connected() && this->clock_reread_due_() &&
      (this->gave_up_ms_ == 0 || millis() - this->gave_up_ms_ >= RETRY_INTERVAL)) {
    this->clock_reread_ms_ = ::espn::ms_stamp(millis());
    this->start_clock_job_();
    this->clock_check_ = true;
    return;
  }
  if (!::espn::board_read_due(millis(), this->next_fetch_ms_))
    return;
  if (!network::is_connected() || !this->clock_set_()) {
    this->wait_for_clock_();
    const uint32_t now = millis();
    if (network::is_connected() && !this->clock_set_() && now - this->wifi_up_ms_ >= HTTP_CLOCK_WAIT &&
        (this->http_clock_ms_ == 0 || now - this->http_clock_ms_ >= HTTP_CLOCK_RETRY)) {
      this->start_clock_job_();
      return;
    }
    this->schedule_next_(NOT_READY_INTERVAL);
    return;
  }
  if (!this->selects_published_) {
    this->selects_published_ = true;
    const uint32_t now = millis();
    ESP_LOGI(TAG, "Startup: Wi-Fi and clock ready at %u ms, clock set %u ms after Wi-Fi%s", (unsigned) now,
             (unsigned) (this->wifi_up_ms_ != 0 ? now - this->wifi_up_ms_ : 0),
             this->clock_approx_ ? " (from ESPN)" : "");
    this->publish_selects_();
  }
  // A picked Weather page reads the owner's games for its bottom row, as
  // seldom as a dark screen does (standby_read_due_()).
  // A picked Flights page with Games take over on does too, for the next
  // start that takes the panel (take_tick_()), and any picked page while
  // rare planes take it, which never do during a game (rare_games_()).
  const bool watch = picked && this->games_watch_() && !this->standby_;
  const bool away = picked || this->standby_;
  // A picked page other than Weather reads nothing for night mode or Wake.
  const bool due = !(picked && !watch) && (this->standby_ || watch) && this->standby_read_due_();
  // Away with the board's game live: that game once a minute, so the
  // Scoreboard is current when it is back (showing.h, kAwayWatchMs). The
  // Weather page's own reads already cover its games.
  const bool keep = away && !watch && this->away_watch_due_();
  if (away && !due && !keep)
    return;
  if (due)
    this->standby_ms_ = millis();
  if (away)
    this->away_read_ms_ = millis();
  // Off for the night, it is the only read that can say the game is over (for
  // After the game), so there it counts as a game read.
  this->job_away_ = keep && !due && !this->night_light_.off;
  this->start_job_();
}

// lwIP's SNTP doubles its wait after each failed try, up to 150 s, and every
// try fails while Wi-Fi is down. A panel that spent minutes in Bluetooth
// setup joined Wi-Fi and then waited over two minutes for the next try, with
// no clock to ask ESPN for today's games. Ask as soon as Wi-Fi is up, and
// again until the clock is set; a restart sends at once and resets the wait.
void GamedayComponent::wait_for_clock_() {
  if (this->clock_set_())
    return;
  if (!network::is_connected()) {
    this->wifi_up_ms_ = 0;
    this->sntp_asked_ms_ = 0;
    this->http_clock_ms_ = 0;
    // Back on Wi-Fi, the board says "Getting ready" again before the reason.
    this->clock_wait_shown_ = false;
    this->clock_late_shown_ = false;
    return;
  }
  const uint32_t now = millis();
  if (this->wifi_up_ms_ == 0)
    this->wifi_up_ms_ = now == 0 ? 1 : now;
  if (!this->clock_wait_shown_) {
    // The board would say "no game" until the first fetch; say why instead.
    this->clock_wait_shown_ = true;
    this->emit_({});
  }
  if (!this->clock_late_shown_ && ::espn::clock_late(false, now - this->wifi_up_ms_)) {
    // Neither the time server nor ESPN's Date header has answered: say so
    // rather than "Getting ready" for as long as it lasts.
    this->clock_late_shown_ = true;
    ESP_LOGW(TAG, "No clock %us after Wi-Fi: no time server or ESPN answer, the board says why",
             (unsigned) ((now - this->wifi_up_ms_) / 1000));
    this->emit_({});
    this->fire_action_("no_internet");  // an effect gives the board back (pages/effects.yaml)
  }
  if (this->sntp_asked_ms_ != 0 && now - this->sntp_asked_ms_ < SNTP_ASK_INTERVAL)
    return;
  this->sntp_asked_ms_ = now == 0 ? 1 : now;
  if (esp_sntp_restart())
    ESP_LOGI(TAG, "Clock not set yet: asking the time server now");
}

uint32_t GamedayComponent::since_join_ms_() const {
  return this->wifi_up_ms_ != 0 && network::is_connected() ? millis() - this->wifi_up_ms_ : 0;
}

// UDP 123 is blocked on some networks (guest Wi-Fi, some offices and
// schools), and then no time server ever answers: no clock meant no game all
// day. Every ESPN reply carries the time in its Date header, and the TLS
// certificate check means it is ESPN's and not a captive portal's.
void GamedayComponent::start_clock_job_() {
  const uint32_t now = millis();
  this->http_clock_ms_ = now == 0 ? 1 : now;
  ::espn::reset_in_place(this->job_);
  this->job_.generation = this->generation_;
  this->job_.need_clock = true;
  this->start_worker_();
}

// Once at boot with no clock, and again once a day while no time server
// has answered this boot (clock_reread_due_).
void GamedayComponent::apply_clock_job_() {
  const Job &j = this->job_;
  const bool again = this->clock_check_;  // a check of a set clock, not the boot's read
  this->clock_check_ = false;
  if (!again)
    this->schedule_next_(0);  // the board's first read, now there is a clock; a check leaves its time be
  if (this->time_server_answered_)
    return;  // a time server answered meanwhile
  if (!again && this->clock_set_() && !this->clock_approx_)
    return;  // the clock was set meanwhile, not from ESPN: keep it
  if (j.clock_epoch == 0) {
    if (again) {
      ESP_LOGW(TAG, "No date from ESPN to check the clock against; trying again in %u min",
               (unsigned) (::espn::kClockRereadRetryMs / 60000));
      return;
    }
    ESP_LOGW(TAG, "Clock not set yet and no date from ESPN; trying again in %us", (unsigned) (HTTP_CLOCK_RETRY / 1000));
    this->net_failed_(true);
    return;
  }
  // The header is in whole seconds, so on average half a second behind when
  // it was sent. Add that and the time since it arrived.
  int64_t ms = j.clock_epoch * 1000 + 500 + (int64_t) (millis() - j.clock_got_ms);
  struct timeval tv;
  gettimeofday(&tv, nullptr);
  const int64_t step = ms - ((int64_t) tv.tv_sec * 1000 + tv.tv_usec / 1000);
  tv.tv_sec = (time_t) (ms / 1000);
  tv.tv_usec = (suseconds_t) ((ms % 1000) * 1000);
  settimeofday(&tv, nullptr);
  this->clock_read_ms_ = ::espn::ms_stamp(millis());
  if (!again) {
    this->clock_approx_ = true;
    ESP_LOGI(TAG, "No time server answer %us after Wi-Fi: clock set from ESPN's Date header until one answers",
             (unsigned) ((millis() - this->wifi_up_ms_) / 1000));
    return;
  }
  ESP_LOGI(TAG, "No time server answer this boot: clock set from ESPN's Date header again, moved %lld ms",
           (long long) step);
  if (!this->clock_approx_) {
    this->clock_approx_ = true;  // a restart kept the clock; it is ESPN's now
    this->rebuild_state_(&this->last_fields_);
  }
}

bool GamedayComponent::clock_reread_due_() const {
  const uint32_t now = millis();
  ::espn::ClockReread c;
  c.clock_set = this->clock_set_();
  c.server_answered = this->time_server_answered_;
  c.up_ms = now;
  c.read = this->clock_read_ms_ != 0;
  c.since_read_ms = now - this->clock_read_ms_;
  c.tried = this->clock_reread_ms_ != 0;
  c.since_try_ms = now - this->clock_reread_ms_;
  return ::espn::clock_reread_due(c);
}

void GamedayComponent::fire_action_(const std::string &name) {
  for (auto &cb : this->action_callbacks_)
    cb(name);
}

// The first mode or favorite picked from the page, the app or Home
// Assistant ends setup: the setup ticker goes and the boot screen hides.
// Returns true when this call is the one that ended it.
bool GamedayComponent::mark_setup_done_() {
  if (this->flag_(FLAG_SETUP))
    return false;
  this->prefs_.flags |= FLAG_SETUP;
  this->save_prefs_();
  this->sync_prefs_();
  this->fire_action_("team_picked");  // the setup screen listens for this
  return true;
}

void GamedayComponent::select_timezone(const std::string &option) {
  for (size_t i = 0; i < ::espn::kTimezoneCount; i++) {
    if (option != ::espn::kTimezones[i].name)
      continue;
    this->prefs_.tz_index = (uint8_t) i;
    this->save_prefs_();
    this->sync_prefs_();
    this->apply_timezone_();
    this->strip_remark_();
    // The forecast's days are the time zone's days.
    this->wx_reread_ = this->wx_forecast_.valid;
    if (this->timezone_select_ != nullptr)
      this->timezone_select_->publish_state(::espn::kTimezones[i].name);
    // Which games to come are tomorrow's depends on the zone too.
    if (this->recap_on_)
      this->recap_rebuild_();
    // Re-render so a PRE ticker picks up the new kickoff time.
    if (this->game_.valid)
      this->emit_({});
    else
      this->rebuild_state_(&this->last_fields_);
    return;
  }
  ESP_LOGW(TAG, "Unknown timezone option '%s'", option.c_str());
}

void GamedayComponent::refresh_now() {
  // Read the team endpoint again, do not just re-poll the game already on
  // the board: the owner presses this when the board looks wrong, and a
  // moved, postponed or finished game only shows up in that read.
  this->force_schedule_ = true;
  this->end_backoff_wait_();
  this->schedule_next_(0);
}

void GamedayComponent::set_flag_(uint8_t f, bool on) {
  uint8_t next = on ? (this->prefs_.flags | f) : (this->prefs_.flags & ~f);
  if (next == this->prefs_.flags)
    return;
  this->prefs_.flags = next;
  this->save_prefs_();
  this->sync_prefs_();
  if (this->game_.valid)
    this->emit_({});
  else
    this->rebuild_state_(&this->last_fields_);
}

void GamedayComponent::set_show_boot_address(bool on) {
  if (this->show_boot_address() == on)
    return;
  this->prefs_boot_.addr = on ? 1 : 0;
  this->pref_boot_.save(&this->prefs_boot_);
  // The old bit too, for older firmware after a rollback. Not through
  // set_flag_, which sends no state when that bit was already right.
  this->prefs_.flags = on ? (this->prefs_.flags & ~FLAG_NOBOOTADDR) : (this->prefs_.flags | FLAG_NOBOOTADDR);
  this->save_prefs_();
  this->sync_prefs_();
  if (this->game_.valid)
    this->emit_({});
  else
    this->rebuild_state_(&this->last_fields_);
}

void GamedayComponent::set_best_game(bool on) {
  uint8_t next = ::espn::best_game_set(this->prefs8_.live, on);
  if (next == this->prefs8_.live)
    return;
  this->prefs8_.live = next;
  this->pref8_.save(&this->prefs8_);
  this->sync_prefs_();
  // Nothing on the board changes: the next pick follows the new rule.
  this->rebuild_state_(&this->last_fields_);
}

// The pictures' bits are "off" bits: a saved zero means on, so every panel
// from before them comes up with all three.
void GamedayComponent::set_viz8_(uint8_t f, bool set) {
  this->store_viz8_(set ? (this->prefs8_.viz | f) : (this->prefs8_.viz & ~f));
}

void GamedayComponent::set_records_live(::espn::RecordsLive r) {
  this->store_viz8_((this->prefs8_.viz & ~VIZ8_RECORDS) | (((uint8_t) r << VIZ8_RECORDS_SHIFT) & VIZ8_RECORDS));
}

// Saves the live-screen byte and redraws the board with it.
void GamedayComponent::store_viz8_(uint8_t next) {
  if (next == this->prefs8_.viz)
    return;
  this->prefs8_.viz = next;
  this->pref8_.save(&this->prefs8_);
  this->sync_prefs_();
  if (this->game_.valid)
    this->emit_({});
  else
    this->rebuild_state_(&this->last_fields_);
}

void GamedayComponent::set_celebrations(::espn::CelebLevel level) {
  uint8_t next = ::espn::celeb_level_to_stored(level);
  if (next == this->prefs8_.celeb)
    return;
  this->prefs8_.celeb = next;
  this->pref8_.save(&this->prefs8_);
  this->sync_prefs_();
  this->rebuild_state_(&this->last_fields_);
}

void GamedayComponent::set_ticker8_(uint8_t f, bool on) {
  uint8_t next = on ? (this->prefs8_.ticker | f) : (this->prefs8_.ticker & ~f);
  if (next == this->prefs8_.ticker)
    return;
  this->prefs8_.ticker = next;
  this->pref8_.save(&this->prefs8_);
  this->sync_prefs_();
  if (this->game_.valid)
    this->emit_({});
  else
    this->rebuild_state_(&this->last_fields_);
}

void GamedayComponent::save_prefs_() { this->pref_.save(&this->prefs_); }

void GamedayComponent::save_countdown_() {
  this->countdown_pref_.save(&this->countdown_);
  this->sync_prefs_();
  this->countdown_tick_ms_ = 0;  // the card turns at the next loop, not up to a second later
  this->rebuild_state_(&this->last_fields_);
}

void GamedayComponent::set_countdown(bool on) {
  if (on == this->countdown_on())
    return;
  this->countdown_.off = on ? 0 : 1;
  this->save_countdown_();
}

bool GamedayComponent::card_on(::espn::Card c) const {
  switch (c) {
    case ::espn::Card::COUNTDOWN:
      return this->countdown_on();
    case ::espn::Card::NEWS:
      return this->news_on();
    case ::espn::Card::WEATHER:
      return this->weather_on();
    default:
      return ::espn::card_saved_on(c, this->countdown_.cards_off);
  }
}

void GamedayComponent::set_card(::espn::Card c, bool on) {
  if (c == ::espn::Card::COUNTDOWN)
    return this->set_countdown(on);
  if (c == ::espn::Card::NEWS)
    return this->set_news(on);
  if (c == ::espn::Card::WEATHER)
    return this->set_weather(on);
  if (on == this->card_on(c))
    return;
  this->countdown_.cards_off = ::espn::card_saved(c, this->countdown_.cards_off, on);
  this->save_countdown_();
  for (const auto &r : ::espn::kCards)
    if (r.card == c)
      ESP_LOGI(TAG, "Between games: %s %s", r.name, on ? "on" : "off");
  // The cards that take turns see their switch at their next tick; the
  // board's own card, the next game or the clock, is drawn again now.
  if (c == ::espn::Card::NEXT || c == ::espn::Card::CLOCK)
    this->redraw_board_();
}

bool GamedayComponent::card_ok_(::espn::Card c) const {
  switch (c) {
    case ::espn::Card::CUSTOM: {
      if (this->countdown_.ymd == 0)
        return false;
      // Its day is over: nothing until the owner picks another.
      return !this->clock_set_() || (int64_t) this->time_->timestamp_now() < this->custom_end_();
    }
    case ::espn::Card::MESSAGE:
      return !this->msg_src_().empty() || !this->msg_text_.empty();
    case ::espn::Card::TOP25:
      return this->top25_slots_() != 0;
    case ::espn::Card::GOLF:
      return this->golf_slots_() != 0;
    case ::espn::Card::PICTURE: {
      ::espn::PicInfo slots[::espn::kPicSlots];
      this->pictures_.slots(slots);
#ifdef USE_STORAGE_AREA
      if (this->library_playing_())
        return true;
#endif
      return ::espn::pic_next_slot(slots, -1) >= 0;
    }
    case ::espn::Card::WEATHER:
      return this->wx_place_known_();  // the town was found
    case ::espn::Card::SCHEDULE:
    case ::espn::Card::RECAP:
      return this->season_any_();
    default:
      return true;
  }
}

void GamedayComponent::redraw_board_() {
  if (this->demo_playing_() || !this->board_ready_)
    return;
  // The finals rotation keeps its card's ticker, so the card is put up again.
  if (this->recap_on_ && this->live_mode_())
    this->recap_show_();
  else
    this->emit_({});
}

void GamedayComponent::set_game_leaders(bool on) { this->set_card(::espn::Card::LEADERS, on); }

// ---- game leaders (game_leaders.h) ------------------------------------------------

bool GamedayComponent::leaders_due_() const {
  if (!this->game_leaders_on() || this->demo_playing_() || this->recap_on_ || this->game_.event_id.empty())
    return false;
  ::espn::LeadersStage st = ::espn::leaders_stage(this->game_);
  return st != ::espn::LeadersStage::NONE && this->leaders_.due(this->game_.event_id, st, millis());
}

// Live games on Switch every's plain timer: the read and the card's turn fit
// before the switch (best_game.h leaders_fit). Otherwise the read waits for a
// visit with room, and the switch isn't late for it.
bool GamedayComponent::leaders_fit_(uint32_t now) const {
  uint32_t switch_ms = 0;
  return this->live_turn_(now, switch_ms) == ::espn::LiveTurn::STAYS ||
         ::espn::leaders_fit(now - this->live_turn_since_(now), switch_ms);
}

// Live games gives the board to another game switch_ms into this one's turn.
// STAYS while this one does (best_game.h live_turn).
::espn::LiveTurn GamedayComponent::live_turn_(uint32_t now, uint32_t &switch_ms) const {
  if (!this->live_mode_() || this->live_fallback_ || this->live_started_ms_ == 0 || this->away_ms_ != 0)
    return ::espn::LiveTurn::STAYS;
  bool on_fav = this->take_over_() && this->live_fav_ >= 0;
  bool held = on_fav && this->prefs4_.collide == 0;
  const int games = on_fav ? this->rot_.list_favs : (int) this->rot_.list.size();
  const bool fresh = ::espn::rotate_list_fresh(now, this->rot_.list_ms, this->rotate_s(),
                                               this->rot_.list_gen == this->generation_);
  switch_ms = this->rotate_switch_ms_(held, on_fav);
  return ::espn::live_turn(held, on_fav, this->best_game(), fresh, games);
}

League GamedayComponent::board_league_() const {
  const ::espn::Team *first = this->fallback_team_();
  League league = this->live_mode_() && this->schedule_.valid ? (League) this->schedule_.league
                  : first != nullptr                         ? first->league
                                                             : League::NFL;
  if (this->favorites_mode_() && this->fav_shown_ >= 0 && this->fav_shown_ < (int) this->fav_.size())
    league = this->fav_[this->fav_shown_].team->league;
  return league;
}

bool GamedayComponent::final_up() const {
  return this->sport_.wins.keeps(::espn::spot_event(this->game_.event_id));
}

// The board's game's leaders when their card is due a turn, else nullptr.
const ::espn::GameLeaders *GamedayComponent::leaders_card_() const {
  if (!this->game_leaders_on())
    return nullptr;
  const ::espn::LeadersStage st = ::espn::leaders_stage(this->game_);
  const ::espn::GameLeaders *l = this->leaders_.read_at(this->game_.event_id, st);
  if (l == nullptr || !l->any())
    return nullptr;
  return st == ::espn::LeadersStage::FINAL || !this->leaders_.find(this->game_.event_id)->half_shown ? l : nullptr;
}

::espn::LeadersCardText GamedayComponent::leaders_card(int width_px) const {
  const ::espn::GameLeaders *l = this->leaders_card_();
  if (l == nullptr)
    return ::espn::LeadersCardText{};
  return ::espn::leaders_card_text(*l, width_px, 55,
                                   this->leaders_.other_side(this->game_.event_id, this->game_.team_id));
}

::espn::BoardCard GamedayComponent::board_card(uint8_t ready) {
  ::espn::BoardTurns &turns = this->board_turns_;
  if (this->logo_held_)
    return turns.up.card;  // game_ is the next game already, the board still the last one
  if (!this->game_.event_id.empty() && this->leaders_card_() == nullptr)
    ready &= ~::espn::board_bit(::espn::CARD_LEADERS);
  const uint32_t now = millis();
  ::espn::BoardOver over;
  over.showing = this->showing_;
  over.page = this->sport_page_();
  over.dark = this->standby_ || this->screen_dark();
  over.keep = this->keep_up();
#ifdef USE_LVGL
  over.leaving = PageChanger::get().holding();
#endif
  over.overlay = this->over_page_up() || this->preview_on() || ::espn::walk_shown(this->walk_.walk) ||
                 this->say_up_(now) || this->night_bye_up() || this->rot_slot_up_() || this->catch_.start_ms != 0 ||
                 (this->fx_covers_ != nullptr && this->fx_covers_());
  over.card = this->countdown_shown_ != ::espn::CountdownCard::NONE || this->msg_shown_ || this->gdcard_shown_ ||
              this->news_shown_ || this->season_shown_ || this->pic_shown_ || this->list_card_up_();
  const ::espn::BoardCard card =
      turns.show(::espn::card_event(this->game_.event_id), this->game_.state == GameState::POST, ready,
                 this->final_up(), this->fav_turn_ending_(), ::espn::board_covered(over), now);
  if (turns.leaders != 0) {
    this->leaders_.turn_taken(turns.leaders);
    turns.leaders = 0;
  }
  return card;
}

::espn::WinPlot GamedayComponent::win_chart(int w, int h) const {
  if (!this->win_chance_on() || !::espn::win_chart_due(this->game_))
    return ::espn::WinPlot{};
  const ::espn::WinChart *c = this->win_charts_.find(this->game_.event_id);
  if (c == nullptr)
    return ::espn::WinPlot{};
  return ::espn::win_plot(*c, this->game_.team_home, w, h, this->game_.period,
                          this->game_.state == ::espn::GameState::POST);
}

// Worker: the summary document, 400 KB to 1.2 MB, streamed through the
// filter in game_leaders.h. The log line carries the internal heap before and
// after, for the memory ledger.
bool GamedayComponent::fetch_leaders_(Job &j) {
  std::string url = ::espn::summary_url((League) j.leaders_league, j.leaders_event);
  ESP_LOGD(TAG, "Fetching game leaders: %s", url.c_str());
  const unsigned free_before = heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024;
  const unsigned block_before = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL) / 1024;
  EspnFetch fetch;
  auto container = this->open_(url, &fetch);
  if (container == nullptr)
    return false;
  ContainerReader reader(container, this->espn_bytes_, &this->job_moot_, &fetch);
  this->bound_read_(reader.pace());
  ::espn::GameLeaders l;
  bool ok = ::espn::parse_summary(reader.source(), j.leaders_sport, j.leaders_our_id, j.leaders_event, j.leaders_stage, l);
  container->end();
  ESP_LOGI(TAG, "Game leaders at the %s: %s, %u + %u lines (%s, internal heap %u/%u KB before, %u/%u after)",
           ::espn::leaders_stage_name(j.leaders_stage), ok ? "read" : "not parsed", (unsigned) l.team.count,
           (unsigned) l.opp.count, reader.stats(), free_before,
           block_before, (unsigned) (heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024),
           (unsigned) (heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL) / 1024));
  if (!ok)
    return false;
  j.leaders = l;
  return true;
}

void GamedayComponent::set_top25(bool on) { this->set_card(::espn::Card::TOP25, on); }

void GamedayComponent::set_news(bool on) {
  if (on == this->news_on())
    return;
  this->countdown_.news = on ? 1 : 0;
  ESP_LOGI(TAG, "News card %s", on ? "on" : "off");
  this->news_reset_();
  this->save_countdown_();
}

void GamedayComponent::set_custom_countdown_name(const std::string &name) {
  std::string n = ::espn::countdown_name(name);
  if (n == this->countdown_.name)
    return;
  memset(this->countdown_.name, 0, sizeof(this->countdown_.name));
  memcpy(this->countdown_.name, n.data(), n.size());
  this->save_countdown_();
}

void GamedayComponent::set_custom_countdown_day(uint32_t ymd) {
  if (ymd == this->countdown_.ymd)
    return;
  this->countdown_.ymd = ymd;
  this->save_countdown_();
}

// ESPHome only writes saved preferences to flash from a 60 s timer or a
// clean shutdown, so a panel unplugged within the minute of a change came
// back without it. An owner's change is written now. sync() reads each
// pending blob back and writes only the ones that changed, and returns at
// once when nothing is pending, so the setters that run together inside
// apply_ops_ share one write at its end (end_batch_).
void GamedayComponent::sync_prefs_() {
  if (this->sync_gate_.request())
    this->write_prefs_();
}

void GamedayComponent::begin_batch_() {
  this->sync_gate_.begin();
  this->state_gate_.begin();
}

void GamedayComponent::end_batch_() {
  if (this->state_gate_.end())
    this->rebuild_state_(&this->last_fields_);
  if (this->sync_gate_.end())
    this->write_prefs_();
}

void GamedayComponent::set_auto_update(bool on) {
  if (on == this->auto_update())
    return;
  this->prefs6_.auto_update = on ? 1 : 0;
  this->pref6_.save(&this->prefs6_);
  this->sync_prefs_();
  ESP_LOGI(TAG, "Install updates automatically: %s", on ? "on" : "off");
  this->rebuild_state_(&this->last_fields_);
}

void GamedayComponent::load_power_log_() {
  if (this->power_loaded_)
    return;
  this->power_loaded_ = true;
  this->power_pref_ = global_preferences->make_preference<::espn::PowerLog>(fnv1_hash("gameday_power_v1"));
  if (!this->power_pref_.load(&this->power_log_))
    this->power_log_ = ::espn::PowerLog{};
  const bool brownout =
      ::espn::classify_restart((int) esp_reset_reason(), false, false) == ::espn::Restart::BROWNOUT;
  if (::espn::power_log_start(this->power_log_, brownout)) {
    // Now, not at the next flash write: a weak brick can brown out again
    // within the minute.
    this->save_power_log_();
    this->power_dipped_ = true;
    this->power_dip_.pending = true;
    ESP_LOGW(TAG, "Brownout restart, %u in all: half brightness for %u s, the plug for %u min",
             (unsigned) this->power_log_.brownouts, (unsigned) (::espn::kDipMs / 1000),
             (unsigned) (::espn::kPowerSettledMs / 60000));
  }
}

void GamedayComponent::save_power_log_() {
  this->power_pref_.save(&this->power_log_);
  global_preferences->sync();
}

uint8_t GamedayComponent::guard_brightness(uint8_t want, bool night) {
  this->load_power_log_();
  if (night)
    this->load_night_();
  if (want == 0 || (night && ::espn::night_brightness(want, this->night_now_, this->night_) == 0))
    return 0;  // off, or screen off for the night
  return ::espn::guard_level(want, night, this->night_now_, this->night_, this->power_dip_.light(millis()));
}

void GamedayComponent::load_night_() {
  if (this->night_loaded_)
    return;
  this->night_loaded_ = true;
  this->night_pref_ = global_preferences->make_preference<::espn::NightPrefs>(fnv1_hash("gameday_night_v1"));
  if (!this->night_pref_.load(&this->night_))
    this->night_ = ::espn::night_defaults();
  ::espn::night_sanitize(this->night_);
}

void GamedayComponent::set_night_(const ::espn::NightPrefs &p) {
  this->load_night_();
  if (memcmp(&p, &this->night_, sizeof(p)) == 0)
    return;
  this->night_ = p;
  this->night_pref_.save(&this->night_);
  this->sync_prefs_();
  ESP_LOGI(TAG, "Night schedule: %s, %s to %s, %s", p.on ? "on" : "off", ::espn::night_clock12(p.start).c_str(),
           ::espn::night_clock12(p.end).c_str(), p.screen_off ? "screen off" : "dimmed");
  // A skipped night runs to the new end time. Hours that leave now outside
  // the night end the skip.
  if (this->night_skip_until_ != 0 && this->time_ != nullptr) {
    ESPTime now = this->time_->now();
    if (now.is_valid()) {
      const int minute = now.hour * 60 + now.minute;
      this->night_skip_until_ =
          p.on && ::espn::night_window(p.start, p.end, minute)
              ? ::espn::night_skip_until(p, (int64_t) now.timestamp, minute, now.second, utc_offset_at)
              : 0;
      this->save_night_skip_();
    }
  }
  this->night_tick_();
  // New hours or a new level with the state unchanged still need the
  // brightness applied again.
  this->fire_action_("guard");
  this->rebuild_state_(&this->last_fields_);
}

bool GamedayComponent::owner_team_(uint8_t league, uint32_t id) const {
  if (id == 0)
    return false;
  for (uint8_t i = 0; i < FAV_MAX; i++)
    if (this->fav_counts_(i) && this->fav_id_(i) == id && ::espn::same_clubs(this->fav_league_(i), league))
      return true;
  return false;
}

// What followed_live and update_waits (wake.h) read: the page, the mode, the
// games at their last read, F1, Golf or UFC on the Scoreboard, and Keep score.
void GamedayComponent::follow_facts_(::espn::WakeFacts &f) const {
  f.keep = this->keep_up() && this->display_on();
  f.sport = this->sport_.on;
  f.off_board = this->rot_off_board_();
  f.standby = this->standby_;
  f.showing = this->showing_;
  f.weather = this->wxp_on_;
  f.favorites = this->favorites_mode_();
  f.live = this->live_mode_();
  f.live_fallback = this->live_fallback_;
  f.read_age_ms = millis() - this->game_read_ms_;
  f.board_in = this->game_.valid && this->game_.state == GameState::IN;
  if (f.live)
    f.awaits_read = ::espn::pick_awaits_read(
        this->schedule_.valid && !this->live_none_ && !this->live_fallback_ && !this->recap_on_, this->game_.valid,
        this->live_started_ms_, millis());
  if (f.favorites)
    for (const auto &e : this->fav_)
      if (!this->fav_off_(e) && e.game.valid && e.game.state == GameState::IN) {
        f.fav_in = true;
        break;
      }
}

// Everything the wake and night rules read but the next start, which only
// the wake needs (wake_inputs_). Live games follows anyone's game: the owner's
// sides are looked up here, on the board and in the last scan.
::espn::WakeFacts GamedayComponent::wake_facts_() const {
  ::espn::WakeFacts f;
  ESPTime now = this->time_ != nullptr ? this->time_->now() : ESPTime{};
  f.clock_valid = now.is_valid();
  if (f.clock_valid) {
    f.now = (int64_t) now.timestamp;
    f.minute = now.hour * 60 + now.minute;
  }
  f.has_team = this->fallback_team_() != nullptr && !this->demo_playing_();
  f.power_on = this->power_on_ || this->night_light_.off;
  this->follow_facts_(f);
  if (!f.live || this->live_fallback_)
    return f;
  const GameSnapshot &g = this->game_;
  const uint8_t league = this->schedule_.league;
  f.board_owner = this->owner_team_(league, g.team_id) || this->owner_team_(league, g.opp_id);
  for (const auto &side : this->scan_live_sides_) {
    if (!this->owner_team_(side.league, side.id))
      continue;
    const bool on_board = g.valid && side.league == league && (side.id == g.team_id || side.id == g.opp_id);
    (on_board ? f.scan_board : f.scan_other) = true;
  }
  return f;
}

void GamedayComponent::night_tick_() {
  this->load_night_();
  const ::espn::WakeFacts facts = this->wake_facts_();
  // A skip lasts to the end of the night it was made in; outside the hours,
  // or with the schedule off, it is over (night_skip_over).
  if (this->night_skip_until_ != 0 && facts.clock_valid &&
      ::espn::night_skip_over(this->night_, facts.minute, facts.now, this->night_skip_until_, utc_offset_at)) {
    this->night_skip_until_ = 0;
    this->save_night_skip_();
  }
  const auto *nets = saved_networks::global_saved_networks;
  const bool in_setup = nets != nullptr && nets->in_setup();
  if (::espn::night_wait_clock(this->night_boot_.kept != ::espn::NightKept::NONE && !this->night_boot_.moved,
                               facts.clock_valid, in_setup, millis()))
    return;
  ::espn::Night next = ::espn::night_now(this->night_, facts, this->night_skip_until_ != 0);
  if (facts.clock_valid && this->night_boot_.taken_ms != 0) {
    // Turned on before the time was known, when night_skip() couldn't tell
    // that it was night.
    if (::espn::night_boot_skips(this->night_, next, facts.minute, facts.now,
                                 (millis() - this->night_boot_.taken_ms) / 1000, utc_offset_at)) {
      this->night_skip_until_ = ::espn::night_skip_until(this->night_, facts.now, facts.minute,
                                                         (int) (facts.now % 60), utc_offset_at);
      this->save_night_skip_();
      next = ::espn::Night::SKIPPED;
    }
    this->night_boot_.taken_ms = 0;
  }
  // asleep_at_boot() left the light off for the night.
  const ::espn::NightLightDo kept =
      ::espn::night_boot_step(this->night_boot_, next, facts.clock_valid, in_setup, this->wake_state_.asleep);
  if (kept != ::espn::NightLightDo::NONE) {
    if (kept == ::espn::NightLightDo::OFF)
      ESP_LOGI(TAG, "Night schedule: the time is back, off again as the panel was left");
    this->night_turn_light_(kept == ::espn::NightLightDo::ON);
    this->rebuild_state_(&this->last_fields_);
  }
  // No goodnight on a start inside the hours: only once a look at the clock
  // came before this one.
  const bool say_bye = this->night_clock_seen_;
  this->night_clock_seen_ |= facts.clock_valid;
  const bool bye = this->night_bye_up();
  const ::espn::NightLightDo todo =
      ::espn::night_light_step(this->night_light_, next, this->display_on(), say_bye, millis());
  if (todo == ::espn::NightLightDo::BYE) {
    ESP_LOGI(TAG, "Night schedule: good night, the screen goes off in %u s", (unsigned) (::espn::kNightByeMs / 1000));
    this->set_timeout("night_bye", ::espn::kNightByeMs, [this]() { this->night_tick_(); });
  }
  if (bye != this->night_bye_up())
    this->fire_action_("night_bye");  // night_bye_draw
  if (this->night_bye_up())
    return;  // what it was doing holds until the screen goes off
  if (next != this->night_now_)
    this->night_turn_(next);
  if (todo != ::espn::NightLightDo::NONE) {
    this->night_turn_light_(todo == ::espn::NightLightDo::ON);
    this->rebuild_state_(&this->last_fields_);
  }
  this->save_night_light_();
}

void GamedayComponent::night_turn_light_(bool on) {
  if (this->display_ == nullptr)
    return;
  this->night_turning_ = true;  // set_power: not somebody's press
  this->display_->make_call().set_state(on).set_transition_length(0).perform();
  this->night_turning_ = false;
}

void GamedayComponent::night_turn_(::espn::Night next) {
  const std::string until = ::espn::night_clock12(this->night_.end);
  switch (next) {
    case ::espn::Night::DIM:
      ESP_LOGI(TAG, "Night schedule: dimming to %u until %s", (unsigned) this->night_.level, until.c_str());
      break;
    case ::espn::Night::DARK:
      ESP_LOGI(TAG, "Night schedule: screen off until %s", until.c_str());
      break;
    case ::espn::Night::GAME:
      ESP_LOGI(TAG, "Night schedule: a game, race, round or bout of yours is on, normal brightness until it ends");
      break;
    case ::espn::Night::SKIPPED:
      ESP_LOGI(TAG, "Night schedule: off for the rest of the night, back at %s",
               ::espn::night_clock12(this->night_.start).c_str());
      break;
    case ::espn::Night::DAY:
      ESP_LOGI(TAG, "Night schedule: over, normal brightness");
      break;
  }
  this->night_now_ = next;
  this->fire_action_("guard");  // pages/guard.yaml applies the brightness
  this->rebuild_state_(&this->last_fields_);
}

void GamedayComponent::save_night_light_() {
  ::espn::rtc_save_light(night_rtc, this->night_light_, this->night_boot_,
                         this->night_now_ != ::espn::Night::DAY && !this->display_on());
}

// Somebody has the panel before the time is known (night_boot_hand).
void GamedayComponent::night_hand_(bool on) {
  ::espn::night_boot_hand(this->night_boot_, on, millis());
  if (on)
    this->night_light_.off = false;
  this->save_night_light_();
}

bool GamedayComponent::night_skip(const char *why) {
  // A dark panel counts once it lights (set_power).
  if (this->wake_loaded_ && !this->night_clock_seen_ && this->display_on())
    this->night_hand_(true);
  if (!this->night_holding() || this->time_ == nullptr)
    return false;
  ESPTime now = this->time_->now();
  if (!now.is_valid())
    return false;  // holding needs a clock, so this can't happen
  ESP_LOGI(TAG, "Night schedule: %s skips the rest of the night", why);
  this->night_skip_until_ =
      ::espn::night_skip_until(this->night_, (int64_t) now.timestamp, now.hour * 60 + now.minute, now.second,
                               utc_offset_at);
  this->save_night_skip_();
  this->night_tick_();
  return true;
}

void GamedayComponent::night_resume() {
  if (this->night_skip_until_ == 0)
    return;
  ESP_LOGI(TAG, "Night schedule: back on for the rest of the night");
  this->night_skip_until_ = 0;
  this->save_night_skip_();
  this->night_tick_();
}

void GamedayComponent::save_night_skip_() { ::espn::rtc_save_skip(night_rtc, this->night_skip_until_); }

bool GamedayComponent::asleep_at_boot() {
  ::espn::rtc_after_start(night_rtc, wake_rtc, (int) esp_reset_reason());
  still_dark = ::espn::boot_log_dark(boot_log, (int) esp_reset_reason());
  return ::espn::rtc_asleep(night_rtc, wake_rtc, still_dark);
}

void GamedayComponent::forget_dark() {
  ::espn::rtc_forget_dark(night_rtc, wake_rtc);
  light_next_start = true;
  // Nor does the end of a kept game darken a panel somebody is setting up.
  keep_found_rtc = 0;
}

void GamedayComponent::keep_found_set_(const ::espn::KeepFound &f) {
  this->keep_.found = f;
  keep_found_rtc = ::espn::keep_found_word(f);
}

void GamedayComponent::save_wake_state_() { ::espn::rtc_save_wake(wake_rtc, this->wake_state_); }

void GamedayComponent::load_wake_() {
  this->wake_pref_ = global_preferences->make_preference<::espn::WakePrefs>(fnv1_hash("gameday_wake_v1"));
  if (!this->wake_pref_.load(&this->wake_))
    this->wake_ = ::espn::wake_defaults();
  ::espn::wake_sanitize(this->wake_);
}

void GamedayComponent::set_wake_(const ::espn::WakePrefs &p) {
  if (memcmp(&p, &this->wake_, sizeof(p)) == 0)
    return;
  this->wake_ = p;
  this->wake_pref_.save(&this->wake_);
  this->sync_prefs_();
  ESP_LOGI(TAG, "Game-day wake: %s, %u min before the start; after the game: %s; holiday effects %s; clock look %u, date %s, weather %s",
           p.on ? "on" : "off", (unsigned) p.lead, ::espn::after_word(p.after), p.noholiday ? "off" : "on",
           (unsigned) ::espn::clk_look_from_saved(p.clock_look), p.clock_nodate ? "off" : "on", p.clock_wx ? "on" : "off");
  this->wake_tick_();
  this->rebuild_state_(&this->last_fields_);
}

// Every turn of the Power switch, from anywhere: the page, the remote, Home
// Assistant, a team pick, or the wake itself. Any turn on ends a sleep After
// the game started, and in the night hours the rest of that night. The one at
// boot (RESTORE_AND_ON) comes before setup() and doesn't, so the restart can
// turn the panel back off.
void GamedayComponent::set_power(bool on) {
  this->power_on_ = on;
  if (!on)
    this->keep_found_set_({});  // somebody turned it off during a kept game
  if (this->wake_loaded_ && !this->night_turning_ && !this->night_clock_seen_)
    this->night_hand_(on);
  if (on && this->wake_loaded_ && !this->night_turning_)
    this->night_skip("turning the panel on");
  if (!on && this->night_bye_up())
    this->night_tick_();  // somebody was quicker: the goodnight goes, and the morning leaves it off
  if (!on && this->wake_loaded_ && !this->night_turning_) {
    ::espn::wake_sport_off(this->wake_, this->wake_state_, this->sport_.seen, this->sport_.on);
    this->save_wake_state_();
  }
  if (!on && this->wake_loaded_ && this->wake_state_.lit && !this->night_light_.off) {
    // Off and on again between two of the wake's checks still counts: the
    // owner has the panel now, so a game called off no longer turns it off.
    ::espn::wake_unlit(this->wake_state_);
    this->save_wake_state_();
  }
  if (!on || !this->wake_loaded_ || !this->wake_state_.asleep)
    return;
  ESP_LOGI(TAG, "Game-day wake: the panel was turned on, so After the game no longer keeps it off");
  this->wake_state_.asleep = false;
  this->save_wake_state_();
  this->rebuild_state_(&this->last_fields_);
}

void GamedayComponent::wake_owner_pick_() {
  this->sport_unhold_();
  if (!this->wake_loaded_ || !this->wake_state_.lit)
    return;
  ESP_LOGD(TAG, "Game-day wake: a new pick, so a game called off no longer turns the panel off");
  ::espn::wake_unlit(this->wake_state_);
  this->save_wake_state_();
}

int64_t GamedayComponent::owner_next_kick_(int64_t now, League *league) const {
  int64_t best = 0;
  auto take = [&](int64_t kick, bool tbd, League l) {
    if (kick <= 0 || tbd || now >= kick + ::espn::kWakeLateS)
      return;
    if (best == 0 || kick < best) {
      best = kick;
      if (league != nullptr)
        *league = l;
    }
  };
  if (this->favorites_mode_()) {
    // Every favorite, in the playlist or not: one outside it still takes
    // the panel near its start. A game polled "pre" can be past its listed
    // start; one only on the schedule counts while its start is ahead, since
    // it may be over already.
    for (const auto &e : this->fav_) {
      if (e.solo)
        continue;  // a button-only team never wakes the panel
      if (e.game.valid && e.game.event_id == e.sched.event_id) {
        if (e.game.state == GameState::PRE)
          take(e.game.kickoff_epoch, e.game.time_tbd, e.team->league);
      } else if (e.sched.valid && !e.sched.event_id.empty() && e.sched.kickoff_epoch > now) {
        take(e.sched.kickoff_epoch, e.sched.time_tbd, e.team->league);
      }
    }
    return best;
  }
  if (this->live_mode_() && this->fallback_team_() != nullptr) {
    // The board's own team while nothing is live, and with Favorites take
    // over the favorites' next start from the last scan. The card's league
    // is schedule_'s: with a sport playlist playing, its first favorite's,
    // maybe another sport than favorite #1.
    const GameSnapshot &g = this->game_;
    if (this->live_fallback_ && g.valid && g.state == GameState::PRE)
      take(g.kickoff_epoch, g.time_tbd, (League) this->schedule_.league);
    take(this->take_kick_, false, (League) this->take_league_);
  }
  return best;
}

::espn::WakeInputs GamedayComponent::wake_inputs_() {
  ::espn::WakeFacts facts = this->wake_facts_();
  League kick_league = this->wake_league_;
  if (facts.clock_valid)
    facts.kick = this->owner_next_kick_(facts.now, &kick_league);
  ::espn::WakeInputs in = ::espn::wake_inputs(facts);
  if (!in.clock_valid)
    return in;
  // The final's linger is its own league's (a baseball doubleheader's is
  // short), so the league is noted while the game is on.
  const ::espn::Team *t = this->fallback_team_();
  if (in.owner_live && t != nullptr) {
    this->wake_league_ = this->live_mode_() && this->schedule_.valid ? (League) this->schedule_.league : t->league;
    if (this->favorites_mode_())
      for (const auto &e : this->fav_)
        if (!this->fav_off_(e) && e.game.valid && e.game.state == GameState::IN) {
          this->wake_league_ = e.team->league;
          break;
        }
  }
  const ::espn::LeagueInfo *info = ::espn::league_info(this->wake_league_);
  in.linger_s = (uint32_t) (info != nullptr ? info->linger_min : 30) * 60;
  // A wake keeps the league of the game it woke for, in case that game is
  // called off: no final comes, and the owner's last live game may be
  // another sport's.
  const ::espn::LeagueInfo *kick_info = ::espn::league_info(kick_league);
  in.kick_linger_s = (uint32_t) (kick_info != nullptr ? kick_info->linger_min : 30) * 60;
  return in;
}

void GamedayComponent::wake_tick_() {
  if (!this->wake_loaded_)
    return;
  ::espn::WakeInputs in = this->wake_inputs_();
  in.message = this->msg_covers_();
  const bool was_asleep = this->wake_state_.asleep;
  const bool night_had = this->night_light_.off;
  ::espn::wake_next_event(this->wake_state_, this->sport_.seen, in.sport);
  const uint8_t sports_had = this->wake_state_.sport_woke;
  const ::espn::WakeStep step = ::espn::wake_step(this->wake_, this->wake_state_, in);
  // A game of the owner's takes the panel from their rotation (rotation.h) as
  // from a picked page. Known under a kept score too, for when that ends.
  const bool rotating = this->rotating();
  this->rot_game_(rotating && this->wake_.notake == 0 &&
                  ::espn::take_game_time(this->wake_, this->wake_state_, in));
  if (this->keep_up() && this->display_on()) {
    this->save_wake_state_();
    return;  // the page under a kept score stays as it is
  }
  const ::espn::WakeLight light = ::espn::wake_light(step, this->wake_state_, this->night_light_, this->power_on_,
                                                     this->night_now_ == ::espn::Night::DARK);
  switch (step) {
    case ::espn::WakeStep::WAKE:
      if (light == ::espn::WakeLight::NONE) {
        ESP_LOGD(TAG, "Game-day wake: a game or a sport you follow is near and the panel is %s",
                 this->night_light_.off ? "dark for the night" : "already on");
      } else {
        if ((this->wake_state_.sport_woke & ~sports_had) != 0)
          ESP_LOGI(TAG, "Game-day wake: a race, round or bout you follow is on or about to start, turning the panel on");
        else if (in.owner_live)
          ESP_LOGI(TAG, "Game-day wake: a game of yours is live, turning the panel on");
        else
          ESP_LOGI(TAG, "Game-day wake: a game starts in %d min, turning the panel on",
                   (int) ((in.kick > in.now ? in.kick - in.now : 0) / 60));
        this->night_turning_ = true;  // a dim night stays dim
        this->fire_action_("wake_on");
        this->night_turning_ = false;
      }
      break;
    case ::espn::WakeStep::SLEEP:
      if (light == ::espn::WakeLight::OFF) {
        ESP_LOGI(TAG, "Game-day wake: the game is over or called off, turning the panel off as After the game asks");
        this->fire_action_("wake_off");
      } else if (night_had) {
        ESP_LOGI(TAG, "Game-day wake: the game is over or called off, so the panel stays off after the night too");
      }
      break;
    case ::espn::WakeStep::NONE:
      break;
  }
  if (night_had != this->night_light_.off) {
    this->save_night_light_();
    this->rebuild_state_(&this->last_fields_);
  }
  this->save_wake_state_();
  // The rotation has the time between games: After the game puts no page of
  // its own up, though it can still turn the panel off.
  // A Live games board on another game, anyone's, keeps that game: the
  // clock is only for its own team's card.
  const bool no_page = rotating || (this->live_mode_() && !this->live_fallback_);
  const bool clock = ::espn::wake_clock(this->wake_, this->wake_state_, in) && !no_page;
  const bool smart = ::espn::wake_smart(this->wake_, this->wake_state_, in) && !no_page;
  const bool fx = ::espn::wake_effects(this->wake_, this->wake_state_, in) && !no_page;
  const bool flights = ::espn::wake_flights(this->wake_, this->wake_state_, in) && !no_page;
  const bool weather = ::espn::wake_weather(this->wake_, this->wake_state_, in) && !no_page;
  const bool changed = clock != this->wake_clock_ || smart != this->wake_smart_ || fx != this->wake_fx_ ||
                       flights != this->wake_fl_ || weather != this->wake_wxp_ || was_asleep != this->wake_state_.asleep;
  // Games take over first, so a page it took comes back at the final before
  // After the game looks (wake_page_moves). With the rotation on, a page from
  // before it coming down is nobody's pick.
  this->rot_moving_(rotating);
  // Nor is After the game's page going up or down: a press on the remote
  // still holds its race, round or bout off.
  this->sport_.after_moving = true;
  ::espn::wake_page_moves([&]() { this->take_tick_(in); }, [&]() {
    if (fx != this->wake_fx_) {
      // fx_between_tick_ puts the page up or takes it down on its next check.
      ESP_LOGI(TAG, fx ? "After the game: effects until the next game is near"
                       : "After the game: back to the scoreboard");
      this->wake_fx_ = fx;
      // The next game's countdown waits while the effect has the screen.
      if (this->board_ready_)
        this->emit_({});
    }
    if (smart != this->wake_smart_) {
      ESP_LOGI(TAG, smart ? "After the game: the Smart board until the next game is near"
                          : "After the game: back to the scoreboard");
      this->wake_smart_ = smart;
      this->fire_action_("smartboard");
    }
    if (flights != this->wake_fl_) {
      ESP_LOGI(TAG, flights ? "After the game: Flights until the next game is near"
                            : "After the game: back to the scoreboard");
      this->wake_fl_ = flights;
      this->fire_action_("flights");
    }
    if (weather != this->wake_wxp_) {
      ESP_LOGI(TAG, weather ? "After the game: the Weather page until the next game is near"
                            : "After the game: back to the scoreboard");
      this->wake_wxp_ = weather;
      this->fire_action_("weather");
    }
    if (clock != this->wake_clock_) {
      ESP_LOGI(TAG, clock ? "After the game: the clock until the next game is near"
                          : "After the game: back to the scoreboard");
      this->wake_clock_ = clock;
      if (this->board_ready_)
        this->emit_({});
    }
  });
  this->sport_.after_moving = false;
  this->rot_moving_(false);
  if (changed)
    this->rebuild_state_(&this->last_fields_);
}

void GamedayComponent::take_tick_(const ::espn::WakeInputs &in) {
  const FxState *f = this->fx_state_;
  if (f == nullptr || f->page == nullptr)
    return;
  if (this->rotating()) {
    this->take_from_ = 0;  // the rotation goes on after the final, not a page picked before it
    // A page picked during this game stays, as ever: only a start takes it
    this->take_was_game_ = ::espn::take_game_time(this->wake_, this->wake_state_, in);
    return;
  }
  const bool fl_pick = this->fl_pinned_ != nullptr && *this->fl_pinned_;
  const bool wx_pick = this->wxp_pinned_ != nullptr && *this->wxp_pinned_;
  ::espn::TakeInputs t;
  t.on = this->wake_.notake == 0;
  t.game_time = ::espn::take_game_time(this->wake_, this->wake_state_, in);
  t.picked = this->fx_page_is_("Flights") && fl_pick ? 1 : this->fx_page_is_("Weather") && wx_pick ? 2 : 0;
  t.on_board = this->fx_page_is_("Scoreboard");
  t.still_picked = this->take_from_ == 1 ? fl_pick : this->take_from_ == 2 ? wx_pick : false;
  uint8_t back = 0;
  const uint8_t was = this->take_from_;
  switch (::espn::take_over_step(this->take_from_, this->take_was_game_, t, back)) {
    case ::espn::TakeStep::TAKE:
      ESP_LOGI(TAG, "Games take over: a game of yours is near or on, so the Scoreboard until its final; %s after",
               this->take_from_ == 1 ? "Flights" : "Weather");
      // The page's own flag keeps it picked through the change (pages/flights.yaml, pages/weather.yaml)
      if (this->take_from_ == 1)
        ::espn::fl_flags().own_change = true;
      else
        ::espn::wxp_flags().own_change = true;
      this->fx_set_page_("Scoreboard");
      break;
    case ::espn::TakeStep::GIVE_BACK:
      ESP_LOGI(TAG, "Games take over: %s, so back to %s", t.on ? "the game is over" : "turned off",
               back == 1 ? "Flights" : "Weather");
      if (back == 1)
        ::espn::fl_flags().own_change = true;
      else
        ::espn::wxp_flags().own_change = true;
      this->fx_set_page_(back == 1 ? "Flights" : "Weather");
      break;
    case ::espn::TakeStep::DROP:
      ESP_LOGI(TAG, "Games take over: another page was picked, which stays");
      break;
    case ::espn::TakeStep::NONE:
      break;
  }
  if (was != this->take_from_)
    this->rebuild_state_(&this->last_fields_);
}

void GamedayComponent::set_chip_temp(float c) {
  if (!this->heat_.feed(c))
    return;
  if (this->heat_.hot)
    ESP_LOGW(TAG, "Chip at %.1f C: running warm", c);
  else
    ESP_LOGI(TAG, "Chip at %.1f C: cooled down", c);
  this->fire_action_("guard");  // pages/guard.yaml shows or clears the corner mark
}

void GamedayComponent::set_follow_beta(bool on) {
#ifdef GAMEDAY_BETA_CHANNEL
  if (on == this->follow_beta())
    return;
  this->follow_beta_ = on ? 1 : 0;
  this->beta_pref_.save(&this->follow_beta_);
  this->sync_prefs_();
  ESP_LOGI(TAG, "Follow beta: %s", on ? "on" : "off");
  this->apply_channel_();
  // The updater keeps the last manifest it read when a read fails, so the
  // old channel's release would stay on offer (and install at night) when
  // the new channel's manifest is missing. Start the new channel from nothing.
  this->forget_update_();
  this->channel_switched_ = true;
  // Read the new manifest now, so the page shows what this channel offers.
  if (this->beta_update_ != nullptr) {
    ::espn::forget_update_refusal();
    this->beta_update_->update();
  }
  this->rebuild_state_(&this->last_fields_);
#else
  (void) on;  // no beta channel in this build
#endif
}

void GamedayComponent::check_for_update() {
#ifdef GAMEDAY_BETA_CHANNEL
  if (this->beta_update_ == nullptr || this->beta_update_->state == update::UPDATE_STATE_INSTALLING)
    return;
  this->beta_update_->status_clear_error();  // set again if this check fails
  this->update_check_ms_ = millis();
  this->set_update_check_(::espn::UpdateCheck::RUNNING);
  this->drop_kept_conns_();
  ::espn::forget_update_refusal();
  this->beta_update_->update();
#elif defined(USE_UPDATE)
  for (auto *u : App.get_updates())
    u->check();
#endif
}

#ifdef GAMEDAY_BETA_CHANNEL
// The panel's own manifest checks (update_check_due, auto_update.h): the
// first once the boot's reads and logos are done, then every
// update_every_ms_. A first check that ran before the clock was set fails
// its HTTPS (verify_ssl), so it runs once more when the clock comes
// (update_check_again_due).
void GamedayComponent::update_schedule_tick_() {
  if (this->beta_update_ == nullptr || this->update_every_ms_ == 0)
    return;
  const uint32_t now = millis();
  if (this->update_auto_ms_ != 0 && !this->update_auto_no_clock_ && now - this->update_auto_ms_ < this->update_every_ms_)
    return;  // the usual loop: nothing due for hours
  const bool clock = this->clock_set_();
  ::espn::UpdateScheduleInputs in;
  in.network = network::is_connected();
  in.clock = clock;
  in.board_ready = this->board_ready_;
  in.reading = this->busy_;
  in.now_ms = now;
  in.last_ms = this->update_auto_ms_;
  in.every_ms = this->update_every_ms_;
  // The logo cache's lock only when it is the last thing to wait on. A logo
  // whose task can never start stays queued, so the first check then waits
  // for the 2 minute fallback, which is meant.
  in.logos = in.last_ms == 0 && in.network && clock && in.board_ready && !in.reading && this->logos_.downloading();
  const bool again =
      ::espn::update_check_again_due(this->update_auto_no_clock_, clock, in.network, now, this->update_auto_ms_);
  if (!again && !::espn::update_check_due(in))
    return;
  if (again) {
    this->update_auto_no_clock_ = false;
    ESP_LOGI(TAG, "Firmware check: again, now the clock is set");
  } else {
    if (in.last_ms == 0) {
      this->update_auto_no_clock_ = !clock;
      ESP_LOGI(TAG, "Firmware check: first since boot, at %u ms (%s)", (unsigned) now,
               now >= ::espn::kFirstUpdateCheckLatestMs ? "2 minutes after boot" : "the boot's reads are done");
    }
    this->update_auto_ms_ = now == 0 ? 1 : now;
  }
  if (this->beta_update_->state == update::UPDATE_STATE_INSTALLING)
    return;
  this->drop_kept_conns_();
  this->beta_update_->update();
}

void GamedayComponent::set_update_check_(::espn::UpdateCheck c) {
  if (c == this->update_check_)
    return;
  this->update_check_ = c;
  this->rebuild_state_(&this->last_fields_);
}

void GamedayComponent::apply_channel_() {
  if (this->beta_update_ != nullptr)
    this->beta_update_->set_source_url(this->follow_beta() ? this->beta_source_ : this->stable_source_);
}

// UpdateEntity keeps its state and info protected, and HttpRequestUpdate is
// final, so these member pointers are taken through a subclass that is never
// built (the standard way to reach a protected member of a base object).
struct UpdateEntityAccess : update::UpdateEntity {
  static constexpr update::UpdateInfo update::UpdateEntity::*kInfo = &UpdateEntityAccess::update_info_;
  static constexpr update::UpdateState update::UpdateEntity::*kState = &UpdateEntityAccess::state_;
};

// Back to "not checked yet" on the running version, as at boot. Left alone
// mid-install, which ends in a restart or a failure either way.
void GamedayComponent::forget_update_() {
  update::UpdateEntity *u = this->beta_update_;
  if (u == nullptr || u->state == update::UPDATE_STATE_INSTALLING)
    return;
  update::UpdateInfo &info = u->*UpdateEntityAccess::kInfo;
  info = update::UpdateInfo{};
#ifdef ESPHOME_PROJECT_VERSION
  info.current_version = ESPHOME_PROJECT_VERSION;
#endif
  u->*UpdateEntityAccess::kState = update::UPDATE_STATE_UNKNOWN;
  this->update_answered_s_ = 0;  // the night's install waits for the new channel's answer
  u->publish_state();
}

// After a switch, the first manifest result: a check that was already
// running when Follow beta switched read the old channel, and lands after
// forget_update_(). Dropped, and the new channel read again.
void GamedayComponent::check_channel_result_() {
  update::UpdateEntity *u = this->beta_update_;
  if (!this->channel_switched_ || u == nullptr || u->state == update::UPDATE_STATE_INSTALLING ||
      u->update_info.firmware_url.empty())
    return;
  this->channel_switched_ = false;
  if (::espn::firmware_from_source(u->update_info.firmware_url, this->beta_update_->get_source_url()))
    return;
  ESP_LOGI(TAG, "Follow beta: dropped %s, read from the other channel before the switch",
           u->update_info.latest_version.c_str());
  this->forget_update_();
  this->defer([this]() { this->beta_update_->update(); });
}
#endif

// At boot, what became of the last install (auto_update.h, UpdateMark), and
// from now on, note every install as it starts.
void GamedayComponent::settle_update_mark_() {
#if defined(USE_UPDATE) && defined(ESPHOME_PROJECT_VERSION)
  if (App.get_updates().empty())
    return;
  // v2 added `written`; a v1 mark just starts over.
  this->update_mark_pref_ = global_preferences->make_preference<::espn::UpdateMark>(fnv1_hash("gameday_update_mark_v2"));
  if (!this->update_mark_pref_.load(&this->update_mark_))
    this->update_mark_ = ::espn::UpdateMark{};
  const ::espn::UpdateMark before = this->update_mark_;
  const std::string running = ESPHOME_PROJECT_VERSION;
  // A power cut, brownout or glitch in the new firmware's first minute rolls
  // it back too, but says nothing against the release (rollback_counts).
  const bool invalid = esp_ota_get_last_invalid_partition() != nullptr;
  const esp_reset_reason_t reason = esp_reset_reason();
  const bool rolled_back = invalid && ::espn::rollback_counts(reason);
  switch (::espn::update_mark_boot(this->update_mark_, running, rolled_back)) {
    case ::espn::UpdateOutcome::NONE:
      break;
    case ::espn::UpdateOutcome::PENDING:
      // Cleared only once this boot is past the point of rolling back; a
      // crash before then and the old firmware sees the mark instead.
      this->set_timeout("update_mark", UPDATE_GOOD_BOOT, [this]() {
        if (strncmp(this->update_mark_.installing, ESPHOME_PROJECT_VERSION, ::espn::kUpdateVersionLen) != 0)
          return;
        ESP_LOGI(TAG, "Update to %s took", ESPHOME_PROJECT_VERSION);
        this->update_mark_.installing[0] = '\0';
        this->update_mark_pref_.save(&this->update_mark_);
      });
      break;
    case ::espn::UpdateOutcome::ROLLED_BACK:
      ESP_LOGW(TAG, "Update to %s rolled back to %s; automatic installs will skip it", before.installing,
               running.c_str());
      break;
    case ::espn::UpdateOutcome::NOT_INSTALLED:
      if (invalid && before.written != 0) {
        // Written and booted, then the supply dipped in its first minute.
        ESP_LOGW(TAG,
                 "Update to %s rolled back to %s after a power cut, brownout or glitch (reset reason %d); "
                 "automatic installs try it again",
                 before.installing, running.c_str(), (int) reason);
      } else {
        ESP_LOGI(TAG, "Update to %s didn't finish; still on %s", before.installing, running.c_str());
      }
      break;
  }
  if (memcmp(&before, &this->update_mark_, sizeof(before)) != 0)
    this->update_mark_pref_.save(&this->update_mark_);
  if (this->update_mark_.failed[0] != '\0')
    ESP_LOGW(TAG, "Update %s rolled back on this panel before", this->update_mark_.failed);
  App.get_updates()[0]->add_on_state_callback([this]() { this->update_state_changed_(); });
#endif
}

void GamedayComponent::update_state_changed_() {
#if defined(USE_UPDATE) && defined(ESPHOME_PROJECT_VERSION)
  update::UpdateEntity *u = App.get_updates()[0];
  const bool was_installing = this->update_installing_;
  if (u->state == update::UPDATE_STATE_INSTALLING) {
    if (this->update_installing_)
      return;  // a progress update
    // Written to flash before the download starts, since the next thing
    // this firmware may do is restart into the new one.
    this->update_installing_ = true;
    ::espn::update_mark_set(this->update_mark_.installing, u->update_info.latest_version);
    this->update_mark_.written = 0;
    this->update_mark_pref_.save(&this->update_mark_);
    global_preferences->sync();
  } else if (this->update_installing_) {
    // Back from installing with no restart: it failed before the new image
    // was in place, and this firmware runs on. Not a rollback.
    ESP_LOGI(TAG, "Update to %s didn't install; still on %s", this->update_mark_.installing, ESPHOME_PROJECT_VERSION);
    this->update_installing_ = false;
    this->update_mark_.installing[0] = '\0';
    this->update_mark_pref_.save(&this->update_mark_);
  }
#ifdef GAMEDAY_BETA_CHANNEL
  this->check_channel_result_();  // may drop a read from the other channel, back to UNKNOWN
  this->set_update_check_(::espn::update_check_published(
      this->update_check_, this->beta_update_->status_has_error(),
      u->state == update::UPDATE_STATE_NO_UPDATE || u->state == update::UPDATE_STATE_AVAILABLE));
#endif
  // An answer from the server, for the night's install: a finished read
  // publishes NO_UPDATE or AVAILABLE with its error cleared. A failed
  // install publishes AVAILABLE too, with the error set; a failed read
  // publishes nothing.
  bool answered = !was_installing &&
                  (u->state == update::UPDATE_STATE_NO_UPDATE || u->state == update::UPDATE_STATE_AVAILABLE);
#ifdef GAMEDAY_BETA_CHANNEL
  answered = answered && !this->beta_update_->status_has_error();
#endif
  if (answered && this->time_ != nullptr) {
    ESPTime now = this->time_->now();
    if (now.is_valid())
      this->update_answered_s_ = (int64_t) now.timestamp;
  }
#endif
}

// A game the panel follows is in progress (wake.h followed_live).
bool GamedayComponent::followed_game_live_() const {
  ::espn::WakeFacts f;
  this->follow_facts_(f);
  return f.keep || ::espn::followed_live(f);  // keep: somebody is keeping score on it
}

void GamedayComponent::auto_update_tick_() {
#ifdef USE_UPDATE
  if (!this->auto_update() || this->time_ == nullptr || App.get_updates().empty())
    return;
  update::UpdateEntity *u = App.get_updates()[0];
  ESPTime now = this->time_->now();
  ::espn::AutoUpdateInputs in;
  in.enabled = true;
  in.clock_valid = now.is_valid();
  in.hour = now.hour;
  in.minute = now.minute;
  in.today = ::espn::auto_update_day(now.year, now.day_of_year);
  in.tried_day = this->prefs6_.tried_day;
  uint8_t mac[6];
  get_mac_address_raw(mac);
  in.slot = ::espn::auto_update_slot(mac[4], mac[5]);
  in.network = network::is_connected();
  in.now = (int64_t) now.timestamp;
  in.answered = this->update_answered_s_;
  in.checked = this->auto_update_check_s_;
  in.available = u->state == update::UPDATE_STATE_AVAILABLE;
  in.newer = ::espn::version_newer(u->update_info.latest_version, u->update_info.current_version);
  ::espn::WakeFacts facts;
  this->follow_facts_(facts);
  in.live = ::espn::update_waits(facts);
  in.failed = ::espn::update_failed_here(this->update_mark_, u->update_info.latest_version);
  switch (::espn::auto_update_step(in)) {
    case ::espn::AutoUpdateStep::IDLE:
      // So the next wait for a game is logged too (an install-now one comes
      // at any hour, not once a night).
      this->auto_update_waiting_ = false;
      break;
    case ::espn::AutoUpdateStep::CHECK:
      if (in.checked != 0 && in.today == this->auto_update_check_day_)
        ESP_LOGI(TAG, "Auto update: no answer to the last check, checking again");
      else
        ESP_LOGI(TAG, "Auto update: checking for a new release");
      this->auto_update_check_s_ = in.now;
      this->auto_update_check_day_ = in.today;
      this->auto_update_waiting_ = false;
      u->check();
      break;
    case ::espn::AutoUpdateStep::WAIT_GAME:
      if (!this->auto_update_waiting_)
        ESP_LOGI(TAG, "Auto update: %s is out, waiting for what's on to end",
                 u->update_info.latest_version.c_str());
      this->auto_update_waiting_ = true;
      break;
    case ::espn::AutoUpdateStep::SKIP_FAILED:
      if (this->auto_update_skipped_ != in.today)
        ESP_LOGI(TAG, "Auto update: %s rolled back on this panel, not installing it on its own",
                 u->update_info.latest_version.c_str());
      this->auto_update_skipped_ = in.today;
      break;
    case ::espn::AutoUpdateStep::INSTALL:
      // Saved, and written to flash now, before the install starts: a power
      // cut partway through boots the old firmware, which must not try again
      // until tomorrow night.
      ESP_LOGI(TAG, "Auto update: installing %s (running %s)", u->update_info.latest_version.c_str(),
               u->update_info.current_version.c_str());
      this->prefs6_.tried_day = in.today;
      this->pref6_.save(&this->prefs6_);
      global_preferences->sync();
      this->drop_kept_conns_();
      u->perform();
      break;
  }
#endif
}

// "Update ready" on the ticker (update_nudge.h). The board is redrawn when
// the line comes or goes, or the release waiting turns important or stops
// being, since a quiet board can go hours between redraws. Not in the bar
// build, which always installs on its own.
void GamedayComponent::update_nudge_tick_() {
#if defined(USE_UPDATE)
  if (App.get_updates().empty() || this->time_ == nullptr)
    return;
  update::UpdateEntity *u = App.get_updates()[0];
  ESPTime now = this->time_->now();
  bool out = u->state == update::UPDATE_STATE_AVAILABLE &&
             ::espn::version_newer(u->update_info.latest_version, u->update_info.current_version);
  ::espn::UpdateNudgeInputs in;
  in.waiting = out && !::espn::update_failed_here(this->update_mark_, u->update_info.latest_version);
  in.auto_on = this->auto_update();
  in.clock_valid = now.is_valid();
  in.hour = now.hour;
  in.today = ::espn::auto_update_day(now.year, now.day_of_year);
  in.now = (int64_t) now.timestamp;
  in.live = this->followed_game_live_();
  in.dark = this->screen_dark() || this->night_now_ == ::espn::Night::DARK;
  // A page picked under Showing or put up by After the game, two or four
  // games, or a race, a golf round or a fight card.
  in.covered = this->showing_now_() != ::espn::Showing::BOARD || this->sport_page_() != ::espn::SportUp::NONE ||
               this->sport_.wins.on;
  int64_t shown = this->nudge_day_.since;
  bool on = ::espn::update_nudge_on(in, this->nudge_day_) && !this->demo_playing_();
  bool important = out && ::espn::update_important(u->update_info.summary);
  // The day's start is update_shown in /gameday/state, so it goes out even
  // when the demo keeps the line off the board.
  if (on == this->nudge_on_ && important == this->update_important_ && shown == this->nudge_day_.since)
    return;
  if (on != this->nudge_on_)
    ESP_LOGI(TAG, "Update ready on the ticker: %s", on ? u->update_info.latest_version.c_str() : "off");
  this->nudge_on_ = on;
  this->update_important_ = important;
  if (this->board_ready_)
    this->emit_({});
  else
    this->rebuild_state_(&this->last_fields_);
#endif
}

void GamedayComponent::apply_timezone_() {
#ifdef GAMEDAY_TZ_PARSED
  // ESPHome 2026.9+: no POSIX parser on the device, hand the clock the
  // pre-parsed rules (scripts/build_timezones.py keeps the table in step).
  const ::espn::TzParsed &p = ::espn::kTimezonesParsed[this->prefs_.tz_index];
  auto rule = [](const ::espn::TzRule &r) {
    time::DSTRule d{};
    d.time_seconds = r.time_seconds;
    d.day = r.day;
    d.type = (time::DSTRuleType) r.type;
    d.month = r.month;
    d.week = r.week;
    d.day_of_week = r.day_of_week;
    return d;
  };
  time::ParsedTimezone tz{};
  tz.std_offset_seconds = p.std_offset_seconds;
  tz.dst_offset_seconds = p.dst_offset_seconds;
  tz.dst_start = rule(p.dst_start);
  tz.dst_end = rule(p.dst_end);
  time::set_global_tz(tz);
#else
  if (this->time_ != nullptr)
    this->time_->set_timezone(::espn::kTimezones[this->prefs_.tz_index].posix);
#endif
}

void GamedayComponent::reset_game_() {
  this->live_restored_ = false;  // the board follows something else now
  this->rebuild_favorites_(true);
  this->lingered_event_.clear();
  this->linger_backoff_ms_ = 0;
  this->live_away_id_ = 0;
  this->live_away_rank_ = 99;
  this->live_home_rank_ = 99;
  this->live_started_ms_ = 0;
  this->live_none_ = false;
  ::espn::reset_in_place(this->rot_.last);
  this->live_rescan_ms_ = NO_LIVE_RESCAN;
  this->live_fallback_ = false;
  this->live_kept_ = false;
  this->live_fav_ = -1;
  this->take_scan_at_ = 0;
  // The finals and the walks stay: they are per league, not per mode. A
  // tournament row's go with it (recap_follow_list_).
  this->recap_on_ = false;
  this->recap_cards_.clear();
  this->recap_step_ = 0;
  this->recap_step_ms_ = 0;
  this->recap_scan_next_ = 0;
  this->schedule_ = Schedule{};
  this->schedule_fetched_ms_ = 0;
  this->comps_.clear();
  this->comp_next_ = -1;
  this->done_event_.clear();
  this->force_schedule_ = false;
  this->upcoming_.clear();
  this->upcoming_due_.clear();
  this->cache_unconfirmed_ = false;
  ::espn::reset_in_place(this->game_);
  ::espn::reset_in_place(this->prev_);
  this->post_since_ms_ = 0;
  this->misses_ = 0;
  this->no_game_confirmed_ = false;
}

void GamedayComponent::restart_board_(bool keep_cards, bool owner_pick) {
  this->reset_game_();
  if (!keep_cards)
    this->rebuild_favorites_(false);
  this->scan_live_sides_.clear();  // until the next scan
  this->sport_.games.live.clear();
  this->sport_.held.alone = 0;  // the board picks its game again
  if (this->live_mode_())
    this->sport_.games.feed.start_over();
  this->sport_.games.live_ms = this->sport_.games.look_ms = 0;
  this->sport_.games.own_first = false;
  this->generation_++;  // a scan in flight read what the board followed before
  this->board_changed_(true);
  // Live games puts favorite #1's card up if the panel holds a fresh one;
  // otherwise the board clears while the next fetch runs. One draw either way.
  const bool kept = this->live_mode_() && this->show_kept_card_();
  if (!kept)
    this->emit_({});
  this->fire_action_("board_pending");  // the boot screen holds (gameday-common.yaml)
  if (kept)
    this->mark_board_ready_();  // after board_pending, which would start a new hold
  this->end_backoff_wait_();
  this->schedule_next_(0);
  if (!owner_pick)
    return;
  // Somebody changed what the panel follows, so they are looking at it.
  this->wake_owner_pick_();
  this->fire_action_("user_pick");
  this->fx_between_end_("a new pick");
}

bool GamedayComponent::show_kept_card_() {
  const ::espn::Team *t = this->live_team_();
  if (t == nullptr || !this->clock_set_())
    return false;
  const uint32_t now = millis();
  for (const auto &e : this->fav_) {
    if (e.team != t)
      continue;
    // The card is the team endpoint's game, not a stale final's leftover.
    bool read = e.fetched_ms != 0 && !e.stale && e.sched.valid && e.game.valid && e.game.event_id == e.sched.event_id;
    if (!::espn::kept_card_now(read, e.game.state == GameState::PRE, e.game.time_tbd, e.game.kickoff_epoch,
                               (int64_t) this->time_->timestamp_now(), now - e.fetched_ms, SCHEDULE_INTERVAL))
      return false;
    ESP_LOGI(TAG, "Live games: %s's card from its last read while the scan runs", t->abbr);
    // As the scan's own "No live games right now" fallback, with the scan
    // still to come: live_started_ms_ 0 makes it due at once (start_job_).
    this->live_none_ = true;
    this->live_fallback_ = true;
    this->live_kept_ = true;  // until a scan answers, the ticker doesn't say nothing is live
    this->live_started_ms_ = 0;
    this->live_away_id_ = 0;  // the card is oriented around favorite #1
    this->schedule_ = e.sched;
    // Its next team read comes on the card's own six hours, as in Favorite teams.
    this->schedule_fetched_ms_ = e.fetched_ms;
    this->game_ = e.game;
    ::espn::reset_in_place(this->prev_);
    this->post_since_ms_ = 0;
    this->emit_({});
    return true;
  }
  return false;
}

void GamedayComponent::keep_fallback_card_() {
  // Only a game still to come, as show_kept_card_ keeps: a live or final
  // card's score is old as soon as Live games stops polling it.
  if (!this->live_mode_() || !this->live_fallback_ || !this->game_.valid || !this->schedule_.valid ||
      this->schedule_fetched_ms_ == 0 || this->game_.state != GameState::PRE)
    return;
  const ::espn::Team *t = this->live_team_();
  for (auto &e : this->fav_) {
    // Never over a card Favorite teams read itself.
    if (e.team != t || e.game.valid)
      continue;
    e.sched = this->schedule_;
    e.game = this->game_;
    e.fetched_ms = this->schedule_fetched_ms_;
    e.stale = false;
    // Its cups may be unread, and after a restart it can be the saved one.
    e.part_ms = ::espn::ms_stamp(millis());
    ESP_LOGD(TAG, "Favorites: %s keeps the card Live games showed", t->abbr);
  }
}

// ---- Showing (showing.h) --------------------------------------------------------

::espn::Showing GamedayComponent::showing_now_() const {
  const FxState *f = this->fx_state_;
  const char *page = nullptr;
  if (f != nullptr && f->page != nullptr) {
    auto at = f->page->active_index();
    if (at.has_value())
      page = f->page->option_at(*at);
  }
  return ::espn::showing_now(page, this->fx_ours_, this->sb_pinned_ != nullptr && *this->sb_pinned_,
                             this->fl_pinned_ != nullptr && *this->fl_pinned_,
                             this->wxp_pinned_ != nullptr && *this->wxp_pinned_, this->rotating());
}

void GamedayComponent::showing_tick_() {
  const ::espn::Showing now = this->showing_now_();
  if (now == this->showing_)
    return;
  // Power off and the night's screen-off put the Scoreboard page up from a
  // picked Effects page (pages/effects.yaml, gd_fx_yield). Nobody sees it
  // while the screen is dark, so the page stays picked until it lights.
  const bool lit = this->power_on_ && this->display_on() && this->guard_brightness(255) != 0;
  if (this->showing_ == ::espn::Showing::PICKED && now == ::espn::Showing::BOARD && !lit)
    return;
  const ::espn::Showing was = this->showing_;
  this->showing_ = now;
  if (now == ::espn::Showing::PICKED) {
    ESP_LOGI(TAG,
             "Showing %s: no ESPN reads but a live game's once a minute, and no game states to Home "
             "Assistant, until the Scoreboard is back",
             ::espn::showing_word(now));
    if (this->away_ms_ == 0) {
      this->away_ms_ = millis() == 0 ? 1 : millis();
      this->away_read_ms_ = millis();
    }
    return;
  }
  // A page After the game put up keeps the board's reads, so the board is
  // current again unless the screen is dark.
  if ((now == ::espn::Showing::AUTO || was != ::espn::Showing::PICKED) && !this->standby_)
    this->away_ms_ = 0;
  if (now == ::espn::Showing::AUTO) {
    ESP_LOGI(TAG, "Showing %s: no game states to Home Assistant until the Scoreboard is back",
             ::espn::showing_word(now));
    return;
  }
  if (was != ::espn::Showing::PICKED) {
    ESP_LOGI(TAG, "Back on the Scoreboard from %s", ::espn::showing_word(was));
    return;
  }
  this->back_on_board_("a picked page");
}

// The board follows a game that was live at its last read.
bool GamedayComponent::board_live_() const {
  if (this->game_.valid && this->game_.state == GameState::IN)
    return true;
  if (this->favorites_mode_())
    for (const auto &e : this->fav_)
      if (!this->fav_off_(e) && e.game.valid && e.game.state == GameState::IN)
        return true;
  return false;
}

bool GamedayComponent::away_watch_due_() const {
  return this->away_ms_ != 0 && this->board_live_() && millis() - this->away_read_ms_ >= ::espn::kAwayWatchMs;
}

// Lit again, or back from a picked page (showing.h, board_resumes): the same
// game, read now, or a fresh start after a long time away with nothing live.
void GamedayComponent::back_on_board_(const char *from) {
  const uint32_t now = millis();
  const uint32_t away = this->away_ms_ == 0 ? 0 : now - this->away_ms_;
  this->away_ms_ = 0;
  // No game event for a score from while it was away.
  this->ha_tracker_.clear();
  if (!this->board_ready_)
    return;  // the board's first read is still to come
  if (!::espn::board_resumes(away, this->board_live_())) {
    // Every card is as old as the time away: start over as a team change
    // does, the boot screen's "Looking for" up until the first fresh read.
    ESP_LOGI(TAG, "Back on the Scoreboard from %s after %u min: reading everything again", from,
             (unsigned) (away / MINUTE));
    this->board_ready_ = false;
    this->board_pending_ms_ = now == 0 ? 1 : now;
    this->restart_board_(false, false);
    return;
  }
  ESP_LOGI(TAG, "Back on the Scoreboard from %s after %u min: the same board, reading it now", from,
           (unsigned) (away / MINUTE));
  // Live games: the game it follows gets a full Switch every from here,
  // rather than moving on the moment the board is back.
  if (this->live_mode_() && this->schedule_.valid && !this->live_none_ && !this->live_fallback_ && !this->recap_on_)
    this->live_started_ms_ = now == 0 ? 1 : now;
  this->end_backoff_wait_();
  this->schedule_next_(0);
}

std::string GamedayComponent::looking_for() const {
  const char *team = nullptr;
  if (!this->live_mode_()) {
    const int held = this->held_fav_();
    int listed = 0;
    for (const auto &e : this->fav_) {
      if (held >= 0 ? (int) e.slot - 1 == held : !this->fav_off_(e)) {
        team = e.team->name;
        listed++;
      }
    }
    if (listed != 1)
      team = nullptr;
  }
  return ::espn::looking_for(this->live_mode_(), this->live_word_(), team);
}

void GamedayComponent::standby_tick_() {
  const uint32_t now = millis();
  if (now - this->standby_tick_ms_ < 1000)
    return;
  this->standby_tick_ms_ = now;
  const bool dark = this->screen_dark();
  if (dark == this->standby_)
    return;
  this->standby_ = dark;
  this->fire_action_("screen");  // pages/guard.yaml pauses or resumes LVGL
  if (dark) {
    this->standby_ms_ = now;  // what the panel knew was fresh a moment ago
    if (this->away_ms_ == 0) {
      this->away_ms_ = now == 0 ? 1 : now;
      this->away_read_ms_ = now;
    }
    ESP_LOGI(TAG, "Screen dark: no cards, side reads or game states to Home Assistant, and only the reads "
                  "that could light it again or keep a live game current");
    return;
  }
  // Under a picked page the board waits for that page to go (showing_tick_),
  // which this same loop may already have done. A page After the game put
  // up keeps its reads, so its board is current when it goes.
  if (this->showing_ == ::espn::Showing::PICKED || this->away_ms_ == 0) {
    ESP_LOGI(TAG, "Screen lit");
    return;
  }
  if (this->showing_ == ::espn::Showing::AUTO) {
    this->away_ms_ = 0;
    ESP_LOGI(TAG, "Screen lit");
    return;
  }
  this->back_on_board_("a dark screen");
}

// While dark, a read only when it could light the screen again (showing.h,
// standby_every_ms), or say that the owner's game is over in a dark night
// (night_dark_read_due).
bool GamedayComponent::standby_read_due_() const {
  // Lit, this is the picked Weather or Flights page's watch on the owner's games.
  const bool watch = !this->standby_ && this->games_watch_();
  // was_live: the wake's last tick still counted a game of the owner's as on.
  if (!watch && this->night_light_.off)
    return ::espn::night_dark_read_due(this->wake_state_.was_live, this->board_live_(), millis() - this->standby_ms_);
  if (!watch && !this->wake_.on)
    return false;
  if (!this->clock_set_() || this->time_ == nullptr)
    return true;
  const int64_t epoch = (int64_t) this->time_->timestamp_now();
  const int64_t kick = this->owner_next_kick_(epoch);
  // A game last read live, however long ago: the next read says whether it
  // still is.
  const bool live = this->board_live_();
  if (watch) {
    return ::espn::weather_watch_due(millis(), this->standby_ms_, this->game_read_ms_, this->game_read_failed_,
                                     ::espn::weather_watch_every_ms(live, epoch, kick, this->wake_.lead),
                                     !live && this->rare_takes_() && this->watch_owed_(epoch));
  }
  const uint32_t every = ::espn::standby_every_ms(this->wake_.on, epoch, kick, this->wake_.lead);
  // A live game has its own read a minute (away_watch_due_).
  return ::espn::standby_read_due(every, millis() - this->standby_ms_, !live && this->standby_owed_(epoch));
}

// The same for rare planes, under a picked page in Favorite teams. One whose
// final ESPN still names is asked again as seldom as in the dark. A look at a
// start that may have moved counts too: each read is one favorite, so without
// it four of them would each wait four hours for theirs.
bool GamedayComponent::watch_owed_(int64_t now_epoch) const {
  if (!this->favorites_mode_())
    return false;
  const uint32_t now = millis();
  for (const auto &e : this->fav_)
    if (!this->fav_off_(e) &&
        (::espn::fav_read_due(e.missing() || this->fav_released_(e, now, now_epoch), e.fetched_ms, now,
                              ::espn::fav_retry_ms(false, true, RETRY_INTERVAL, e.team_fails), SCHEDULE_INTERVAL) ||
         this->fav_part_due_(e, now) || (e.comp_next > 0 && e.comp_next < (int) e.comps.size())))
      return true;
  return this->fav_look_due_(now, now_epoch) >= 0;
}

// Favorite teams: whether the last reads say if any of them plays now or soon.
bool GamedayComponent::favs_known_(int64_t now_epoch) const {
  const uint32_t now = millis();
  for (const auto &e : this->fav_) {
    if (this->fav_off_(e))
      continue;
    ::espn::FavRead r;
    r.answered = e.answered_ms != 0;
    r.over = e.stale || this->fav_released_(e, now, now_epoch);
    r.same_final = !e.stuck_event.empty() && e.stuck_event == e.game.event_id;
    r.no_game = !e.sched.event_id.empty() && e.game.event_id != e.sched.event_id;
    r.part = e.part_ms != 0 || (e.comp_next > 0 && e.comp_next < (int) e.comps.size());
    r.tbd = e.game.valid && e.game.state == GameState::PRE && e.game.time_tbd;
    r.kickoff = e.game.kickoff_epoch;
    r.answered_ms = e.answered_ms;
    if (!::espn::fav_known(r, now, now_epoch, SCHEDULE_INTERVAL))
      return false;
  }
  return true;
}

// Dark, with no live game on the board: a read that can name the owner's next
// start is still to come.
bool GamedayComponent::standby_owed_(int64_t now_epoch) const {
  const uint32_t now = millis();
  if (this->favorites_mode_()) {
    for (const auto &e : this->fav_)
      if (!this->fav_off_(e) &&
          (this->fav_team_due_(e, now, this->fav_released_(e, now, now_epoch)) ||
           (e.comp_next > 0 && e.comp_next < (int) e.comps.size())))
        return true;
    return this->fav_look_due_(now, now_epoch) >= 0;
  }
  if (!this->live_mode_())
    return false;
  // Somebody else's game, over: the scan that goes to the owner's team. A
  // sport playlist's scans find its favorites' starts themselves (take_kick_).
  if (!this->live_fallback_)
    return this->sport_list_() == 0 && this->fallback_team_() != nullptr;
  // The team's card, read between two scans as start_job_ does when lit.
  return ::espn::schedule_due(this->schedule_.valid, false, now, this->schedule_fetched_ms_, SCHEDULE_INTERVAL) ||
         (!this->schedule_.event_id.empty() && this->game_.event_id != this->schedule_.event_id) ||
         (this->comp_next_ > 0 && this->comp_next_ < (int) this->comps_.size()) ||
         (this->post_since_ms_ != 0 && now - this->post_since_ms_ >= this->linger_ms_());
}

void GamedayComponent::board_changed_(bool board_cleared) {
  this->board_first_ms_ = millis() == 0 ? 1 : millis();
  if (!this->busy_ || this->job_moot_)
    return;
  const ::espn::JobKind kind = this->job_kind_();
  const bool listed = kind == ::espn::JobKind::FAV_TEAM && this->fav_listed_(this->job_.team);
  if (!::espn::job_moot_after_change(kind, board_cleared, listed))
    return;
  this->job_moot_ = true;
  if (kind == ::espn::JobKind::SEASON)
    ESP_LOGI(TAG, "Season: stopping the read in flight, the board's read goes first");
}

::espn::JobKind GamedayComponent::job_kind_() const {
  const Job &j = this->job_;
  if (j.need_msg || j.need_top25 || j.need_strip || j.need_news || j.need_wx != 0 || j.need_fl != 0 || j.need_area ||
      j.need_f1 != 0 || j.need_ufc || j.need_games || j.need_clock || j.need_champ || j.need_catchup)
    return ::espn::JobKind::SIDE;
  if (j.need_season)
    return ::espn::JobKind::SEASON;
  if (j.fav_index >= 0 && j.team != nullptr && !j.need_leaders)
    return ::espn::JobKind::FAV_TEAM;
  return ::espn::JobKind::BOARD;
}

bool GamedayComponent::fav_listed_(const ::espn::Team *team) const {
  if (team == nullptr || !this->favorites_mode_())
    return false;
  for (const auto &e : this->fav_)
    if (e.team == team)
      return true;
  return false;
}

// Without this the finals and the "No live ... games" wait from the old
// leagues stayed up until the next scheduled scan, up to three hours.
bool GamedayComponent::live_leagues_changed_(const ::espn::LiveReads &before) {
  if (!::espn::live_scan_changed(this->effective_mode_(), before, this->live_reads_()))
    return false;
  ESP_LOGI(TAG, "Live games leagues changed: scanning again");
  this->board_ready_ = false;
  this->board_pending_ms_ = millis() == 0 ? 1 : millis();
  this->restart_board_();
  return true;
}

std::shared_ptr<http_request::HttpContainer> GamedayComponent::open_(const std::string &url, const EspnFetch *fetch,
                                                                     EspnConn *conn) {
  // A job of many reads (a scan, a look-ahead, an F1 or UFC round) stops
  // asking once its time is up, so it ends before the loop writes it off.
  if (this->read_time_up_()) {
    ESP_LOGW(TAG, "Out of time for this job's reads, not asking for %s", url.c_str());
    this->espn_status_.not_sent();
    return nullptr;
  }
  if (conn != nullptr) {
    // The reply's cleanup also stops on job_moot_, which the body read
    // stops on: a body cut short by a change of board or by the board's
    // read coming due closes the connection instead of waiting on the rest.
    ::espn::ReadStop stop = this->read_stop_();
    stop.moot = &this->job_moot_;
    conn->set_stop(stop);
  }
  const bool gzip = fetch != nullptr && fetch->work() != nullptr;
  this->espn_requests_++;
  // A read on another connection closes this task's kept one first, so two
  // are never open at once.
  EspnConn *kept = this->kept_conn_();
  if (kept != nullptr && kept != conn)
    kept->close();
  const uint32_t had = conn != nullptr ? conn->connects() : 0;
  std::shared_ptr<http_request::HttpContainer> container;
  ::espn::UnverifiedOk unverified_ok(::espn::Source::SCORES);
  bool alone = conn == nullptr;
  if (!alone) {
    // A kept connection sets its headers from constants (EspnConn::get), so
    // the reads of a live game build no header lists. It counts each connect
    // it made (EspnConn::event_).
    container = conn->get(url, gzip, this->http_->get_timeout());
    this->espn_conns_ += conn->connects() - had;
    // It doesn't follow a new address; http_request, below, does.
    alone = ::espn::leave_for_forward(container, conn->vouched(), this->read_time_up_(), [conn]() { conn->close(); });
    if (alone) {
      ESP_LOGI(TAG, "ESPN forwards %s", url.c_str());
      this->espn_answers_++;  // the forward itself
      this->espn_requests_++;
      this->espn_conns_++;  // the new address's; a second forward isn't counted
      // http_request asks this address again and follows it by itself, so from
      // here every server has to be one the panel can verify: a sign-in network
      // could have taken ESPN's place. unverified_ok puts the source back.
      ::espn::source_here() = ::espn::Source::NONE;
    }
  }
  if (alone) {
    // http_request takes lists; it sets up a new client for each read anyway,
    // which opens one connection when it gets an answer.
    std::vector<http_request::Header> headers = {{"User-Agent", USER_AGENT}, {"Accept", ESPN_ACCEPT}};
    if (gzip)
      headers.push_back({"Accept-Encoding", "gzip"});
    container = this->http_->get(url, headers, {ESPN_KEEP[0], ESPN_KEEP[1]});
    this->espn_conns_ += container != nullptr ? 1 : 0;
  }
  this->espn_status_.answered(container == nullptr ? 0 : container->status_code, millis());
  if (container == nullptr) {
    ESP_LOGW(TAG, "Request failed: %s", url.c_str());
    return nullptr;
  }
  this->espn_answers_++;  // any status, a refusal too: the link carries traffic
  if (container->status_code != 200) {
    ESP_LOGW(TAG, "HTTP %d for %s", container->status_code, url.c_str());
    if (::espn::is_throttle_status(container->status_code)) {
      // Worker task: the job is this task's until it reports done.
      this->job_.throttled = true;
      uint32_t ra = ::espn::parse_retry_after_ms(container->get_response_header("retry-after"));
      if (ra > this->job_.retry_after_ms)
        this->job_.retry_after_ms = ra;
    }
    container->end();
    return nullptr;
  }
  this->espn_ok_reads_++;
  return container;
}

// ---- Sign-in Wi-Fi (captive.h) ---------------------------------------------

struct ProbeHeaders {
  std::string location;
  std::string content_type;
};

static esp_err_t probe_event(esp_http_client_event_t *evt) {
  if (evt->event_id != HTTP_EVENT_ON_HEADER || evt->user_data == nullptr || evt->header_key == nullptr ||
      evt->header_value == nullptr)
    return ESP_OK;
  auto *h = static_cast<ProbeHeaders *>(evt->user_data);
  // Only the host matters, and a portal's link can carry a long query.
  if (strcasecmp(evt->header_key, "Location") == 0)
    h->location.assign(evt->header_value, strnlen(evt->header_value, 256));
  else if (strcasecmp(evt->header_key, "Content-Type") == 0)
    h->content_type.assign(evt->header_value, strnlen(evt->header_value, 64));
  return ESP_OK;
}

void GamedayComponent::probe_task_fn_(void *arg) {
  auto *self = static_cast<GamedayComponent *>(arg);
  while (true) {
    self->run_probe_();
    // The least stack a check has left untouched, for /gameday/heap.
    const uint32_t left = uxTaskGetStackHighWaterMark(nullptr);
    if (left < self->probe_stack_low_.load())
      self->probe_stack_low_.store(left);
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
  }
}

// Whether a plain connection to the address opens in time. It sends nothing,
// so it needs no TLS memory, and networks that drop pings let it through.
static ::espn::Try net_connects(const char *ip) {
  const int fd = ::lwip_socket(AF_INET, SOCK_STREAM, 0);
  if (fd < 0)
    return ::espn::Try::COULDNT;
  sockaddr_in to = {};
  to.sin_family = AF_INET;
  to.sin_port = htons(::espn::kNetPort);
  to.sin_addr.s_addr = ipaddr_addr(ip);
  ::lwip_fcntl(fd, F_SETFL, O_NONBLOCK);
  int err = ::lwip_connect(fd, (sockaddr *) &to, sizeof(to)) == 0 ? 0 : errno;
  if (err == EINPROGRESS) {
    fd_set w;
    FD_ZERO(&w);
    FD_SET(fd, &w);
    timeval tv = {::espn::kNetConnectMs / 1000, (::espn::kNetConnectMs % 1000) * 1000};
    socklen_t len = sizeof(err);
    const int ready = ::lwip_select(fd + 1, nullptr, &w, nullptr, &tv);
    if (ready == 0)
      err = ETIMEDOUT;
    else if (ready < 0 || ::lwip_getsockopt(fd, SOL_SOCKET, SO_ERROR, &err, &len) != 0)
      err = ENOMEM;
  }
  ::lwip_close(fd);
  return err == 0                            ? ::espn::Try::YES
         : err == ENOMEM || err == ENOBUFS ? ::espn::Try::COULDNT
                                             : ::espn::Try::NO;
}

static ::espn::Try net_looks_up(const char *name) {
  addrinfo hints = {};
  hints.ai_family = AF_INET;
  addrinfo *found = nullptr;
  const int err = ::lwip_getaddrinfo(name, nullptr, &hints, &found);
  if (err != 0)
    return err == EAI_MEMORY ? ::espn::Try::COULDNT : ::espn::Try::NO;
  ::lwip_freeaddrinfo(found);
  return ::espn::Try::YES;
}

// Whether the internet works when ESPN gave no answer (trouble.h). On the
// probe task: up to 6 s for the addresses, and with no name lookup working
// lwIP's own tries on top.
static ::espn::Net check_internet() {
  bool reached = false;
  const ::espn::Net net = ::espn::check_internet(
      [&reached](const char *ip) {
        const ::espn::Try t = net_connects(ip);
        reached = reached || t == ::espn::Try::YES;
        return t;
      },
      net_looks_up);
  ESP_LOGI(TAG, "Internet check: %s",
           net == ::espn::Net::ONLINE    ? "works"
           : net == ::espn::Net::UNKNOWN ? "couldn't run, no socket or memory free"
           : reached                     ? "connects, but no name can be looked up"
                                         : "neither address answered");
  return net;
}

// One probe, on the probe task. Its own esp_http_client rather than
// http_request, which follows redirects: a portal's redirect is the answer,
// and following it to an HTTPS sign-in page with its own certificate would
// only fail.
void GamedayComponent::run_probe_() {
  ProbeHeaders h;
  esp_http_client_config_t cfg = {};
  cfg.url = this->probe_url_.load();
  cfg.timeout_ms = 10000;
  cfg.disable_auto_redirect = true;
  cfg.event_handler = &probe_event;
  cfg.user_data = &h;
  cfg.user_agent = USER_AGENT;
  int status = 0;
  std::string body;
  esp_http_client_handle_t client = esp_http_client_init(&cfg);
  if (client != nullptr) {
    esp_http_client_set_header(client, "Accept", "application/json");
    if (esp_http_client_open(client, 0) == ESP_OK && esp_http_client_fetch_headers(client) >= 0) {
      status = esp_http_client_get_status_code(client);
      char buf[256];
      int n = esp_http_client_read(client, buf, sizeof(buf));
      if (n > 0)
        body.assign(buf, n);
    }
    esp_http_client_close(client);
    esp_http_client_cleanup(client);
  }
  ::espn::Probe r = ::espn::classify_probe(status, h.location, h.content_type, body);
  const bool redirect = status >= 300 && status < 400 && !h.location.empty();
  ESP_LOGI(TAG, "Wi-Fi check: %s (HTTP %d%s%s)", ::espn::probe_name(r), status, redirect ? ", to " : "",
           redirect ? ::espn::detail::url_host(h.location).c_str() : "");
  this->probe_result_ = (uint8_t) r;
  this->probe_heard_ = status > 0;
  this->probe_online_ = (uint8_t) ::espn::net_after_probe(r, this->probe_net_, check_internet);
  this->probe_done_ = true;
}

void GamedayComponent::start_probe_() {
  this->probe_join_done_ = true;
  this->probe_ms_ = millis();
  this->probe_ok_mark_ = this->espn_ok_reads_.load();
  this->probe_net_ = this->net_.due();
  this->net_.started();
  this->probe_done_ = false;
  this->probe_running_ = true;
  if (this->probe_task_.is_created()) {
    xTaskNotifyGive(this->probe_task_.get_handle());
    return;
  }
  // Plain HTTP and a 256 byte read, no TLS. The deepest check measured left
  // 3,392 of these 6,144 bytes untouched (probe_stack in /gameday/heap, on
  // 12/16 with ESPHome 2026.11.3): a redirect with a 1,500-character link,
  // with 40 long headers, a failed DNS lookup, a connect timeout, a 4 KB page
  // and a slow body all ran. With check_internet() after it, both addresses
  // timing out and names that don't look up, it was 3,168 on 12/24 with
  // ESPHome 2026.12.2. The new task makes this first probe at once.
  if (!this->probe_task_.create(&GamedayComponent::probe_task_fn_, "gameday_probe", 6144, this, 1, true)) {
    ESP_LOGW(TAG, "Could not start the Wi-Fi check (largest free PSRAM block %u bytes)",
             (unsigned) heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM));
    this->probe_running_ = false;
  }
}

void GamedayComponent::set_captive_(bool on) {
  if (on == this->captive_)
    return;
  this->captive_ = on;
  if (on)
    ESP_LOGW(TAG, "This Wi-Fi needs a sign-in: a sign-in page answered in ESPN's place");
  else
    ESP_LOGI(TAG, "Wi-Fi sign-in state cleared");
  this->emit_({});
  this->fire_action_(on ? "captive" : "captive_clear");  // boot.yaml shows or hides the screen
}

// Once per join, then again while on a sign-in network or while ESPN reads
// fail (captive.h, probe_due). Any ESPN answer over HTTPS ends the state, so
// a network that only looks like a portal to the probe never covers a board
// that is working.
// A sign-in network usually blocks the time server too, and with no clock
// nothing is read from ESPN, so a clock still unset 30 s after joining counts
// as reads failing.
bool GamedayComponent::reads_failing_(uint32_t now) const {
  return this->fail_run_.streak > 0 ||
         (!this->clock_set_() && this->probe_join_ms_ != 0 && now - this->probe_join_ms_ >= 30000);
}

// Leaving the network would break what is under way: a switch the owner
// asked for comes back by itself if it fails, a setup is choosing the
// network, and an install is downloading.
bool GamedayComponent::dead_link_blocked_() const {
  if (this->update_installing_ || this->walk_open())
    return true;
#ifdef USE_GAMEDAY_SAVED_NETWORKS
  auto *nets = saved_networks::global_saved_networks;
  if (nets != nullptr && (nets->switching() || nets->in_setup()))
    return true;
#endif
  return false;
}

void GamedayComponent::captive_tick_() {
  const uint32_t now = millis();
  const bool off = !network::is_connected() || this->demo_playing_();
  if (off) {
    // Before the wait for a check that is out: one that ends after a quick
    // rejoin was of the connection before, and says nothing of this one.
    this->probe_join_ms_ = 0;
    this->probe_join_done_ = false;
    this->captive_suspect_ = false;
    this->dead_link_.link_down();
    this->net_.reset();
    this->net_no_clock_ = false;
    this->set_captive_(false);
  }
  if (this->probe_running_) {
    if (!this->probe_done_.load())
      return;
    this->probe_running_ = false;
    const auto r = (::espn::Probe) this->probe_result_.load();
    this->net_.checked((::espn::Net) this->probe_online_.load());
    // A refusal from ESPN is an answer: espn_answers_ counts it when it
    // comes, so a 403 before the link died doesn't hold the leave off.
    const bool failing = this->reads_failing_(now);
    const uint64_t now64 = (uint64_t) (esp_timer_get_time() / 1000);
    if (network::is_connected() && !this->demo_playing_() &&
        this->dead_link_.probe(now64, this->probe_heard_.load(), failing, this->espn_answers_.load(),
                               this->dead_link_blocked_())) {
      ESP_LOGW(TAG, "Wi-Fi is joined but nothing has answered for %u min: leaving it to join again",
               (unsigned) (::espn::kDeadLinkMs / 60000));
#ifdef USE_WIFI
      // ESPHome's reconnect joins again, as SavedNetworks::leave_() relies on.
      const esp_err_t err = esp_wifi_disconnect();
      if (err != ESP_OK) {
        ESP_LOGW(TAG, "Leaving Wi-Fi failed: %s", esp_err_to_name(err));
        this->dead_link_.undo_drop();
      }
#endif
      return;
    }
    if (r == ::espn::Probe::OPEN || this->espn_ok_reads_.load() != this->probe_ok_mark_) {
      this->captive_suspect_ = false;
      this->set_captive_(false);
    } else if (r == ::espn::Probe::CAPTIVE && network::is_connected() && !this->demo_playing_()) {
      // With another page up ESPN isn't read, so there a forecast that failed
      // too is what says so.
      const bool wx_agrees = this->reads_paused_() && this->wx_fail_ms_ != 0;
      if (this->clock_set_() && this->fail_run_.streak == 0 && !this->captive_ && !wx_agrees) {
        // Nothing says ESPN is out of reach yet (a DNS block page can look
        // like a portal to the probe): ask ESPN now and say so only if that
        // read fails too. With no clock nothing can be read to check.
        ESP_LOGI(TAG, "Wi-Fi check saw a sign-in page: reading ESPN now to check");
        this->captive_suspect_ = true;
        this->suspect_fails_mark_ = this->read_fails_;
        this->end_backoff_wait_();
        if (!this->busy_)
          this->schedule_next_(0);
      } else {
        this->set_captive_(true);
      }
    }
  }
  if (off)
    return;
  if (this->probe_join_ms_ == 0) {
    this->probe_join_ms_ = now == 0 ? 1 : now;
    this->net_.joined(this->misses_ >= ::espn::kNetMisses || this->wx_fail_ms_ != 0);
  }
  // Any good ESPN read, whichever job made it.
  this->net_.good_reads(this->espn_ok_reads_.load());
  // The internet is back: the forecast is read now, not after the wait its
  // failed reads built up.
  if (this->net_.take_back())
    this->wx_backoff_ms_ = 0;
  // With no clock the only read is ESPN's Date header, and one that hangs
  // would end after the board has to say why.
  if (!this->net_no_clock_ && !this->clock_set_() && now - this->probe_join_ms_ >= ::espn::kNetNoClockMs) {
    this->net_no_clock_ = true;
    this->net_.failed(false, true);
  }
  if (this->net_.due()) {
    this->start_probe_();
    return;
  }
  if ((this->captive_ || this->captive_suspect_) && this->espn_ok_reads_.load() != this->probe_ok_mark_) {
    ESP_LOGI(TAG, "ESPN answered: this Wi-Fi %s", this->captive_ ? "no longer needs a sign-in" : "is open");
    this->captive_suspect_ = false;
    this->set_captive_(false);
  } else if (this->captive_suspect_ && this->read_fails_ != this->suspect_fails_mark_) {
    this->captive_suspect_ = false;
    this->set_captive_(true);
  }
  // Nothing is due inside the shortest recheck wait.
  if (this->probe_join_done_ && now - this->probe_ms_ < ::espn::kProbeCaptiveRecheckMs)
    return;
  // ESPN isn't read with the Weather page up, so there it's the forecast that
  // keeps the Wi-Fi check looking for the internet to come back.
  const bool failing = this->reads_failing_(now) || this->wx_trouble_() == ::espn::Trouble::OFFLINE;
  if (::espn::probe_due(this->probe_join_done_, this->captive_, failing, now - this->probe_ms_))
    this->start_probe_();
}

void GamedayComponent::net_failed_(bool enough) {
  // A 200 whose body was cut short proves nothing about the internet now.
  const int status = this->espn_status_.job();
  this->net_.good_before_failure(this->espn_ok_reads_.load());
  this->net_.failed(status > 0 && status != 200, enough);
}

uint32_t GamedayComponent::back_off_() {
  this->read_fails_++;
  uint32_t ms = this->fail_run_.fail(this->job_.throttled, this->job_.retry_after_ms, random_uint32());
  this->net_failed_(this->fail_run_.streak >= ::espn::kNetMisses || this->misses_ >= ::espn::kNetMisses);
  ESP_LOGW(TAG, "%u failed read(s) in a row%s: next try in %us", (unsigned) this->fail_run_.streak,
           this->fail_run_.throttled ? ", ESPN is refusing" : "", (unsigned) (ms / 1000));
  this->backoff_since_ms_ = millis();
  this->backoff_ms_ = ms;
  return ms;
}

bool GamedayComponent::fetch_schedule_(const ::espn::Team *team, Schedule &out, const char *comp_slug) {
  std::string url = comp_slug != nullptr ? ::espn::team_url(team->league, team->espn_id, comp_slug)
                                         : ::espn::team_url(team->league, team->espn_id);
  ESP_LOGD(TAG, "Fetching schedule: %s", url.c_str());
  EspnFetch fetch;
  auto container = this->open_(url, &fetch, this->kept_conn_());
  if (container == nullptr)
    return false;
  ContainerReader reader(container, this->espn_bytes_, &this->job_moot_, &fetch);
  this->bound_read_(reader.pace());
  Schedule s;
  bool ok = ::espn::parse_team(reader.source(), s);
  container->end();
  if (!ok) {
    ESP_LOGW(TAG, "Schedule parse failed (%s)", reader.stats());
    return false;
  }
#if LEAGUE_PWHL() || LEAGUE_WCHK()
  ::espn::fill_hockey_color(team->league, team->espn_id, s.team_color);
#endif
#if LEAGUE_PWHL()
  // ESPN's team document counts regulation wins and losses only ("0-2" for
  // a team that is 0-3-1-2). The games and the season's results have it all.
  if (team->league == League::PWHL)
    s.team_record.clear();
#endif
  ESP_LOGI(TAG, "Schedule: event %s kickoff %lld group %u (%s)", s.event_id.c_str(),
           (long long) s.kickoff_epoch, (unsigned) s.group, reader.stats());
  out = s;
  return true;
}

bool GamedayComponent::needs_lookahead_(League league) const {
  const ::espn::LeagueInfo *info = ::espn::league_info(league);
  return info != nullptr && info->sport != ::espn::Sport::FOOTBALL && !info->season_list;
}

int GamedayComponent::fetch_team_day_(const ::espn::Team *team, uint32_t group, int64_t day_epoch,
                                      const std::string &skip_event, Schedule &out, const char *comp_slug) {
  std::string url = ::espn::team_day_url(team->league, group, day_epoch, comp_slug);
  ESP_LOGD(TAG, "Looking ahead: %s", url.c_str());
  EspnFetch fetch;
  auto container = this->open_(url, &fetch, this->kept_conn_());
  if (container == nullptr)
    return -1;
  ContainerReader reader(container, this->espn_bytes_, &this->job_moot_, &fetch);
  this->bound_read_(reader.pace());
  int found = ::espn::parse_team_game(reader.source(), team->espn_id, skip_event, out);
  container->end();
  return found;
}

// ESPN's team endpoint names a team's next game as soon as the current one
// starts (MIL and LAD on 2026-10-12; soccer the same, CRU and BRA in Brazil's
// Serie A that night, and a cup's team endpoint is the same endpoint; college
// football too, FLA @ TEX on 2026-10-17). So a
// read during a game (a boot, a team pick, the six-hour read, a cup read)
// checks today's scoreboard for one on now. Its date is taken 9 hours back
// (team_day_url's 5 plus 4 here), so a late West Coast game still finds its
// own day after midnight Eastern. The NFL's endpoint keeps the game
// (team_names_game_on_now), so it skips the read. A failed day read fails
// the team read (take_today_game): taking the next game then would drop the
// one on now until it was over.
bool GamedayComponent::take_game_on_now_(const ::espn::Team *team, Schedule &s, const std::string &done_event,
                                         const char *comp_slug) {
  if (::espn::team_names_game_on_now(team->league))
    return true;
  int64_t now = (int64_t) this->time_->timestamp_now();
  if (!s.event_id.empty() && s.kickoff_epoch <= now)
    return true;
  Schedule today;
  int found = this->fetch_team_day_(team, s.group, now - 4 * 3600, done_event, today, comp_slug);
  // A home game of Hawaii's that started after midnight Eastern is on the
  // next day's (late_start_day; team_day_url is 4 hours ahead of scan_url).
  const int64_t late = found == 0 ? ::espn::late_start_day(team->league, now) : 0;
  if (late != 0)
    found = this->fetch_team_day_(team, s.group, late - 4 * 3600, done_event, today, comp_slug);
  const std::string named = s.event_id;
  if (!::espn::take_today_game(s, found, today)) {
    ESP_LOGW(TAG, "%s: today's scoreboard didn't answer, so the team read counts as failed", team->abbr);
    return false;
  }
  if (s.event_id != named)
    ESP_LOGI(TAG, "%s is playing now: event %s", team->abbr, s.event_id.c_str());
  return true;
}

bool GamedayComponent::fetch_upcoming_(const ::espn::Team *team, std::vector<::espn::Upcoming> &out) {
  const ::espn::LeagueInfo *info = ::espn::league_info(team->league);
  if (info != nullptr && !info->season_list) {
    out.clear();  // the season schedule is megabytes in this league: no Up next list
    return true;
  }
  std::string url = ::espn::schedule_url(team->league, team->espn_id);
  ESP_LOGD(TAG, "Fetching upcoming games: %s", url.c_str());
  EspnFetch fetch;
  auto container = this->open_(url, &fetch, this->kept_conn_());
  if (container == nullptr)
    return false;
  ContainerReader reader(container, this->espn_bytes_, &this->job_moot_, &fetch);
  this->bound_read_(reader.pace());
  // Four: the game on the board plus the three after it.
  bool ok = ::espn::parse_upcoming(reader.source(), team->espn_id, 4, out);
  container->end();
  // Worker task: the job is this task's until it reports done.
  this->job_.upcoming_stopped = !ok && reader.timed_out();
  ESP_LOGI(TAG, "Upcoming: %u game(s) (%s)", (unsigned) out.size(), reader.stats());
  return ok;
}

bool GamedayComponent::fetch_live_games_(League league, ::espn::LiveList &out, int64_t &next_kickoff,
                                         ::espn::FinalList *finals, ::espn::PendingList *pending,
                                         int64_t epoch, bool top25, const std::vector<uint32_t> *watch,
                                         int64_t *watch_kickoff, uint32_t fcs_group) {
  // A tournament row: only its games, and what each is called. Bowl season
  // reads the FCS (group 81) too, after the FBS games every scan reads.
  // Another league, read for a favorite's game, scans as for any playlist.
  const ::espn::TourneyInfo *ti = ::espn::tourney_info(this->job_.tourney);
#if LEAGUE_CBASE() || LEAGUE_CSOFT()
  const uint8_t tourney = league == League::CBASE || league == League::CSOFT ? ::espn::kDiamondNames
                          : ti != nullptr && ti->league == league            ? this->job_.tourney
                                                                             : 0;
#else
  const uint8_t tourney = ti != nullptr && ti->league == league ? this->job_.tourney : 0;
#endif
  std::string url =
      ::espn::scan_url(league, epoch != 0 ? epoch : this->job_.recap_now, top25, fcs_group);
  ESP_LOGD(TAG, "Scanning for live games: %s", url.c_str());
  EspnFetch fetch;
  auto container = this->open_(url, &fetch, this->kept_conn_());
  if (container == nullptr)
    return false;
  ContainerReader reader(container, this->espn_bytes_, &this->job_moot_, &fetch);
  this->bound_read_(reader.pace());
  size_t before = out.size();
  size_t finals_before = finals != nullptr ? finals->size() : 0;
  size_t pending_before = pending != nullptr ? pending->size() : 0;
  int64_t next = 0, watched = 0;
  // A league read for the playlist's or tournament row's teams: their games alone.
  const bool teams_only = ::espn::sport_list_teams_only(this->job_.sport_lg, (uint8_t) league);
  bool ok = ::espn::parse_live_games(reader.source(), out, &next, finals, pending, watch, &watched, tourney,
                                     &this->job_.tourney_title, teams_only
#if LEAGUE_PWHL()
                                     , (int64_t) this->time_->timestamp_now()
#endif
  );
  for (size_t i = before; i < out.size(); i++)
    out[i].league = (uint8_t) league;
  if (finals != nullptr)
    for (size_t i = finals_before; i < finals->size(); i++)
      (*finals)[i].league = (uint8_t) league;
  if (pending != nullptr)
    for (size_t i = pending_before; i < pending->size(); i++)
      (*pending)[i].league = (uint8_t) league;
  container->end();
  ESP_LOGI(TAG, "Scan: %u live game(s), %u final(s), %u to come (%s)", (unsigned) out.size(),
           (unsigned) (finals != nullptr ? finals->size() - finals_before : 0),
           (unsigned) (pending != nullptr ? pending->size() - pending_before : 0), reader.stats());
  if (next != 0 && (next_kickoff == 0 || next < next_kickoff))
    next_kickoff = next;
  if (watch_kickoff != nullptr && watched != 0 && (*watch_kickoff == 0 || watched < *watch_kickoff))
    *watch_kickoff = watched;
  // Bowl season's FCS games, after the FBS ones: a failed FCS read leaves
  // the bowls this pass found, and the next pass tries it again.
  bool whole = ok;
  if (ok && tourney == 1 && league == League::NCAA && fcs_group == 0 &&
      !this->fetch_live_games_(league, out, next_kickoff, finals, pending, epoch, top25, watch, watch_kickoff, 81)) {
    ESP_LOGW(TAG, "Bowl season: no FCS games this pass (the read failed)");
    whole = false;
  }
  if (whole && fcs_group == 0)
    this->job_.scan_read |= ::espn::league_bit((uint8_t) league);
  return ok;
}

bool GamedayComponent::fetch_late_starts_(League league, ::espn::LiveList &out, bool top25,
                                          const std::vector<uint32_t> &watch, int64_t &watch_kickoff) {
  const int64_t now = (int64_t) this->time_->timestamp_now();
  const int64_t day = ::espn::late_start_day(league, now);
  ::espn::LateDay &late = this->late_day_[(size_t) league];
  if (day == 0) {
    late = ::espn::LateDay{};
    return true;
  }
  const bool teams_only = ::espn::sport_list_teams_only(this->job_.sport_lg, (uint8_t) league);
  if (late.due(now, ::espn::late_day_key(this->job_.tourney, top25, teams_only, watch))) {
    const size_t had = out.size();
    int64_t next = 0, watched = 0;
    if (!this->fetch_live_games_(league, out, next, nullptr, nullptr, day, top25, watch.empty() ? nullptr : &watch,
                                 &watched))
      return false;
    late.read(now, out.size() > had, next, watched);
  }
  if (late.watched != 0 && (watch_kickoff == 0 || late.watched < watch_kickoff))
    watch_kickoff = late.watched;
  return true;
}

bool GamedayComponent::fetch_game_(const ::espn::Team *team, const Schedule &schedule, GameSnapshot &out) {
  bool live = is_live_mode_(this->job_.mode);
  League league = live || this->job_.fav_index >= 0 ? (League) schedule.league : team->league;
  // The one game, 8 to 20 KB a poll, where the day's scoreboard it sits in
  // is up to 750 KB for college football.
  const ::espn::LeagueInfo *info = ::espn::league_info(league);
  if (info == nullptr)
    return false;
  std::string url = ::espn::event_url(league, schedule.event_id, schedule.comp_slug);
  ESP_LOGD(TAG, "Fetching game: %s", url.c_str());
  EspnFetch fetch;
  auto container = this->open_(url, &fetch, this->kept_conn_());
  if (container == nullptr) {
    // Worker task: the job is this task's until it reports done.
    this->job_.game_gone = ::espn::poll_says_gone(false, this->espn_status_.job(), false);
    return false;
  }
  ContainerReader reader(container, this->espn_bytes_, &this->job_moot_, &fetch);
  this->bound_read_(reader.pace());
  // parse_event writes out only once the whole document parsed, so no copy of
  // its own is needed here.
  bool parsed = false;
  bool ok = ::espn::parse_event(reader.source(), info->sport, this->our_id_(), out, schedule.event_id, &parsed);
  container->end();
  if (!ok) {
    ESP_LOGW(TAG, "Game %s %s (%s)", schedule.event_id.c_str(),
             parsed ? "not in ESPN's reply" : "not parsed: the reply was cut short", reader.stats());
    this->job_.game_gone = ::espn::poll_says_gone(true, 0, parsed);
    this->job_.game_cut = !parsed;
    return false;
  }
#if LEAGUE_PWHL()
  ::espn::pwhl_hold_level(out, (int64_t) this->time_->timestamp_now());
#endif
  // Worker task only.
  if (++this->reads_taken_ == 0)
    this->reads_taken_ = 1;
  out.read_no = this->reads_taken_;
  ESP_LOGD(TAG, "Game: %s %s %d - %s %d [%s] (%s)", ::espn::state_name(out.state), out.team_abbr.c_str(),
           out.team_score, out.opp_abbr.c_str(), out.opp_score, out.short_detail.c_str(), reader.stats());
  return true;
}

uint32_t GamedayComponent::interval_for_phase_() const {
  uint32_t ms;
  switch (this->tv_.hold.newest(this->game_.state)) {
    case GameState::IN:
      ms = IN_INTERVAL;
      break;
    case GameState::POST:
      ms = POST_INTERVAL;
      break;
    case GameState::PRE: {
      // A TBD game's kickoff is a midnight placeholder: nothing to close in on.
      int64_t now = (int64_t) this->time_->timestamp_now();
      int64_t until = this->game_.kickoff_epoch - now;
      ms = until <= PRE_NEAR_SECONDS && !this->game_.time_tbd ? PRE_NEAR_INTERVAL : PRE_FAR_INTERVAL;
      // Past the season horizon the board is the off-season clock, which a
      // poll can't change: the schedule's own six hours catch a new date.
      if (::espn::off_season(GameState::PRE, this->game_.kickoff_epoch, now,
                             ::espn::season_horizon(this->game_.sport)))
        ms = SCHEDULE_INTERVAL;
      break;
    }
    default:
      ms = SCHEDULE_INTERVAL;
      break;
  }
  // The fallback card is only borrowing the board: a 15 minute PRE cycle, or
  // the 6 hours an out of season team gets, must never outlast the rescan.
  if (this->live_fallback_) {
    uint32_t since = millis() - this->live_started_ms_;
    uint32_t left = since >= this->live_rescan_ms_ ? 0 : this->live_rescan_ms_ - since;
    if (ms > left)
      ms = left;
  } else if (this->live_mode_() && this->live_started_ms_ != 0 && this->away_ms_ == 0 &&
             this->sport_.turn.up == ::espn::SportUp::NONE) {
    // Live games: the read that comes when Switch every runs out, not the
    // one after it (rotate_wait_ms). The same on_fav and held as start_job_.
    // No switch comes while a sport has the screen (turn_since).
    bool on_fav = this->take_over_() && this->live_fav_ >= 0;
    bool held = on_fav && this->prefs4_.collide == 0;
    ms = ::espn::rotate_wait_ms(ms, millis() - this->live_started_ms_, this->rotate_switch_ms_(held, on_fav), held,
                                on_fav, this->best_game());
  }
  return ms;
}

void GamedayComponent::upcoming_ended_(bool stopped, uint32_t now) {
  if (this->upcoming_due_.ended(stopped, now, random_uint32()))
    ESP_LOGW(TAG, "Upcoming: the read ran out of time, next try in %us",
             (unsigned) (this->upcoming_due_.wait_ms / 1000));
  else if (stopped)
    ESP_LOGW(TAG, "Upcoming: the read ran out of time %u times, waiting for the next schedule read",
             (unsigned) ::espn::kUpcomingTries);
}

uint32_t GamedayComponent::board_wait_() const {
  const uint32_t ms = this->interval_for_phase_();
  // Live games on a live game reads no list (start_job_), so one left due
  // must not hurry the game's reads.
  if (this->live_mode_() && !this->live_fallback_)
    return ms;
  const uint32_t now = millis();
  return std::min(this->upcoming_due_.next_in(now, ms), this->last_live_in_(now));
}

uint32_t GamedayComponent::last_live_in_(uint32_t now) const {
  // Every two minutes a scan is as good as a look, and while the board's card
  // is that same game its own polls are.
  if (!this->live_mode_() || !this->live_none_ || this->standby_ || this->live_rescan_ms_ <= NO_LIVE_RESCAN ||
      (this->live_fallback_ && this->game_.valid && this->game_.event_id == this->rot_.last.game.event_id))
    return UINT32_MAX;
  return this->rot_.last.due_in(now);
}

void GamedayComponent::apply_last_live_(uint32_t now) {
  Job &j = this->job_;
  if (j.game_ok && j.game.state == GameState::IN) {
    ESP_LOGI(TAG, "ESPN has game %s live again: scanning", j.schedule.event_id.c_str());
    this->live_started_ms_ = 0;  // the scan puts it up, as at any start
    this->schedule_next_(0);
    return;
  }
  if (j.game_ok)
    this->rot_.last.read(j.game);
  if (j.throttled) {
    this->schedule_next_(this->back_off_());
    return;
  }
  // What the board was waiting for before this look, no sooner and no later.
  uint32_t wait = 0;
  if (this->live_fallback_) {
    const uint32_t card = this->interval_for_phase_();
    const uint32_t age = now - this->game_read_ms_;
    wait = std::min(age >= card ? 0 : card - age, this->last_live_in_(now));
  }
  this->schedule_next_(wait);
}

int GamedayComponent::live_switch_s_() const {
  return ::espn::games_switch_s(this->turn_s_(), this->games_spots_() > 1 && this->sport_.games.live.size() > 1);
}

uint32_t GamedayComponent::rotate_switch_ms_(bool held, bool on_fav) const {
  uint32_t sw = (uint32_t) this->live_switch_s_() * 1000u;
  if (!::espn::rotate_on_timer(held, on_fav, this->best_game()))
    return sw;
  return sw - ::espn::rotate_lead_ms(this->live_turn_since_(millis()) + sw, this->rot_.list_ms, this->rotate_s(),
                                     this->rot_.list_gen == this->generation_, this->rot_.scan_ms);
}

void GamedayComponent::rotate_keep_back_(int fav) {
  RotateState &r = this->rot_;
  r.back = this->game_.valid;
  if (!r.back) {
    ::espn::reset_in_place(r.back_game);
    return;
  }
  std::swap(r.back_game, this->game_);
  r.back_gen = this->generation_;
  r.back_schedule = this->schedule_;
  r.back_away_id = this->live_away_id_;
  r.back_away_rank = this->live_away_rank_;
  r.back_home_rank = this->live_home_rank_;
  r.back_fav = fav;
}

bool GamedayComponent::rotate_put_back_() {
  RotateState &r = this->rot_;
  if (!r.back || r.back_gen != this->generation_ || !this->live_mode_()) {
    this->rotate_drop_back_();
    return false;
  }
  std::swap(this->game_, r.back_game);
  this->schedule_ = r.back_schedule;
  this->live_away_id_ = r.back_away_id;
  this->live_away_rank_ = r.back_away_rank;
  this->live_home_rank_ = r.back_home_rank;
  this->live_fav_ = r.back_fav;
  ESP_LOGI(TAG, "Switch every: the new game's first read failed, back on %s vs %s", this->game_.team_abbr.c_str(),
           this->game_.opp_abbr.c_str());
  this->rotate_drop_back_();
  return true;
}

void GamedayComponent::rotate_drop_back_() {
  if (!this->rot_.back)
    return;
  this->rot_.back = false;
  ::espn::reset_in_place(this->rot_.back_game);
}

uint32_t GamedayComponent::linger_ms_() const {
  const ::espn::Team *t = this->fallback_team_();
  League league = t != nullptr ? t->league : League::NFL;
  if (this->live_mode_() && this->schedule_.valid)
    league = (League) this->schedule_.league;
  const ::espn::LeagueInfo *info = ::espn::league_info(league);
  // The team endpoint named this final again after the last linger and the
  // look-ahead found nothing or failed: back off (run_job_, apply_job_).
  if (this->linger_backoff_ms_ != 0 && !this->lingered_event_.empty() &&
      this->game_.event_id == this->lingered_event_ && this->needs_lookahead_(league))
    return this->linger_backoff_ms_;
  return (uint32_t) (info != nullptr ? info->linger_min : 30) * MINUTE;
}

// Main loop: decide what this cycle needs and hand it to the worker task.
void GamedayComponent::start_job_() {
  uint32_t now = millis();
  Job &j = this->job_;
  ::espn::reset_in_place(j);
  j.generation = this->generation_;
  j.team = this->live_mode_() ? this->live_team_() : this->fallback_team_();
  j.mode = this->effective_mode_();
  j.our_id = this->orient_id_();
  j.recap_now = (int64_t) this->time_->timestamp_now();
  j.scan_leagues = ::espn::scan_order(this->scan_leagues_(), this->scan_live_leagues_);
  j.top25 = this->every_league_();
  j.tourney = this->sport_list_() != 0 ? this->prefs_tourney_.tourney : 0;
  this->recap_follow_list_();
  if (this->scan_rest_.stage != 0 && (this->scan_rest_.generation != this->generation_ || !this->live_mode_()))
    ::espn::reset_in_place(this->scan_rest_);  // the board follows something else now
  // This game's leaders at halftime and the final (game_leaders.h): one
  // summary read for the board's game, ahead of whatever the mode reads next,
  // except a favorite just added and not read yet (leaders_wait).
  bool unread = false;
  for (const auto &e : this->fav_)
    unread = unread || (this->favorites_mode_() && e.fetched_ms == 0);
  if (this->leaders_due_() && !::espn::leaders_wait(now, this->board_first_ms_, unread) && this->leaders_fit_(now)) {
    j.need_leaders = true;
    j.leaders_league = (uint8_t) this->board_league_();
    j.leaders_sport = this->game_.sport;
    j.leaders_event = this->game_.event_id;
    j.leaders_our_id = this->game_.team_id;
    j.leaders_stage = ::espn::leaders_stage(this->game_);
    this->leaders_.start(j.leaders_event, j.leaders_stage, j.leaders_our_id, now);
    this->start_worker_();
    return;
  }
  if (this->favorites_mode_()) {
    this->start_fav_job_(now);
    return;
  }
  // Every read below may put another game on the board: a scan, Team up's
  // pick, the team's season or its next cup.
  if (this->final_up()) {
    this->schedule_next_(FINAL_TICK);
    return;
  }
  // Favorites take over: a scan when a favorite's game is due to start.
  bool take_due = false;
  if (this->take_over_()) {
    j.fav_watch = this->fav_refs_();
    take_due = this->take_scan_at_ != 0 && (int64_t) this->time_->timestamp_now() >= this->take_scan_at_;
  }
  // The final waiting out the owner's delay goes up first (tv_delay.h).
  const bool final_waits = this->tv_.hold.final_waits(this->game_);
  take_due = take_due && !final_waits;
  j.sport_lg = this->sport_list_();
  if (j.team == nullptr && !this->live_mode_()) {
    this->schedule_next_(SCHEDULE_INTERVAL);
    return;
  }
  if (this->start_scan_rest_(j))
    return;
  // After a restart, Live games reads the game it followed before first
  // (startup.h, LiveCache), the way a scan's pick is read: the first read
  // says whether it is still on (apply_job_).
  if (this->live_mode_() && !this->live_cache_tried_ && !this->schedule_.valid && this->clock_set_()) {
    this->live_cache_tried_ = true;
    Schedule s;
    uint32_t away = 0;
    bool listed = false;
    if (::espn::live_cache_load(this->live_saved_, (int64_t) this->time_->timestamp_now(), s, away))
      for (League l : this->live_leagues_())
        listed = listed || (uint8_t) l == s.league;
    if (listed) {
      ESP_LOGI(TAG, "Live games: reading game %s first, the one it followed before the restart", s.event_id.c_str());
      this->schedule_ = s;
      this->schedule_fetched_ms_ = now == 0 ? 1 : now;
      this->live_away_id_ = away;
      this->live_fav_ = -1;
      this->live_none_ = false;
      this->live_fallback_ = false;
      this->recap_on_ = false;
      this->live_started_ms_ = now == 0 ? 1 : now;
      this->live_restored_ = true;
      // The read names its side from live_away_id_, taken above before it
      // was set: without the side the game doesn't parse.
      j.our_id = this->orient_id_();
    }
  }
  if (this->team_repick_(j, now)) {
    this->start_worker_();
    return;
  }
  if (!this->force_schedule_ && !take_due && this->last_live_in_(now) == 0 &&
      !::espn::live_rescan_due(now, this->live_started_ms_, this->live_rescan_ms_, false)) {
    this->rot_.last.look_ms = now;
    j.last_live = true;
    j.schedule = this->rot_.last.game;
    j.our_id = this->rot_.last.our_id;
    this->start_worker_();
    return;
  }
  if (this->live_mode_() && this->recap_on_) {
    // The finals rotation is up: rescan for a live game when the wait is
    // over, and in between read the days it still needs one by one.
    if (this->force_schedule_) {
      this->force_schedule_ = false;  // Refresh Now: scan now
      this->live_started_ms_ = 0;
    }
    const bool rescan_due = ::espn::live_rescan_due(now, this->live_started_ms_, this->live_rescan_ms_, take_due);
    const ::espn::RecapRead next = ::espn::recap_next_read(
        rescan_due, [&] { return this->recap_job_(j, (int64_t) this->time_->timestamp_now()); });
    if (next == ::espn::RecapRead::kDay) {
      this->start_worker_();
      return;
    }
    if (next == ::espn::RecapRead::kWait) {
      this->schedule_next_(
          std::min(this->live_rescan_ms_ - (now - this->live_started_ms_), this->last_live_in_(now)));
      return;
    }
    j.need_scan = true;
    j.scan_early = ::espn::finals_may_show_early(this->team_splits_());  // the finals are up, not a game
    j.want_finals = true;
    this->start_worker_();
    return;
  }
  if (this->live_mode_()) {
    // Inside the fallback live_started_ms_ times the rescan instead of the
    // rotate: the board is on the owner's own team until a game kicks off.
    bool rescan_due = ::espn::live_rescan_due(now, this->live_started_ms_, this->live_rescan_ms_, take_due);
    if (!this->live_fallback_ || rescan_due) {
      if (this->live_fallback_) {
        j.need_scan = true;
        // Stamped here, so a scan that finds nothing live again starts the
        // next wait. A failed scan clears it (apply_job_) and retries on the
        // back-off.
        this->live_started_ms_ = now == 0 ? 1 : now;
      } else {
        // Picking the best game: only at a break in this one, never in the
        // middle of a drive, and one look per break.
        // A favorite's game that took the board holds it with Stick: only a
        // slow look, for a higher favorite with no kickoff time to scan at.
        // A favorite higher in the list starting later comes in on its
        // kickoff scan (take_due). Alternate keeps Favorite teams' plain
        // timer, so it doesn't wait for a break (rotate_due, best_game.h).
        bool on_fav = this->take_over_() && this->live_fav_ >= 0;
        bool held = on_fav && this->prefs4_.collide == 0;
        bool brk = ::espn::pick_break(this->game_);
        if (!brk)
          this->break_looked_ = false;  // play is on again: the next break gets its look
        // Nobody sees a move to another game while it is away, so the board
        // keeps the one it follows until it is back (back_on_board_).
        // A switch that will read every league starts early by the time the
        // last one took (rotate_lead_ms), so its board lands on time.
        uint32_t switch_ms = this->rotate_switch_ms_(held, on_fav);
        bool early = switch_ms < (uint32_t) this->live_switch_s_() * 1000u;
        bool rotate = this->away_ms_ == 0 && this->live_started_ms_ != 0 &&
                      ::espn::rotate_due(now - this->live_turn_since_(now), switch_ms, held, on_fav,
                                         this->best_game(), brk, this->break_looked_);
        bool ended = this->game_.valid && this->game_.state != GameState::IN;
        if (final_waits) {
          // Its scan wouldn't find this game any more, and would take the
          // board from it before the final and its celebration were up.
          rotate = false;
          this->live_started_ms_ = now == 0 ? 1 : now;
        }
        // Switch every under a minute: move to another game the last scan
        // found and read only that one. Reading every league takes longer
        // than the switch (best_game.h rotate_list_fresh). Pick the best game
        // still reads them all, at its break. An early start reads them all.
        // Not while reads fail: a full scan that fails keeps the game up.
        bool listed = rotate && !early && !ended && !take_due && !this->live_none_ && this->schedule_.valid &&
                      this->fail_run_.streak == 0 && (on_fav || !this->best_game()) &&
                      ::espn::rotate_list_fresh(now, this->rot_.list_ms, this->rotate_s(),
                                                this->rot_.list_gen == this->generation_);
        j.scan_cached = listed && this->rot_.list.size() >= 2;
        if (listed && !j.scan_cached) {
          // Nothing else was on at that scan: stay, and look again at the
          // next switch, which reads the leagues once the list is a minute old.
          rotate = false;
          this->live_started_ms_ = now == 0 ? 1 : now;
        }
        // ESPN stopped serving this game: its last read says live for good, so
        // it never ends and Pick the best game never sees a break in it.
        const bool gone = !this->gone_event_.empty() && this->gone_event_ == this->schedule_.event_id;
        const bool lost = ::espn::scan_for_gone_game(this->force_schedule_, gone, this->misses_);
        if (lost)
          this->force_schedule_ = false;
        j.scan_lost = lost;
        j.need_scan = !this->schedule_.valid || rotate || ended || this->live_none_ || take_due || lost;
        j.rotate = rotate;
        // A switch that reads every league: timed for the next one's lead.
        this->rot_.scan_start_ms = rotate && !j.scan_cached ? (now == 0 ? 1 : now) : 0;
        if (j.scan_cached) {
          ESP_LOGD(TAG, "Switch every %d s: another of the %u games from the scan %u s ago", this->rotate_s(),
                   (unsigned) this->rot_.list.size(), (unsigned) ((now - this->rot_.list_ms) / 1000));
          j.scan_leagues.clear();
          j.live = this->rot_.list;
        }
        // Two or four games on the screen, picked from an old list or none.
        SportPick::Games &games = this->sport_.games;
        if (!j.need_scan && this->game_.valid && this->fail_run_.streak == 0 && this->games_spots_() > 1 &&
            this->sport_board_() && ::espn::games_look_due(now, games.live_ms, games.look_ms, games.own_first)) {
          games.look_ms = now == 0 ? 1 : now;
          j.scan_look = true;
          j.need_scan = true;
        }
        if (!j.need_scan)
          games.own_first = false;  // this job is the board's own read
      }
      // Dark, nobody is waiting for the first game: the whole scan says
      // whether the owner's is on (dark_scan_shows_team).
      j.scan_early = j.need_scan && !j.scan_look && !this->standby_ &&
                     ::espn::scan_may_show_early(this->schedule_.valid, this->live_none_);
      // With no team, nothing live means the finals rotation: the scan keeps
      // today's finals for it, and for a panel every live game is taken from
      // (Team up). A switch from the kept list read no finals.
      j.want_finals = (j.team == nullptr || this->team_splits_()) && !j.scan_cached && !j.scan_look;
      j.schedule = this->schedule_;
      this->start_worker_();
      return;
    }
    // In the fallback with the rescan not due: fall through to the one-team
    // path below, so the card is fetched and polled by that code and not by
    // a copy of it.
  }
  if (!this->schedule_.valid && !this->team_cache_tried_) {
    this->team_cache_tried_ = true;
    if (this->load_team_cache_(j.team)) {
      this->schedule_fetched_ms_ = now == 0 ? 1 : now;
      this->cache_unconfirmed_ = true;
      // Behind the game: the season download in front of the scoreboard is
      // what the cache is here to skip.
      this->upcoming_due_.ask(true);
    }
  }
  j.need_schedule = ::espn::schedule_due(this->schedule_.valid, this->force_schedule_, now,
                                         this->schedule_fetched_ms_, SCHEDULE_INTERVAL);
  // Soccer: after each league read, one cup's team read per cycle.
  if (this->comp_next_ > 0 && this->comp_next_ < (int) this->comps_.size() && !j.need_schedule) {
    j.comp = this->comp_next_;
    j.comps = this->comps_;
    j.schedule = this->schedule_;
    j.need_game = this->game_.event_id.empty() || this->game_.event_id != this->schedule_.event_id;
    j.done_event = this->done_event_;
    this->start_worker_();
    return;
  }
  // The season schedule is ~200KB; it is fetched on a cycle of its own right
  // after the board has its game, never in front of it.
  if (!j.need_schedule && this->schedule_.valid &&
      this->upcoming_due_.ready(now, !this->schedule_.event_id.empty())) {
    j.need_upcoming = true;
    j.schedule = this->schedule_;
    this->start_worker_();
    return;
  }
  if (this->post_since_ms_ != 0 && (now - this->post_since_ms_) >= this->linger_ms_()) {
    // Game is over and lingered: look for the next one. Re-reading the team
    // endpoint is not enough on its own, because it can keep pointing at a
    // game that finished hours ago. The season schedule lists only games that
    // have not started, so prefer it when it has one.
    int64_t tnow = (int64_t) this->time_->timestamp_now();
    const ::espn::Upcoming *next = nullptr;
    for (const auto &u : this->upcoming_) {
      if (u.kickoff_epoch > tnow && u.event_id != this->game_.event_id) {
        next = &u;
        break;
      }
    }
    ::espn::reset_in_place(this->prev_);
    this->done_event_ = this->game_.event_id;
    this->lingered_event_ = this->game_.event_id;
    ::espn::reset_in_place(this->game_);
    this->post_since_ms_ = 0;
    if (next != nullptr) {
      ESP_LOGI(TAG, "Game is over: taking event %s from the season schedule", next->event_id.c_str());
      // group, colors and the record are team properties from the team
      // endpoint and stay valid; only the event moves.
      this->schedule_.event_id = next->event_id;
      this->schedule_.kickoff_epoch = next->kickoff_epoch;
      this->schedule_.time_tbd = next->time_tbd;
      this->schedule_.comp_slug = nullptr;  // the list is the league's own
      if (!this->comps_.empty()) {
        // A cup game can come before the league's next fixture.
        this->comps_[0] = this->schedule_;
        int pick = ::espn::pick_schedule(this->comps_, tnow, this->done_event_);
        if (pick > 0) {
          this->schedule_ = this->comps_[pick];
          ESP_LOGI(TAG, "A cup game is first: event %s in %s", this->schedule_.event_id.c_str(),
                   this->schedule_.comp_slug);
        }
      }
      this->schedule_fetched_ms_ = now == 0 ? 1 : now;
      this->upcoming_due_.ask();  // the list just lost an entry: refresh it
    } else {
      j.need_schedule = true;  // no list yet: a fresh boot or the end of a season
    }
  }
  if (::espn::team_step(this->schedule_, j.need_schedule) == ::espn::TeamStep::WAIT) {
    this->schedule_next_(this->board_wait_());
    return;
  }
  j.schedule = this->schedule_;
  size_t cups = ::espn::league_cup_count(j.team->league);
  if (j.need_schedule && cups > 0) {
    j.comps = this->comps_;
    j.comps.resize(cups + 1);
  }
  if (j.need_schedule) {
    j.done_event = this->done_event_;
    // A routine six-hour read must not cut a lingering final short.
    j.no_lookahead = this->post_since_ms_ != 0;
  }
  this->start_worker_();
}

void GamedayComponent::start_worker_() {
  this->job_moot_ = false;
  this->job_.take_asks = this->take_asks_;
  // Only a live game is read again within KEPT_CONN_IDLE_MS (IN_INTERVAL,
  // and Switch every under it). A connection kept after any other job sat
  // beside the boot's logo and firmware reads for nothing: least free
  // internal heap since boot 128.0 to 123.5 KiB on 500ebc (memory_ab, 12/16).
  this->job_.keep_conn = this->game_.state == GameState::IN;
  this->job_done_ = false;
  this->busy_ = true;
  this->busy_since_ms_ = millis() == 0 ? 1 : millis();
  this->deadline_ms_ = this->job_deadline_ms_();
  const uint32_t read_limit = ::espn::read_limit_ms(this->deadline_ms_);
  // A fetch task waiting for its next job takes this one (fetch_slots_).
  for (auto &s : this->fetch_slots_) {
    if (s.task.is_created() && s.idle.load()) {
      s.since_ms = this->busy_since_ms_;
      s.limit_ms = read_limit;
      s.abort = false;
      s.idle = false;
      xTaskNotifyGive(s.task.get_handle());
      return;
    }
  }
  // None is free: start one, which runs this job at once. TLS plus a nested
  // JSON parse needs a roomy stack; 16KB has headroom.
  for (auto &s : this->fetch_slots_) {
    if (s.task.is_created())
      continue;
    s.owner = this;
    s.since_ms = this->busy_since_ms_;
    s.limit_ms = read_limit;
    s.abort = false;
    s.idle = false;
    if (s.task.create(&GamedayComponent::worker_, "gameday_fetch", 16384, &s, 1, true))
      return;
    ESP_LOGW(TAG, "Could not start the fetch task (largest free PSRAM block %u bytes)",
             (unsigned) heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM));
    this->busy_ = false;
    this->fav_read_lost_();
    this->schedule_next_(RETRY_INTERVAL);
    return;
  }
  ESP_LOGW(TAG, "Could not start a fetch task: the %u jobs given up on are still running", (unsigned) kFetchSlots);
  this->busy_ = false;
  this->fav_read_lost_();
  this->schedule_next_(RETRY_INTERVAL);
}

EspnConn *GamedayComponent::kept_conn_() {
  const FetchSlot *s = this->my_slot_();
  return s != nullptr ? s->conn : nullptr;
}

const GamedayComponent::FetchSlot *GamedayComponent::my_slot_() {
  TaskHandle_t me = xTaskGetCurrentTaskHandle();
  for (auto &s : this->fetch_slots_)
    if (s.task.is_created() && s.task.get_handle() == me)
      return &s;
  return nullptr;
}

void GamedayComponent::bound_read_(::espn::ReadPace &pace) {
  const FetchSlot *s = this->my_slot_();
  if (s == nullptr)
    return;
  pace.set_limit(s->since_ms, s->limit_ms);
  pace.add_abort(&s->abort);
}

::espn::ReadStop GamedayComponent::read_stop_() {
  ::espn::ReadStop stop;
  const FetchSlot *s = this->my_slot_();
  if (s != nullptr) {
    stop.since_ms = &s->since_ms;
    stop.limit_ms = &s->limit_ms;
    stop.abort = &s->abort;
  }
  return stop;
}

bool GamedayComponent::read_time_up_() { return this->read_stop_().up(millis()); }

bool GamedayComponent::written_off_running_() const {
  for (const auto &s : this->fetch_slots_)
    if (s.task.is_created() && !s.idle.load())
      return true;
  return false;
}

// A Live games scan reads one scoreboard per league, so past two leagues it
// gets the same allowance per request (60 s) as the rest.
uint32_t GamedayComponent::job_deadline_ms_() {
  uint32_t deadline = WORKER_DEADLINE;
  const int64_t now = (int64_t) this->time_->timestamp_now();
  if (this->job_.need_scan) {
    uint32_t reads = 0;  // a league with late starts reads two days (fetch_late_starts_)
    for (League l : this->job_.scan_leagues)
      reads += ::espn::late_start_day(l, now) != 0 ? 2 : 1;
    if (reads > 2)
      deadline = WORKER_DEADLINE / 2 * reads;
  }
  // A team read can add the look-ahead's day reads, and any other team or
  // cup read today's scoreboard (run_job_).
  const ::espn::Team *team = this->job_.team;
  if (this->job_.need_schedule && team != nullptr && this->needs_lookahead_(team->league))
    deadline = WORKER_DEADLINE / 2 * (2 + LOOKAHEAD_DAYS);
  else if ((this->job_.need_schedule || this->job_.comp > 0) && team != nullptr)
    deadline = WORKER_DEADLINE / 2 * (::espn::late_start_day(team->league, now) != 0 ? 4 : 3);
  // An F1 round reads the order, the status and each picked driver.
  if (this->job_.need_f1 == 2)
    deadline = WORKER_DEADLINE / 2 * (2 + this->job_.f1_nids);
  // A UFC round reads the card, the last bout's result, the bout and, on
  // fight day, both fighters.
  if (this->job_.need_ufc)
    deadline = WORKER_DEADLINE / 2 * 5;
  return deadline;
}

void GamedayComponent::worker_(void *arg) {
  auto *slot = static_cast<FetchSlot *>(arg);
  GamedayComponent *self = slot->owner;
  // This task's kept connection: on its stack (PSRAM), for as long as the
  // task runs, which is for good.
  EspnConn conn;
  slot->conn = &conn;
  while (true) {
    uint32_t mine = self->worker_seq_;
    const bool keep = self->job_.keep_conn;
    self->run_job_();
    if (!keep)
      conn.close();
    // The least stack a fetch task has left untouched, for /gameday/heap.
    uint32_t left = uxTaskGetStackHighWaterMark(nullptr);
    uint32_t low = self->fetch_stack_low_.load();
    while (left < low && !self->fetch_stack_low_.compare_exchange_weak(low, left)) {
    }
    // Free for the next job before the loop hears this one is done, so the
    // loop never starts a second task for a job this one could take. The
    // loop only reuses it once job_done_ is set, or once it has given up
    // on this job, and a notification sent early is kept for the take below.
    slot->idle = true;
    // A worker the loop gave up on must not hand back a result: the Job it
    // was writing into belongs to a later cycle by now.
    if (self->worker_seq_ == mine)
      self->job_done_ = true;
    // The next job within KEPT_CONN_IDLE_MS reads on a connection kept for
    // a live game. A wait that ends with none, or a wake while still idle (a poke from
    // drop_kept_conns_: start_worker_ clears idle before it wakes the task
    // for a job), closes it, and the task waits on.
    while (true) {
      uint32_t woke = ulTaskNotifyTake(pdTRUE, conn.is_open() ? pdMS_TO_TICKS(KEPT_CONN_IDLE_MS) : portMAX_DELAY);
      if (woke != 0 && !slot->idle.load())
        break;
      conn.close();
    }
  }
}

// Main loop: each idle fetch task closes its kept connection now, not at
// KEPT_CONN_IDLE_MS, before a firmware check or install opens a connection
// of its own. The boot's first check is timed for after the boot's reads
// (update_check_due), and an ESPN connection held open beside it took the
// least free internal heap since boot 4 to 12 KiB lower on a Waveshare
// panel (61d448, 12/15). A task in the middle of a job keeps its connection.
void GamedayComponent::drop_kept_conns_() {
  for (auto &s : this->fetch_slots_)
    if (s.task.is_created() && s.idle.load())
      xTaskNotifyGive(s.task.get_handle());
}

// A scan that stopped at its first game (live_scan.h) left the leagues it
// hasn't read in the job. Keep them and what it read so far: the next job
// reads the game just picked, so the board has it, and the one after reads
// the rest. Called after every job, so the rest starts as soon as the
// game's read is in, not at that game's next poll.
void GamedayComponent::keep_scan_rest_() {
  Job &j = this->job_;
  ScanRest &r = this->scan_rest_;
  if (j.need_scan && !j.scan_rest.empty() && j.generation == this->generation_ && this->schedule_.valid) {
    ::espn::reset_in_place(r);
    r.stage = 1;
    r.generation = j.generation;
    r.leagues.swap(j.scan_rest);
    r.live.swap(j.live);
    r.finals.swap(j.finals);
    r.pending.swap(j.pending);
    r.scan_read = j.scan_read;
    r.recap_now = j.recap_now;
    r.next_kickoff = j.next_kickoff;
    r.fav_kickoff = j.fav_kickoff;
    r.fav_kick_league = j.fav_kick_league;
    r.scan_ok = j.scan_ok;
    r.want_finals = j.want_finals;
  }
  if (r.stage != 0)
    this->schedule_next_(0);
}

bool GamedayComponent::start_scan_rest_(Job &j) {
  ScanRest &r = this->scan_rest_;
  if (r.stage == 0)
    return false;
  if (r.stage == 1 && this->schedule_.valid) {
    r.stage = 2;
    j.schedule = this->schedule_;  // the game the scan just picked: one read and it is on the board
    this->start_worker_();
    return true;
  }
  j.need_scan = true;
  j.scan_cont = true;
  j.scan_leagues.swap(r.leagues);
  j.live.swap(r.live);
  j.finals.swap(r.finals);
  j.pending.swap(r.pending);
  j.scan_read = r.scan_read;
  j.recap_now = r.recap_now;
  j.next_kickoff = r.next_kickoff;
  j.fav_kickoff = r.fav_kickoff;
  j.fav_kick_league = r.fav_kick_league;
  j.scan_ok = r.scan_ok;
  j.want_finals = r.want_finals;
  ::espn::reset_in_place(r);
  this->start_worker_();
  return true;
}

// Worker task: network and parsing only, no display or entity access.
void GamedayComponent::run_job_() {
  Job &j = this->job_;
  if (j.need_msg) {
    this->run_msg_job_();
    return;
  }
  if (j.need_top25) {
    this->run_top25_job_();
    return;
  }
  if (j.need_strip) {
    this->run_strip_job_();
    return;
  }
  if (j.need_catchup) {
    this->run_catchup_job_();
    return;
  }
  if (j.need_golf) {
    this->run_golf_job_();
    return;
  }
  if (j.need_news) {
    this->run_news_job_();
    return;
  }
  if (j.need_season) {
    this->run_season_job_();
    return;
  }
  if (j.need_champ) {
    this->run_champ_job_();
    return;
  }
  if (j.need_wx != 0) {
    this->run_wx_job_();
    return;
  }
  if (j.need_area) {
    this->run_area_job_();
    return;
  }
  if (j.need_fl != 0) {
    this->run_fl_job_();
    return;
  }
  if (j.need_f1 != 0) {
    this->run_f1_job_();
    return;
  }
  if (j.need_ufc) {
    this->run_ufc_job_();
    return;
  }
  if (j.need_games) {
    this->run_games_job_();
    return;
  }
  if (j.need_clock) {
    // Any status will do, a 404 or a 503 carries the date just the same.
    std::vector<http_request::Header> headers = {{"User-Agent", USER_AGENT}};
    this->espn_requests_++;
    ::espn::ClockRead clock_read;
    auto container = this->http_->get(HTTP_CLOCK_URL, headers, {"date"});
    if (container == nullptr) {
      ESP_LOGW(TAG, "Request failed: %s", HTTP_CLOCK_URL);
      return;
    }
    j.clock_got_ms = millis();
    if (container->status_code > 0)
      j.clock_epoch = ::espn::parse_http_date(container->get_response_header("date"));
    container->end();
    return;
  }
  if (j.need_leaders) {
    j.leaders_ok = this->fetch_leaders_(j);
    return;
  }
  if (j.need_recap) {
    // One day's scoreboard: its finals going back, its first kickoff and that
    // game's matchup going forward. The live list is always empty for a day
    // that is not today.
    ::espn::LiveList live;
    const std::vector<uint32_t> watch = ::espn::watched_ids(j.fav_watch, j.recap_league);
    j.recap_ok = this->fetch_live_games_((League) j.recap_league, live, j.next_kickoff,
                                         j.recap_forward ? nullptr : &j.finals,
                                         j.recap_forward ? &j.pending : nullptr, ::espn::espn_day_epoch(j.recap_day),
                                         j.top25, watch.empty() ? nullptr : &watch);
    return;
  }
  if (j.need_scan) {
    ::espn::FinalList *finals = j.want_finals ? &j.finals : nullptr;
    ::espn::PendingList *pending = j.want_finals ? &j.pending : nullptr;
    if (!j.scan_cont)
      j.scan_ok = true;  // the rest of a scan carries on from what the first part read
    for (size_t li = 0; li < j.scan_leagues.size(); li++) {
      League l = j.scan_leagues[li];
      // The owner changed what the board follows (a mode, a team, the
      // favorites): the main loop throws this scan away, so stop at the next
      // league instead of reading the rest first. Nine leagues take about
      // 9 s, and the new pick used to wait behind every one of them.
      if (this->job_moot_) {
        ESP_LOGD(TAG, "Scan stopped at %s: the board follows something else now", ::espn::league_key(l));
        return;
      }
      // Favorites take over: this league's favorites, for their next kickoff.
      const std::vector<uint32_t> watch = ::espn::watched_ids(j.fav_watch, (uint8_t) l);
      const int64_t fav_kick_was = j.fav_kickoff;
      const bool read_ok =
          this->fetch_live_games_(l, j.live, j.next_kickoff, finals, pending, 0, j.top25,
                                  watch.empty() ? nullptr : &watch, &j.fav_kickoff) &&
          this->fetch_late_starts_(l, j.live, j.top25, watch, j.fav_kickoff);
      j.scan_ok = read_ok && j.scan_ok;
      if (j.fav_kickoff != fav_kick_was)
        j.fav_kick_league = (uint8_t) l;
      // Last: the league's first read may have answered and its second
      // (fetch_late_starts_) not.
      if (::espn::scan_stops(read_ok, this->espn_status_.job())) {
        ESP_LOGW(TAG, "Scan stopped at %s: no answer, so the %u leagues after it would wait out the timeout too",
                 ::espn::league_key(l), (unsigned) (j.scan_leagues.size() - li - 1));
        return;
      }
      // The board has no game on it and this league has one: hand it over
      // now, and read the leagues left in a job of their own.
      if (::espn::scan_show_now(j.scan_early, j.live.size(), j.scan_leagues.size() - li - 1) && !this->job_moot_) {
        j.scan_rest.assign(j.scan_leagues.begin() + li + 1, j.scan_leagues.end());
        break;
      }
    }
    return;  // the main loop picks a game, then the next cycle polls it
  }
  if (j.need_upcoming) {
    j.upcoming_ok = this->fetch_upcoming_(j.team, j.upcoming);  // sets upcoming_stopped
    return;
  }
  if (j.comp > 0) {
    this->run_cup_job_();
    return;
  }
  if (j.need_schedule) {
    Schedule s;
    j.schedule_ok = this->fetch_schedule_(j.team, s);
    if (!j.schedule_ok)
      return;
    j.schedule = s;
    ::espn::adopt_league(j.schedule, j.team->league);
    // ESPN can also still call a game live that the panel saw finish.
    bool known_over = !j.done_event.empty() && j.schedule.event_id == j.done_event;
    if ((j.schedule.next_final || known_over) && !j.no_lookahead && this->needs_lookahead_(j.team->league)) {
      // ESPN's team endpoint keeps naming a finished game until the next one
      // is near (the previous night's finals were still named at 11 AM
      // Eastern on 2026-10-08). Without a season list, read the next days'
      // scoreboards for this team's next game. A failed read ends the search
      // so a later day's game is never taken over an unread earlier one.
      int64_t now = (int64_t) this->time_->timestamp_now();
      j.lookahead = 2;
      for (int d = 0; d < LOOKAHEAD_DAYS; d++) {
        if (this->job_moot_)
          return;  // thrown away by the main loop, like the scan above
        Schedule next;
        int found = this->fetch_team_day_(j.team, j.schedule.group, now + (int64_t) d * 86400, j.done_event, next);
        if (found < 0) {
          j.lookahead = -1;
          break;
        }
        if (found > 0) {
          ESP_LOGI(TAG, "Next game for %s: event %s", j.team->abbr, next.event_id.c_str());
          j.schedule.event_id = next.event_id;
          j.schedule.kickoff_epoch = next.kickoff_epoch;
          j.schedule.time_tbd = next.time_tbd;
          j.schedule.next_final = false;
          j.schedule.opp_id = next.opp_id;
          j.schedule.opp_abbr = next.opp_abbr;
          j.lookahead = 1;
          break;
        }
      }
    } else if (!this->take_game_on_now_(j.team, j.schedule, j.done_event)) {
      j.schedule_ok = false;  // the board keeps the game it has, and the read is tried again
      return;
    }
    if (!j.comps.empty()) {
      // Soccer: the cup reads from the last sweep still count.
      j.comps[0] = j.schedule;
      int pick = ::espn::pick_schedule(j.comps, (int64_t) this->time_->timestamp_now(), j.done_event);
      if (pick > 0)
        j.schedule = j.comps[pick];
    }
    if (j.schedule.event_id.empty()) {
      j.no_event = true;
      return;
    }
    if (this->job_moot_)
      return;  // the main loop drops it: skip the game read and the logos
    // Both logos download while the scoreboard read below runs, so the
    // board usually has them the moment it shows.
    League league = j.team->league;
    this->logos_.prefetch(::espn::team_logo_url(league, j.team->espn_id, j.team->abbr));
    if (j.schedule.opp_id != 0)
      this->logos_.prefetch(::espn::team_logo_url(league, j.schedule.opp_id, j.schedule.opp_abbr.c_str()));
  }
  j.game_ok = this->fetch_game_(j.team, j.schedule, j.game);
}

// Main loop: fold the worker's result into the component state and render.
void GamedayComponent::apply_job_() {
  Job &j = this->job_;
  const ::espn::JobKind kind = this->job_kind_();
  // A tournament's title game read final: its row goes kTourneyLinger after
  // the kickoff (tourney_tick_), whatever the board follows now.
  if (::espn::tourney_info(j.tourney) != nullptr && j.tourney_title != 0) {
    int64_t &end = this->tourney_end_[j.tourney - 1];
    if (end < j.tourney_title + ::espn::kTourneyLinger) {
      end = j.tourney_title + ::espn::kTourneyLinger;
      this->prefs_tourney_.ended[j.tourney - 1] = (uint32_t) end;  // kept through a restart
      this->pref_tourney_.save(&this->prefs_tourney_);
      ESP_LOGI(TAG, "%s: title game final, the row ends in %d h", ::espn::kTourneys[j.tourney - 1].name,
               (int) ((end - (int64_t) this->time_->timestamp_now()) / 3600));
    }
  }
  // The once-a-minute read while away (job_away_) keeps the board current,
  // but isn't a read for followed_live (wake.h): a game the owner turned the
  // panel off during doesn't light it, and the automatic update doesn't wait
  // on it (followed_game_live_). On a picked page the night schedule and the
  // wake go by the game on the board instead (owner_live_night).
  // Nor is a look at the last live game, or one for the two or four games' list
  // alone: they say nothing about the board's.
  if ((kind == ::espn::JobKind::BOARD || kind == ::espn::JobKind::FAV_TEAM) && !this->job_away_ && !j.last_live &&
      !j.scan_look) {
    this->game_read_ms_ = ::espn::ms_stamp(millis());
    // A job that read no game (a cup's team read, the season list, the
    // leaders, a day of finals, golf, a switch from the kept list) says
    // nothing about the last one that did.
    if (j.need_scan) {
      if (!j.scan_cached)
        this->game_read_failed_ = !j.scan_ok;
    } else if (j.comp > 0 ? j.polled : !(j.need_upcoming || j.need_leaders || j.need_recap || j.need_golf))
      this->game_read_failed_ = !j.game_ok && !j.no_event;
  }
  if (j.need_msg) {
    this->apply_msg_job_();  // whatever the board follows, the card is the same
    return;
  }
  if (j.need_top25) {
    this->apply_top25_job_();  // a poll is the same whatever the board follows
    return;
  }
  if (j.need_strip) {
    this->apply_strip_job_();  // a day is the same whatever the board follows
    return;
  }
  if (j.need_golf) {
    this->apply_golf_job_();  // a leaderboard is the same whatever the board follows
    return;
  }
  if (j.need_news) {
    this->apply_news_job_();  // checks its source against the panel's own
    return;
  }
  if (j.need_season) {
    this->apply_season_job_();  // kept per team, whatever the board follows
    return;
  }
  if (j.need_champ) {
    this->apply_champ_job_();  // the champion is the same whatever the board follows
    return;
  }
  if (j.need_wx != 0) {
    this->apply_wx_job_();  // a forecast is the same whatever the board follows
    return;
  }
  if (j.need_area) {
    this->apply_area_job_();
    return;
  }
  if (j.need_fl != 0) {
    this->apply_fl_job_();  // the sky is the same whatever the board follows
    return;
  }
  if (j.need_f1 != 0) {
    this->apply_f1_job_();  // the race is the same whatever the board follows
    return;
  }
  if (j.need_catchup) {
    this->apply_catchup_job_();  // checks that the board still has the game
    return;
  }
  if (j.need_games) {
    this->apply_games_job_();  // kept by game, whatever the board follows
    return;
  }
  if (j.need_ufc) {
    this->apply_ufc_job_();  // the card is the same whatever the board follows
    return;
  }
  if (j.need_clock) {
    this->apply_clock_job_();  // whatever the board follows now, it needs the clock
    return;
  }
  const bool listed = j.fav_index >= 0 && !j.need_leaders && this->fav_listed_(j.team);
  if (j.generation != this->generation_ &&
      ::espn::fav_answer_counts(true, this->job_moot_, this->favorites_mode_(), listed)) {
    // The favorites or the playlist changed while a favorite's read ran,
    // and the team is still a favorite: its card stays, so the read counts.
    ESP_LOGD(TAG, "Keeping %s's read: still a favorite", j.team->abbr);
  } else if (j.generation != this->generation_) {
    ESP_LOGD(TAG, "Discarding a fetch for the previous team");
    // A favorite's read took its stamps when it started (start_fav_job_).
    // The list was rebuilt since and kept the entry, stamps and all, so give
    // them back: the team is read again now, not after the retry wait.
    if (j.fav_index >= 0 && j.team != nullptr) {
      for (auto &e : this->fav_) {
        if (e.team != j.team)
          continue;
        e.fetched_ms = ::espn::fav_stamp_after_drop(e.fetched_ms, j.need_schedule);
        e.side_ms = ::espn::fav_stamp_after_drop(e.side_ms, j.fav_side);
      }
    }
    return;
  }
  uint32_t now = millis();
  if (j.need_leaders) {
    if (j.leaders_ok) {
      this->leaders_.done(j.leaders);
      this->emit_({});  // the page lays the card out
    } else {
      const ::espn::LeadersBook::Entry *e = this->leaders_.find(j.leaders_event);
      if (e != nullptr && e->tries >= ::espn::kLeadersTries)
        ESP_LOGW(TAG, "Game leaders at the %s: giving up after %u reads", ::espn::leaders_stage_name(j.leaders_stage),
                 (unsigned) e->tries);
    }
    this->schedule_next_(0);  // whatever the mode was about to read
    return;
  }
  if (j.fav_index >= 0) {
    this->apply_fav_job_(now);
    return;
  }
  if (j.last_live) {
    this->apply_last_live_(now);
    return;
  }
  if (j.need_recap) {
    this->apply_recap_job_();
    return;
  }
  if (j.scan_look) {
    // The list for two or four games, and nothing else: the board's own read
    // is next. One that failed is tried again after kGamesLookRetryMs.
    // ESPN asking for a wait gets it, whatever the leagues before that found.
    SportPick::Games &games = this->sport_.games;
    if (j.scan_ok)
      games.live = j.live;
    ::espn::games_look_over(j.scan_ok, now, games.live_ms, games.look_ms);
    this->schedule_next_(!j.scan_ok && j.throttled ? this->back_off_() : 0);
    return;
  }
  if (j.need_scan) {
    if (!j.scan_ok && j.live.empty()) {
      this->count_miss_();
      // The look for another game in place of one ESPN stopped serving goes
      // again after the wait: that game's own polls ask for it only once.
      if (!this->gone_event_.empty() && this->gone_event_ == this->schedule_.event_id)
        this->force_schedule_ = true;
      // Retry the scan, not the long wait.
      this->live_started_ms_ =
          ::espn::live_clock_after_failed_scan(this->live_started_ms_, this->live_fallback_, this->recap_on_);
      this->emit_({});
      this->schedule_next_(this->back_off_());
      return;
    }
    this->live_kept_ = false;  // a scan answered: the ticker can say what it found
    // A scan that stopped at its first game: the finals, the next kickoff
    // and the favorites' kickoffs wait for the leagues still to be read.
    const bool part = !j.scan_rest.empty();
    this->scan_live_leagues_ = ::espn::scan_live_after(this->scan_live_leagues_, ::espn::scan_live_leagues(j.live),
                                                       j.scan_ok && !part);
    if (j.want_finals && !part)
      this->recap_absorb_(j);
    // A switch from the kept list read nothing, so it says nothing about ESPN.
    // A look in place of a game ESPN stopped serving keeps the run of failures
    // until the game it picks reads: that one may not be served either, and
    // the next look then waits longer (gone_game_waits).
    if (!j.scan_cached && !j.scan_lost)
      this->clear_backoff_();
    // Favorites take over: when to scan for the next favorite's kickoff. The
    // pick below says again whether a favorite has the board.
    if (part || j.scan_cached) {
      // The rest of this scan is the look take-over asked for; a switch from
      // the kept list read no kickoffs, so the last scan's times stand.
    } else if (this->take_over_()) {
      int64_t tnow = (int64_t) this->time_->timestamp_now();
      int64_t at = ::espn::take_over_rescan_at(tnow, j.fav_kickoff);
      this->take_scan_at_ = j.scan_ok ? at : ::espn::take_over_rescan_keep(tnow, at, this->take_scan_at_);
      if (j.scan_ok) {
        this->take_kick_ = j.fav_kickoff;
        this->take_league_ = j.fav_kick_league;
      }
    } else {
      this->take_scan_at_ = 0;
      this->take_kick_ = 0;
      this->take_league_ = 0;
    }
    // Under a minute's Switch every, the next switches pick from this scan's
    // games until it is a minute old (rotate_list_fresh). A scan one league
    // failed in counts too: without its list, every switch would read all
    // the leagues again while ESPN is refusing one.
    if (!part && !j.scan_cached) {
      if ((this->rotate_s() < 60 || this->team_splits_()) && j.generation == this->generation_) {
        this->rot_.list = j.live;
        this->rot_.list_favs = this->take_over_() ? ::espn::live_fav_games(j.live, this->fav_refs_()) : 0;
        this->rot_.list_ms = now == 0 ? 1 : now;
        this->rot_.list_gen = j.generation;
        if (j.rotate && this->rot_.scan_start_ms != 0) {
          uint32_t took = now - this->rot_.scan_start_ms;
          this->rot_.scan_ms = took < 10000u ? took : 10000u;
          ESP_LOGD(TAG, "Switch every %d s: reading the leagues took %u ms; the next such switch starts that early",
                   this->rotate_s(), (unsigned) took);
        }
      } else {
        this->rot_.list.clear();
        this->rot_.list_ms = 0;
      }
    }
    if (!part && !j.scan_cached && j.scan_ok && j.generation == this->generation_) {
      this->sport_.games.live = j.live;
      this->sport_.games.live_ms = ::espn::ms_stamp(now);
    }
    const int had_fav = this->live_fav_;  // whose game a switch from the kept list leaves
    this->live_fav_ = -1;
    // For the night schedule: a game of the owner's on now, whichever game
    // the board picks.
    this->scan_live_sides_.clear();
    for (const auto &g : j.live) {
      this->scan_live_sides_.push_back({g.away_id, g.league});
      this->scan_live_sides_.push_back({g.home_id, g.league});
    }
    // The board's game ended since its last read, and it is a favorite's or
    // the owner's TV delay is on: its waiting scores, its final and its win go
    // up before the next game.
    if (!part && !j.scan_cached && !j.scan_lost && !this->live_fallback_ &&
        this->tv_.hold.stay_for_end(this->game_, had_fav >= 0 && !this->live_none_,
                                    std::any_of(j.live.begin(), j.live.end(), [this](const ::espn::LiveGame &g) {
                                      return g.event_id == this->game_.event_id;
                                    }))) {
      ESP_LOGI(TAG, "Not live any more: staying on %s %s for its final", this->game_.team_abbr.c_str(),
               this->game_.opp_abbr.c_str());
      this->live_fav_ = had_fav;
      this->live_started_ms_ = ::espn::ms_stamp(now);
      this->schedule_next_(0);
      return;
    }
    // Team up: without the games other panels have. After the lines above,
    // which are about the owner's games wherever they show.
    const bool extra = this->team_filter_(j.live, part);
    // Prefer a different game than the one we just showed.
    std::vector<size_t> pick;
    for (size_t i = 0; i < j.live.size(); i++)
      if (j.live[i].event_id != this->schedule_.event_id)
        pick.push_back(i);
    if (pick.empty() && !j.live.empty())
      pick.push_back(0);
    bool owner_live = false;
    for (const auto &side : this->scan_live_sides_)
      owner_live = owner_live || this->owner_team_(side.league, side.id);
    const bool dark_team = !pick.empty() && ::espn::dark_scan_shows_team(this->standby_, this->live_team_() != nullptr,
                                                                         this->board_live_(), owner_live, part);
    if (dark_team) {
      ESP_LOGI(TAG, "Screen dark: the owner's team, not the %u other game(s) on", (unsigned) j.live.size());
      pick.clear();
    }
    if (pick.empty()) {
      if (!j.scan_cached)
        this->clear_backoff_();  // no game to try after that look, so its run ends here
      // A failed scan took the retry above, so this kickoff covers every
      // league the mode reads.
      this->live_rescan_ms_ = ::espn::no_live_rescan_ms((int64_t) this->time_->timestamp_now(), j.next_kickoff,
                                                        NO_LIVE_RESCAN, NO_GAMES_RESCAN, j.recap_now);
      for (League l : this->scan_leagues_())
        this->live_rescan_ms_ =
            ::espn::wait_for_late_starts(l, (int64_t) this->time_->timestamp_now(), this->late_day_[(size_t) l],
                                         NO_LIVE_RESCAN, this->live_rescan_ms_);
      if (dark_team || extra)
        this->live_rescan_ms_ = NO_LIVE_RESCAN;  // lit again, or a game free, the live games are a scan away
      if (this->live_rescan_ms_ > NO_LIVE_RESCAN)
        ESP_LOGI(TAG, "Next scan in %u min", (unsigned) (this->live_rescan_ms_ / MINUTE));
      // An extra panel shows the finals: the owner's team may be what another
      // panel has.
      const ::espn::Team *saved = extra ? nullptr : this->live_team_();
      if (saved != nullptr) {
        this->recap_on_ = false;
        // Nothing live, but the owner has a team: show that team's card and
        // keep scanning. The mode they picked is untouched.
        bool already = this->live_fallback_;
        this->live_none_ = true;
        this->live_fallback_ = true;
        this->live_started_ms_ = now == 0 ? 1 : now;  // start the rescan clock
        this->save_live_cache_();  // nothing live to come back to
        // No freshness marking here on purpose. What is on the board in the
        // fallback is favorite #1's card, and only a poll of that card can
        // say how old it is. Marking a scan good here reset misses_ every
        // rescan, so a failing game endpoint never reached the three misses
        // the ticker warns at, and stale_s stayed near zero under a frozen
        // score. The card's own poll below marks it good when it lands.
        if (already) {
          // The card is already on the board: leave it there, and let the My
          // team path keep polling it rather than reloading it every scan.
          ESP_LOGI(TAG, "Still no live games: staying on %s", saved->abbr);
          this->rebuild_state_(&this->last_fields_);
          this->schedule_next_(0);
          return;
        }
        ESP_LOGI(TAG, "No live games right now: showing %s instead", saved->abbr);
        this->live_away_id_ = 0;  // the card is oriented around favorite #1
        // Clearing the schedule is what forces the re-read; zeroing the
        // timestamp alone would not, because the test is on schedule_.valid.
        this->schedule_ = Schedule{};
        this->schedule_fetched_ms_ = 0;
        ::espn::reset_in_place(this->game_);
        ::espn::reset_in_place(this->prev_);
        this->post_since_ms_ = 0;
        this->emit_({});
        this->schedule_next_(0);  // fetch the card now
        return;
      }
      // No team either: the finals rotation (recap.h) has the board until a
      // game kicks off. The scan clock times the next scan from here.
      bool already = this->recap_on_;
      if (!already)
        ESP_LOGI(TAG, "No live games %s: showing recent finals", extra ? "for this panel" : "right now");
      this->live_none_ = true;
      this->live_fallback_ = false;
      this->live_started_ms_ = now == 0 ? 1 : now;
      this->schedule_ = Schedule{};
      this->save_live_cache_();  // nothing live to come back to
      ::espn::reset_in_place(this->prev_);
      // The scan itself came back clean, so there is no run of failures to
      // report: clear the miss count. last_good_ms_ stays where it was,
      // because no game was polled - finals are fetched once, not polled,
      // so they have no freshness to report. Nothing polls a game in this
      // state, so clearing the count here cannot hide a failing game poll.
      this->misses_ = 0;
      this->recap_on_ = true;
      if (!already) {
        this->recap_step_ = 0;
        this->recap_step_ms_ = 0;
      }
      this->recap_rebuild_();
      this->mark_board_ready_();
      this->schedule_next_(0);  // the days the rotation still needs, or the wait
      return;
    }
    bool best = this->best_game();
    bool over = this->game_.valid && this->game_.state != GameState::IN;
    // Favorites take over: a favorite's game in progress has the board.
    std::vector<::espn::FavRef> favs;
    if (this->take_over_())
      favs = this->fav_refs_();
    // Alternate moves on only at a rotate scan, every Switch every; a kickoff
    // scan keeps the favorite that is up.
    int taken = favs.empty() ? -1
                             : ::espn::take_over_pick(j.live, favs, this->schedule_.event_id, over,
                                                      this->prefs4_.collide == 1, j.rotate);
    // The rest of a scan that already put a game up: with Pick the best
    // game off that game stays, where a rescan would move on to another.
    const int shown = taken >= 0 ? -1 : ::espn::scan_keep_shown(j.live, this->schedule_.event_id, j.scan_cont, best);
    const ::espn::LiveGame &g =
        j.live[taken >= 0   ? (size_t) taken
               : shown >= 0 ? (size_t) shown
               : best       ? ::espn::best_live_game(j.live, this->schedule_.event_id, over)
                            : pick[random_uint32() % pick.size()]];
    int fav_rank = taken >= 0 ? ::espn::live_fav_rank(g, favs) : -1;
    // The favorite's side is the board's own team, as in Favorite teams mode;
    // any other game reads like a broadcast, away team first.
    bool fav_home = fav_rank >= 0 && favs[fav_rank].id == g.home_id && favs[fav_rank].id != g.away_id;
    uint32_t side_id = fav_home ? g.home_id : g.away_id;
    uint8_t side_rank = fav_home ? g.home_rank : g.away_rank;
    uint8_t other_rank = fav_home ? g.away_rank : g.home_rank;
    if (::espn::keep_on_rescan(this->game_, this->schedule_.event_id, this->live_away_id_,
                               !this->live_none_ && !this->live_fallback_, g.event_id, side_id)) {
      // Still the favorite's game, the best game on, or the only game on:
      // keep it, its last read included, and look again at the next scan.
      if (taken >= 0)
        ESP_LOGI(TAG, "Favorites take over: staying on %s @ %s", g.away_abbr.c_str(), g.home_abbr.c_str());
      else if (best)
        ESP_LOGI(TAG, "Still the best game: staying on %s @ %s", g.away_abbr.c_str(), g.home_abbr.c_str());
      else if (shown >= 0)
        ESP_LOGI(TAG, "Scan done, %u live: staying on %s @ %s", (unsigned) j.live.size(), g.away_abbr.c_str(),
                 g.home_abbr.c_str());
      else
        ESP_LOGI(TAG, "Still the only game on: staying on %s @ %s", g.away_abbr.c_str(), g.home_abbr.c_str());
      // This break has had its look; the next one comes when play resumes.
      if (best && taken < 0 && ::espn::pick_break(this->game_))
        this->break_looked_ = true;
      this->live_fav_ = fav_rank;
      this->live_away_rank_ = side_rank;
      this->live_home_rank_ = other_rank;
      this->live_started_ms_ = now == 0 ? 1 : now;
      this->rebuild_state_(&this->last_fields_);
      this->schedule_next_(0);
      return;
    }
    if (taken >= 0)
      ESP_LOGI(TAG, "Favorites take over: following %s @ %s for %s", g.away_abbr.c_str(), g.home_abbr.c_str(),
               this->fav_[fav_rank].team->abbr);
    else if (best)
      ESP_LOGI(TAG, "Following %s @ %s, the best of %u (interest %d)", g.away_abbr.c_str(), g.home_abbr.c_str(),
               (unsigned) j.live.size(), ::espn::live_interest(g));
    else
      ESP_LOGI(TAG, "Following %s @ %s", g.away_abbr.c_str(), g.home_abbr.c_str());
    if (part)
      ESP_LOGI(TAG, "Showing it now: %u more league(s) to read", (unsigned) j.scan_rest.size());
    // Both logos download while the game is read, so its board can go up whole.
    this->logos_.prefetch(::espn::team_logo_url((League) g.league, g.away_id, g.away_abbr.c_str()));
    this->logos_.prefetch(::espn::team_logo_url((League) g.league, g.home_id, g.home_abbr.c_str()));
    if (j.scan_cached)
      this->rotate_keep_back_(had_fav);  // before schedule_ and game_ are replaced below
    else
      this->rotate_drop_back_();
    this->live_none_ = false;
    this->live_fallback_ = false;
    this->recap_on_ = false;
    this->recap_cards_.clear();
    this->recap_step_ms_ = 0;
    this->schedule_ = Schedule{};
    this->schedule_.valid = true;
    this->schedule_.event_id = g.event_id;
    this->schedule_.group = g.group;
    this->schedule_.league = g.league;
    this->schedule_.kickoff_epoch = (int64_t) this->time_->timestamp_now();
    this->schedule_fetched_ms_ = now == 0 ? 1 : now;  // 0 reads as "never fetched"
    this->live_away_id_ = side_id;
    this->live_away_rank_ = side_rank;
    this->live_home_rank_ = other_rank;
    this->live_fav_ = fav_rank;
    this->live_started_ms_ = now == 0 ? 1 : now;
    ::espn::reset_in_place(this->game_);
    ::espn::reset_in_place(this->prev_);
    this->save_live_cache_();  // a restart during it comes back to it
    this->schedule_next_(0);  // poll the chosen game right away
    return;
  }
  if (j.need_upcoming) {
    this->upcoming_ended_(j.upcoming_stopped, now);
    if (j.upcoming_ok)
      this->upcoming_ = j.upcoming;
    this->rebuild_state_(&this->last_fields_);
    // The list is optional and never counts as a failed read, but a refusal
    // still holds back the game poll that would come next.
    this->schedule_next_(j.throttled ? this->back_off_() : this->board_wait_());
    return;
  }
  if (j.comp > 0) {
    this->apply_cup_job_(now);
    return;
  }
  if (j.need_schedule) {
    if (!j.schedule_ok) {
      this->count_miss_();
      this->emit_({});
      this->schedule_next_(this->back_off_());
      return;
    }
    this->clear_backoff_();
    this->schedule_ = j.schedule;
    this->schedule_fetched_ms_ = now == 0 ? 1 : now;  // 0 reads as "never fetched"
    // Nothing found ahead: check back hourly; a failed read: in 15 minutes.
    this->linger_backoff_ms_ = j.lookahead == 2 ? 60 * MINUTE : j.lookahead < 0 ? 15 * MINUTE : 0;
    this->force_schedule_ = false;
    this->upcoming_due_.ask();  // refreshed on the next cycle, once the board is drawn
    this->cache_unconfirmed_ = false;
    this->save_team_cache_(j.team);
    if (!j.comps.empty()) {
      this->comps_ = j.comps;
      this->comp_next_ = 1;
    }
    if (j.no_event) {
      ESP_LOGI(TAG, "No upcoming game for this team");
      this->no_game_confirmed_ = true;
      ::espn::reset_in_place(this->game_);
      // Same as the no-live-games case: the schedule fetch succeeded, so the
      // failure run is over, but no GameSnapshot was applied and the board
      // has no score whose age last_good_ms_ could describe.
      this->misses_ = 0;
      this->emit_({});
      this->mark_board_ready_();
      this->schedule_next_(0);
      return;
    }
  }
  // The game Live games followed before a restart (start_job_): still on, it
  // keeps the board; over, or not read, the scan picks as at any start.
  if (this->live_restored_) {
    this->live_restored_ = false;
    if (!j.game_ok || j.game.state != GameState::IN) {
      ESP_LOGI(TAG, "The game from before the restart is %s: scanning", j.game_ok ? "over" : "not read");
      this->schedule_ = Schedule{};
      this->schedule_fetched_ms_ = 0;
      this->live_away_id_ = 0;
      this->schedule_next_(0);
      return;
    }
    ESP_LOGI(TAG, "Back on %s vs %s, the game it followed before the restart", j.game.team_abbr.c_str(),
             j.game.opp_abbr.c_str());
    // The favorite's game it was locked on, still so: without this the other
    // side's scores celebrate too, until the next look for a game.
    const ::espn::LiveBack back = ::espn::live_back(this->take_over_(), this->schedule_.league, j.game.team_id,
                                                    this->fav_refs_(), {this->live_fav_, this->take_scan_at_});
    this->live_fav_ = back.live_fav;
    this->take_scan_at_ = back.scan_at;
  }
  if (!j.game_ok) {
    // A switch from the kept list whose new game couldn't be read: the board
    // it left, not an empty one. Its reads then back off as any failed
    // read's do.
    const std::string failed = this->schedule_.event_id;
    const bool back = this->rotate_put_back_();
    this->count_miss_();
    if (back && (j.game_gone || j.game_cut) && !j.throttled) {
      // ESPN no longer serves that game, or its reply was cut short: off the
      // kept list until the next scan, and the game back up is read now.
      auto &l = this->rot_.list;
      l.erase(std::remove_if(l.begin(), l.end(),
                             [&](const ::espn::LiveGame &g) { return g.event_id == failed; }),
              l.end());
      this->emit_({});
      this->schedule_next_(0);
      return;
    }
    bool again = this->gone_event_ == this->schedule_.event_id;
    if (::espn::reread_team_after_poll(this->cache_unconfirmed_, j.game_gone, j.throttled, again)) {
      // The cache may be wrong, or ESPN no longer serves this game under its
      // id (a rescheduled game it renumbered): read the team endpoint now,
      // not after a back-off that would keep asking for the same game for
      // hours.
      if (this->cache_unconfirmed_)
        ESP_LOGI(TAG, "Cached game not found: reading the team again");
      else
        ESP_LOGI(TAG, "ESPN didn't serve game %s: reading the team again", this->schedule_.event_id.c_str());
      if (j.game_gone)
        this->gone_event_ = this->schedule_.event_id;
      this->cache_unconfirmed_ = false;
      this->force_schedule_ = true;
      if (!::espn::gone_game_waits(this->live_mode_() && !this->live_fallback_, this->misses_)) {
        this->schedule_next_(0);
        return;
      }
    }
    this->emit_({});
    this->schedule_next_(this->back_off_());
    return;
  }
  this->cache_unconfirmed_ = false;
  this->gone_event_.clear();
  this->upcoming_due_.game_read();
  if (this->live_mode_()) {
    if (j.game.state == GameState::IN)
      this->rot_.last.live(this->schedule_, j.our_id, now);
    else
      this->rot_.last.read(j.game);
  }
  if (this->tv_.hold.read(this->game_, j.game, now))
    this->tv_read_good_();  // the board gets it once the owner's delay is over (tv_tick_)
  else
    this->take_board_read_(j.game, true);
  this->schedule_next_(this->board_wait_());
}

// A read of the game My team, a cup or Live games follows, onto the board:
// from apply_job_ (fresh), or once its delay is over from tv_tick_.
void GamedayComponent::take_board_read_(GameSnapshot &g, bool fresh) {
  this->goal_holds_.update(g);
  this->stories_.read(g, millis());
  this->prev_ = this->game_;
  this->game_ = g;
  this->rotate_drop_back_();
  this->celeb_hold_.read(this->prev_, this->game_, millis());
  if (fresh)
    this->mark_good_poll_();
  ::espn::Splash splash =
      ::espn::decide_splash(this->prev_, this->game_, this->opponent_splashes(),
                            this->live_mode_() && !this->live_fallback_ && this->live_fav_ < 0);
  // A ranked side trailing late in the best game on: once a game, and never
  // over a score's own splash (the next poll shows it).
  if (splash.text.empty() && this->live_mode_() && !this->live_fallback_ && this->best_game() &&
      this->game_.state == GameState::IN && this->upset_event_ != this->game_.event_id &&
      ::espn::upset_alert(::espn::live_view(this->game_, this->schedule_.league, this->live_away_rank_,
                                            this->live_home_rank_))) {
    this->upset_event_ = this->game_.event_id;
    splash = ::espn::Splash{"UPSET ALERT", ::espn::kUpsetColor};
  }
  if (this->game_.state == GameState::POST) {
    if (this->post_since_ms_ == 0)
      this->post_since_ms_ = ::espn::ms_stamp(millis());
  } else {
    this->post_since_ms_ = 0;
  }
  this->emit_(splash);
  this->mark_board_ready_();
}

// Worker: one cup's team read, then the pick across every read so far. The
// game is polled when the pick moves, or at the end of a sweep that left the
// board without one.
void GamedayComponent::run_cup_job_() {
  Job &j = this->job_;
  const char *slug = ::espn::league_cup(j.team->league, (size_t) (j.comp - 1));
  Schedule s;
  j.cup_ok = slug != nullptr && this->fetch_schedule_(j.team, s, slug);
  if (j.cup_ok) {
    ::espn::adopt_league(s, j.team->league);
    ::espn::adopt_comp(s, slug);
    // A failed day read fails the cup read: the cup keeps its last read.
    j.cup_ok = this->take_game_on_now_(j.team, s, j.done_event, slug);
    if (j.cup_ok)
      j.comps[j.comp] = s;
  }
  int pick = ::espn::pick_schedule(j.comps, (int64_t) this->time_->timestamp_now(), j.done_event);
  Schedule next = pick >= 0 ? j.comps[pick] : j.comps[0];
  bool moved = next.event_id != j.schedule.event_id;
  bool last = j.comp + 1 >= (int) j.comps.size();
  j.schedule = next;
  if (!moved && !(last && j.need_game))
    return;
  if (next.event_id.empty()) {
    j.no_event = true;
    return;
  }
  j.polled = true;
  j.game_ok = this->fetch_game_(j.team, j.schedule, j.game);
}

// Main loop, Live games' fallback team: fold a cup read in. A new pick takes
// the board.
void GamedayComponent::apply_cup_job_(uint32_t now) {
  Job &j = this->job_;
  this->comps_ = j.comps;
  this->comp_next_ = j.comp + 1 < (int) j.comps.size() ? j.comp + 1 : -1;
  bool moved = j.schedule.event_id != this->schedule_.event_id;
  if (moved) {
    ESP_LOGI(TAG, "Next game: event %s in %s", j.schedule.event_id.c_str(),
             j.schedule.comp_slug != nullptr ? j.schedule.comp_slug : "the league");
    this->schedule_ = j.schedule;
    this->save_team_cache_(j.team);
    this->post_since_ms_ = 0;
  }
  if (j.no_event) {
    ESP_LOGI(TAG, "No upcoming game for this team");
    this->no_game_confirmed_ = true;
    ::espn::reset_in_place(this->game_);
    ::espn::reset_in_place(this->prev_);
    this->misses_ = 0;
    this->emit_({});
    this->mark_board_ready_();
  } else if (j.polled && !j.game_ok) {
    this->count_miss_();
    this->emit_({});
  } else if (j.polled && !moved && this->tv_.hold.read(this->game_, j.game, now)) {
    this->tv_read_good_();  // the board gets it once the owner's delay is over (tv_tick_)
  } else if (j.polled) {
    if (moved)
      ::espn::reset_in_place(this->prev_);
    else
      this->prev_ = this->game_;
    this->game_ = j.game;
    if (moved)
      this->tv_.hold.start(this->game_);
    this->celeb_hold_.read(this->prev_, this->game_, millis());
    this->mark_good_poll_();
    if (this->game_.state == GameState::POST) {
      if (this->post_since_ms_ == 0)
        this->post_since_ms_ = now == 0 ? 1 : now;
    } else {
      this->post_since_ms_ = 0;
    }
    this->emit_(::espn::decide_splash(this->prev_, this->game_, this->opponent_splashes(), false));
    this->mark_board_ready_();
  }
  if (::espn::cup_read_backs_off(j.cup_ok, j.polled, j.game_ok, j.throttled)) {
    this->schedule_next_(this->back_off_());
    return;
  }
  this->schedule_next_(this->comp_next_ > 0 ? 0 : this->board_wait_());
}

std::string GamedayComponent::no_game_why_() const {
  if (this->game_.valid || this->demo_playing_())
    return "";
  size_t favs = 0, read = 0;
  if (this->favorites_mode_()) {
    favs = this->fav_.size();
    for (const auto &e : this->fav_)
      read += e.sched.valid ? 1 : 0;
  }
  // The Live fallback shows favorite #1's card, which says why it is
  // empty as a favorite's card does.
  const bool live = this->live_mode_() && !this->live_fallback_;
  // The finals rotation is on the board, so the ticker's end says it instead.
  const uint32_t misses = live && this->recap_on_ ? 0 : this->misses_;
  return ::espn::no_game_text(this->clock_set_(), live,
                              live ? this->live_none_ : ::espn::no_game_said(favs, read, this->no_game_confirmed_),
                              misses, this->captive_, this->since_join_ms_(), this->net_.net());
}

::espn::Trouble GamedayComponent::score_trouble_() const {
  if (this->captive_ || this->demo_playing_())
    return ::espn::Trouble::NONE;
  return ::espn::score_trouble(::espn::clock_late(this->clock_set_(), this->since_join_ms_()),
                               ::espn::misses_now(this->misses_, this->reads_paused_(), this->net_.net()),
                               this->net_.net());
}

bool GamedayComponent::wx_fresh_() const {
  return this->wx_forecast_.valid && this->wx_read_ms_ != 0 && millis() - this->wx_read_ms_ < ::espn::kWxFreshMs;
}

::espn::Trouble GamedayComponent::wx_trouble_() const {
  // A sign-in page in ESPN's place, or a hint of one still being looked into:
  // the weather service isn't to blame.
  if (this->wx_fresh_() || this->captive_ || this->captive_suspect_)
    return ::espn::Trouble::NONE;
  // The same tests as the loop's before a weather read, but for the clock and
  // the waits. A town still to be looked up is read whatever is on screen.
  const bool reading =
      !this->wx_place_known_() ||
      (this->wx_shown_() && (!this->reads_paused_() || this->wx_read_ms_ == 0 || this->wxp_on_ ||
                             this->fl_wants_wx_() || this->clock_wants_wx_()));
  return ::espn::wx_trouble(reading, ::espn::clock_late(this->clock_set_(), this->since_join_ms_()),
                            this->wx_fail_ms_ != 0, this->net_.net());
}

// What the screen, the page and the apps have been told, as one number.
uint32_t GamedayComponent::trouble_said_() const {
  const ::espn::Trouble score = this->score_trouble_(), wx = this->wx_trouble_();
  uint32_t said = (uint32_t) score | (uint32_t) wx << 4;
  if (said != 0)
    said |= (uint32_t) this->net_.net() << 8;
  if (wx == ::espn::Trouble::WEATHER)
    said |= ::espn::trouble_minutes(this->wx_wait_s_()) << 16;
  return said;
}

void GamedayComponent::trouble_tick_() {
  const uint32_t said = this->trouble_said_();
  if (said == this->trouble_shown_)
    return;
  const bool board = ((said ^ this->trouble_shown_) & 0x30F) != 0;
  this->trouble_shown_ = said;
  if (board)
    this->emit_({});
  else
    this->rebuild_state_(&this->last_fields_);
}

void GamedayComponent::emit_(const ::espn::Splash &splash) {
  const GameSnapshot &g = this->game_;
  UpdateFields f;
  f.game_state = g.valid ? ::espn::state_name(g.state) : "NOT_FOUND";
  f.team_abbr = g.team_abbr;
  f.team_score = ::espn::board_team_score(g);
  f.opponent_abbr = g.opp_abbr;
  f.opponent_score = ::espn::board_opp_score(g);
  f.team_logo = g.team_logo;
  f.opponent_logo = g.opp_logo;
  f.possession = g.possession;
  f.team_timeouts = g.team_timeouts;
  f.opponent_timeouts = g.opp_timeouts;
  f.team_record = g.team_record;
  f.opponent_record = g.opp_record;
  f.records = ::espn::records_on_board(g, this->records_live());
  f.last_play = g.last_play;
  if (g.valid && g.state == GameState::IN) {
    f.clock_text = ::espn::clock_text(g);
    f.down_distance = g.short_down_distance;
    f.is_red_zone = g.is_red_zone;
  }
  f.sport = (uint8_t) g.sport;
  if (g.valid && g.state == GameState::IN && g.sport == ::espn::Sport::BASEBALL) {
    f.situation = ::espn::baseball_count(g);
    f.outs = g.mlb.outs;
    f.bases = g.mlb.bases;
    f.highlight = g.mlb.bases == (::espn::Baseball::FIRST | ::espn::Baseball::SECOND | ::espn::Baseball::THIRD);
  }
  if (g.valid && g.sport == ::espn::Sport::SOCCER) {
    // Red cards under the logos (the latest goal is on the situation row,
    // below), and records that fit the label under a logo.
    if (g.state != GameState::PRE) {
      f.team_marks = g.soc.team_reds;
      f.opp_marks = g.soc.opp_reds;
    }
    f.team_record = ::espn::soccer_board_record(g.team_record);
    f.opponent_record = ::espn::soccer_board_record(g.opp_record);
  }
  if (g.valid && g.sport == ::espn::Sport::HOCKEY) {
    // Shots on goal and the latest goal on the situation row
    f.situation = ::espn::hockey_situation(g, this->goal_holds_.find(g.event_id));
    // "30-12-10" is a character too wide for the label under a logo.
    f.team_record = ::espn::hockey_board_record(g.team_record, g.nhl.college);
    f.opponent_record = ::espn::hockey_board_record(g.opp_record, g.nhl.college);
#if LEAGUE_PWHL()
    if (g.nhl.pwhl) {
      f.team_record = ::espn::pwhl_board_record(g.team_record, g.state == GameState::IN);
      f.opponent_record = ::espn::pwhl_board_record(g.opp_record, g.state == GameState::IN);
    }
#endif
    if (f.records && !f.clock_text.empty() && card_w() >= kCardMaxW && !this->big_game())
      f.records = ::espn::fit_hockey_records(f.clock_text, f.team_record, f.opponent_record);
  }
  // The field strip on a wide board's situation row (game_viz.h), and the
  // text lines the row takes turns showing (row_text.h). The strip is off at
  // halftime and after the final: the line score and leaders cards take the
  // row's turns then. A redraw of the same read holds the same basket.
  const bool playing = g.valid && g.state == GameState::IN && !::espn::at_halftime(g);
  if (playing && this->field_strip_on() && g.sport == ::espn::Sport::FOOTBALL && g.yard_line <= 100)
    f.viz |= ::espn::VIZ_FIELD;
  // Only while play is on: at halftime the row is the line score, so a
  // showing then would go unseen.
  const bool win_due = playing && this->win_swing_.read(g, millis());
  if (win_due && this->win_swing_.began != nullptr && this->win_chance_on())
    ESP_LOGI(TAG, "Win chance (%s): %s", this->win_swing_.began, ::espn::win_chance(g).c_str());
  if (g.valid) {
    this->row_hold_.read(g);
    ::espn::RowOptions ro;
    ro.win_chance = this->win_chance_on() && win_due;
    ro.last_play = this->ticker_last_play();
    // The read that filled the board may have come another way than the two
    // polls; a repeat of the same read changes nothing.
    if (playing)
      this->stories_.read(g, millis());
    const ::espn::Story *story = this->stories_.find(g);
    if (playing && g.sport == ::espn::Sport::BASKETBALL)
      ::espn::fill_story_rows(f.row, g, story, ro, this->row_hold_.timeout);
    else
      ::espn::fill_row_lines(f.row, g, ro, playing);
    // Hockey's one line (shots and the last goal, sport_hockey.cpp) on the same row.
    if (g.sport == ::espn::Sport::HOCKEY && g.state == GameState::IN && f.row.n == 0)
      f.row.add(f.situation, 0xFFFFFF);
    // A new down, a break, a story or a play: the row turns to it at once.
    std::string news = ::espn::row_news(g, this->row_hold_.timeout);
    const uint32_t told = story != nullptr ? story->news() : 0;
    const uint32_t play = story != nullptr && f.row.play_at < f.row.n ? story->play_news() : this->row_play_n_;
    if (news != this->row_news_ || told != this->row_story_n_) {
      this->row_jump_ = 0;
      this->row_news_n_++;
    } else if (play != this->row_play_n_) {
      this->row_jump_ = f.row.play_at;
      this->row_news_n_++;
    }
    this->row_news_ = news;
    this->row_story_n_ = told;
    this->row_play_n_ = play;
    f.row.news = this->row_news_n_;
    f.row.jump = this->row_jump_;
  }
  f.team_color = ::espn::parse_color(g.team_color);
  f.opponent_color = ::espn::parse_color(g.opp_color);
#if SPORT_LACROSSE()
  // The names in the box score's colors: some colleges are a pure dark blue,
  // still dim after the page's own lift.
  if (g.sport == ::espn::Sport::LACROSSE) {
    f.team_color = ::espn::row_name_rgb(f.team_color);
    f.opponent_color = ::espn::row_name_rgb(f.opponent_color);
  }
#endif
  // ESPN has no logo for some small schools (a Division III team on a
  // Division I schedule): that side shows its abbreviation badge, the way
  // the app does. A logo that can't be loaded gets it from gd_show_logos.
  f.team_badge = f.team_logo.empty() && !f.team_abbr.empty();
  f.opponent_badge = f.opponent_logo.empty() && !f.opponent_abbr.empty();
  f.team_badge_rgb = ::espn::badge_text(::espn::badge_rgb(g.team_color), g.team_alt);
  f.opponent_badge_rgb = ::espn::badge_text(::espn::badge_rgb(g.opp_color), g.opp_alt);
#ifdef GAMEDAY_DEMO
  this->demo_badges_(f);
#endif
  // The celebration for it (celebrate.h). The neutral boards are the live
  // modes with nobody's team on them; the demo always has a side.
  bool neutral = this->live_mode_() && !this->live_fallback_ && this->live_fav_ < 0;
#ifdef GAMEDAY_DEMO
  if (this->demo_playing_())
    neutral = false;
#endif
  // Two favorites playing each other: the other one's show is as big as ours.
  const bool rival = this->fav_rival_news_();
  ::espn::CelebPlan celeb = ::espn::decide_celebration(this->prev_, g, splash, this->celebrations(), neutral || rival,
                                                       rival || this->opponent_splashes(), this->big_plays());
  // Only a fresh read shows a three or a big play; this emit_ also runs for redraws.
  if (::espn::celeb_latched(celeb.kind) && !this->celeb_latch_.take(g, celeb.kind, millis()))
    celeb = ::espn::CelebPlan{};
  // A score read while the screen is dark or another page is up (the watch
  // while away) is one nobody saw: no celebration for it when the board is
  // back. The picked Weather page shows the owner's games, so it keeps them.
  if (this->standby_ || (this->showing_ == ::espn::Showing::PICKED && !this->wxp_watch_()))
    celeb = ::espn::CelebPlan{};
  this->team_score_(celeb);  // Team up: the other panels celebrate it too
#ifdef USE_STORAGE_AREA
  // After your team wins (media_lib.h): a library picture follows the win
  // of the side the board follows, or of the other side when it is a
  // favorite too, in Live games as well. A final read with the screen dark
  // or a page picked is one nobody saw: it is only remembered, so this
  // running again for a redraw brings no picture for it later.
  {
    const uint32_t won_id = ::espn::celeb_team_won(g) ? g.team_id : g.opp_id;
    if (::espn::lib_win_ours(::espn::ends_game(this->prev_, g), neutral, rival, ::espn::celeb_margin(g),
                             this->games_fav_((uint8_t) this->board_league_(), won_id, won_id) !=
                                 ::espn::kTileNotFav))
      this->library_won_(g.event_id, !this->standby_ && this->showing_ != ::espn::Showing::PICKED);
  }
#endif
  // One of two or four games up may have been read to its end before the
  // board's own read, or be read after it: one win screen for both.
  const bool wins = ::espn::splash_wins(splash);
  ::espn::GamesRead *const spot = wins ? this->sport_.games.feed.find(::espn::spot_event(g.event_id)) : nullptr;
  if (spot != nullptr) {
    if (spot->won)
      celeb = ::espn::CelebPlan{};
    spot->won = true;
  }
  // Another page has the board's turn, or a win is on over it (win_turn.h)
  const bool covered = this->sport_.wins.on || this->sport_page_() != ::espn::SportUp::NONE;
  // A walk-off in the same read as the final: the walk-off plays now and the
  // win screen when it ends (loop() calls back with walk_off_release_ set).
  if (this->walk_off_release_) {
    this->walk_off_release_ = false;
    if (celeb.kind == ::espn::CelebKind::NONE && g.event_id == this->walk_off_event_)
      celeb = this->walk_off_win_;
  } else if (celeb.kind == ::espn::CelebKind::WIN && this->celebrations() == ::espn::CelebLevel::FULL &&
             this->big_plays() && !covered) {
    ::espn::CelebPlan walk = ::espn::walk_off_before_win(this->prev_, g, celeb);
    if (walk.kind != ::espn::CelebKind::NONE) {
      this->walk_off_win_ = celeb;
      this->walk_off_event_ = g.event_id;
      const uint32_t at = millis() + walk.duration_ms;
      this->walk_off_win_ms_ = at == 0 ? 1 : at;
      celeb = walk;
    }
  }
  // The owner's team won under that page: the win takes the screen from
  // sport_tick_. Nothing else cuts into a win that has it.
  if (covered && celeb.kind != ::espn::CelebKind::NONE) {
    const uint32_t winner = ::espn::celeb_team_won(g) ? g.team_id : g.opp_id;
    const bool ours = (wins || celeb.kind == ::espn::CelebKind::WIN) &&
                      (!neutral || this->games_fav_((uint8_t) this->board_league_(), winner, winner) !=
                                       ::espn::kTileNotFav);
    if (ours)
      this->sport_.wins.add(celeb, millis());
    if (ours || this->sport_.wins.on)
      celeb = ::espn::CelebPlan{};
  }
  // A loss has no show, so the plain final gets its ten seconds from a sport
  if (::espn::plain_final(this->prev_, g, !neutral, rival, this->celebrations() == ::espn::CelebLevel::OFF)) {
    this->sport_.wins.add_plain(::espn::spot_event(g.event_id), this->sport_.turn.up, this->sport_.games.page,
                                millis());
  }
  f.splash_text = celeb.kind == ::espn::CelebKind::NONE ? std::string() : celeb.text;
  f.splash_color = celeb.color;
  f.celeb_kind = (uint8_t) celeb.kind;
  f.celeb_sweep = celeb.sweep;
  f.celeb_alt = celeb.alt;
  f.celeb_line2 = celeb.line2;
  f.celeb_ms = celeb.duration_ms;

  TickerOptions opts;
  opts.clock = false;  // the clock has its own row on the panel; never in the ticker
  opts.down_distance = this->ticker_down_distance();
  opts.baseball_count = this->ticker_baseball_count();
  opts.soccer_stats = this->ticker_soccer_stats();
  opts.last_play = this->ticker_last_play();
  opts.odds = this->ticker_odds();
  opts.leaders = this->ticker_leaders();
  // Changing the panel count restarts the panel, so this holds until then.
  opts.records = this->panels_ != nullptr && this->panels_->cols() == 1;
  // A wide board's row under the clock says football's win chance and down
  // and distance, so the ticker doesn't repeat them; a basketball timeout
  // is shown nowhere there, since the stopped clock says it.
  const bool wide = this->panels_ != nullptr && this->panels_->cols() >= 2;
  opts.row_win = wide && this->win_chance_on();
  opts.win_due = playing && this->win_swing_.ticker;
  opts.row_timeout = wide;
  opts.row_sets = wide;
#if SPORT_LACROSSE()
  if (const ::espn::LeagueInfo *info = ::espn::league_info(this->board_league_()))
    opts.league = info->prefix;
#endif
  if (this->row_hold_.event_id == g.event_id) {
    opts.held_play = this->row_hold_.play.c_str();
    opts.held_break = this->row_hold_.timeout;
  }
  opts.row_down = wide;

  auto kickoff_of = [this](const GameSnapshot &s) -> std::string {
    if (!s.valid || s.state != GameState::PRE || s.kickoff_epoch <= 0 || this->time_ == nullptr)
      return "";
    int64_t at = s.time_tbd ? ::espn::tbd_day_epoch(s.kickoff_epoch) : s.kickoff_epoch;
    struct tm kick = ESPTime::from_epoch_local((time_t) at).to_c_tm();
    struct tm now = this->time_->now().to_c_tm();
    return ::espn::kickoff_label(kick, now, s.time_tbd);
  };
  std::string kickoff = kickoff_of(g);
  f.kickoff = kickoff;
  if (g.valid && (g.state == GameState::PRE || g.state == GameState::POST) && this->time_ != nullptr &&
      this->time_->now().is_valid()) {
    const int64_t at = g.time_tbd ? ::espn::tbd_day_epoch(g.kickoff_epoch) : g.kickoff_epoch;
    const struct tm kick = ESPTime::from_epoch_local((time_t) (at > 0 ? at : 0)).to_c_tm();
    ::espn::big_board_word(f.board_word, sizeof(f.board_word), g, kick, this->time_->now().to_c_tm());
  }
  this->kick_fields_(f, opts);  // the board's forecast, and the ticker's in the owner's degrees
  f.status_text = ::espn::status_text(g, opts, kickoff);
  // Halftime and the final: ESPN's headline (a final only) and the scores the
  // panel saw, behind the same switch as the last play.
  this->score_log_.update(g, millis());
  this->champ_note_(g);
  this->win_charts_.read(g, ::espn::win_clock(this->board_league_(), g), this->demo_playing_());
  if (opts.last_play && g.valid && (::espn::at_halftime(g) || (g.state == GameState::POST && g.completed)))
    f.status_text = ::espn::with_score_log(f.status_text, g.state == GameState::POST ? g.headline : "",
                                           this->score_log_.lines(g.event_id));
  const GameSnapshot &ha = this->ha_game_();
  f.ha_quiet = this->showing_ != ::espn::Showing::BOARD || this->standby_;
  f.ha_status_text = ::espn::ha_status_text(ha, kickoff_of(ha));
  f.ha_last_play = ha.last_play;
  if (ha.valid && ha.state != GameState::NOT_FOUND) {
    f.ha_live = ha.state == GameState::IN;
    if (ha.state != GameState::PRE) {
      f.ha_team_score = ha.team_score;
      f.ha_opp_score = ha.opp_score;
    }
  }
  if (ha.valid && ha.state != GameState::NOT_FOUND) {
    f.ha_team = ha.team_abbr;
    f.ha_opponent = ha.opp_abbr;
    f.ha_team_rgb = ::espn::ha_rgb_text(::espn::ha_rgb(ha.team_color));
    f.ha_opp_rgb = ::espn::ha_rgb_text(::espn::ha_rgb(ha.opp_color));
    f.ha_period = ::espn::ha_period_text(ha);
    f.ha_clock = ::espn::ha_clock_text(ha);
  }
  // Redraws repeat the same read, which the tracker sees as no change.
  this->ha_track_();
  // Before the Live mode prefixes, so a fallback team's Next line keeps "No
  // live X games, showing CHI |" in front of it.
  this->clock_fields_(f);
  this->countdown_fields_(f);
  std::string showing;  // the Live fallback's "No live X games, showing DAL | "
  if (this->live_mode_() && !this->demo_playing_()) {
    std::string league_word = this->live_word_();
    const ::espn::Team *saved = this->fallback_team_();
    if (this->recap_on_) {
      // The finals rotation follows no game, so Home Assistant gets one steady
      // line instead of a change on every card.
      f.status_text = this->recap_ticker_;
      f.ha_status_text = "No live " + league_word + "games right now";
      f.ha_last_play.clear();
      f.ha_live = false;
      f.ha_team_score = f.ha_opp_score = -1;
      f.ha_team.clear();
      f.ha_opponent.clear();
      f.ha_team_rgb.clear();
      f.ha_opp_rgb.clear();
      f.ha_period.clear();
      f.ha_clock.clear();
      f.message = this->recap_message_;
    } else if (this->live_fallback_ && saved != nullptr) {
      // Not before a scan has answered (show_kept_card_): a game may be on.
      if (!this->live_kept_) {
        showing = "No live " + league_word + "games, showing " + saved->abbr + " | ";
        f.row.notice = true;
        f.status_text = showing + f.status_text;
        f.ha_status_text = showing + f.ha_status_text;
      }
    } else if (!g.valid || g.state == GameState::NOT_FOUND) {
      f.status_text = this->live_none_ ? "No live " + league_word + "games right now"
                                       : "Looking for a live " + league_word + "game";
      f.ha_status_text = f.status_text;
      f.message = this->live_none_ ? "No live " + league_word + "games" : "Looking for a live " + league_word + "game";
    }
  }
  // An empty board says why (espn_parse.h, no_game_text): the clock is not
  // set yet, or ESPN cannot be reached. "No upcoming game" is only right
  // once ESPN itself has said so; before that it would be a guess.
  std::string why = this->no_game_why_();
  if (!why.empty()) {
    f.status_text = showing + why;
    f.ha_status_text = showing + why;
    f.row.notice = true;
    f.message = why;
  }
  if (this->prefs2_.mode == (uint8_t) Mode::FAVORITES && this->fav_.empty() && this->sport_list_() == 0 &&
      !this->demo_playing_()) {
    f.row.notice = true;
    f.status_text = "Favorites: add teams in the app or on the page | " + f.status_text;
    f.ha_status_text = "Favorites: add teams in the app or on the page | " + f.ha_status_text;
  }
  // An empty board that already gives the reason has no age to add.
  const ::espn::Trouble trouble = this->score_trouble_();
  if (this->misses_ >= kMissesShown && !this->demo_playing_() && (why.empty() || trouble == ::espn::Trouble::NONE)) {
    const std::string tail = trouble == ::espn::Trouble::NONE ? "" : std::string(": ") + ::espn::trouble_tail(trouble);
    f.row.notice = true;
    if (!this->ever_polled_good_()) {
      // Nothing has ever come back, so there is no age to quote. Saying "no
      // update for 1 min" here was wrong however long the panel had been
      // trying, on a screen someone is reading because something is broken.
      f.status_text += " | no update yet" + tail;
      f.ha_status_text += " | no update yet" + tail;
    } else {
      uint32_t mins = this->stale_seconds_() / 60;
      if (mins < 1)
        mins = 1;
      f.status_text += " | no update for " + std::to_string(mins) + " min" + tail;
      // Without the minutes, which would log a change every minute.
      f.ha_status_text += " | not updating" + tail;
    }
  }
  // Once a day while a release waits (update_nudge.h). A game going live
  // takes it off at once, not at the next tick.
  if (this->nudge_on_ && !this->followed_game_live_() && !this->demo_playing_()) {
    f.row.notice = true;
    std::string ready = std::string(::espn::update_nudge_text(this->update_important_)) + " | ";
    f.status_text = ready + f.status_text;
  }
  // Until a team, mode or favorite has been picked once, the ticker asks for
  // one. The app comes first; without it, a hold of the button shows a QR
  // code for the device page, the one place the panel shows its address.
  if (!this->flag_(FLAG_SETUP) && network::is_connected() && !this->demo_playing_()) {
    static const char PICK[] = "Pick a team in the Game Day app, or hold the button for a code to scan | ";
    f.row.notice = true;
    f.status_text = PICK + f.status_text;
    f.ha_status_text = PICK + f.ha_status_text;
  }

  this->strip_board_(g, !this->recap_on_ && why.empty());
  if (!f.splash_text.empty()) {
    ESP_LOGI(TAG, "Splash: %s", f.splash_text.c_str());
    this->splash_up_(f.celeb_ms);
  }
  if (this->clock_set_())
    this->drawn_day_ = ::espn::local_day(this->time_->now().to_c_tm());
  this->last_fields_ = f;
  this->rebuild_state_(&f);
  if (this->hold_for_logos_(f))
    return;
  this->draw_(f);
}

void GamedayComponent::splash_up_(uint32_t celeb_ms) {
  this->catchup_splash_(celeb_ms);
  // The message card makes way at once, and stays away for a while after.
  this->splash_ms_ = millis() == 0 ? 1 : millis();
  this->splash_play_ms_ = celeb_ms;
  // A long celebration (the win) holds the cards off for its whole run.
  this->splash_hold_ms_ = celeb_ms + 2000 > ::espn::kMsgSplashGapMs ? celeb_ms + 2000 : ::espn::kMsgSplashGapMs;
  if (this->msg_shown_)
    this->msg_show_("");
}

::espn::CelebNowBlock GamedayComponent::celeb_now_block_now_() {
  // Keep score covers the board, so a celebration would play behind it.
  const bool keep = this->keep_up();
  return ::espn::celeb_now_block(this->celebrations(), this->screen_dark(), this->board_live_() && !keep,
                                 this->board_page_up_() && !keep);
}

// celebnow: the board as it is, with the team's score show over it. The
// board itself isn't new, so last_fields_ keeps no splash to draw again, and
// the show ends on its own (tt_hide_splash) with the board under it. The
// color is the team's as the panel last read it for a favorite (its game or
// its schedule); any other team gets the panel's gold.
void GamedayComponent::celebrate_now_(uint8_t league, uint32_t id) {
  const ::espn::CelebNowBlock block = this->celeb_now_block_now_();
  if (block != ::espn::CelebNowBlock::NONE) {
    ESP_LOGW(TAG, "No celebration now: %s", ::espn::celeb_now_words(block));
    return;
  }
  const bool has_team = league != 0 || id != 0;
  const ::espn::CelebPlan plan =
      ::espn::celeb_now_plan(this->celebrations(), has_team, ::espn::league_sport((::espn::League) league),
                             has_team ? this->fav_color_(league, id) : 0);
  ESP_LOGI(TAG, "Celebration now: %s", plan.text.c_str());
  this->play_plan_(plan);
  if (has_team)  // whatever this panel's own level: the others have theirs
    this->team_sample_(league, id,
                       ::espn::celeb_now_plan(::espn::CelebLevel::FULL, true,
                                              ::espn::league_sport((::espn::League) league), plan.color));
}

void GamedayComponent::play_plan_(const ::espn::CelebPlan &plan) {
  UpdateFields f = this->last_fields_;
  f.splash_text = plan.text;
  f.splash_color = plan.color;
  f.celeb_kind = (uint8_t) plan.kind;
  f.celeb_sweep = plan.sweep;
  f.celeb_alt = plan.alt;
  f.celeb_line2 = plan.line2;
  f.celeb_ms = plan.duration_ms;
  this->splash_up_(plan.duration_ms);
  this->draw_(f);
}

uint32_t GamedayComponent::fav_color_(uint8_t league, uint32_t id) const {
  for (const auto &e : this->fav_) {
    if (e.team == nullptr || (uint8_t) e.team->league != league || e.team->espn_id != id)
      continue;
    const std::string &c = e.game.valid && !e.game.team_color.empty() ? e.game.team_color : e.sched.team_color;
    return c.empty() ? 0 : ::espn::parse_color(c);
  }
  return 0;
}

// A board with different logos from the one up now waits for them, so it goes
// up whole instead of one logo and then the other a second later. loop() draws
// it from last_fields_, which later updates keep current, once both are in or
// the wait runs out (logo_lru.h, logo_hold_over). A splash goes up at once.
bool GamedayComponent::hold_for_logos_(const UpdateFields &f) {
  bool same = f.team_logo == this->shown_team_logo_ && f.opponent_logo == this->shown_opp_logo_;
  if (same || !f.splash_text.empty() || this->demo_playing_()) {
    this->logo_held_ = false;
    return false;
  }
  if (!this->logo_held_)
    this->logo_hold_ms_ = millis();
  this->logo_held_ = !this->logo_hold_done_();
  return this->logo_held_;
}

bool GamedayComponent::logo_hold_done_() {
  const UpdateFields &f = this->last_fields_;
  return ::espn::logo_hold_over(this->logos_.waiting(f.team_logo), this->logos_.waiting(f.opponent_logo),
                                this->logo_hold_ms_, millis());
}

void GamedayComponent::draw_(const UpdateFields &f) {
  if (this->logo_held_) {
    ESP_LOGD(TAG, "Board held %u ms for its logos", (unsigned) (millis() - this->logo_hold_ms_));
    this->logo_held_ = false;
  }
  this->shown_team_logo_ = f.team_logo;
  this->shown_opp_logo_ = f.opponent_logo;
  for (auto &cb : this->callbacks_)
    cb(f);
#ifdef USE_LVGL
  // Back on the Scoreboard, the page change waits for the board drawn from
  // a read made since (board_waits_read): this is it.
  PageChanger &pc = PageChanger::get();
  if (pc.holding() && this->game_read_ms_ != 0 && (int32_t) (this->game_read_ms_ - pc.held_since()) >= 0)
    pc.release();
#endif
}

// Showing the Scoreboard now would put up the board as it was when it went
// away, with a read of it to come (back_on_board_ keeps the same board): the
// page change holds the page it leaves until that read is drawn. An effect
// yielding the screen (an install, Power off, No internet, a mark) is a cut:
// what comes up has to show now, and a read may never land.
bool GamedayComponent::board_waits_read() const {
  if (this->fx_yielding_ || this->showing_ != ::espn::Showing::PICKED || this->away_ms_ == 0 ||
      !this->board_ready_ || this->demo_playing_())
    return false;
  return ::espn::board_resumes(millis() - this->away_ms_, this->board_live_());
}

// The clock card (offseason.h): favorite #1 between seasons as a Live
// mode's card when nothing is live, a Live mode whose rotation has no cards,
// or Favorites with no card at all. With Next game off (cards.h,
// clock_instead) it also stands in for the next game's card. Team colors, or
// neutral gray with no team.
void GamedayComponent::clock_fields_(UpdateFields &f) {
  if (this->demo_playing_() || !this->clock_set_())
    return;
  if (this->wake_clock_) {
    this->wake_clock_fields_(f);
    return;
  }
  const GameSnapshot &g = this->game_;
  const ::espn::Team *team = this->fallback_team_();
  const bool next_on = this->card_on(::espn::Card::NEXT), clock_on = this->card_on(::espn::Card::CLOCK);
  std::string color;  // hex, from the team endpoint or the game
  if (this->live_mode_() && !this->live_fallback_) {
    // Nothing in the last week and no kickoff in the next (recap_show_).
    if (!clock_on || !this->recap_on_ || !this->recap_cards_.empty())
      return;
  } else if (this->favorites_mode_()) {
    // A favorite's game locked on has the board, playlist or not (a favorite
    // outside the playlist still takes the panel near its kickoff).
    if (this->fav_locked_)
      return;
    // Between seasons: every favorite in the playlist has been read, and each
    // has no game, or the next one past the season horizon (often next
    // season's opener). The Next line is the soonest game ahead.
    int64_t tnow = (int64_t) this->time_->timestamp_now();
    const FavEntry *first = nullptr, *next = nullptr;
    bool off_season = true;
    for (const auto &e : this->fav_) {
      if (!this->fav_in_list_(e.slot - 1))
        continue;
      if (first == nullptr)
        first = &e;
      bool polled = e.game.valid && e.game.event_id == e.sched.event_id;
      int64_t kick = polled ? e.game.kickoff_epoch : e.sched.kickoff_epoch;
      if (::espn::fav_off_season(e.sched.valid, !e.sched.event_id.empty(), polled, e.game.state, kick, tnow,
                                 ::espn::season_horizon(::espn::league_sport(e.team->league))) != 1)
        off_season = false;
      if (polled && e.game.state == GameState::PRE && e.game.kickoff_epoch > 0 &&
          (next == nullptr || e.game.kickoff_epoch < next->game.kickoff_epoch))
        next = &e;
    }
    // Unlocked, no favorite's game is under way or just over.
    if (first == nullptr || !::espn::clock_instead(next_on, clock_on, true, off_season))
      return;
    const FavEntry &shown = next != nullptr ? *next : *first;
    team = shown.team;
    color = shown.game.valid ? shown.game.team_color : shown.sched.team_color;
    if (next != nullptr)
      this->clock_next_line_(f, next->game);
  } else {
    if (team == nullptr)
      return;
    // The team endpoint named no game, as opposed to a card still loading.
    bool none = !g.valid && this->schedule_.valid && this->schedule_.event_id.empty();
    if (!none && !g.valid)
      return;
    int64_t tnow = (int64_t) this->time_->timestamp_now();
    GameState state = none ? GameState::NOT_FOUND : g.state;
    bool upcoming = state == GameState::PRE || state == GameState::NOT_FOUND;
    if (!::espn::clock_instead(next_on, clock_on, upcoming,
                               ::espn::off_season(state, g.kickoff_epoch, tnow,
                                                  ::espn::season_horizon(::espn::league_sport(team->league)))))
      return;
    color = g.valid ? g.team_color : this->schedule_.team_color;
    if (g.valid && g.state == GameState::PRE && g.kickoff_epoch > 0)
      this->clock_next_line_(f, g);
  }
  f.clock = true;
  f.team_color = ::espn::clock_color(team != nullptr, ::espn::parse_color(color));
}

// After the game's clock (wake.h): the time and the next game of the owner's,
// in that team's color.
void GamedayComponent::wake_clock_fields_(UpdateFields &f) {
  const ::espn::Team *team = this->fallback_team_();
  const GameSnapshot *next = nullptr;
  std::string color;
  if (this->favorites_mode_()) {
    color = this->fav_[0].sched.team_color;
    for (const auto &e : this->fav_) {
      if (this->fav_off_(e) || !e.game.valid || e.game.state != GameState::PRE || e.game.kickoff_epoch <= 0)
        continue;
      if (next == nullptr || e.game.kickoff_epoch < next->kickoff_epoch) {
        next = &e.game;
        team = e.team;
        color = e.game.team_color;
      }
    }
  } else {
    const GameSnapshot &g = this->game_;
    color = g.valid ? g.team_color : this->schedule_.team_color;
    if (g.valid && g.state == GameState::PRE && g.kickoff_epoch > 0)
      next = &g;
  }
  if (next != nullptr)
    this->clock_next_line_(f, *next);
  f.clock = true;
  f.team_color = ::espn::clock_color(team != nullptr, ::espn::parse_color(color));
}

// The clock's "Next: DAL vs PHI" and kickoff, for a game still ahead.
void GamedayComponent::clock_next_line_(UpdateFields &f, const GameSnapshot &g) {
  int64_t at = g.time_tbd ? ::espn::tbd_day_epoch(g.kickoff_epoch) : g.kickoff_epoch;
  struct tm kick = ESPTime::from_epoch_local((time_t) at).to_c_tm();
  struct tm now = this->time_->now().to_c_tm();
  std::string ours = panel_text(g.team_abbr), opp = panel_text(g.opp_abbr);
  f.next_line = ::espn::next_line(ours, opp, g.team_home, kick, now, "\n", g.time_tbd, g.neutral_site);
  // The ticker carries it on both layouts, since a single panel has no
  // room for it under the time.
  f.status_text = ::espn::next_line(ours, opp, g.team_home, kick, now, " ", g.time_tbd, g.neutral_site);
}

// The countdown card (countdown.h). Never over a game in progress, a locked
// favorite or the demo. A Live mode's fallback card turns between the next
// game and its countdown; Favorites gives a favorite's countdown its own turn
// after its card; the custom countdown takes the last turn of each minute in
// every mode.
::espn::CountdownCard GamedayComponent::countdown_card_(int64_t now) const {
  using ::espn::CountdownCard;
  if (this->demo_playing_() || !this->clock_set_() || !this->board_ready_)
    return CountdownCard::NONE;
  const GameSnapshot &g = this->game_;
  if ((g.valid && g.state == GameState::IN) || this->sport_.wins.plain_up())
    return CountdownCard::NONE;
  bool custom = this->card_on(::espn::Card::CUSTOM) && this->countdown_.ymd != 0 && now < this->custom_end_();
  // After the game's clock keeps the screen between games; the owner's own
  // countdown and the weather still get their turns.
  bool next = this->countdown_on() && !this->wake_clock_ && !this->wake_fx_ && g.valid && g.state == GameState::PRE && !g.time_tbd &&
              g.kickoff_epoch > now;
  bool weather = this->wx_card_ready_();
  if (this->live_mode_() && !this->live_fallback_) {
    if (custom && ::espn::custom_turn(now))
      return CountdownCard::CUSTOM;
    return weather && ::espn::weather_turn(now) ? CountdownCard::WEATHER : CountdownCard::NONE;
  }
  if (this->favorites_mode_()) {
    if (this->fav_locked_)
      return CountdownCard::NONE;
    if (custom && ::espn::custom_turn(now))
      return CountdownCard::CUSTOM;
    if (weather && ::espn::weather_turn(now))
      return CountdownCard::WEATHER;
    // The second half of the card's turn (favorites.h, countdown_s).
    return next && this->fav_shown_ >= 0 && now - this->fav_shown_since_ >= ::espn::kCountdownTurnS
               ? CountdownCard::NEXT
               : CountdownCard::NONE;
  }
  return ::espn::countdown_turn(now, next, custom, weather);
}

int64_t GamedayComponent::custom_start_() const {
  return ::espn::countdown_day_start(this->countdown_.ymd, utc_offset_at);
}

int64_t GamedayComponent::custom_end_() const {
  return ::espn::countdown_day_end(this->countdown_.ymd, utc_offset_at);
}

void GamedayComponent::countdown_fields_(UpdateFields &f) {
  this->countdown_shown_ = ::espn::CountdownCard::NONE;
  if (!f.splash_text.empty() || !this->clock_set_())
    return;
  ::espn::CountdownCard c = this->countdown_card_((int64_t) this->time_->timestamp_now());
  if (c == ::espn::CountdownCard::NONE)
    return;
  this->countdown_shown_ = c;
  if (c == ::espn::CountdownCard::WEATHER) {
    this->wx_fields_(f);
    return;
  }
  const GameSnapshot &g = this->game_;
  bool has_team = this->fallback_team_() != nullptr;
  std::string color = g.valid ? g.team_color : this->schedule_.team_color;
  if (this->favorites_mode_()) {
    has_team = true;
    color = this->fav_[this->fav_shown_ >= 0 ? this->fav_shown_ : 0].sched.team_color;
  } else if (this->live_mode_() && !this->live_fallback_) {
    has_team = false;  // the games on the board are anyone's
  }
  if (c == ::espn::CountdownCard::NEXT) {
    f.countdown_at = f.countdown_end = g.kickoff_epoch;
    f.next_line = ::espn::matchup_line(panel_text(g.team_abbr), panel_text(g.opp_abbr), g.team_home,
                                         g.neutral_site);
    color = g.team_color;
  } else {
    f.countdown_at = this->custom_start_();
    f.countdown_end = this->custom_end_();
    std::string name = panel_text(this->countdown_.name);
    f.next_line = name.empty() ? ::espn::countdown_day_label(this->countdown_.ymd) : name;
  }
  f.clock = false;  // the countdown has the clock card's screen
  f.team_color = ::espn::clock_color(has_team, ::espn::parse_color(color));
}

// ---- The weather card (weather.h) --------------------------------------------

void GamedayComponent::load_wx_() {
  this->wx_page_pref_ = global_preferences->make_preference<PrefsWxPage>(fnv1_hash("gameday_wx_page_v1"));
  if (!this->wx_page_pref_.load(&this->wx_page_))
    this->wx_page_ = PrefsWxPage{};
  this->wx_page_.line = (uint8_t) ::espn::wx_hold_from_stored(this->wx_page_.line);
  this->wx_pref_ = global_preferences->make_preference<PrefsWx>(fnv1_hash("gameday_wx_v1"));
  const bool wx_saved = this->wx_pref_.load(&this->wx_);
  if (!wx_saved)
    this->wx_ = PrefsWx{};  // no town: no card
  this->wx_.town[::espn::kTownMax] = '\0';
  this->wx_.place[::espn::kPlaceMax] = '\0';
  std::string town = ::espn::town_clean(this->wx_.town);
  std::string place = ::espn::message_clean(::espn::utf8_only(this->wx_.place), ::espn::kPlaceMax, false);
  if (town != this->wx_.town || place != this->wx_.place || !std::isfinite(this->wx_.lat) ||
      !std::isfinite(this->wx_.lon) || this->wx_.lat < -90.0f || this->wx_.lat > 90.0f || this->wx_.lon < -180.0f ||
      this->wx_.lon > 180.0f)
    this->wx_ = PrefsWx{};  // a later firmware's blob, or damage
  this->wx_.on = this->wx_.on ? 1 : 0;
  if (this->wx_.unit > ::espn::kWxUnitC)
    this->wx_.unit = ::espn::kWxUnitAuto;
  for (char c : this->wx_.country)
    if (c < 'A' || c > 'Z')
      memset(this->wx_.country, 0, sizeof(this->wx_.country));
  // A town saved before its lookup answered (a power cut) is looked up now;
  // a saved place stands for a lookup that answered.
  if (this->wx_.town[0] != '\0' && !this->wx_place_known_())
    this->wx_lookup_due_ = true;
  else if (this->wx_place_known_())
    this->wx_lookup_status_ = 200;
  if (this->wx_page_.town_by > kTownByOwner)
    this->wx_page_.town_by = 0;
  this->wx_where_due_ = ::espn::town_guess_at_boot(wx_saved, this->wx_.town[0] != '\0', this->wx_page_.town_by);
}

void GamedayComponent::load_wx_src_() {
  WxOwn &own = this->wx_own_;
  own.pref = global_preferences->make_preference<PrefsWxSrc>(fnv1_hash("gameday_wx_src_v1"));
  if (!own.pref.load(&own.saved))
    own.saved = PrefsWxSrc{};
  if (own.saved.src >= ::espn::kWxSrcs)
    own.saved.src = ::espn::kWxSrcUsual;  // a later firmware's
  for (auto &key : own.saved.keys) {
    key[::espn::kFlTextMax] = '\0';
    if (!::espn::fl_text_ok(key))
      memset(key, 0, sizeof(key));
  }
}

void GamedayComponent::set_wx_src_(const PrefsWxSrc &p) {
  WxOwn &own = this->wx_own_;
  if (memcmp(&p, &own.saved, sizeof(p)) == 0)
    return;
  const bool was = own.saved.has_key();
  own.saved = p;
  // The page says Key saved or Key cleared even when the write to flash fails,
  // as it does for flkey and nearly every other setting: write_prefs_ only
  // logs that, and tries again with the next change. Until then a restart
  // brings back the key from before.
  own.pref.save(&own.saved);
  this->sync_prefs_();
  // A new key gets its own tries, starting now; the forecast up stays until
  // the next one is in.
  own.reads = ::espn::WxOwnReads{};
  if (was || own.saved.has_key())
    this->wx_reread_ = this->wx_forecast_.valid;
  ESP_LOGI(TAG, "Weather: from %s, key %s", ::espn::wx_src_name(p.src),
           p.has_key() ? "set" : "not set");
  this->rebuild_state_(&this->last_fields_);
}

// The usual sources have the weather until its next try works: the forecast
// it left is read again from them once it is due.
void GamedayComponent::wx_own_failed_(int status, uint32_t retry_after_ms, uint32_t now) {
  ::espn::WxOwnReads &r = this->wx_own_.reads;
  r.failed(status, retry_after_ms, now, random_uint32());
  ESP_LOGW(TAG, "Weather: %u failed %s read(s) in a row, HTTP %d, using the usual sources, next try in %us",
           (unsigned) r.fail.streak, ::espn::wx_src_name(this->wx_own_.saved.src), status,
           (unsigned) (r.backoff_ms / 1000));
  this->rebuild_state_(&this->last_fields_);
}

void GamedayComponent::save_wx_() {
  this->wx_pref_.save(&this->wx_);
  this->sync_prefs_();
  this->countdown_tick_ms_ = 0;  // the card turns at the next loop
  this->rebuild_state_(&this->last_fields_);
}

void GamedayComponent::set_weather(bool on) {
  if (on == this->weather_on())
    return;
  this->wx_.on = on ? 1 : 0;
  ESP_LOGI(TAG, "Weather card: %s", on ? "on" : "off");
  this->save_wx_();
}

void GamedayComponent::set_town(const std::string &town) {
  std::string t = ::espn::town_clean(town);
  // The owner's town from now on, a blank one too: the panel stops guessing.
  this->wx_where_due_ = false;
  if (this->wx_page_.town_by != kTownByOwner) {
    this->wx_page_.town_by = kTownByOwner;
    this->wx_page_pref_.save(&this->wx_page_);
    // Written now: the same town, the guess said yes to, returns below
    // without save_wx_, and a power cut inside ESPHome's minute brought the
    // question back.
    this->sync_prefs_();
    this->rebuild_state_(&this->last_fields_);  // the guess's question goes
  }
  if (t == this->wx_.town) {
    // The same town again: a lookup that found nothing is tried once more.
    if (!t.empty() && !this->wx_place_known_() && !this->wx_lookup_due_) {
      this->wx_lookup_status_ = -1;
      this->wx_lookup_due_ = true;
      this->wx_fail_ms_ = 0;
      this->wx_unstarted_wait_ms_ = 0;
      this->rebuild_state_(&this->last_fields_);
    }
    return;
  }
  memset(this->wx_.town, 0, sizeof(this->wx_.town));
  memcpy(this->wx_.town, t.data(), t.size());
  memset(this->wx_.place, 0, sizeof(this->wx_.place));
  memset(this->wx_.country, 0, sizeof(this->wx_.country));
  this->wx_.lat = this->wx_.lon = 0;
  this->wx_.on = t.empty() ? 0 : 1;
  this->wx_forecast_ = ::espn::WxForecast{};
  this->wx_pressure_.clear();
  this->wx_station_ = ::espn::WxStationReads{};
  this->wx_lookup_status_ = -1;
  this->wx_status_ = -1;
  this->wx_read_ms_ = 0;
  this->wx_fail_ms_ = 0;
  this->wx_fail_.clear();
  this->wx_unstarted_wait_ms_ = 0;
  this->wx_lookup_due_ = !t.empty();
  ESP_LOGI(TAG, "Weather town: %s", t.empty() ? "(none)" : t.c_str());
  this->save_wx_();
}

bool GamedayComponent::wx_due_() const {
  if (this->busy_)
    return false;
  // The guess waits for the clock, like the ESPN reads: a first boot's
  // first minute often has neither.
  if (((this->wx_where_due_ && this->clock_set_()) || this->wx_lookup_due_) && !this->wx_waiting_())
    return true;
  return this->wx_wanted_() && (this->wx_forecast_due_() || this->wx_station_due_());
}

bool GamedayComponent::wx_wanted_() const { return this->wx_shown_() && this->clock_set_(); }

bool GamedayComponent::wx_shown_() const {
  // The Weather page on screen reads it with the card off, and during a
  // live game (its bottom row has the score; the read is one small one each
  // half hour, and waits for a gap between ESPN's). A new town's first
  // forecast goes during a live game too (weather.h wx_live_holds).
  // Flights and the Clock (its Weather switch, or Ballpark sky) read it too (fl_wants_wx_,
  // clock_wants_wx_).
  return (this->weather_on() || this->wxp_on_ || this->fl_wants_wx_() || this->clock_wants_wx_() ||
          this->walk_home_up_()) &&
         this->wx_place_known_() && !this->demo_playing_() && !this->wx_live_held_();
}

bool GamedayComponent::wx_live_held_() const {
  // The Clock with its weather counts as a page up the way the Weather page
  // does: from a playlist, or kept up over a game, it is on screen while a
  // followed game is live, and its temperature and sky would stand still
  // until the final and come off after three hours (kWxFreshMs).
  return ::espn::wx_live_holds(this->followed_game_live_(), this->wxp_on_ || this->clock_wants_wx_(),
                               this->wx_read_ms_ == 0);
}

bool GamedayComponent::clock_wants_wx_() const {
  // With its Weather switch on the Clock reads the forecast the way the
  // Weather page does. Without it only Ballpark sky needs one, for the sun: a
  // valid forecast's first day is today (wx_day_tick_), and after a change of
  // time zone its sunrise and sunset are the old zone's until it is read again.
  if (this->standby_)
    return false;
  if (this->wake_.clock_wx == 0 && (this->clock_look() != (uint8_t) ::espn::ClkLook::SKY ||
                                    (this->wx_forecast_.valid && !this->wx_reread_)))
    return false;
  const FxState *f = this->fx_state_;
  if (f == nullptr || f->page == nullptr)
    return false;
  auto at = f->page->active_index();
  const char *page = at.has_value() ? f->page->option_at(*at) : nullptr;
  return page != nullptr && strcmp(page, "Clock") == 0;
}

void GamedayComponent::wx_failed_(uint32_t at, int status, uint32_t retry_after_ms) {
  this->wx_fail_ms_ = at == 0 ? 1 : at;
  this->wx_backoff_ms_ = this->wx_fail_.fail(::espn::is_throttle_status(status), retry_after_ms, random_uint32());
  // Checked after the first miss: the next read can be minutes away, and the
  // Weather page already says something is wrong.
  this->net_.good_before_failure(this->espn_ok_reads_.load());
  this->net_.failed(::espn::wx_failed_status(status) > 0, true);
}

bool GamedayComponent::wx_waiting_() const {
  return this->wx_fail_ms_ != 0 && millis() - this->wx_fail_ms_ < this->wx_backoff_ms_;
}

bool GamedayComponent::wx_forecast_due_() const {
  // The owner's source has its own wait, and takes over again after a fallback
  // as soon as that is over.
  const bool own = this->wx_own_ready_();
  if (!own && this->wx_waiting_())
    return false;
  const uint32_t now = millis();
  return this->wx_reread_ || this->wx_read_ms_ == 0 || this->wx_height_due_() ||
         (own && this->wx_forecast_.own == 0) || now - this->wx_read_ms_ >= ::espn::kWxReadMs;
}

// Whether the Weather page is up on a lit screen: only then is the forecast
// read for it (with the card off, or a game live) and, picked under Showing,
// the owner's games for its bottom row.
void GamedayComponent::wxp_tick_() {
  const uint32_t now = millis();
  if (now - this->wxp_tick_ms_ < 250)
    return;
  this->wxp_tick_ms_ = now;
  bool on = false;
  const FxState *f = this->fx_state_;
  if (f != nullptr && f->page != nullptr) {
    auto at = f->page->active_index();
    const char *page = at.has_value() ? f->page->option_at(*at) : nullptr;
    on = page != nullptr && strcmp(page, "Weather") == 0;
  }
  // Another page: the next time Weather loads, it's the next look's turn,
  // the screen lit or not
  if (!on)
    this->wxp_turned_ = false;
  on = on && this->power_on_ && this->display_on() && this->guard_brightness(255) != 0;
  if (on == this->wxp_on_)
    return;
  this->wxp_on_ = on;
  ESP_LOGI(TAG, on ? "Weather page: up" : "Weather page: down");
  if (on)
    this->weather_page_up();  // loaded while the screen was dark, or lit again on it
  else
    this->wxp_turned_ = false;
  this->rebuild_state_(&this->last_fields_);
}

void GamedayComponent::weather_view(::espn::WxPageView &v, int w, int h) const {
  ::espn::WxPageIn in;
  in.town = this->wx_.town[0] != '\0';
  char addr[48];
  snprintf(addr, sizeof(addr), "%s.local", App.get_name().c_str());
  in.addr = addr;
  in.not_found = this->wx_lookup_status_ == 200 && !this->wx_place_known_();
  in.fresh = this->wx_fresh_();
  in.trouble = this->wx_trouble_();
  in.fahrenheit = this->wx_fahrenheit_();
  in.hold = (::espn::WxHold) this->wx_page_.line;
  in.look = ::espn::wx_look_now(::espn::wx_look_from_stored(this->wx_page_.look), this->wx_page_.turn);
  in.w = (int16_t) w;
  in.h = (int16_t) h;
  if (this->clock_set_() && this->time_ != nullptr) {
    const ESPTime t = this->time_->now();
    in.press10_3h = this->wx_pressure_.trend(this->wx_forecast_);
    in.now_min = ::espn::wx_days_from_civil(t.year, t.month, t.day_of_month) * 1440 + t.hour * 60 + t.minute;
    in.epoch = (int64_t) t.timestamp;
  }
  // The owner's live games for the bottom row: every favorite's in Favorite
  // teams, else the board's when it is the owner's (Live games' own team, or
  // a game of theirs on its board).
  if (this->followed_game_live_()) {
    if (this->favorites_mode_()) {
      for (const auto &e : this->fav_)
        if (in.n_live < 2 && !this->fav_off_(e) && e.game.valid && e.game.state == GameState::IN)
          in.live[in.n_live++] = &e.game;
    } else if (this->game_.valid && this->game_.state == GameState::IN) {
      const GameSnapshot &g = this->game_;
      const uint8_t league = this->schedule_.league;
      if (!this->live_mode_() || this->live_fallback_ || this->owner_team_(league, g.team_id) ||
          this->owner_team_(league, g.opp_id))
        in.live[in.n_live++] = &g;
    }
  }
  ::espn::wx_page_compose(in, this->wx_now_(), v);
}

// The time for the Clock page's looks (clock_looks.h), with what they
// follow: when the sun rises and sets, Digital's Show date, and the weather
// when its switch is on. False until the clock is set.
bool GamedayComponent::clock_now(::espn::ClkNow &t) {
  const ESPTime now = this->time_->now();
  if (!now.is_valid())
    return false;
  t.hour = now.hour;
  t.minute = now.minute;
  t.second = now.second;
  t.wday = now.day_of_week - 1;
  t.month = now.month;
  t.mday = now.day_of_month;
  t.date = this->wake_.clock_nodate == 0;
  const ::espn::WxForecast &f = this->wx_forecast_;
  const int32_t day = ::espn::wx_days_from_civil(now.year, now.month, now.day_of_month) - f.day0;
  const bool known = f.valid && day >= 0 && day < (int32_t) ::espn::kWxSunDays;
  t.sun(known ? f.sunrise[day] : ::espn::kWxNoSun, known ? f.sunset[day] : ::espn::kWxNoSun);
  // The weather, worked out once a second: the page asks 20 times in one, and
  // the forecast with the station's reading in it is a big thing to copy.
  const uint32_t ms = millis();
  // The one the Weather card shows: none with no town found, before the first
  // read, or once the last good read is too old (kWxFreshMs)
  const bool on = this->wake_.clock_wx != 0, fresh = this->wx_fresh_();
  if (on && fresh && (this->clk_wx_ms_ == 0 || ms - this->clk_wx_ms_ >= 1000)) {
    this->clk_wx_ms_ = ms == 0 ? 1 : ms;
    const ::espn::WxForecast w = this->wx_now_();
    this->clk_wx_temp_ = (int16_t) ::espn::wx_deg(w.t10, this->wx_fahrenheit_());
    this->clk_wx_code_ = w.code;
  }
  using ::espn::WxIcon;
  static_assert((uint8_t) WxIcon::CLOUD == ::espn::kClkWxCloud && (uint8_t) WxIcon::SUN == ::espn::kClkWxSun &&
                    (uint8_t) WxIcon::MOON == ::espn::kClkWxMoon && (uint8_t) WxIcon::PART == ::espn::kClkWxPart &&
                    (uint8_t) WxIcon::FOG == ::espn::kClkWxFog && (uint8_t) WxIcon::RAIN == ::espn::kClkWxRain &&
                    (uint8_t) WxIcon::SNOW == ::espn::kClkWxSnow && (uint8_t) WxIcon::STORM == ::espn::kClkWxStorm,
                "clock_ink.h names each WxIcon by its number, and kClkWx has their pictures in that order");
  ::espn::clk_weather(t, on, this->wx_place_known_(), fresh, this->clk_wx_temp_,
                      (uint8_t) ::espn::wx_icon(this->clk_wx_code_, false),
                      (uint8_t) ::espn::wx_icon(this->clk_wx_code_, true));
  return true;
}

void GamedayComponent::other_scores_view(::espn::OtherView &v, bool games) const {
  v.n = 0;
  if (!this->favorites_mode_() || !this->clock_set_() || this->time_ == nullptr)
    return;
  ::espn::OtherGame in[::espn::kOtherGames];
  size_t n = 0;
  for (const auto &e : this->fav_) {
    if (n >= ::espn::kOtherGames)
      break;
    if (!e.game.valid || this->fav_off_(e) || !this->fav_in_list_((size_t) e.slot - 1))
      continue;
    // Beside two or four games, not one of those, nor a live score too old to
    // stay among them.
    if (games && (this->sport_.games.feed.shown(::espn::spot_event(e.game.event_id)) ||
                  !::espn::games_board_read_counts(e.game.state == GameState::IN, millis() - e.read_ms)))
      continue;
    const int64_t at = e.game.time_tbd ? ::espn::tbd_day_epoch(e.game.kickoff_epoch) : e.game.kickoff_epoch;
    in[n].game = &e.game;
    in[n].kick = ESPTime::from_epoch_local((time_t) at).to_c_tm();
    n++;
  }
  const struct tm now = this->time_->now().to_c_tm();
  ::espn::other_scores(v, in, n, !games && this->game_.valid ? this->game_.event_id.c_str() : "", now);
}

// After midnight the forecast's first day is yesterday's: move it on a day,
// so the card's high and low are today's, and read it again.
void GamedayComponent::wx_day_tick_() {
  const struct tm now = this->time_->now().to_c_tm();
  const int32_t today = ::espn::wx_days_from_civil(now.tm_year + 1900, (unsigned) now.tm_mon + 1, (unsigned) now.tm_mday);
  if (!::espn::wx_roll_day(this->wx_forecast_, today))
    return;
  ESP_LOGI(TAG, "Weather: a new day, %s", this->wx_forecast_.valid ? "moved the forecast on" : "forecast too old");
  this->wx_reread_ = true;
}

bool GamedayComponent::wx_card_ready_() const {
  const bool answered = this->wx_lookup_status_ == 200;
  return ::espn::wx_card_ready(this->weather_on(), this->wx_.town, answered, this->wx_place_known_(),
                               this->wx_forecast_.valid, millis() - this->wx_read_ms_, this->wx_read_ms_ != 0);
}

void GamedayComponent::start_wx_job_() {
  ::espn::reset_in_place(this->job_);
  this->job_.generation = this->generation_;
  if (this->wx_where_due_ && this->clock_set_()) {
    this->wx_where_due_ = false;
    this->job_.need_wx = 5;
    this->job_.wx_url = ::espn::where_url();
  } else if (this->wx_lookup_due_) {
    this->wx_lookup_due_ = false;
    this->job_.need_wx = 1;
    this->job_.wx_town = this->wx_.town;
    this->job_.wx_url = ::espn::geocode_url(this->wx_.town);
  } else if (!this->wx_forecast_due_()) {
    this->job_.need_wx = 6;
    this->job_.wx_lat = this->wx_.lat;
    this->job_.wx_lon = this->wx_.lon;
    this->job_.wx_at = (int64_t) this->time_->timestamp_now();
    this->job_.wx_url = ::espn::stations_url(this->wx_.lat, this->wx_.lon, this->wx_station_.wide);
  } else if (this->wx_own_ready_() && !this->wx_height_due_()) {
    this->job_.need_wx = 11;
    this->job_.wx_lat = this->wx_.lat;
    this->job_.wx_lon = this->wx_.lon;
    this->job_.wx_at = (int64_t) this->time_->timestamp_now();
    memcpy(this->job_.wx_key, this->wx_own_.saved.key(), sizeof(this->job_.wx_key));
    this->job_.wx_own = this->wx_own_.saved.src;
    this->job_.wx_url = this->job_.wx_own == ::espn::kWxSrcTomorrow
                            ? ::espn::tomorrow_url(this->wx_.lat, this->wx_.lon)
                            : ::espn::pirate_url(this->wx_.lat, this->wx_.lon);
  } else {
    this->job_.need_wx = 2;
    // With the owner's source ready, this read is only ever for the height
    this->job_.wx_height = this->wx_own_ready_();
    this->job_.wx_lat = this->wx_.lat;
    this->job_.wx_lon = this->wx_.lon;
    this->job_.wx_url =
        ::espn::forecast_url(this->wx_.lat, this->wx_.lon, ::espn::kTimezones[this->prefs_.tz_index].iana);
  }
  if (this->wx_start_worker_())
    return;
  // The lookup is still owed. No read went out: it isn't a failed one
  // (wx_failed_), or one of the guess's three tries.
  if (this->job_.need_wx == 1)
    this->wx_lookup_due_ = true;
  else if (this->job_.need_wx == 5)
    this->wx_where_due_ = true;
}

// Starts job_, a weather read. When no task could start, the weather's reads
// wait, or every loop would try again. The scores keep their time:
// start_worker_ put them off a minute, and these tries come sooner.
bool GamedayComponent::wx_start_worker_() {
  const uint32_t score_read_ms = this->next_fetch_ms_;
  this->start_worker_();
  this->wx_unstarted_wait_ms_ = 0;
  if (this->busy_)
    return true;
  this->next_fetch_ms_ = score_read_ms;
  this->wx_unstarted_ms_ = millis();
  this->wx_unstarted_wait_ms_ = ::espn::backoff_ms(1, false, 0, random_uint32());
  ESP_LOGW(TAG, "Weather: the read couldn't start, next try in %us", (unsigned) (this->wx_unstarted_wait_ms_ / 1000));
  return false;
}

// Worker task.
void GamedayComponent::run_wx_job_() {
  Job &j = this->job_;
  const bool stations = j.need_wx == 6;
  const bool own = j.need_wx == 11;
  const bool nws = j.need_wx >= 7 && !own;
  const char *const who = stations ? "the Aviation Weather Center"
                          : nws    ? "the National Weather Service"
                          : own    ? ::espn::wx_src_name(j.wx_own)
                                   : "Open-Meteo";
  // The first two ask callers to say who they are
  std::vector<http_request::Header> headers = {{"User-Agent", stations || nws || own ? FL_USER_AGENT : USER_AGENT},
                                               {"Accept", nws ? "application/geo+json" : "application/json"}};
  if (own)
    headers.push_back({"apikey", j.wx_key});
  this->wx_requests_++;
  // The address carries the town's coordinates, so it stays out of the log,
  // which the device page streams to the network and the problem report
  // keeps.
  ESP_LOGD(TAG, "Weather: reading the %s", stations ? "stations" : "forecast");
  // Not the guess at the panel's own town (5): nobody asked for it, and the
  // forecast would follow a wrong answer. A town the owner typed is looked up,
  // or a panel with an old list could never be given one. Nor the owner's own
  // source: the key would go to whoever answered.
  ::espn::UnverifiedOk unverified_ok(own || j.need_wx == 5 ? ::espn::Source::NONE : ::espn::Source::FORECAST);
  auto container = this->http_->get(j.wx_url, headers, {"retry-after"});
  if (container == nullptr) {
    ESP_LOGW(TAG, "Weather: no answer from %s", who);
    return;
  }
  j.wx_status = container->status_code;
  // No station in the box is a 204 with no body
  if (stations && container->status_code == 204) {
    container->end();
    j.wx_ok = true;
    return;
  }
  if (container->status_code != 200) {
    ESP_LOGW(TAG, "Weather: HTTP %d from %s", container->status_code, who);
    j.wx_retry_after_ms = ::espn::parse_retry_after_ms(container->get_response_header("retry-after"));
    container->end();
    return;
  }
  ContainerReader reader(container, this->wx_bytes_);
  this->bound_read_(reader.pace());
  bool ok = own && j.wx_own == ::espn::kWxSrcTomorrow
                 ? ::espn::parse_tomorrow_from(reader, j.wx_lat, j.wx_lon, j.wx_at, j.wx_forecast, utc_offset_at)
             : own ? ::espn::parse_pirate_from(reader, j.wx_lat, j.wx_lon, j.wx_at, j.wx_forecast, utc_offset_at)
             : j.need_wx == 1 || j.need_wx == 3 ? ::espn::parse_geocode_from(reader, j.wx_place)
             : j.need_wx == 5                ? ::espn::parse_where_from(reader, j.wx_place)
             : j.need_wx == 4                ? ::espn::parse_hour_from(reader, j.wx_hour)
             : stations ? ::espn::parse_stations_from(reader, j.wx_lat, j.wx_lon, j.wx_at, j.wx_station)
             : j.need_wx == 10               ? ::espn::parse_nws_hour_from(reader, j.wx_at, j.wx_hour)
             : j.need_wx == 7 || j.need_wx == 9 ? ::espn::parse_nws_grid_from(reader, j.nws_grid)
             : j.need_wx == 8                ? ::espn::parse_nws_days_from(reader, j.nws_days)
                                             : ::espn::parse_forecast_from(reader, j.wx_forecast, utc_offset_at);
  container->end();
  if (!ok) {
    static const char *const kWhat[] = {"",          "the lookup",       "the forecast", "the venue's lookup",
                                        "the kickoff hour", "where the panel is", "the stations' reports",
                                        "the forecast square", "the forecast days",
                                        "the venue's forecast square", "the kickoff hour",
                                        "the owner's source's forecast"};
    ESP_LOGW(TAG, "Weather: %s didn't parse after %u bytes", kWhat[j.need_wx < 12 ? j.need_wx : 0],
             (unsigned) reader.total());
    return;
  }
  j.wx_ok = true;
}

void GamedayComponent::apply_wx_job_() {
  Job &j = this->job_;
  if (j.need_wx == 5) {
    this->apply_where_job_();
    return;
  }
  if (j.need_wx == 6) {
    this->apply_station_job_();
    return;
  }
  if (j.need_wx == 7 || j.need_wx == 8) {
    this->apply_nws_job_();
    return;
  }
  const uint32_t now = millis();
  if (j.need_wx == 11) {
    if (!this->wx_own_job_current_())
      return;  // the town or the key changed meanwhile; its own read is due now
    if (!j.wx_ok) {
      this->wx_own_failed_(::espn::wx_failed_status(j.wx_status), j.wx_retry_after_ms, now);
      return;
    }
    this->wx_own_.reads.answered();
  } else if (j.need_wx >= 3) {
    this->apply_kick_job_();
    return;
  }
  if (j.need_wx == 1 && j.wx_town != this->wx_.town)
    return;  // the town changed meanwhile; set_town started a new lookup
  if (j.need_wx == 2 && (j.wx_lat != this->wx_.lat || j.wx_lon != this->wx_.lon))
    return;  // a forecast for the town before; the new one's is due now
  if (!j.wx_ok) {
    this->wx_failed_(now, j.wx_status, j.wx_retry_after_ms);
    ESP_LOGW(TAG, "Weather: %u failed read(s) in a row, next try in %us", (unsigned) this->wx_fail_.streak,
             (unsigned) (this->wx_backoff_ms_ / 1000));
    if (j.need_wx == 1) {
      this->wx_lookup_status_ = ::espn::wx_failed_status(j.wx_status);
      this->wx_lookup_due_ = true;  // tried again after the wait
    } else if (!j.wx_height) {  // the forecast up is the owner's source's, and fine
      this->wx_status_ = ::espn::wx_failed_status(j.wx_status);
    }
    this->rebuild_state_(&this->last_fields_);
    return;
  }
  this->wx_fail_ms_ = 0;
  this->wx_fail_.clear();
  this->net_.worked();
  // With no failed ESPN read, only the forecast's said this Wi-Fi needs a sign-in.
  if (this->fail_run_.streak == 0)
    this->set_captive_(false);
  if (j.need_wx == 1) {
    this->wx_lookup_status_ = 200;
    memset(this->wx_.place, 0, sizeof(this->wx_.place));
    memcpy(this->wx_.place, j.wx_place.name.data(), j.wx_place.name.size());
    memset(this->wx_.country, 0, sizeof(this->wx_.country));
    if (j.wx_place.country.size() == 2)
      memcpy(this->wx_.country, j.wx_place.country.data(), 2);
    this->wx_.lat = j.wx_place.lat;
    this->wx_.lon = j.wx_place.lon;
    this->fl_new_home_();
    // The town, not its coordinates: the log is streamed to the network.
    ESP_LOGI(TAG, "Weather: %s is %s", this->wx_.town,
             this->wx_place_known_() ? this->wx_.place : "not a place Open-Meteo knows");
    this->save_wx_();  // rebuilds the state; the forecast read is due now
    if (this->walk_home_up_())
      this->fire_action_("walk");  // Where's home: the place, or that it wasn't found
    return;
  }
  if (j.wx_height) {
    // The owner's source keeps the forecast, also when Flights closed or the
    // key changed during the read
    this->wx_height_asked_ = true;
    this->keep_home_(j.wx_forecast.elev_m);
    this->rebuild_state_(&this->last_fields_);
    return;
  }
  this->wx_status_ = 200;
  this->wx_forecast_ = j.wx_forecast;
  if (this->clock_set_() && this->time_ != nullptr)
    this->wx_pressure_.add((int64_t) this->time_->timestamp_now(), this->wx_forecast_);
  this->wx_read_ms_ = now == 0 ? 1 : now;
  this->wx_reread_ = false;
  // The owner's source's height only for a town that has none: its map and
  // Open-Meteo's can differ, and each change is a write to flash.
  if (this->wx_forecast_.own == 0 || !this->fl_home_known_())
    this->keep_home_(this->wx_forecast_.elev_m);
  this->wx_use_nws_();
  ESP_LOGI(TAG, "Weather: %.1f F now, %.1f/%.1f today, code %u", this->wx_forecast_.t10 / 10.0,
           this->wx_forecast_.today.hi10 / 10.0, this->wx_forecast_.today.lo10 / 10.0,
           (unsigned) this->wx_forecast_.code);
  this->wx_redraw_();
}

void GamedayComponent::wx_redraw_() {
  this->rebuild_state_(&this->last_fields_);
  if (this->countdown_shown_ == ::espn::CountdownCard::WEATHER)
    this->emit_({});  // the card is up: redraw it with the new numbers
  if (this->walk_home_up_())
    this->fire_action_("walk");  // Where's home: its weather
}

::espn::WxForecast GamedayComponent::wx_now_() const {
  const int64_t now = this->clock_set_() && this->time_ != nullptr ? (int64_t) this->time_->timestamp_now() : 0;
  return ::espn::wx_with_station(this->wx_forecast_, this->wx_station_.now, now);
}

void GamedayComponent::apply_station_job_() {
  const Job &j = this->job_;
  if (!this->wx_job_current_())
    return;  // the new town's is due once its forecast is in
  if (!j.wx_ok) {
    // The report in use stays until it is too old, then Open-Meteo's now
    this->wx_station_.failed(millis(), ::espn::is_throttle_status(j.wx_status), j.wx_retry_after_ms, random_uint32());
    ESP_LOGW(TAG, "Weather: no station reports, %u in a row, next try in %us",
             (unsigned) this->wx_station_.fail.streak, (unsigned) (this->wx_station_.wait_ms / 1000));
    return;
  }
  this->wx_station_.answered(millis(), j.wx_station);
  if (j.wx_station.valid)
    ESP_LOGI(TAG, "Weather: %s, %.0f km away, says %.1f F, code %u, %d min ago", j.wx_station.id, j.wx_station.km,
             j.wx_station.t10 / 10.0, (unsigned) j.wx_station.code, (int) ((j.wx_at - j.wx_station.at) / 60));
  else
    ESP_LOGI(TAG, "Weather: no station with a fresh report%s", this->wx_station_.wait_ms == 0 ? ", looking farther out" : "");
  this->wx_redraw_();
}

// ---- The National Weather Service's days (nws.h) ---------------------------------

uint8_t GamedayComponent::nws_due_() {
  // Open-Meteo first for a new town: its one read fills the whole page.
  if (this->busy_ || this->wx_read_ms_ == 0 || this->wx_lookup_due_ || !this->wx_wanted_())
    return 0;
  if (this->wx_own_ready_())
    return 0;  // the owner's source has the days too
  // A town looked up before the panel kept the country goes by the time zone;
  // the Weather Service answers 404 for one that isn't in the US.
  const std::string cc = this->wx_country_();
  if (cc.empty() ? !::espn::wx_tz_f(::espn::kTimezones[this->prefs_.tz_index].iana) : !::espn::nws_country(cc))
    return 0;
  if (!this->nws_here_()) {
    this->nws_ = ::espn::NwsTown{};
    this->nws_.lat = this->wx_.lat;
    this->nws_.lon = this->wx_.lon;
  }
  return this->nws_.due(millis());
}

void GamedayComponent::start_nws_job_(uint8_t kind) {
  ::espn::reset_in_place(this->job_);
  this->job_.generation = this->generation_;
  this->job_.need_wx = kind == 1 ? 7 : 8;
  this->job_.wx_lat = this->wx_.lat;
  this->job_.wx_lon = this->wx_.lon;
  this->job_.wx_url =
      kind == 1 ? ::espn::nws_grid_url(this->wx_.lat, this->wx_.lon) : ::espn::nws_days_url(this->nws_.grid);
  this->wx_start_worker_();
}

void GamedayComponent::apply_nws_job_() {
  Job &j = this->job_;
  if (!this->wx_job_current_())
    return;  // the town changed meanwhile
  if (!j.wx_ok) {
    this->nws_failed_(::espn::wx_failed_status(j.wx_status), j.wx_retry_after_ms);
    return;
  }
  const uint32_t now = millis() == 0 ? 1 : millis();
  this->nws_.fail_ms = 0;
  if (j.need_wx == 7) {
    this->nws_.grid = j.nws_grid;
    this->nws_.grid_known = true;
    this->nws_.outside = false;
    this->nws_.grid_ms = now;
    return;  // the forecast is read next (nws_due_)
  }
  this->nws_.fail.clear();
  ::espn::nws_keep_today(j.nws_days, this->nws_.days);
  this->nws_.days = j.nws_days;
  this->nws_.read_ms = now;
  this->nws_.status = 200;
  this->wx_use_nws_();
  ESP_LOGI(TAG, "Weather: the National Weather Service's days, %.1f/%.1f tomorrow",
           this->wx_forecast_.next[0].hi10 / 10.0, this->wx_forecast_.next[0].lo10 / 10.0);
  this->wx_redraw_();
}

// Open-Meteo has the days from now on: they are read again when the
// forecast has the Weather Service's.
void GamedayComponent::nws_failed_(int status, uint32_t retry_after_ms) {
  const uint32_t wait = this->nws_.fail.fail(::espn::is_throttle_status(status), retry_after_ms, random_uint32());
  this->nws_.failed(this->job_.need_wx == 7, status, wait, millis());
  if (this->nws_.outside)
    ESP_LOGI(TAG, "Weather: the National Weather Service doesn't cover the town, so its days are Open-Meteo's");
  else
    ESP_LOGW(TAG, "Weather: %u failed National Weather Service read(s) in a row, days from Open-Meteo, next try in %us",
             (unsigned) this->nws_.fail.streak, (unsigned) (wait / 1000));
  if (this->wx_forecast_.nws)
    this->wx_reread_ = true;
  this->rebuild_state_(&this->last_fields_);
}

void GamedayComponent::wx_use_nws_() {
  if (this->wx_forecast_.own == 0 && this->nws_here_() && millis() - this->nws_.read_ms < ::espn::kWxFreshMs)
    ::espn::wx_use_nws(this->wx_forecast_, this->nws_.days);
}

// The town guessed from the panel's internet address. It stands for a
// lookup that answered, so the forecast is read next; the device page asks
// whether it's right (townguess in the state document).
void GamedayComponent::apply_where_job_() {
  Job &j = this->job_;
  // A town typed or cleared while the guess was out is the owner's, so drop the guess and its failure
  if (this->wx_.town[0] != '\0' || this->wx_page_.town_by == kTownByOwner)
    return;
  if (!j.wx_ok) {
    if (++this->wx_where_tries_ < 3) {
      this->wx_failed_(millis(), j.wx_status, j.wx_retry_after_ms);
      this->wx_where_due_ = true;
    } else {
      this->wx_fail_ms_ = 0;
      this->wx_fail_.clear();
      ESP_LOGW(TAG, "Weather: couldn't tell where the panel is; the device page asks for a town");
    }
    return;
  }
  this->wx_fail_ms_ = 0;
  this->wx_fail_.clear();
  this->net_.worked();
  if (j.wx_place.name.empty() || j.wx_place.town.empty()) {
    ESP_LOGW(TAG, "Weather: the internet address names no town; the device page asks for one");
    return;
  }
  memcpy(this->wx_.town, j.wx_place.town.data(), std::min(j.wx_place.town.size(), sizeof(this->wx_.town) - 1));
  memset(this->wx_.place, 0, sizeof(this->wx_.place));
  memcpy(this->wx_.place, j.wx_place.name.data(), std::min(j.wx_place.name.size(), sizeof(this->wx_.place) - 1));
  memset(this->wx_.country, 0, sizeof(this->wx_.country));
  if (j.wx_place.country.size() == 2)
    memcpy(this->wx_.country, j.wx_place.country.data(), 2);
  this->wx_.lat = j.wx_place.lat;
  this->wx_.lon = j.wx_place.lon;
  this->fl_new_home_();
  this->wx_lookup_status_ = 200;
  this->wx_page_.town_by = kTownByGuess;
  this->wx_page_pref_.save(&this->wx_page_);
  ESP_LOGI(TAG, "Weather: guessed %s from the internet address", this->wx_.place);
  this->save_wx_();  // rebuilds the state; the forecast read is due now
}

void GamedayComponent::wx_fields_(UpdateFields &f) {
  f.wx_card = true;
  f.clock = false;  // the card has the clock card's screen
  f.wx_text = ::espn::wx_card_text(this->weather_on(), this->wx_.town, this->wx_lookup_status_ == 200,
                                   this->wx_place_known_());
  if (!f.wx_text.empty()) {
    f.message = f.wx_text;  // in the no-game screen's words label
    return;
  }
  if (!this->wx_forecast_.valid)
    return;
  const ::espn::WxForecast w = this->wx_now_();
  const bool wide = this->panels_ == nullptr || this->panels_->cols() >= 2;
  const bool fahr = this->wx_fahrenheit_();
  auto deg = [fahr](int t10) { return ::espn::wx_deg(t10, fahr); };
  f.wx_temp = deg(w.t10);
  f.wx_hi = deg(w.today.hi10);
  f.wx_lo = deg(w.today.lo10);
  f.wx_icon = (uint8_t) ::espn::wx_icon(w.code, w.night);
  f.wx_words = ::espn::wx_words(w.code, wide);
  f.wx_d1 = ::espn::weekday_text(w.next[0].wday);
  f.wx_d1_hilo = ::espn::wx_hilo_text(deg(w.next[0].hi10), deg(w.next[0].lo10));
  f.wx_d1_icon = (uint8_t) ::espn::wx_icon(w.next[0].code, false);
  f.wx_d2 = ::espn::weekday_text(w.next[1].wday);
  f.wx_d2_hilo = ::espn::wx_hilo_text(deg(w.next[1].hi10), deg(w.next[1].lo10));
  f.wx_d2_icon = (uint8_t) ::espn::wx_icon(w.next[1].code, false);
}

std::string GamedayComponent::wx_country_() const {
  // Only once the lookup found the town; a town looked up before the panel
  // kept the country has none, and the time zone decides.
  if (!this->wx_place_known_() || this->wx_.country[0] == '\0')
    return "";
  return std::string(this->wx_.country, sizeof(this->wx_.country));
}

bool GamedayComponent::wx_fahrenheit_() const {
  return ::espn::wx_fahrenheit(this->wx_.unit, this->wx_country_(), ::espn::kTimezones[this->prefs_.tz_index].iana);
}

void GamedayComponent::set_wx_unit(uint8_t unit) {
  if (unit > ::espn::kWxUnitC || unit == this->wx_.unit)
    return;
  this->wx_.unit = unit;
  ESP_LOGI(TAG, "Weather in %s", unit == ::espn::kWxUnitF   ? "Fahrenheit"
                                 : unit == ::espn::kWxUnitC ? "Celsius"
                                                            : "the town's or time zone's degrees");
  this->save_wx_();
  this->redraw_board_();  // the card, the next game's forecast and the ticker
}

void GamedayComponent::set_wx_line(::espn::WxHold hold) {
  if ((uint8_t) hold == this->wx_page_.line)
    return;
  this->wx_page_.line = (uint8_t) hold;
  if (hold == ::espn::WxHold::TURNS)
    ESP_LOGI(TAG, "Weather page: the bottom line takes turns");
  else
    ESP_LOGI(TAG, "Weather page: the bottom line stays on fact %u", (unsigned) hold);
  this->wx_page_pref_.save(&this->wx_page_);
  this->sync_prefs_();
  this->rebuild_state_(&this->last_fields_);  // the page draws it at its next frame
}

// Taking turns, the next look, once each time the page comes up: from the
// page's on_load before its first frame (a pick under Showing, After the
// game, a restart on it), or the screen lighting again on it (wxp_tick_).
// Saved, so a restart moves on too: a few writes a day at most, which
// ESPHome makes at its next flash sync.
void GamedayComponent::weather_page_up() {
  if (this->wxp_turned_ || ::espn::wx_look_from_stored(this->wx_page_.look) != ::espn::kWxLookTurns)
    return;
  this->wxp_turned_ = true;
  this->wx_page_.turn = (uint8_t) ((this->wx_page_.turn + 1) % ::espn::kWxLooks);
  this->wx_page_pref_.save(&this->wx_page_);
  static const char *const kNames[::espn::kWxLooks] = {"sky", "big picture", "day ahead", "posters"};
  ESP_LOGI(TAG, "Weather page: its turn for the %s look",
           kNames[(uint8_t) ::espn::wx_look_now(::espn::kWxLookTurns, this->wx_page_.turn) % ::espn::kWxLooks]);
}

void GamedayComponent::set_wx_look(uint8_t pick) {
  if (pick >= ::espn::kWxLookPicks || pick + 1 == this->wx_page_.look)
    return;
  this->wx_page_.look = (uint8_t) (pick + 1);
  static const char *const kLooks[::espn::kWxLookPicks] = {"take turns", "sky", "big picture", "day ahead", "posters"};
  ESP_LOGI(TAG, "Weather page: look %s", kLooks[pick]);
  this->wx_page_pref_.save(&this->wx_page_);
  this->sync_prefs_();
  this->rebuild_state_(&this->last_fields_);  // the page draws it at its next frame
}

uint32_t GamedayComponent::espn_quiet_ms_() const {
  const uint32_t now = millis();
  if (!this->favorites_mode_() || this->demo_playing_()) {
    int32_t left = (int32_t) (this->next_fetch_ms_ - now);
    return left > 0 ? (uint32_t) left : 0;
  }
  // Favorite teams re-runs its choice every FAV_TICK, so next_fetch_ms_ is
  // never far off there: the reads it would start come from the favorites.
  if (this->force_schedule_)
    return 0;
  // No favorite is read until a back-off is over, a live one's polls
  // included (start_fav_job_), so the gap runs to its end.
  const uint32_t backoff = ::espn::backoff_left_ms(this->backoff_since_ms_, this->backoff_ms_, now);
  if (backoff > 0)
    return backoff;
  const int64_t tnow = (int64_t) this->time_->timestamp_now();
  uint32_t quiet = UINT32_MAX;
  for (const auto &e : this->fav_) {
    if (this->fav_off_(e))
      continue;  // not read (start_fav_job_), so never waited for
    quiet = std::min(quiet, ::espn::wx_fav_read_in_ms(!e.sched.valid || e.stale, e.fetched_ms, now, RETRY_INTERVAL,
                                                      SCHEDULE_INTERVAL));
    // A cup read waiting, or a favorite under way (or due to be): its polls
    // come every few seconds, and the weather waits for them.
    if (e.comp_next > 0 && e.comp_next < (int) e.comps.size())
      return 0;
    if (e.game.valid && (e.game.state == GameState::IN ||
                         (e.game.state == GameState::PRE && !e.game.time_tbd && e.game.kickoff_epoch <= tnow)))
      return 0;
  }
  if (this->fav_locked_ && this->fav_shown_ >= 0)
    quiet = std::min(quiet, ::espn::wx_due_in_ms(this->fav_poll_ms_, this->interval_for_phase_(), now));
  return quiet;
}

// In Favorite teams mode espn_quiet_ms_() is 0 for as long as a favorite is
// live, so the weather never reads during a game. A ticker day read is cut
// the moment the board's own read comes due (loop()), so it goes in the
// gaps a live game leaves: up to the shown game's next poll, and the other
// live favorites' slower polls (fav_side_due_()).
uint32_t GamedayComponent::strip_quiet_ms_() const {
  if (!this->favorites_mode_() || this->demo_playing_())
    return this->espn_quiet_ms_();
  if (this->force_schedule_)
    return 0;
  const uint32_t now = millis();
  const uint32_t backoff = ::espn::backoff_left_ms(this->backoff_since_ms_, this->backoff_ms_, now);
  if (backoff > 0)
    return backoff;  // as in espn_quiet_ms_()
  const int64_t tnow = (int64_t) this->time_->timestamp_now();
  const bool locked = this->fav_locked_ && this->fav_shown_ >= 0;
  const bool extras = this->jump_to_action() || this->score_banner();
  const bool stick = this->prefs4_.collide != 1;
  uint32_t quiet = UINT32_MAX;
  for (size_t i = 0; i < this->fav_.size(); i++) {
    const FavEntry &e = this->fav_[i];
    if (this->fav_off_(e))
      continue;
    quiet = std::min(quiet, ::espn::wx_fav_read_in_ms(!e.sched.valid || e.stale, e.fetched_ms, now, RETRY_INTERVAL,
                                                      SCHEDULE_INTERVAL));
    if (e.comp_next > 0 && e.comp_next < (int) e.comps.size())
      return 0;
    const bool live = e.game.valid && (e.game.state == GameState::IN ||
                                       (e.game.state == GameState::PRE && !e.game.time_tbd && e.game.kickoff_epoch <= tnow));
    if (!live || (int) i == this->fav_shown_)
      continue;
    // A live game the board hasn't settled on: its read is next.
    if (!locked)
      return 0;
    if (e.sched.valid && !e.stale && ::espn::fav_side_polled(e.game, this->game_, extras, stick, tnow))
      quiet = std::min(quiet, ::espn::wx_due_in_ms(e.side_ms, ::espn::side_poll_wait_ms(e.side_fails, FAV_SIDE_INTERVAL), now));
  }
  if (locked)
    quiet = std::min(quiet, ::espn::wx_due_in_ms(this->fav_poll_ms_, this->interval_for_phase_(), now));
  else if (this->fav_shown_ >= 0) {
    const FavEntry &e = this->fav_[this->fav_shown_];
    if (e.game.valid && e.game.state == GameState::IN)
      return 0;
  }
  return quiet;
}

// ---- The kickoff forecast (weather.h) --------------------------------------------

// Main loop: what the next game's forecast needs read now, if anything. A
// game nobody can forecast yet (more than 15 days off) waits until it
// can; one ESPN sends a forecast for needs nothing.
uint8_t GamedayComponent::kick_due_() {
  if (this->busy_ || this->demo_playing_() || !this->clock_set_())
    return 0;
  const GameSnapshot &g = this->game_;
  const bool outdoor = g.sport == ::espn::Sport::FOOTBALL || g.sport == ::espn::Sport::BASEBALL ||
                       g.sport == ::espn::Sport::SOCCER;
  if (!::espn::wx_kick_wanted(g.valid && g.state == GameState::PRE && !g.time_tbd, outdoor, g.venue_indoor,
                              g.weather_f != ::espn::kNoWeatherF, g.venue_place, g.kickoff_epoch,
                              (int64_t) this->time_->timestamp_now()))
    return 0;
  const uint32_t now = millis();
  if (this->kick_fail_ms_ != 0 && now - this->kick_fail_ms_ < this->kick_backoff_ms_)
    return 0;
  return this->kicks_.due(g.event_id, g.kickoff_epoch, g.venue_place, now, (int64_t) this->time_->timestamp_now());
}

void GamedayComponent::start_kick_job_(uint8_t kind) {
  const GameSnapshot &g = this->game_;
  ::espn::reset_in_place(this->job_);
  this->job_.generation = this->generation_;
  this->job_.need_wx = kind;
  this->job_.wx_event = g.event_id;
  this->job_.wx_at = g.kickoff_epoch;
  this->job_.wx_town = g.venue_place;
  if (kind == 3) {
    this->job_.wx_url = ::espn::geocode_url(g.venue_place);
  } else {
    const ::espn::WxKicks::Venue *v = this->kicks_.venue(g.venue_place);
    this->job_.wx_lat = v->lat;
    this->job_.wx_lon = v->lon;
    this->job_.wx_url = kind == 9    ? ::espn::nws_grid_url(v->lat, v->lon)
                        : kind == 10 ? ::espn::nws_hours_url(v->grid)
                                     : ::espn::hour_url(v->lat, v->lon, g.kickoff_epoch);
  }
  this->wx_start_worker_();
}

void GamedayComponent::apply_kick_job_() {
  Job &j = this->job_;
  const uint32_t now = millis() == 0 ? 1 : millis();
  if (!j.wx_ok && j.need_wx >= 9) {
    this->kicks_.nws_failed(j.wx_town, ::espn::wx_failed_status(j.wx_status), now);
    ESP_LOGW(TAG, "Kickoff forecast: nothing from the National Weather Service, so Open-Meteo's");
    return;  // Open-Meteo's hour is read next (kick_due_)
  }
  if (j.need_wx == 9) {
    this->kicks_.put_grid(j.wx_town, j.nws_grid, now);
    return;  // the hour is read next
  }
  if (!j.wx_ok) {
    this->kick_status_ = ::espn::wx_failed_status(j.wx_status);
    this->kick_fail_ms_ = now;
    this->kick_backoff_ms_ =
        this->kick_fail_.fail(::espn::is_throttle_status(j.wx_status), j.wx_retry_after_ms, random_uint32());
    ESP_LOGW(TAG, "Kickoff forecast: %u failed read(s) in a row, next try in %us", (unsigned) this->kick_fail_.streak,
             (unsigned) (this->kick_backoff_ms_ / 1000));
    return;
  }
  this->kick_fail_ms_ = 0;
  this->kick_fail_.clear();
  this->kick_status_ = 200;
  if (j.need_wx == 3) {
    // Kept whatever the board shows now: the next poll's game is likely the same.
    const ::espn::WxKicks::Venue &v =
        this->kicks_.put_venue(j.wx_town, !j.wx_place.name.empty(), j.wx_place.lat, j.wx_place.lon,
                                ::espn::nws_country(j.wx_place.country));
    if (v.found)
      ESP_LOGI(TAG, "Kickoff forecast: %s is %s", v.place.c_str(), j.wx_place.name.c_str());
    else {
      // The town in an info line only: warnings go into the problem report.
      ESP_LOGW(TAG, "Kickoff forecast: Open-Meteo doesn't know the panel's town, so no forecast of its own");
      ESP_LOGI(TAG, "Kickoff forecast: the town was %s", v.place.c_str());
    }
    return;  // the hour is read next (kick_due_)
  }
  if (j.wx_hour.nws)
    j.wx_hour.night = ::espn::wx_sun_down(j.wx_at, j.wx_lat, j.wx_lon);
  // Kept even if the board has moved on, for the next time that game's card
  // comes up.
  const ::espn::WxKicks::Slot *slot = this->kicks_.put_slot(j.wx_event, j.wx_at, j.wx_town, j.wx_hour, now);
  ESP_LOGI(TAG, "Kickoff forecast for %s: %.1f F, code %u%s, from %s", j.wx_town.c_str(), j.wx_hour.t10 / 10.0,
           (unsigned) j.wx_hour.code, j.wx_hour.night ? ", after dark" : "",
           j.wx_hour.nws ? "the National Weather Service" : "Open-Meteo");
  if (this->game_.valid && this->kick_slot_(this->game_) == slot)
    this->redraw_board_();  // the board's forecast and the ticker now
}

// ESPN's forecast first: it is the stadium's, the one broadcasts quote. The
// panel's own only fills in where ESPN's event has none.
void GamedayComponent::kick_fields_(UpdateFields &f, ::espn::TickerOptions &o) const {
  const GameSnapshot &g = this->game_;
  if (!g.valid || g.state != GameState::PRE || this->demo_playing_())
    return;
  const bool fahr = this->wx_fahrenheit_();
  int t10;
  uint8_t icon;
  if (g.weather_f != ::espn::kNoWeatherF) {
    t10 = g.weather_f * 10;
    // ESPN's icon number can be for the hour it read the forecast, not the
    // kickoff's: the sun or the moon by whether the sun is up at the venue, when
    // its state is known (a US venue), else ESPN's as it is.
    const std::string words = ::espn::espn_wx_words(g.weather);
    icon = ::espn::espn_wx_icon(g.weather_accu, words);
    int dark = g.time_tbd ? -1 : ::espn::wx_venue_dark(g.kickoff_epoch, g.venue_place);
    if (dark >= 0)
      icon = ::espn::wx_icon_at(icon, dark == 1);
    if (!fahr)
      o.weather = ::espn::wx_ticker_text(t10, false, words);
  } else if (const ::espn::WxKicks::Slot *k = this->kick_slot_(g);
             k != nullptr && k->hour.valid && millis() - k->read_ms < ::espn::kWxKickStaleMs) {
    t10 = k->hour.t10;
    icon = (uint8_t) ::espn::wx_icon(k->hour.code, k->hour.night);  // is_day at the venue
    o.weather = ::espn::wx_ticker_text(t10, fahr, ::espn::wx_words(k->hour.code, true));
  } else {
    return;
  }
  f.kick_temp = ::espn::wx_temp_text(::espn::wx_deg(t10, fahr));
  f.kick_unit = fahr ? "F" : "C";
  f.kick_icon = icon;
}

// Once a second: put the card up, or take it down, when its turn changes.
void GamedayComponent::countdown_tick_() {
  if (this->countdown_tick_ms_ != 0 && millis() - this->countdown_tick_ms_ < 1000)
    return;
  this->countdown_tick_ms_ = millis() == 0 ? 1 : millis();
  if (!this->clock_set_())
    return;
  if (this->countdown_card_((int64_t) this->time_->timestamp_now()) != this->countdown_shown_)
    this->emit_({});
  this->wx_day_tick_();
  this->day_tick_();
}

// Nothing else redraws at midnight: the fallback team can go 15 minutes
// between reads before a far kickoff, and a favorite hours. A game under way
// has no kickoff label, and is redrawn every read anyway.
void GamedayComponent::day_tick_() {
  if (this->drawn_day_ == 0 || ::espn::local_day(this->time_->now().to_c_tm()) == this->drawn_day_)
    return;
  if (this->demo_playing_() || (this->game_.valid && this->game_.state == GameState::IN))
    return;
  ESP_LOGI(TAG, "New local day, redrawing the kickoff labels");
  this->redraw_board_();
}

// ---- The Flights page (flights.h, flights_page.h) -----------------------------

// Built for size, as flights.h is.
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize("Os")
#endif

void GamedayComponent::load_fl_() {
  this->fl_pref_ = global_preferences->make_preference<PrefsFl>(fnv1_hash("gameday_fl_v1"));
  if (!this->fl_pref_.load(&this->fl_)) {
    this->fl_ = PrefsFl{};
    this->fl_.rad = ::espn::kFlRadiusDefault;
  }
  // A later firmware's blob, or damage, goes back to the defaults field by field.
  if (this->fl_.rad >= ::espn::kFlRadiusSteps)
    this->fl_.rad = ::espn::kFlRadiusDefault;
  if (this->fl_.face > 8)
    this->fl_.face = 0;
  if (this->fl_.look >= ::espn::kFlLookPicks)
    this->fl_.look = 0;
  if (this->fl_.rare >= ::espn::kFlRareModes)
    this->fl_.rare = 0;
  if (this->fl_.kind >= ::espn::kFlRareKinds)
    this->fl_.kind = 0;
  if (this->fl_.empty >= ::espn::kFlEmptyPicks)
    this->fl_.empty = 0;
  this->fl_.no_iss = this->fl_.no_iss != 0;
  this->fl_.every = ::espn::fl_every(this->fl_.every);
  this->fl_.rx[::espn::kFlTextMax] = '\0';
  this->fl_.key[::espn::kFlTextMax] = '\0';
  if (!::espn::fl_text_ok(this->fl_.rx))
    memset(this->fl_.rx, 0, sizeof(this->fl_.rx));
  if (!::espn::fl_text_ok(this->fl_.key))
    memset(this->fl_.key, 0, sizeof(this->fl_.key));
  PrefsFlLooks &l = this->fl_looks_;
  this->fl_looks_pref_ = global_preferences->make_preference<PrefsFlLooks>(fnv1_hash("gameday_fl_looks_v1"));
  if (!this->fl_looks_pref_.load(&l))
    l = PrefsFlLooks{};
  l.looks = ::espn::fl_looks_loaded(l.looks, this->fl_.look);
  if (l.side >= ::espn::kFlSides)
    l.side = 0;
  FlData &d = this->fl_data_;
  d.home_pref = global_preferences->make_preference<PrefsHome>(fnv1_hash("gameday_home_v1"));
  if (!d.home_pref.load(&d.home) || !::espn::wx_elev_ok(d.home.elev_m))
    d.home = PrefsHome{0, 0, ::espn::kWxNoFact};
}

void GamedayComponent::set_fl_looks_(const PrefsFlLooks &p) {
  if (memcmp(&p, &this->fl_looks_, sizeof(p)) == 0)
    return;
  this->fl_looks_ = p;
  char looks[::espn::kFlLooksText];
  ::espn::fl_looks_text(p.looks, looks, sizeof(looks));
  ESP_LOGI(TAG, "Flights: looks %s; beside the radar %s", looks, p.side == 0 ? "one plane" : "the closest planes");
  this->fl_looks_pref_.save(&this->fl_looks_);
  this->sync_prefs_();
  this->rebuild_state_(&this->last_fields_);
}

bool GamedayComponent::fl_home_known_() const {
  const PrefsHome &h = this->fl_data_.home;
  return h.elev_m != ::espn::kWxNoFact && h.lat == this->wx_.lat && h.lon == this->wx_.lon;
}

void GamedayComponent::keep_home_(int16_t elev_m) {
  PrefsHome &h = this->fl_data_.home;
  if (elev_m == ::espn::kWxNoFact || (this->fl_home_known_() && h.elev_m == elev_m))
    return;
  h = PrefsHome{this->wx_.lat, this->wx_.lon, elev_m};
  ESP_LOGI(TAG, "Flights: home is %d m above sea level", (int) elev_m);
  this->fl_data_.home_pref.save(&h);
  this->sync_prefs_();
}

void GamedayComponent::set_fl_(const PrefsFl &p) {
  if (memcmp(&p, &this->fl_, sizeof(p)) == 0)
    return;
  const bool rx = strcmp(p.rx, this->fl_.rx) != 0, key = strcmp(p.key, this->fl_.key) != 0;
  const bool rad = p.rad != this->fl_.rad || p.empty != this->fl_.empty;
  this->fl_ = p;
  if (rx) {
    // A new receiver gets its own tries, starting now.
    this->fl_rx_fails_ = 0;
    this->fl_rx_ms_ = 0;
    ESP_LOGI(TAG, "Flights: receiver %s", p.rx[0] != '\0' ? p.rx : "none, adsb.lol only");
  }
  if (key) {
    // A new key can lift a limit, so adsb.lol is asked again now.
    this->fl_fail_ms_ = 0;
    this->fl_fail_.clear();
    this->fl_lol_at_ = 0;
    ESP_LOGI(TAG, "Flights: adsb.lol key %s", p.key[0] != '\0' ? "set" : "cleared");
  }
  if (rad) {
    // Read the new distance now; until then the page draws the planes within
    // it. The next read finds out again whether the sky is empty.
    this->fl_data_.far = false;
    this->fl_rx_ms_ = 0;
    this->fl_lol_at_ = 0;
  }
  char radius[16];
  this->fl_radius_text_(radius, sizeof(radius));
  static const char *const kEmpty[::espn::kFlEmptyPicks] = {"looks farther out", "shows the weather",
                                                            "shows the clock"};
  static const char *const kRare[] = {"off", "on Flights, notable", "on Flights, military", "take the panel, notable",
                                      "take the panel, military"};
  ESP_LOGI(TAG, "Flights: within %s, adsb.lol every %u s, rare planes %s; an empty sky %s; the Space Station %s",
           radius, (unsigned) (::espn::fl_lol_gap_ms(this->fl_.every, this->fl_.key[0] != '\0', true) / 1000),
           kRare[this->fl_.rare == (uint8_t) ::espn::FlRareMode::OFF ? 0 : this->fl_.rare + 1 + this->fl_.kind],
           kEmpty[this->fl_.empty], this->fl_.no_iss ? "off" : "on");
  this->fl_pref_.save(&this->fl_);
  this->sync_prefs_();
  this->rebuild_state_(&this->last_fields_);
}

// The last read was the old town's sky: forget it and read the new one's
// now. A wait after a limit or a failure still runs.
void GamedayComponent::fl_new_home_() {
  this->wx_height_asked_ = false;
  this->fl_data_.far = false;
  this->fl_read_ms_ = 0;
  this->fl_rx_ms_ = 0;
  this->fl_lol_at_ = 0;
}

void GamedayComponent::fl_radius_text_(char *out, size_t n) const {
  const bool metric = this->fl_metric_();
  snprintf(out, n, "%u %s", (unsigned) (metric ? ::espn::kFlRadiusKm[this->fl_.rad] : ::espn::kFlRadiusMi[this->fl_.rad]),
           metric ? "km" : "mi");
}

uint32_t GamedayComponent::fl_stale_ms_() const {
  return ::espn::fl_stale_ms(this->fl_receiver_(), this->fl_.every, this->fl_.key[0] != '\0');
}

uint32_t GamedayComponent::fl_wait_s_() const {
  // Copied before the clock is read, as in ages_json_, which calls this on
  // the web server task.
  const uint32_t fail_ms = this->fl_fail_ms_, backoff_ms = this->fl_backoff_ms_;
  return ::espn::backoff_wait_s(fail_ms, backoff_ms, millis());
}

uint32_t GamedayComponent::wx_wait_s_() const {
  // On the web server task too (ages_json_): copied before the clock is read.
  const uint32_t fail_ms = this->wx_fail_ms_, backoff_ms = this->wx_backoff_ms_;
  return ::espn::backoff_wait_s(fail_ms, backoff_ms, millis());
}

int GamedayComponent::fl_route_index_() const {
  return ::espn::fl_route_plane(this->fl_data_.sky, this->fl_card_index_(), this->fl_data_.far);
}

int GamedayComponent::fl_card_index_() const {
  if (this->fl_data_.card[0] == '\0')
    return -1;
  const ::espn::Sky &sky = this->fl_data_.sky;
  for (uint8_t i = 0; i < sky.n; i++)
    if (strcmp(sky.p[i].hex, this->fl_data_.card) == 0)
      return i;
  return -1;
}

const GamedayComponent::FlRouteSlot *GamedayComponent::fl_route_slot_(const char *call) const {
  if (!::espn::airline_call(call))
    return nullptr;
  const uint32_t now = millis();
  for (const auto &r : this->fl_data_.routes) {
    if (r.call[0] == '\0' || strcmp(r.call, call) != 0)
      continue;
    return now - r.at_ms < (r.route.found ? ::espn::kFlRouteHitMs : ::espn::kFlRouteMissMs) ? &r : nullptr;
  }
  return nullptr;
}

// Whether the Flights page is up on a lit screen: only then does it read,
// or for a rare plane to take the panel (FlData::watch).
void GamedayComponent::fl_tick_() {
  const uint32_t now = millis();
  if (now - this->fl_tick_ms_ < 250)
    return;
  this->fl_tick_ms_ = now;
  bool on = false;
  const FxState *f = this->fx_state_;
  if (f != nullptr && f->page != nullptr) {
    auto at = f->page->active_index();
    const char *page = at.has_value() ? f->page->option_at(*at) : nullptr;
    on = page != nullptr && strcmp(page, "Flights") == 0;
  }
  on = on && this->power_on_ && this->display_on() && this->guard_brightness(255) != 0;
  const bool turned = on != this->fl_on_;
  this->fl_on_ = on;
  FlData &d = this->fl_data_;
  const ::espn::RareHold hold = this->rare_hold_(), held = d.hold;
  const bool watch = this->rare_takes_() && hold == ::espn::RareHold::NONE && !on && !this->demo_playing_();
  const bool watched = d.watch;
  d.hold = hold;
  d.watch = watch;
  if (on || watch) {
    // The planes' stamps, the page's and the watch's alike. The watch keeps
    // its own longer wait between reads through a short stop.
    const uint64_t stopped = d.reads_ms, now64 = millis_64();
    d.reads_ms = now64;
    if (on ? ::espn::fl_up_forgets(stopped, now64, this->fl_stale_ms_())
           : now64 - stopped >= std::max<uint64_t>(::espn::kFlWatchLolMs, this->fl_stale_ms_())) {
      // The old reads are stale, and their stamps would read as fresh again
      // 49.7 days on: the receiver is read anew now, and adsb.lol when its
      // time between reads is up (fl_lol_at_ doesn't come round).
      this->fl_read_ms_ = 0;
      this->fl_rx_ms_ = 0;
      if (::espn::fl_up_forgets_waits(stopped, now64)) {
        // Every wait after an old failure has run out too, and with it the
        // error it left on the page.
        this->fl_err_ = ::espn::FlErr::NONE;
        ::espn::fl_forget_wait(this->fl_fail_ms_, this->fl_backoff_ms_, this->fl_fail_);
      }
    }
  }
  this->rare_tick_();  // after an old read is forgotten above
  if (!turned) {
    if (watch != watched)
      ESP_LOGI(TAG, watch ? "Flights: watching for a rare plane to take the panel"
                          : "Flights: no more reads for a rare plane");
    if (watch != watched || hold != held)
      this->rebuild_state_(&this->last_fields_);
    return;
  }
  this->fl_on_ms_ = now;
  if (!on) {
    this->fl_down_ms_ = millis_64();
  } else if (::espn::fl_up_forgets(this->fl_down_ms_, millis_64(), this->fl_stale_ms_())) {
    // The same for the page's own reads, the route and the Space Station
    this->fl_route_ms_ = 0;
    this->fl_data_.iss_try_ms = 0;
    if (::espn::fl_up_forgets_waits(this->fl_down_ms_, millis_64())) {
      ::espn::fl_forget_wait(this->fl_route_fail_ms_, this->fl_route_backoff_ms_, this->fl_route_fail_);
      ::espn::fl_forget_wait(this->fl_data_.iss_fail_ms, this->fl_data_.iss_backoff_ms, this->fl_data_.iss_fail);
    }
  }
  ESP_LOGI(TAG, on      ? "Flights: up, reading the planes near home"
                : watch ? "Flights: down, reading only for a rare plane to take the panel"
                        : "Flights: down, no more reads");
  this->rebuild_state_(&this->last_fields_);
}

// Main loop: the read due now, if any. The receiver first, every 10 s; after
// two failures in a row adsb.lol takes over and the receiver is tried once
// a minute until it answers. adsb.lol every flevery minutes, twice as often
// with a key (fl_lol_gap_ms), and not while a failure's wait runs. Then the card's plane's route, when adsbdb
// hasn't been asked about its callsign lately. Down and watching for a rare
// plane, only the planes, and adsb.lol every 5 minutes or slower.
uint8_t GamedayComponent::fl_due_() {
  if (this->busy_ || !this->wx_place_known_() || this->demo_playing_())
    return 0;
  const uint32_t now = millis();
  if (this->fl_.rx[0] != '\0') {
    const uint32_t gap = this->fl_receiver_() ? ::espn::kFlReceiverMs : ::espn::kFlReceiverRetryMs;
    if (this->fl_rx_ms_ == 0 || now - this->fl_rx_ms_ >= gap)
      return 1;
  }
  if (!this->fl_receiver_()) {
    const bool waiting = this->fl_fail_ms_ != 0 && now - this->fl_fail_ms_ < this->fl_backoff_ms_;
    const uint32_t gap = ::espn::fl_lol_gap_ms(this->fl_.every, this->fl_.key[0] != '\0', this->fl_on_);
    if (::espn::fl_lol_read_now(this->fl_fail_ms_ != 0, waiting, this->fl_lol_at_, millis_64(), gap))
      return 2;
  }
  if (!this->fl_on_)
    return 0;
  if (this->fl_.no_iss == 0) {
    const FlData &d = this->fl_data_;
    if (::espn::iss_read_due(now, d.iss_try_ms, d.iss_gap_ms, d.iss_fail_ms, d.iss_backoff_ms))
      return 4;
  }
  if (this->fl_read_ms_ == 0 || now - this->fl_read_ms_ >= this->fl_stale_ms_())
    return 0;
  const int plane = this->fl_route_index_();
  if (plane < 0)
    return 0;
  const char *call = this->fl_data_.sky.p[plane].call;
  if (!::espn::airline_call(call) || this->fl_route_slot_(call) != nullptr)
    return 0;
  if (this->fl_route_ms_ != 0 && now - this->fl_route_ms_ < ::espn::kFlRouteGapMs)
    return 0;
  if (this->fl_route_fail_ms_ != 0 && now - this->fl_route_fail_ms_ < this->fl_route_backoff_ms_)
    return 0;
  return 3;
}

void GamedayComponent::start_fl_job_(uint8_t kind) {
  ::espn::reset_in_place(this->job_);
  Job &j = this->job_;
  j.generation = this->generation_;
  j.need_fl = kind;
  const uint32_t now = millis() == 0 ? 1 : millis();
  if (kind == 3) {
    const int plane = this->fl_route_index_();
    if (plane >= 0)
      memcpy(j.fl_call, this->fl_data_.sky.p[plane].call, sizeof(j.fl_call));
    j.fl_url = ::espn::route_url(j.fl_call);
    this->fl_route_ms_ = now;
  } else if (kind == 4) {
    j.fl_url = ::espn::kIssUrl;
    this->fl_data_.iss_try_ms = now;
  } else {
    j.fl_lat = this->wx_.lat;
    j.fl_lon = this->wx_.lon;
    j.fl_radius_km = this->fl_read_km_();
    if (kind == 1) {
      j.fl_url = ::espn::receiver_url(this->fl_.rx);
      this->fl_rx_ms_ = now;
    } else {
      j.fl_url = ::espn::point_url(j.fl_lat, j.fl_lon, ::espn::radius_nm_for(j.fl_radius_km));
      j.fl_key = this->fl_.key;
      this->fl_lol_at_ = std::max<uint64_t>(millis_64(), 1);
    }
  }
  this->start_worker_();
}

// Worker task.
void GamedayComponent::run_fl_job_() {
  Job &j = this->job_;
  static const char *const kWhat[] = {"", "the receiver", "adsb.lol", "adsbdb", "wheretheiss.at"};
  const char *what = kWhat[j.need_fl < 5 ? j.need_fl : 0];
  if (j.fl_url.empty())
    return;
  std::vector<http_request::Header> headers = {{"User-Agent", FL_USER_AGENT}, {"Accept", "application/json"}};
  if (!j.fl_key.empty())
    headers.push_back({"x-api-key", j.fl_key});
  ESP_LOGD(TAG, "Flights: reading %s", what);
  auto container = this->http_->get(j.fl_url, headers, {"retry-after", "x-ratelimit-reset"});
  if (container == nullptr) {
    ESP_LOGW(TAG, "Flights: no answer from %s", what);
    return;
  }
  j.fl_status = container->status_code;
  if (container->status_code != 200) {
    if (j.need_fl == 3 && container->status_code == 404) {
      j.fl_ok = true;  // adsbdb doesn't know the callsign: a Route not found
    } else {
      ESP_LOGW(TAG, "Flights: HTTP %d from %s", container->status_code, what);
      if (::espn::is_throttle_status(container->status_code)) {
        j.fl_wait_ms = ::espn::parse_retry_after_ms(container->get_response_header("retry-after"));
        if (j.fl_wait_ms == 0)
          j.fl_wait_ms = ::espn::parse_retry_after_ms(container->get_response_header("x-ratelimit-reset"));
      }
    }
    container->end();
    return;
  }
  ContainerReader reader(container, this->fl_bytes_);
  this->bound_read_(reader.pace());
  const bool ok = j.need_fl == 3   ? ::espn::parse_route_from(reader, j.fl_route)
                  : j.need_fl == 4 ? ::espn::parse_iss_from(reader, j.fl_iss)
                                   : ::espn::parse_sky_from(reader, j.fl_lat, j.fl_lon, j.fl_radius_km, j.fl_sky);
  container->end();
  if (!ok) {
    ESP_LOGW(TAG, "Flights: %s's answer didn't parse after %u bytes", what, (unsigned) reader.total());
    return;
  }
  j.fl_ok = true;
}

void GamedayComponent::apply_fl_job_() {
  Job &j = this->job_;
  const uint32_t now = millis() == 0 ? 1 : millis();
  if (j.need_fl == 3) {
    if (!j.fl_ok) {
      this->fl_route_fail_ms_ = now;
      this->fl_route_backoff_ms_ =
          this->fl_route_fail_.fail(::espn::is_throttle_status(j.fl_status), j.fl_wait_ms, random_uint32());
      ESP_LOGW(TAG, "Flights: route lookup failed, next in %us", (unsigned) (this->fl_route_backoff_ms_ / 1000));
      return;
    }
    this->fl_route_fail_ms_ = 0;
    this->fl_route_fail_.clear();
    FlData &d = this->fl_data_;
    FlRouteSlot *slot = nullptr;
    for (auto &r : d.routes)
      if (strcmp(r.call, j.fl_call) == 0)
        slot = &r;
    if (slot == nullptr) {
      slot = &d.routes[d.route_next];
      d.route_next = (uint8_t) ((d.route_next + 1) % ::espn::kFlRouteCache);
    }
    memcpy(slot->call, j.fl_call, sizeof(slot->call));
    slot->at_ms = now;
    slot->route = j.fl_route;
    if (j.fl_route.found)
      ESP_LOGI(TAG, "Flights: %s is listed %s to %s", j.fl_call, j.fl_route.from, j.fl_route.to);
    else
      ESP_LOGI(TAG, "Flights: adsbdb has no route for %s", j.fl_call);
    return;
  }
  if (j.need_fl == 4) {
    FlData &d = this->fl_data_;
    if (!j.fl_ok) {
      d.iss_fail_ms = now;
      d.iss_backoff_ms = d.iss_fail.fail(::espn::is_throttle_status(j.fl_status), j.fl_wait_ms, random_uint32());
      ESP_LOGW(TAG, "Flights: the Space Station's position failed, next in %us", (unsigned) (d.iss_backoff_ms / 1000));
      return;
    }
    d.iss_fail_ms = 0;
    d.iss_fail.clear();
    // Against the last read as it was then: moved on to now, it is nearly
    // always on the same side of kIssMinUpDeg as this read.
    const bool recent = d.iss_ms != 0 && now - d.iss_ms <= (uint32_t) ::espn::kIssStepMaxS * 1000;
    const ::espn::IssPass pass =
        ::espn::iss_pass_change(this->wx_.lat, this->wx_.lon, recent ? &d.iss[1] : nullptr, j.fl_iss);
    d.iss[0] = d.iss[1];
    d.iss[1] = j.fl_iss;
    d.iss_ms = now;
    d.iss_gap_ms = ::espn::iss_gap_ms(::espn::iss_look(this->wx_.lat, this->wx_.lon, j.fl_iss));
    const ::espn::IssLook l = this->fl_iss_now_(now);
    ESP_LOGD(TAG, "Flights: the Space Station is %.0f km away, %.0f deg up", l.ground_km, l.up_deg);
    if (pass == ::espn::IssPass::ROSE)
      ESP_LOGI(TAG, "Flights: the Space Station is passing over, %s", ::espn::iss_seen_text(l));
    else if (pass == ::espn::IssPass::SET)
      ESP_LOGI(TAG, "Flights: the Space Station has passed");
    this->rebuild_state_(&this->last_fields_);
    return;
  }
  const bool rx = j.need_fl == 1;
  if (!j.fl_ok) {
    if (!rx || ::espn::fl_receiver_error_counts(this->fl_rx_fails_, this->fl_lol_at_ != 0, this->fl_fail_ms_ != 0))
      this->fl_err_ = j.fl_status == 0     ? ::espn::FlErr::NET
                      : j.fl_status == 429 ? ::espn::FlErr::LIMIT
                                           : ::espn::FlErr::HTTP;
    if (rx) {
      this->fl_rx_fails_ = ::espn::miss_count_after(this->fl_rx_fails_);
      ESP_LOGW(TAG, "Flights: the receiver failed %u time(s) in a row%s", (unsigned) this->fl_rx_fails_,
               this->fl_rx_fails_ == ::espn::kFlReceiverFails ? ", adsb.lol until it answers again" : "");
    } else {
      this->fl_fail_ms_ = now;
      if (j.fl_status == 429 && j.fl_wait_ms > 0) {
        // A daily limit can run for hours, past the backoff's hour: wait what it says.
        this->fl_fail_.fail(true, 0, 0);
        this->fl_backoff_ms_ = std::min(j.fl_wait_ms, ::espn::kFlLimitMaxMs);
      } else {
        this->fl_backoff_ms_ =
            this->fl_fail_.fail(::espn::is_throttle_status(j.fl_status), j.fl_wait_ms, random_uint32());
      }
      ESP_LOGW(TAG, "Flights: adsb.lol failed %u time(s) in a row, next try in %us", (unsigned) this->fl_fail_.streak,
               (unsigned) (this->fl_backoff_ms_ / 1000));
    }
    this->rebuild_state_(&this->last_fields_);
    return;
  }
  if (rx) {
    if (this->fl_rx_fails_ >= ::espn::kFlReceiverFails)
      ESP_LOGI(TAG, "Flights: the receiver answers again");
    this->fl_rx_fails_ = 0;
  } else {
    this->fl_fail_ms_ = 0;
    this->fl_fail_.clear();
  }
  this->fl_err_ = ::espn::FlErr::NONE;
  if (j.fl_lat != this->wx_.lat || j.fl_lon != this->wx_.lon ||
      j.fl_radius_km != this->fl_read_km_()) {
    // The town or the distance changed meanwhile: the next read is for the
    // new ones, and adsb.lol's comes now and not a gap after this one.
    if (!rx)
      this->fl_lol_at_ = 0;
    return;
  }
  ::espn::Sky &sky = this->fl_data_.sky;
  sky = j.fl_sky;
  for (uint8_t i = 0; i < sky.n; i++)
    sky.p[i].home_ft = this->fl_home_ft_();
  this->fl_read_ms_ = now;
  this->fl_data_.read_far_km = j.fl_radius_km;
  // Looking farther out: no plane within the distance, so the next reads go
  // farther until one is within it again.
  const bool far = ::espn::fl_far_after(this->fl_.empty, sky, this->fl_radius_km_());
  if (far != this->fl_data_.far) {
    // The next read, when it is due, goes to the new distance: a far read
    // holds the planes within the distance too, so nothing is read twice.
    this->fl_data_.far = far;
    if (this->fl_on_)
      ESP_LOGI(TAG, far ? "Flights: no planes within the distance, looking farther out"
                      : "Flights: a plane within the distance again");
  }
  const int card = ::espn::fl_card_after(sky, this->fl_radius_km_(), this->fl_data_.card, this->fl_data_.card_ms, now,
                                         (::espn::FlRareMode) this->fl_.rare, (::espn::FlRareKind) this->fl_.kind);
  ESP_LOGD(TAG, "Flights: %u heard within the distance from %s, the card %s, %d deg up%s", (unsigned) sky.heard,
           rx ? "the receiver" : "adsb.lol", card >= 0 ? ::espn::plane_label(sky.p[card]) : "none",
           card >= 0 ? (int) lroundf(::espn::plane_elev_deg(sky.p[card])) : 0,
           card >= 0 && this->fl_.rare != (uint8_t) ::espn::FlRareMode::OFF &&
                   ::espn::plane_rare(sky.p[card], (::espn::FlRareKind) this->fl_.kind) != ::espn::FlRare::NONE
               ? ", rare"
               : "");
  this->rebuild_state_(&this->last_fields_);
}

::espn::IssLook GamedayComponent::fl_iss_now_(uint32_t now) const {
  const FlData &d = this->fl_data_;
  if (this->fl_.no_iss != 0 || d.iss_ms == 0 || now - d.iss_ms >= ::espn::kIssStaleMs || !this->wx_place_known_())
    return {};
  const ::espn::Iss s = ::espn::iss_advance(d.iss[0], d.iss[1], (float) (now - d.iss_ms) / 1000.0f);
  return ::espn::iss_look(this->wx_.lat, this->wx_.lon, s);
}

bool GamedayComponent::flights_draw(::espn::FlView &v, ::espn::F1Frame &f) const {
  const uint32_t now = millis();
  ::espn::FlPageIn in;
  in.home = this->wx_place_known_();
  in.finding = !in.home && this->wx_.town[0] != '\0' && this->wx_lookup_status_ == -1;
  char addr[48];
  snprintf(addr, sizeof(addr), "%s.local", App.get_name().c_str());
  in.addr = addr;
  in.fresh = this->fl_read_ms_ != 0 && now - this->fl_read_ms_ < this->fl_stale_ms_();
  in.err = this->fl_err_;
  in.wait_s = this->fl_wait_s_();
  char radius[16];
  this->fl_radius_text_(radius, sizeof(radius));
  in.radius = radius;
  in.metric = this->fl_metric_();
  in.wide = f.w >= 128;
  in.list_turn = ((now - this->fl_on_ms_) / ::espn::kFlTurnMs) % 2 == 1;
  // The read's planes moved on to now (a copy: the read stays as it came),
  // nearest first, within the distance as it is set now.
  ::espn::Sky sky;
  int card = -1;
  const ::espn::Route *route = nullptr;
  const float secs = (float) (now - this->fl_read_ms_) / 1000.0f;
  auto planes_within = [&](float km) {
    const ::espn::Sky &read = this->fl_data_.sky;
    sky.n = 0;
    for (uint8_t i = 0; i < read.n; i++) {
      ::espn::Plane p = read.p[i];
      p.home_ft = this->fl_home_ft_();  // the town's height can come after the read
      ::espn::plane_advance(p, secs, this->wx_.lat, this->wx_.lon);
      if (p.dist_km <= km)
        ::espn::detail::sky_insert(sky, p);
    }
  };
  auto route_for = [&](int i) {
    const FlRouteSlot *r = this->fl_route_slot_(sky.p[i].call);
    return r != nullptr && ::espn::route_fits(r->route, sky.p[i]) ? &r->route : nullptr;
  };
  if (in.home && in.fresh) {
    planes_within(this->fl_radius_km_());
    for (uint8_t i = 0; i < sky.n && this->fl_data_.card[0] != '\0'; i++)
      if (strcmp(sky.p[i].hex, this->fl_data_.card) == 0)
        card = i;
    if (card < 0)
      card = ::espn::pick_card(sky, nullptr, (::espn::FlRareMode) this->fl_.rare,
                               (::espn::FlRareKind) this->fl_.kind);
    if (card >= 0)
      route = route_for(card);
  }
  // What the planes are doing, for under the Space Station and the clock.
  char quiet[32] = "";
  if (in.home && in.fresh)
    ::espn::fl_planes_line(quiet, sizeof(quiet), sky.n, radius, in.wide);
  // The Space Station over the horizon takes the page while it passes.
  const ::espn::IssLook iss = this->fl_iss_now_(now);
  if (iss.up_deg > ::espn::kIssMinUpDeg) {
    v = ::espn::FlView{};
    ::espn::fl_iss(f, iss, quiet);
    return true;
  }
  // The rest of the scene, the same near and far, and the look whose turn it is
  const auto draw = [&](::espn::FlScene &s) {
    s.cpa = ::espn::plane_cpa(sky.p[s.card]);
    s.metric = in.metric;
    s.side = this->fl_looks_.side;
    s.home_lat = this->wx_.lat;
    s.home_lon = this->wx_.lon;
    s.map = this->area_map_();  // asked for every frame: a new town drops the old one
    s.ms = now - this->fl_on_ms_;
    if (this->clock_set_()) {
      const ESPTime t = this->time_->now();
      s.hour = (int8_t) t.hour;
      s.utc = t.timestamp;
    }
    const ::espn::FlLook look = ::espn::fl_draw_turn(this->fl_looks_.looks, f, s);
    ::espn::wxp_flags().pace.posters = ::espn::fl_look_moves(look);
  };
  ::espn::fl_compose(in, sky, card, route, v);
  if (v.screen == ::espn::FlScreen::MESSAGE && in.home && in.fresh && sky.n == 0) {
    // No plane within the distance: what the owner picked for an empty sky
    const bool forecast =
        this->wx_forecast_.valid && this->wx_read_ms_ != 0 && now - this->wx_read_ms_ < ::espn::kWxFreshMs;
    const ::espn::FlEmpty pick =
        ::espn::fl_empty_screen(this->fl_.empty, this->fl_data_.far, forecast, this->clock_set_());
    if (pick == ::espn::FlEmpty::WEATHER) {
      v.weather = true;
      return false;
    }
    if (pick == ::espn::FlEmpty::CLOCK) {
      const ESPTime t = this->time_->now();
      char date[24];
      ::espn::fl_date_text(date, sizeof(date), t.day_of_week - 1, t.month, t.day_of_month, f.w >= 128);
      ::espn::fl_clock(f, t.hour, t.minute, date, quiet);
      return true;
    }
    if (pick == ::espn::FlEmpty::FARTHER) {
      const float far_km = ::espn::fl_far_km(this->fl_.rad, in.metric);
      char far[16];
      snprintf(far, sizeof(far), "%ld %s", lroundf(in.metric ? far_km : far_km / ::espn::kKmPerMi),
               in.metric ? "km" : "mi");
      planes_within(far_km);
      if (sky.n == 0) {
        char sub[48];
        ::espn::fl_far_none(sub, sizeof(sub), far, this->fl_data_.read_far_km, far_km);
        ::espn::fl_message(v, "Quiet sky", sub);
        return false;
      }
      ::espn::FlScene s;
      s.sky = &sky;
      s.card = 0;  // the nearest
      s.route = route_for(0);
      s.radius_km = far_km;
      s.radius = far;
      s.quiet = true;
      draw(s);
      return true;
    }
  }
  if (v.screen == ::espn::FlScreen::MESSAGE || card < 0)
    return false;
  ::espn::FlScene s;
  s.sky = &sky;
  s.card = (uint8_t) card;
  s.route = route;
  s.radius_km = this->fl_radius_km_();
  s.radius = radius;
  // A rare plane's banner for its first 20 s on the card, counted from when
  // the page came up if it took the card while another page showed.
  if (this->fl_.rare != (uint8_t) ::espn::FlRareMode::OFF && strcmp(sky.p[card].hex, this->fl_data_.card) == 0 &&
      ::espn::fl_rare_banner_on(now, this->fl_data_.card_ms, this->fl_on_ms_))
    s.rare = ::espn::plane_rare(sky.p[card], (::espn::FlRareKind) this->fl_.kind);
  if (s.rare != ::espn::FlRare::NONE)
    memcpy(this->fl_data_.bannered, this->fl_data_.card, sizeof(this->fl_data_.bannered));
  draw(s);
  return true;
}

// ---- The F1 page (racing.h, racing_page.h, racing_big.h) --------------------

void GamedayComponent::load_f1_() {
  this->f1_pref_ = global_preferences->make_preference<PrefsF1>(fnv1_hash("gameday_f1_v1"));
  if (!this->f1_pref_.load(&this->f1_data_.prefs)) {
    this->f1_data_.prefs = PrefsF1{};
    this->f1_data_.prefs.scenes = ::espn::kF1AllScenes;
    this->f1_data_.prefs.moments = 1;
    this->f1_data_.prefs.offered = 1;
  }
  // Saved before Fly the track with every scene on: it joins them, once.
  // A panel whose owner turned a scene off keeps its pick.
  if (this->f1_data_.prefs.offered != 1) {
    if (this->f1_data_.prefs.scenes == ::espn::kF1FirstScenes)
      this->f1_data_.prefs.scenes = ::espn::kF1AllScenes;
    this->f1_data_.prefs.offered = 1;
  }
  // A later firmware's blob, or damage, goes back to the defaults field by field.
  this->f1_data_.prefs.scenes &= ::espn::kF1AllScenes;
  if (this->f1_data_.prefs.scenes == 0)
    this->f1_data_.prefs.scenes = ::espn::kF1AllScenes;
  if (this->f1_data_.prefs.moments > 1)
    this->f1_data_.prefs.moments = 1;
  this->f1_data_.prefs.look = ::espn::f1_look_from_stored(this->f1_data_.prefs.look);
  this->f1_data_.prefs.driver[3] = '\0';
  if (!::espn::f1_code_ok(this->f1_data_.prefs.driver))
    memset(this->f1_data_.prefs.driver, 0, sizeof(this->f1_data_.prefs.driver));
}

void GamedayComponent::set_f1_(const PrefsF1 &p) {
  if (memcmp(&p, &this->f1_data_.prefs, sizeof(p)) == 0)
    return;
  const bool scenes = p.scenes != this->f1_data_.prefs.scenes;
  if (strcmp(p.driver, this->f1_data_.prefs.driver) != 0)
    this->sport_unhold_();
  this->f1_data_.prefs = p;
  char text[40];
  ::espn::f1_scenes_text(p.scenes, text, sizeof(text));
  static const char *const kLooks[::espn::kF1LookPicks] = {"taking turns", "big track", "timing tower"};
  ESP_LOGI(TAG, "F1: scenes %s, moments %s, following %s, bigger screens %s", text, p.moments ? "on" : "off",
           p.driver[0] != '\0' ? p.driver : "nobody", kLooks[::espn::f1_look_from_stored(p.look)]);
  if (scenes) {
    // The new pick's scene now, not after the old one's turn.
    this->f1_data_.dir.scene = ::espn::F1Scene::COUNT;
    this->f1_data_.dir.since_ms = 0;
  }
  this->f1_pref_.save(&this->f1_data_.prefs);
  this->sync_prefs_();
  this->rebuild_state_(&this->last_fields_);
}

int GamedayComponent::f1_session_(const F1Data &d) const {
  if (!this->clock_set_())
    return -1;
  return ::espn::f1_active(d.week, (int64_t) this->time_->timestamp_now());
}

int GamedayComponent::f1_follow_(const F1Data &d) const {
#if RACING_BOARDS()
  if (!d.week.series->gaps) {
    const ::espn::F1Car *c = ::espn::f1_find(d.race, static_cast<const BoardData &>(d).driver.id);
    return c != nullptr ? (int) (c - d.race.car) : -1;
  }
#endif
  return ::espn::f1_index_of(d.race, d.prefs.driver);
}

// Whether the F1 page is up on a lit screen (only then does it read), and
// Director's pick of the scene while it is.
void GamedayComponent::f1_tick_(F1Data &d, ::espn::SportUp page) {
  const uint32_t now = millis();
  const char *const title = d.week.series->title;
  if (now - d.tick_ms < 250)
    return;
  d.tick_ms = now;
  // Up only when the Scoreboard puts it up (sport_up.cpp): Showing has no
  // page of its own for it.
  const bool on = this->sport_up_(page) && this->power_on_ && this->display_on() && this->guard_brightness(255) != 0;
  if (on != d.on) {
    d.on = on;
    // Up again: the weekend first, then a round, at once. A round a minute is
    // plenty for a board, so one that was up a moment ago, taking turns with
    // another, reads when it would have.
    const bool fresh = ::espn::kRacingBoards && !d.week.series->gaps && d.round_ok_ms != 0 &&
                       now - d.round_ok_ms < 2 * d.week.series->round_ms;
    if (on && !fresh) {
      d.week_ms = 0;
      d.round_ms = 0;
    }
    ESP_LOGI(TAG, "%s: %s", title, on ? "up" : "down");
    this->rebuild_state_(&this->last_fields_);
  }
  if (on && (!::espn::kRacingBoards || d.week.series->gaps)) {
    const ::espn::F1Scene was = d.dir.scene;
    const uint32_t played = d.dir.play_ms;
    const uint8_t scenes =
        d.big ? ::espn::f1_big_scenes(d.race) : d.prefs.scenes;
    ::espn::f1_direct(d.dir, d.race, scenes, d.prefs.moments != 0,
                      this->f1_follow_(d), now == 0 ? 1 : now);
    const ::espn::F1Moment &m = d.dir.playing;
    if (m.kind != ::espn::F1MomentKind::NONE && d.dir.play_ms != played) {
      const bool finish = m.kind == ::espn::F1MomentKind::FINISH;
      const ::espn::F1Car *a = ::espn::f1_find(d.race, finish ? m.podium[0] : m.a);
      const ::espn::F1Car *b = ::espn::f1_find(d.race, m.b);
      if (m.kind == ::espn::F1MomentKind::LIGHTS)
        ESP_LOGI(TAG, "%s: lights out", title);
      else if (!finish)
        ESP_LOGI(TAG, "%s: %s passes %s for P%u", title, a != nullptr ? a->code : "?", b != nullptr ? b->code : "?",
                 (unsigned) m.pos);
      else
        ESP_LOGI(TAG, "%s: chequered flag, %s wins", title, a != nullptr ? a->code : "?");
    }
    if (d.dir.scene != was)
      this->rebuild_state_(&this->last_fields_);  // the state's f1.scene
  }
}

// Main loop: the read due now, if any. The weekend every few minutes (every
// minute near or during a session); during a session, from just before its
// start to a while after its end, a round every round_ms. Not while a
// failure's wait runs.
uint8_t GamedayComponent::f1_due_(const F1Data &d) {
  if (this->busy_ || !this->clock_set_() || this->demo_playing_())
    return 0;
  const uint32_t now = millis();
  const int64_t tnow = (int64_t) this->time_->timestamp_now();
  // With the page down it waits for the next session it knows of.
  const uint32_t week_every = ::espn::f1_week_wait(d.week, d.on, d.week_t, tnow);
  if (!d.week_fail.waiting(now) && (d.week_ms == 0 || now - d.week_ms >= week_every))
    return 1;
  if (d.fail.waiting(now) || !d.on)
    return 0;  // rounds only for the page up
  const int s = ::espn::f1_active(d.week, tnow);
#if RACING_BOARDS()
  if (!d.week.series->gaps && this->board_points_due_(static_cast<const BoardData &>(d), s))
    return 3;
#endif
  if (s < 0)
    return 0;
  // A session that is over needs its result once, then a look now and then.
  const uint32_t every = ::espn::f1_round_every(::espn::f1_over(d.week, s, d.race, d.round_ok_ms), *d.week.series);
  if (d.round_ms == 0 || now - d.round_ms >= every)
    return 2;
  return 0;
}

void GamedayComponent::start_f1_job_(F1Data &d, uint8_t kind) {
  ::espn::reset_in_place(this->job_);
  Job &j = this->job_;
  j.generation = this->generation_;
  j.need_f1 = kind;
  j.f1_data = &d;
  j.f1_week.series = d.week.series;
  const uint32_t now = millis() == 0 ? 1 : millis();
  j.f1_now = (int64_t) this->time_->timestamp_now();
  if (kind == 1) {
    d.week_ms = now;
    d.week_t = j.f1_now;
#if RACING_BOARDS()
  } else if (kind == 3) {
    BoardData &b = static_cast<BoardData &>(d);
    b.points_ms = now;
    b.points_for = j.board_follow = b.driver.id;
#endif
  } else {
    const int s = ::espn::f1_active(d.week, j.f1_now);
    if (s >= 0) {
      j.f1_comp = d.week.s[s].comp;
      // A board's week is a run of races, each an event of its own
      j.f1_event = ::espn::kRacingBoards && !d.week.series->sessions ? j.f1_comp : d.week.event;
      ::espn::f1_begin(d.race, d.ps, j.f1_comp, d.week.s[s].kind);
      // A bigger screen, or three in a row with its tower, shows every car's
      // gap at once, whatever scenes are picked
      const uint8_t scenes = d.every ? ::espn::kF1AllScenes : d.prefs.scenes;
      if (d.week.series->gaps)
        j.f1_nids =
            ::espn::f1_pick_reads(d.race, scenes, this->f1_follow_(d), now, j.f1_ids, ::espn::kF1StatReads, d.cut_id);
    }
    d.round_ms = now;
  }
  this->start_worker_();
}

// Worker task. A round reads the order and the status (f1_round_read), then
// each driver's statistics, all on one connection; a round whose order failed
// reads no statistics, and one that ESPN refused, that got no answer or whose
// reply was cut off stops there (f1_round_stops).
void GamedayComponent::run_f1_job_() {
  Job &j = this->job_;
  EspnConn conn;
  bool stop = false, cut = false;
  j.f1_cut = 0;
  // One read: true when it answered and parsed.
  auto one = [this, &j, &stop, &cut](const char *url, EspnConn *on, auto parse) -> bool {
    EspnFetch fetch;
    auto container = this->open_(url, &fetch, on);
    if (container == nullptr) {
      j.f1_http = this->espn_status_.job();
      stop = ::espn::f1_round_stops(j.throttled, j.f1_http);
      return false;
    }
    ContainerReader reader(container, this->f1_bytes_, &this->job_moot_, &fetch);
    this->bound_read_(reader.pace());
    const bool ok = parse(reader);
    container->end();
    if (!ok) {
      ESP_LOGW(TAG, "%s: %s didn't parse after %u bytes%s", j.f1_week.series->title, url, (unsigned) reader.total(),
               reader.cut() ? ", cut off" : "");
      // The cut closed the connection, so each driver left would open a new
      // one and could wait out the timeout too: up to 24 minutes a round.
      cut = reader.cut();
      stop = ::espn::f1_round_stops(j.throttled, container->status_code, cut);
    }
    return ok;
  };
  const ::espn::RacingSeries &series = *j.f1_week.series;
  char url[160];
#if RACING_BOARDS()
  // One lambda for a series' points and either kind of its races: each more is another copy of `one`
  const bool points = j.need_f1 == 3;
  if (points || j.need_f1 == 1) {
    const auto *board = points || !series.gaps ? static_cast<const ::espn::BoardSeries *>(&series) : nullptr;
    if (points)
      ::espn::board_points_url(url, sizeof(url), series);
    else if (board != nullptr)
      ::espn::board_races_url(url, sizeof(url), *board, j.f1_now);
    else
      ::espn::f1_weekend_url(url, sizeof(url), series);
    const bool ok = one(url, nullptr, [&j, &series, board, points](::espn::ByteSource &s) {
      return points             ? ::espn::parse_board_points_from(s, j.board_follow, j.board_points)
             : board != nullptr ? ::espn::parse_board_races_from(s, j.f1_now, j.f1_week, *board)
                                : ::espn::parse_f1_weekend_from(s, j.f1_now, j.f1_week, series);
    });
    (points ? j.board_points_ok : j.f1_week_ok) = ok;
    return;
  }
#else
  if (j.need_f1 == 1) {
    ::espn::f1_weekend_url(url, sizeof(url), series);
    j.f1_week_ok = one(url, nullptr, [&j, &series](::espn::ByteSource &s) {
      return ::espn::parse_f1_weekend_from(s, j.f1_now, j.f1_week, series);
    });
    return;
  }
#endif
  if (j.f1_comp == 0)
    return;
  const uint32_t start = millis();
  for (uint8_t k = 0; k < 2 && !stop && (k == 0 || !this->job_moot_); k++) {
    const uint8_t what = ::espn::f1_round_read(series, k);
    ::espn::f1_url(url, sizeof(url), what, j.f1_event, j.f1_comp, 0, series);
    if (what == 0)
      j.f1_order_ok =
          one(url, &conn, [&j](::espn::ByteSource &s) { return ::espn::parse_f1_order_from(s, j.f1_order); });
    else
      j.f1_status_ok =
          one(url, &conn, [&j](::espn::ByteSource &s) { return ::espn::parse_f1_status_from(s, j.f1_status); });
  }
#if RACING_BOARDS()
  if (!series.gaps) {
    ::espn::board_drop_unplaced(j.f1_order);
    ::espn::board_stopped(j.f1_status);
  }
#endif
  for (uint8_t i = 0; i < j.f1_nids && j.f1_order_ok && !stop && !this->job_moot_; i++) {
    ::espn::f1_url(url, sizeof(url), 2, j.f1_event, j.f1_comp, j.f1_ids[i], series);
    if (one(url, &conn, [&j, i](::espn::ByteSource &s) { return ::espn::parse_f1_stat_from(s, j.f1_stat[i]); }))
      ::espn::f1_stat_mark(j.f1_stat_ok, i);
    else if (cut)
      j.f1_cut = j.f1_ids[i];  // read last next round, so one reply that keeps being cut can't hold up the rest
  }
  j.f1_ms = millis() - start;
  j.f1_conns = (uint8_t) std::min<uint32_t>(conn.connects(), 255);
}

// Worker task. The UFC page's read: the card, then how the bout on the board
// ended once it is over, then that bout's document when the page doesn't have
// it yet (its title and its place on the card), then on fight day before the
// card its fighters' heights, reaches and ages. Any of those failing leaves
// the page without them until the next read tries again, or after ESPN
// refused one until the wait is over (ufc_info_hold, UfcInfoWait).
void GamedayComponent::run_ufc_job_() {
  Job &j = this->job_;
  auto one = [this](const char *url, int *http, auto parse) -> bool {
    EspnFetch fetch;
    auto container = this->open_(url, &fetch);
    if (container == nullptr) {
      if (http != nullptr)
        *http = this->espn_status_.job();
      return false;
    }
    ContainerReader reader(container, this->ufc_.bytes, &this->job_moot_, &fetch);
    this->bound_read_(reader.pace());
    const bool ok = parse(reader);
    container->end();
    if (!ok)
      ESP_LOGW(TAG, "UFC: %s didn't parse after %u bytes", url, (unsigned) reader.total());
    return ok;
  };
  char url[160];
  ::espn::ufc_url(url, sizeof(url), 0, 0);
#if LEAGUE_PFL()
  if (j.ufc_pfl)
    ::espn::ufc_url_pfl(url);
#endif
  j.ufc_ok = one(url, &j.ufc_http, [&j](::espn::ByteSource &s) { return ::espn::parse_ufc_card_from(s, j.ufc_card); });
#if LEAGUE_PFL()
  j.ufc_card.pfl = j.ufc_pfl;
  if (j.ufc_card_only)
    return;
#endif
  if (!j.ufc_ok || this->job_moot_)
    return;
  const int pick = ::espn::ufc_pick(j.ufc_card, j.ufc_held, j.ufc_follow, j.ufc_any);
  if (pick < 0)
    return;
  if (j.ufc_info_hold) {
    j.ufc_info_missed = true;  // asked for once the wait is over (ufc_read_every)
    return;
  }
  // These share the core API and one wait after a refusal: the last of them
  // asked for decides it, and a refusal ends the round
  auto detail = [&j, &one](const char *u, auto parse) -> bool {
    j.ufc_info_tried = true;
    j.ufc_info_http = 0;
    j.ufc_info_read = one(u, &j.ufc_info_http, parse);
    if (!j.ufc_info_read)
      j.ufc_info_missed = true;
    return j.ufc_info_read;
  };
  const ::espn::UfcBout &b = j.ufc_card.bout[pick];
  // How it ended, with every card while it is on the board: ESPN corrects a
  // result in the minutes after the bout. Up next, the bout before it's.
  const int ended = ::espn::ufc_result_for(j.ufc_card, pick);
  if (ended >= 0) {
    const uint32_t id = j.ufc_card.bout[ended].id;
    ::espn::ufc_result_url(url, sizeof(url), j.ufc_card.event, id);
#if LEAGUE_PFL()
    if (j.ufc_pfl)
      ::espn::ufc_url_pfl(url);
#endif
    j.ufc_result_ok =
        detail(url, [&j, id](::espn::ByteSource &s) { return ::espn::parse_ufc_result_from(s, id, j.ufc_result); });
    if (this->job_moot_ || ::espn::is_throttle_status(j.ufc_info_http))
      return;
  }
  if (b.id != j.ufc_have) {
    ::espn::ufc_url(url, sizeof(url), j.ufc_card.event, b.id);
#if LEAGUE_PFL()
    if (j.ufc_pfl)
      ::espn::ufc_url_pfl(url);
#endif
    j.ufc_info_ok =
        detail(url, [&j, &b](::espn::ByteSource &s) { return ::espn::parse_ufc_bout_from(s, b.id, j.ufc_info); });
    if (::espn::is_throttle_status(j.ufc_info_http))
      return;
  }
  // The tale of the tape, on fight day before the card
  if (!::espn::ufc_before(j.ufc_card, pick, j.ufc_now) || !::espn::ufc_fight_day(b.start, j.ufc_now))
    return;
  const uint32_t ids[2] = {b.red.id, b.blue.id};
  for (int i = 0; i < 2 && !this->job_moot_; i++) {
    if (ids[i] == 0 || ::espn::ufc_tape_for(j.ufc_tape[i], ids[i], j.ufc_card.event))
      continue;
    ::espn::ufc_fighter_url(url, sizeof(url), ids[i]);
    ::espn::UfcTape &to = j.ufc_tape[i];
    const uint32_t id = ids[i];
    if (!detail(url, [&to, id](::espn::ByteSource &s) { return ::espn::parse_ufc_tape_from(s, id, to); }))
      return;
    to.event = j.ufc_card.event;
  }
}

void GamedayComponent::apply_f1_job_() {
  Job &j = this->job_;
  F1Data &d = *j.f1_data;
#if RACING_BOARDS()
  if (j.need_f1 == 3) {
    this->apply_board_points_(static_cast<BoardData &>(d));
    return;
  }
#endif
  const char *const title = d.week.series->title;
  const uint32_t now = millis() == 0 ? 1 : millis();
  // The weekend read and the rounds each keep their own failures and wait
  const bool week = j.need_f1 == 1;
#if RACING_BOARDS()
  if (week && !d.week.series->gaps && ::espn::board_lost_races(d.week, j.f1_week, j.f1_now))
    j.f1_week_ok = false;
#endif
  F1Data::Fail &f = week ? d.week_fail : d.fail;
  const uint8_t stats = ::espn::f1_stat_count(j.f1_stat_ok, j.f1_nids);
  const uint8_t streak = f.b.streak;
  // What read is used even when the round failed for its statistics alone
  const bool read = week ? j.f1_week_ok : (j.f1_comp == 0 || (j.f1_order_ok && j.f1_status_ok));
  const bool failed =
      week ? !j.f1_week_ok
           : j.f1_comp != 0 && ::espn::f1_round_failed(j.f1_order_ok, j.f1_status_ok, j.throttled, j.f1_nids, stats);
  if (!week)
    d.cut_id = j.f1_cut;
  if (failed) {
    f.ms = now;
    f.backoff_ms = f.b.fail(j.throttled, j.retry_after_ms, random_uint32());
    // Inside a session the next round comes sooner than the backoff's first
    // minutes: a race moves on in that time. Not after a refusal.
    if (!week && f.b.streak <= 3 && !f.b.throttled)
      f.backoff_ms = std::min<uint32_t>(f.backoff_ms, d.week.series->round_ms * 2);
    ESP_LOGW(TAG, "%s: %s read failed, %u in a row (HTTP %d%s, %u/%u stats), next in %us", title,
             week ? "weekend" : "session", (unsigned) f.b.streak, j.f1_http, j.throttled ? ", ESPN is refusing" : "",
             (unsigned) stats, (unsigned) j.f1_nids, (unsigned) (f.backoff_ms / 1000));
  } else {
    f.ms = 0;
    f.b.clear();
  }
  if (!read) {
    this->rebuild_state_(&this->last_fields_);
    return;
  }
  if (week) {
    const bool changed = j.f1_week.event != d.week.event || !d.week.valid;
#if RACING_BOARDS()
    if (!d.week.series->gaps)
      ::espn::board_keep_ended(d.week, j.f1_week, j.f1_now, now - d.week_ok_ms);
#endif
    d.week = j.f1_week;
    d.week_ok_ms = now;
    if (changed)
      ESP_LOGI(TAG, "%s: %s, %u sessions, %u drivers", title,
               d.week.name[0] != '\0' ? d.week.name : "no weekend listed", (unsigned) d.week.ns, (unsigned) d.week.nn);
    if (!d.on)
      ESP_LOGI(TAG, "%s: weekend read with the page down, next in %u min", title,
               (unsigned) (::espn::f1_watch_every(d.week, j.f1_now) / 60000u));
    this->rebuild_state_(&this->last_fields_);
    return;
  }
  if (j.f1_comp == 0 || d.race.comp != j.f1_comp)
    return;  // the session moved on meanwhile; the next round is for the new one
  const int follow = this->f1_follow_(d);
  const uint32_t follow_id = follow >= 0 ? d.race.car[follow].id : 0;
  const uint16_t lap = d.race.lap;
  const uint8_t cars = d.race.n;
  const ::espn::F1State state = d.race.state;
  const bool first = d.round_ok_ms == 0;
#if RACING_BOARDS()
  const uint32_t sum = ::espn::board_sum(d.race);
#endif
  ::espn::f1_apply_round(d.race, j.f1_status, j.f1_order, &d.week, now, d.round_ok_ms, follow_id,
                         d.week.series->stale_ms);
#if RACING_BOARDS()
  if (!d.week.series->gaps) {
    BoardData &b = static_cast<BoardData &>(d);
    b.since_ms = ::espn::board_since(b.since_ms, b.top_lap, cars, d.race.lap, ::espn::board_sum(d.race) != sum,
                                     d.round_ok_ms, now);
  }
#endif
  for (uint8_t i = 0; i < j.f1_nids; i++)
    if (::espn::f1_stat_read(j.f1_stat_ok, i))
      ::espn::f1_apply_stat(d.race, j.f1_ids[i], j.f1_stat[i], now);
  d.round_ok_ms = now;
  ESP_LOGD(TAG, "%s: lap %u, %u cars, %u/%u stats, %u connection%s, %u ms", title, (unsigned) d.race.lap,
           (unsigned) d.race.n, (unsigned) stats, (unsigned) j.f1_nids, (unsigned) j.f1_conns,
           j.f1_conns == 1 ? "" : "s", (unsigned) j.f1_ms);
  // The state's f1 block, when it says something new (its age is in ages).
  // The session going "post" can come with no new lap: f1.over changes.
  if (first || lap != d.race.lap || cars != d.race.n || state != d.race.state || streak != f.b.streak)
    this->rebuild_state_(&this->last_fields_);
}

::espn::F1Screen GamedayComponent::f1_draw(::espn::F1Frame &f) {
#if RACING_BOARDS()
  for (BoardData &b : this->boards_.of)
    if (b.on)
      return this->board_draw_(b, f);
#endif
  F1Data &d = this->f1_data_;
  d.big = ::espn::f1_big(f);
  d.every = ::espn::f1_reads_every_car(f);
  const uint32_t now = millis() == 0 ? 1 : millis();
  ::espn::F1PageIn in;
  in.race = &d.race;
  in.weekend = &d.week;
  in.dir = &d.dir;
  in.outline = ::espn::f1_circuit_outline(d.week.circuit);
  in.follow = this->f1_follow_(d);
  in.look = d.prefs.look;
  in.now_ms = now;
  char when[24] = "";
  const int s = this->f1_session_(d);
  const bool fresh =
      ::espn::f1_fresh(::espn::f1_over(d.week, s, d.race, d.round_ok_ms), d.round_ok_ms, now, *d.week.series);
  const int64_t tnow = this->clock_set_() ? (int64_t) this->time_->timestamp_now() : 0;
  if (tnow == 0 || !d.week.valid) {
    in.msg_title = d.week.series->title;
    in.msg_sub = d.week_fail.ms != 0 ? "No race data right now, trying again" : "Loading the race weekend";
  } else if (s >= 0 && d.race.comp == d.week.s[s].comp && d.race.n > 0 && fresh) {
    in.live = true;
    in.session = ::espn::f1_session_word(d.week.s[s]);
  } else if (s >= 0 && d.week.s[s].start <= tnow) {
    // A session is on, but its reads are late or failing
    in.msg_title = ::espn::f1_session_word(d.week.s[s]);
    in.msg_sub = d.fail.ms != 0 ? "No timing right now, trying again" : "Waiting for timing";
  } else {
    const int k = s >= 0 ? s : ::espn::f1_next_session(d.week, tnow);
    struct tm lt {};
    char raw[24] = "";
    if (k >= 0) {
      // A session still to come this weekend: its day and time
      const time_t at = (time_t) d.week.s[k].start;
      localtime_r(&at, &lt);
      strftime(raw, sizeof(raw), d.week.s[k].start - tnow < 6 * 86400 ? "%a %l:%M %p" : "%a %b %e", &lt);
      in.next_title = d.week.name;
      in.next_what = ::espn::f1_session_word(d.week.s[k]);
      in.next_in_s = d.week.s[k].start - tnow;
    } else if (d.week.next_race != 0) {
      // The next Grand Prix: the calendar gives its race day, not its time
      const time_t at = (time_t) d.week.next_race;
      localtime_r(&at, &lt);
      strftime(raw, sizeof(raw), "%a %b %e", &lt);
      in.next_title = d.week.next_name;
      in.next_what = "RACE WEEKEND";
    } else {
      in.msg_title = d.week.series->title;
      in.msg_sub = "No race on the calendar";
    }
    ::espn::f1_when_text(when, sizeof(when), raw);
    in.next_when = when;
  }
  return ::espn::f1_page_draw(f, in, d.ps);
}

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif

// ---- finals rotation ------------------------------------------------------------

// Main loop: the next day the rotation needs read, if any. Going back, per
// league, until it has kRecapMinFinals or has looked a week back. Going
// forward, only when no game is left today, until a day has a kickoff. Each
// league counts days its own way (recap.h, espn_day).
bool GamedayComponent::recap_job_(Job &j, int64_t tnow) {
  const ::espn::LeagueMask leagues = this->recap_leagues_();
  for (uint8_t i = 0; i < ::espn::kLeagueCount; i++) {
    const size_t g = ::espn::game_league_slot(i);
    if (!(leagues & ::espn::league_bit(i)) || g >= ::espn::kGameLeagueCount)
      continue;
    const int32_t today = ::espn::espn_day(tnow, i);
    if (this->recap_walks_[g].back.back_due(today, ::espn::recap_count(this->recap_days_, i),
                                            ::espn::recap_count(this->recap_days_, i, today), j.recap_day)) {
      j.need_recap = true;
      j.recap_forward = false;
      j.recap_league = i;
      return true;
    }
  }
  if (this->recap_scan_next_ != 0)
    return false;  // a game later today: that is the next kickoff
  for (uint8_t i = 0; i < ::espn::kLeagueCount; i++) {
    const size_t g = ::espn::game_league_slot(i);
    if (!(leagues & ::espn::league_bit(i)) || g >= ::espn::kGameLeagueCount)
      continue;
    RecapLeague &r = this->recap_walks_[g];
    if (r.fwd.fwd_due(::espn::espn_day(tnow, i), r.fwd_next, tnow, j.recap_day)) {
      j.need_recap = true;
      j.recap_forward = true;
      j.recap_league = i;
      return true;
    }
  }
  return false;
}

void GamedayComponent::apply_recap_job_() {
  Job &j = this->job_;
  const size_t g = ::espn::game_league_slot(j.recap_league);
  if (g >= ::espn::kGameLeagueCount)
    return;
  uint8_t i = j.recap_league;
  int64_t tnow = (int64_t) this->time_->timestamp_now();
  int32_t today = ::espn::espn_day(tnow, i);
  if (!j.recap_ok) {
    // The same day again after the backoff. The rotation keeps going with
    // what it has.
    this->schedule_next_(this->back_off_());
    return;
  }
  this->clear_backoff_();
  if (j.recap_forward) {
    bool found = j.next_kickoff > tnow;
    if (found) {
      this->recap_walks_[g].fwd_next = j.next_kickoff;
      // The game the Next card names. The scan keeps a college day's ranked
      // games first, so the first kickoff may not be among them.
      this->recap_walks_[g].fwd_match.clear();
      this->recap_walks_[g].fwd_round[0] = '\0';
      for (const auto &p : j.pending)
        if (p.kickoff_epoch == j.next_kickoff) {
          this->recap_walks_[g].fwd_match = ::espn::recap_matchup(p);
          memcpy(this->recap_walks_[g].fwd_round, p.round, sizeof(p.round));
          break;  // the first one kept at that time: best ranked, then ESPN's order
        }
    }
    if (!this->recap_walks_[g].fwd.fwd_read(today, found)) {
      ESP_LOGI(TAG, "No %s kickoff in the next week", ::espn::recap_league_word(i));
      this->recap_walks_[g].fwd_next = 0;
      this->recap_walks_[g].fwd_match.clear();
      this->recap_walks_[g].fwd_round[0] = '\0';
    }
  } else {
    ::espn::RecapDay d;
    d.league = i;
    d.day = j.recap_day;
    d.finals.assign(std::make_move_iterator(j.finals.begin()), std::make_move_iterator(j.finals.end()));
    ::espn::recap_merge(this->recap_days_, std::move(d));
    this->recap_walks_[g].back.back_read(::espn::recap_count(this->recap_days_, i, j.recap_day));
    if (this->recap_walks_[g].back.step == ::espn::RecapWalk::kDone)
      ESP_LOGI(TAG, "Recent %s finals: %u", ::espn::recap_league_word(i),
               (unsigned) ::espn::recap_count(this->recap_days_, i));
  }
  ::espn::recap_trim(this->recap_days_, tnow);
  this->recap_rebuild_();
  this->schedule_next_(0);
}

// A scan's finals and games to come go in as the day's it read (recap.h),
// not the next one's when ESPN's day turned over while it ran.
void GamedayComponent::recap_absorb_(const Job &j) {
  ::espn::recap_absorb(this->recap_days_, j.finals, j.pending, j.scan_read, j.recap_now);
  this->recap_scan_next_ =
      ::espn::recap_scan_next(j.next_kickoff, j.pending, (int64_t) this->time_->timestamp_now());
  this->recap_rebuild_();
}

// Finals and a next game read with a tournament row's filter, or for a sport
// playlist's teams alone, are the wrong ones without it, and the other way
// round: the rotation reads its days again when a row or a playlist starts
// or stops, its teams change, or the mode changes to or from it. A
// favorite's game held over the row changes nothing: it is no live mode, so
// no rotation.
void GamedayComponent::recap_follow_list_() {
  if (!this->live_mode_())
    return;
  const ::espn::LeagueMask sports = this->sport_list_();
  // College basketball's days hold one list or the other, the Top 25's games
  // or all of Division I: the wrong ones once the scan reads the other.
  const bool top25 = this->every_league_();
  if (top25 != this->recap_top25_) {
    const ::espn::LeagueMask slate = ::espn::recap_slate_leagues(this->scan_leagues_());
    if (slate != 0) {
      this->recap_top25_ = top25;
      ::espn::recap_drop(this->recap_days_, slate);
      this->recap_cards_.clear();
      for (uint8_t i = 0; i < ::espn::kLeagueCount; i++) {
        const size_t g = ::espn::game_league_slot(i);
        if ((slate & ::espn::league_bit(i)) != 0 && g < ::espn::kGameLeagueCount)
          this->recap_walks_[g] = RecapLeague{};
      }
    }
  }
  const uint32_t key = ::espn::sport_list_finals_key(sports != 0 ? this->prefs_tourney_.tourney : 0, sports,
                                                     this->sport_list_teams_());
  if (key == this->recap_key_)
    return;
  this->recap_key_ = key;
  this->recap_days_.clear();
  this->recap_cards_.clear();
  for (auto &r : this->recap_walks_)
    r = RecapLeague{};
}

int64_t GamedayComponent::recap_next_kickoff_(std::string *matchup, const char **round) const {
  int64_t tnow = (int64_t) this->time_->timestamp_now();
  int64_t best = this->recap_scan_next_ > tnow ? this->recap_scan_next_ : 0;
  std::string match;
  const char *rnd = "";
  const ::espn::LeagueMask leagues = this->recap_leagues_();
  for (uint8_t i = 0; i < ::espn::kLeagueCount; i++) {
    const size_t g = ::espn::game_league_slot(i);
    if (!(leagues & ::espn::league_bit(i)) || g >= ::espn::kGameLeagueCount)
      continue;
    int64_t k = this->recap_walks_[g].fwd_next;
    if (k > tnow && (best == 0 || k < best)) {
      best = k;
      match = this->recap_walks_[g].fwd_match;
      rnd = this->recap_walks_[g].fwd_round;
    }
  }
  if (best != 0 && best == this->recap_scan_next_)
    for (const auto &d : this->recap_days_)
      for (const auto &p : d.later)
        if (p.kickoff_epoch == best && (leagues & ::espn::league_bit(d.league))) {
          match = ::espn::recap_matchup(p);
          rnd = p.round;
        }
  if (matchup != nullptr)
    *matchup = match;
  if (round != nullptr)
    *round = rnd;
  return best;
}

// The finals rotation's way to the panel's clock (recap.h LocalTm).
static struct tm panel_tm(int64_t epoch) { return ESPTime::from_epoch_local((time_t) epoch).to_c_tm(); }

std::string GamedayComponent::live_word_() const {
  uint8_t m = this->effective_mode_();
  if (m == (uint8_t) Mode::LIVE_NCAA)
    return "college ";
  if (m == (uint8_t) Mode::LIVE_NFL)
    return "NFL ";
  if (m == (uint8_t) Mode::LIVE) {
    std::vector<League> leagues = this->live_leagues_();
    if (leagues.size() == 1)
      return std::string(::espn::recap_league_word((uint8_t) leagues[0])) + " ";
  }
  return "";
}

// The cards for the leagues this mode reads. The card on the board stays up
// until its time is over; a rotation with nothing up yet starts now.
void GamedayComponent::recap_rebuild_() {
  ::espn::recap_fill_cards(this->recap_cards_, this->recap_days_, this->recap_leagues_(),
                           this->recap_next_kickoff_() != 0, (int64_t) this->time_->timestamp_now(), panel_tm);
  if (!this->recap_on_)
    return;
  if (this->recap_step_ >= this->recap_cards_.size())
    this->recap_step_ = 0;
  if (this->recap_step_ms_ == 0 && this->team_extra_())
    this->recap_step_ = this->team_card_();
  if (this->recap_step_ms_ == 0 || this->recap_cards_.size() < 2)
    this->recap_show_();
}

void GamedayComponent::recap_tick_() {
  if (this->recap_cards_.size() < 2 || this->recap_step_ms_ == 0)
    return;
  if (this->team_extra_()) {
    const size_t step = this->team_card_();
    if (step != this->recap_step_) {
      this->recap_step_ = step;
      this->recap_show_();
    }
    return;
  }
  const ::espn::RecapCard &c = this->recap_cards_[this->recap_step_];
  if (millis() - this->recap_step_ms_ < ::espn::recap_card_ms(c.kind))
    return;
  this->recap_step_ = (this->recap_step_ + 1) % this->recap_cards_.size();
  this->recap_show_();
}

// Puts the current card on the board: a header or the next kickoff on the
// no-game screen, a final or a game later today on the scoreboard. The
// ticker on a final names the day it was played, on a game later today its
// kickoff and channel.
void GamedayComponent::recap_show_() {
  this->recap_step_ms_ = millis() == 0 ? 1 : millis();
  ::espn::reset_in_place(this->prev_);
  this->post_since_ms_ = 0;
  int64_t tnow = (int64_t) this->time_->timestamp_now();
  std::string word = this->live_word_();
  std::string none = this->team_extra_() ? "Your other panels have the live " + word + "games"
                                         : "No live " + word + "games right now";
  if (this->recap_cards_.empty()) {
    // Nothing in the last week and no kickoff in the next: the off season.
    ::espn::reset_in_place(this->game_);
    this->recap_message_ = "No live " + word + "games";
    this->recap_ticker_ = none;
    this->emit_({});
    return;
  }
  const ::espn::RecapCard &c = this->recap_cards_[this->recap_step_];
  switch (c.kind) {
    case ::espn::RecapKind::HEADER:
      ::espn::reset_in_place(this->game_);
      this->recap_message_ = ::espn::recap_header(this->recap_days_[c.day], tnow, panel_tm, c.final);
      this->recap_ticker_ = none;
      break;
    case ::espn::RecapKind::FINAL: {
      this->game_ = ::espn::final_snapshot(this->recap_days_[c.day].finals[c.final]);
      this->recap_message_.clear();
      std::string detail = ::espn::recap_final_detail(this->game_);
      // A tournament row's round between: "... scores | Rose Bowl | Final".
      const char *round = this->recap_days_[c.day].finals[c.final].round;
      this->recap_ticker_ = ::espn::recap_final_text(this->recap_days_[c.day].finals[c.final], tnow, panel_tm);
      this->recap_ticker_.append(" | ");
      if (round[0] != '\0')
        this->recap_ticker_.append(round).append(" | ");
      this->recap_ticker_.append(detail);
      // No records on this ticker, so a Top 25 side is named: "... | Final | #19 ILL".
      if (std::string ranked = ::espn::detail::ranked_teams(this->game_); !ranked.empty())
        this->recap_ticker_.append(" | ").append(ranked);
      break;
    }
    case ::espn::RecapKind::LATER_HEADER:
      ::espn::reset_in_place(this->game_);
      this->recap_message_ = ::espn::recap_later_header(this->recap_days_[c.day].later[c.final], tnow, panel_tm);
      this->recap_ticker_ = none;
      break;
    case ::espn::RecapKind::LATER: {
      const ::espn::Pending &p = this->recap_days_[c.day].later[c.final];
      this->game_ = ::espn::pending_snapshot(p);
      this->recap_message_.clear();
      struct tm k = ESPTime::from_epoch_local((time_t) p.kickoff_epoch).to_c_tm();
      struct tm n = this->time_->now().to_c_tm();
      this->recap_ticker_ = ::espn::recap_later_ticker(p, ::espn::recap_later_header(p, tnow, panel_tm),
                                                       ::espn::kickoff_label(k, n));
      if (std::string ranked = ::espn::detail::ranked_teams(this->game_); !ranked.empty())
        this->recap_ticker_.append(" | ").append(ranked);
      break;
    }
    case ::espn::RecapKind::NEXT: {
      ::espn::reset_in_place(this->game_);
      std::string match;
      const char *round = "";
      int64_t kick = this->recap_next_kickoff_(&match, &round);
      if (kick == 0) {
        // It kicked off since the cards were made; the scan due now finds it.
        this->recap_message_ = "No live " + word + "games";
        this->recap_ticker_ = none;
        break;
      }
      struct tm k = ESPTime::from_epoch_local((time_t) kick).to_c_tm();
      struct tm n = this->time_->now().to_c_tm();
      const std::string when = ::espn::kickoff_label(k, n);
      std::string label = ::espn::recap_next_text(match, when);
      // No ticker shows under this card, so a tournament row's round goes on it.
      if (round[0] != '\0') {
        char card[80];
        ::espn::recap_next_round_text(card, sizeof(card), round, match.c_str(), when.c_str());
        this->recap_message_ = card;
      } else {
        this->recap_message_ = label;
      }
      // A tournament row's round between, as on its finals: "... | Rose Bowl | Next: ...".
      this->recap_ticker_ = none;
      this->recap_ticker_.append(" | ");
      if (round[0] != '\0')
        this->recap_ticker_.append(round).append(" | ");
      this->recap_ticker_.append(label);
      break;
    }
  }
  this->emit_({});
  // The logos for the card after this one start downloading now.
  const ::espn::RecapCard &nx = this->recap_cards_[(this->recap_step_ + 1) % this->recap_cards_.size()];
  if (nx.kind == ::espn::RecapKind::FINAL) {
    const ::espn::Final &f = this->recap_days_[nx.day].finals[nx.final];
    this->logos_.prefetch(::espn::team_logo_url((League) f.league, f.away_id, f.away_abbr.c_str()));
    this->logos_.prefetch(::espn::team_logo_url((League) f.league, f.home_id, f.home_abbr.c_str()));
  } else if (nx.kind == ::espn::RecapKind::LATER) {
    const ::espn::Pending &p = this->recap_days_[nx.day].later[nx.final];
    this->logos_.prefetch(::espn::team_logo_url((League) p.league, p.away_id, p.away_abbr.c_str()));
    this->logos_.prefetch(::espn::team_logo_url((League) p.league, p.home_id, p.home_abbr.c_str()));
  }
}

// ---- startup ------------------------------------------------------------------

// The first real scoreboard since boot or since the team changed is on the
// board: a polled game, or the mode deciding there is none. The boot screen
// hold (boot.yaml) ends on the board_ready action.
void GamedayComponent::mark_board_ready_() {
  if (this->board_ready_)
    return;
  this->board_ready_ = true;
  ESP_LOGI(TAG, "Board ready after %u ms (%s)", (unsigned) (millis() - this->board_pending_ms_),
           this->board_pending_ms_ == 0 ? "since boot" : "since the team change");
  this->fire_action_("board_ready");
}

// Only while it can still be right (startup.h): this team, saved in the last
// day, and a game that has not been over for hours.
bool GamedayComponent::load_team_cache_(const ::espn::Team *team) {
  ::espn::TeamCache c{};
  if (team == nullptr || !this->team_cache_pref_.load(&c))
    return false;
  Schedule s;
  if (!::espn::team_cache_load(c, team->league, team->espn_id, (int64_t) this->time_->timestamp_now(), s))
    return false;
  this->schedule_ = s;
  ESP_LOGI(TAG, "Team info from cache: event %s kickoff %lld", s.event_id.c_str(), (long long) s.kickoff_epoch);
  return true;
}

void GamedayComponent::save_team_cache_(const ::espn::Team *team) {
  ::espn::TeamCache c{};
  if (team == nullptr || !::espn::team_cache_save(this->schedule_, team->league, team->espn_id,
                                                  (int64_t) this->time_->timestamp_now(), c))
    return;
  this->team_cache_pref_.save(&c);
}

// Live games: the game the board follows now, or a blank record when it
// follows none. Written only when that changes, which at a short Switch every
// is every few seconds: ESPHome batches the flash writes.
void GamedayComponent::save_live_cache_() {
  const bool following = this->live_mode_() && !this->live_none_ && !this->live_fallback_ && !this->recap_on_;
  const ::espn::LiveCache c =
      following && this->time_ != nullptr
          ? ::espn::live_cache_save(this->schedule_, this->live_away_id_, (int64_t) this->time_->timestamp_now())
          : ::espn::LiveCache{};
  // The side too: a favorite added during its game turns the board around.
  if (memcmp(c.event_id, this->live_saved_.event_id, sizeof(c.event_id)) == 0 &&
      c.league == this->live_saved_.league && c.away_id == this->live_saved_.away_id)
    return;
  this->live_saved_ = c;
  this->live_cache_pref_.save(&c);
  ESP_LOGD(TAG, "Live games: kept game %.16s for a restart", c.event_id[0] != '\0' ? c.event_id : "(none)");
}

// ---- device page routes -----------------------------------------------------

static void put_trouble(JsonObject o, ::espn::Trouble t, ::espn::Net net, uint32_t wait_s) {
  char text[::espn::kTroubleText];
  ::espn::trouble_text(text, sizeof(text), t, net, wait_s);
  o["s"] = ::espn::trouble_key(t);
  o["head"] = ::espn::trouble_head(t);
  if (text[0] != '\0')
    o["text"] = (char *) text;
}

static void put_tv_play(JsonObject o, const ::espn::TvPlay &e, const ::espn::TvHold &hold) {
  o["away"] = e.away;
  o["home"] = e.home;
  o["ago"] = hold.ago(e);
  o["kind"] = e.kind;
  // Copied: ArduinoJson keeps a pointer to a const char *.
  o["text"] = (char *) e.text;
  o["clock"] = (char *) e.clock;
  o["down"] = (char *) e.down;
  o["team"] = (char *) e.team;
}

// name: an athlete's kept name (fav_names.h), "" for a team or none kept.
static void put_team(JsonObject o, uint8_t league, uint32_t id, const char *name = "") {
  // A golfer has no team entry: the ref, and the name the panel keeps, with
  // the surname as the short form when it is short enough.
  if (::espn::athlete_league(league)) {
    o["l"] = ::espn::league_key((League) league);
    o["id"] = id;
    if (name[0] != '\0') {
      char abbr[::espn::kAthleteAbbrMax + 1];
      ::espn::athlete_abbr(name, abbr);
      o["name"] = (char *) name;  // char *: the document copies it
      if (abbr[0] != '\0')
        o["abbr"] = (char *) abbr;
    }
    return;
  }
  for (size_t i = 0; i < ::espn::kTeamCount; i++) {
    const auto &t = ::espn::kTeams[i];
    if ((uint8_t) t.league == league && t.espn_id == id) {
      o["l"] = ::espn::league_key((League) league);
      o["id"] = id;
      o["abbr"] = t.abbr;
      o["name"] = t.name;
      return;
    }
  }
}

#if RACING_BOARDS()
// nascardriver, "4480:Chris Buescher" or "" for none; and nascar, what the
// page is doing, as f1 says it (IndyCar's the same, in its own two). race: the
// race followed now, or the next one. How old its order is goes in ages
// (ages_json_). drivers: the cars entered, "4480:BUESCHER", for picking the
// one to follow.
void GamedayComponent::board_state_(const BoardData &d, JsonDocument &doc) const {
  // One function each, where every o["key"] = v compiles to code of its own
  struct Put {
    __attribute__((noinline)) static void number(JsonObject o, const char *key, int32_t v) {
      o[JsonString(key, true)] = v;
    }
    __attribute__((noinline)) static void flag(JsonObject o, const char *key, bool v) { o[JsonString(key, true)] = v; }
  };
  char text[40];
  ::espn::board_driver_text(d.driver, text, sizeof(text));
  doc[d.series().driver] = (char *) text;  // char *: the document copies it
  const int s = this->f1_session_(d);
  const bool followed = s >= 0 && d.race.comp == d.week.s[s].comp;
  JsonObject o = doc[d.series().key].to<JsonObject>();
  Put::flag(o, "on", d.on);
  o["race"] = d.week.valid ? (const char *) d.week.name : "";
  Put::flag(o, "racing", s >= 0);
  Put::number(o, "lap", followed ? d.race.lap : 0);
  Put::number(o, "cars", followed ? d.race.n : 0);
  Put::flag(o, "over", ::espn::f1_over(d.week, s, d.race, d.round_ok_ms));
  Put::number(o, "fails", std::max({d.fail.b.streak, d.week_fail.b.streak, d.points_fail.b.streak}));
  JsonArray drivers = o["drivers"].to<JsonArray>();
  for (uint8_t i = 0; i < d.week.nn; i++) {
    snprintf(text, sizeof(text), "%u:%s", (unsigned) d.week.names[i].id, d.week.names[i].code);
    drivers.add((char *) text);
  }
}
#endif

// Serialises everything the page shows into state_json_. Main loop only; the
// HTTP task copies the finished string under the mutex. A build takes about
// 25 ms, so inside a batch it waits for the end (end_batch_), which builds from
// last_fields_: emit_ stores its fields there before it asks.
void GamedayComponent::rebuild_state_(const UpdateFields *f) {
  if (!this->state_gate_.request())
    return;
  JsonDocument doc(::espn::detail::json_allocator());
  const GameSnapshot &g = this->game_;
  doc["name"] = this->hostname();
  doc["nick"] = this->nick_;  // "" until the owner names the panel
  // The panel's own address without .local, "" for none; one asked for and not
  // saved; and "checking" or "taken" about that one, or about addr without one.
  doc["addr"] = (const char *) this->own_addr_.a.saved;
  doc["addr_try"] = (const char *) this->own_addr_.a.wanted;
  doc["addr_note"] = ::espn::addr_note(this->own_addr_.a);
  doc["version"] = App.get_comment();
  doc["board"] = this->board_;  // waveshare or moonhub75 (gameday-common.yaml)
  doc["setup"] = this->flag_(FLAG_SETUP);
  doc["panels"] = this->panels_ != nullptr ? this->panels_->cols() : 0;
  doc["rows"] = this->panels_ != nullptr ? this->panels_->rows() : 0;  // rows of modules: 2 on a 128x128
  // What a bigger screen shows: "game", one game across it, or "scores", the card and the other scores.
  doc["big"] = panel_shape::big_word(this->panels_ != nullptr ? this->panels_->big() : panel_shape::kBigGame);
  doc["serpentine"] = this->panels_ != nullptr && this->panels_->serpentine();  // one of two rows upside down
  // The size a ready-made unit was built as at the bench, "128x64", or "" on
  // a panel built at home: setup asks that one its size first.
  if (this->panels_ != nullptr && this->panels_->has_built()) {
    char built[12];
    snprintf(built, sizeof(built), "%ux%u", 64u * this->panels_->built_cols(), 64u * this->panels_->built_rows());
    doc["built"] = built;
  } else {
    doc["built"] = "";
  }
  doc["mode"] = this->prefs2_.mode;
  doc["rotate"] = this->prefs2_.rotate_minutes;  // 1 while Switch every is under a minute
  doc["rotsec"] = this->rotate_s();             // Switch every in seconds, steps included
  doc["lockon"] = this->prefs4_.lockon_minutes;
  doc["release"] = this->prefs4_.release_seconds;
  doc["tv_delay"] = this->tv_delay();
  {
    // My TV just showed it (tv_delay.h): the plays to pick from, and the one
    // it went by.
    const ::espn::TvHold &hold = this->tv_.hold;
    const ::espn::TvSync now = hold.sync();
    JsonObject sync = doc["tv_sync"].to<JsonObject>();
    sync["result"] = ::espn::tv_sync_word(now);
    sync["tap"] = this->tv_.tap;
    sync["at"] = this->tv_.at;
    sync["away"] = hold.away();
    sync["home"] = hold.home();
    JsonArray scores = sync["scores"].to<JsonArray>();
    for (size_t i = 0; i < hold.picks(); i++) {
      JsonObject o = scores.add<JsonObject>();
      put_tv_play(o, hold.pick_at(i), hold);
    }
    if (now == ::espn::TvSync::SET || now == ::espn::TvSync::AHEAD) {
      JsonObject matched = sync["matched"].to<JsonObject>();
      put_tv_play(matched, hold.matched(), hold);
    }
    if (now == ::espn::TvSync::AHEAD)
      sync["ahead_s"] = -hold.ago(hold.matched());
  }
  doc["collide"] = this->prefs4_.collide;
  // Always the four remote slots (older apps expect four), then the rest of
  // the list up to its last entry.
  uint8_t fav_n = 4;
  for (uint8_t i = 4; i < FAV_MAX; i++)
    if (this->fav_id_(i) != 0)
      fav_n = i + 1;
  JsonArray favs = doc["favs"].to<JsonArray>();
  for (uint8_t i = 0; i < fav_n; i++) {
    JsonObject o = favs.add<JsonObject>();
    if (this->fav_id_(i) != 0)
      put_team(o, this->fav_league_(i), this->fav_id_(i), this->fav_name_(this->fav_league_(i), this->fav_id_(i)));
    if (this->fav_id_(i) != 0 && this->fav_solo_(i))
      o["btn"] = true;  // a button-only team (playlists.h): on a remote button, no favorite elsewhere
  }
  doc["favmax"] = FAV_MAX;
  // Each playlist's teams as places in favs.
  JsonArray lists = doc["lists"].to<JsonArray>();
  for (uint8_t n = 1; n <= this->prefs9_.count; n++) {
    JsonObject o = lists.add<JsonObject>();
    o["n"] = this->list_name_(n);
    JsonArray f = o["f"].to<JsonArray>();
    for (uint8_t i = 0; i < FAV_MAX; i++)
      if (this->fav_id_(i) != 0 && ((this->prefs9_.mask[n - 1] >> i) & 1u))
        f.add(i);
    // Its options (playlists.h ListOpt): the schedule's days as digits (0
    // Sunday), its hours, Only this list's games, and its own Only today's
    // games only when set.
    const ::espn::ListOpt &opt = this->prefs10_.opt[n - 1];
    std::string days;
    for (int d = 0; d < 7; d++)
      if ((opt.days >> d) & 1u)
        days += (char) ('0' + d);
    o["days"] = days;
    o["start"] = ::espn::list_time_text(opt.start);
    o["end"] = ::espn::list_time_text(opt.end);
    o["only"] = (opt.flags & ::espn::LISTOPT_ONLY) != 0;
    if (opt.flags & ::espn::LISTOPT_TODAY_SET)
      o["today"] = (opt.flags & ::espn::LISTOPT_TODAY) != 0;
    // Its color and icon by key (playlists.h kListColors, kListIcons), "" for none.
    o["color"] = ::espn::list_color_key(this->prefs12_.mark[n - 1]);
    o["icon"] = ::espn::list_icon_key(this->prefs12_.mark[n - 1]);
    // Its sports by league key, in kLeagues order (playlists.h list_league_token).
    JsonArray lg = o["lg"].to<JsonArray>();
    for (const auto &info : ::espn::kLeagues)
      if (this->leagues_.lists[n - 1] & ::espn::league_bit(info.league))
        lg.add(info.key);
  }
  doc["list"] = this->prefs9_.active;
  doc["sched"] = this->prefs10_.sched_applied;  // the playlist a schedule put on, 0 = none
  uint32_t sched_backup;  // stored with the document below, so a backup reads the two from one moment
  {
    const Prefs10 &p = this->prefs10_;
    sched_backup = ::espn::sched_backup(
        p.sched_applied, this->prefs9_.active, this->sched_other_(), this->prefs2_.mode,
        ::espn::read_mode(p.sched_mode) >= 0 ? p.sched_mode : (uint8_t) Mode::FAVORITES,
        ::espn::schedule_back({(uint8_t) p.sched_before, p.sched_sport, p.sched_tourney}, this->sport_rows_(),
                              this->tourney_rows_()));
  }
  // The four WizMote buttons: what each is set to (remote_text) and whether
  // that is gone, so the button does its default for now.
  const RemoteNames remote_names = this->remote_names_();
  JsonArray remote = doc["remote"].to<JsonArray>();
  for (uint8_t b = 1; b <= 4; b++) {
    JsonObject o = remote.add<JsonObject>();
    o["v"] = ::espn::remote_text(this->prefs11_.btn[b - 1]);
    o["gone"] = this->remote_action_(b, remote_names).gone;
  }
  // The button in use (its league, or its button-only team on its own), 0 for none.
  doc["held"] = this->held_league_() >= 0 || this->held_fav_() >= 0 ? this->prefs11_.held : 0;
  doc["listmax"] = ::espn::kListMax;
  // Effect playlists (fx_playlists.h): each one's name, Shuffle and effects,
  // an effect as its name, palette name, speed, intensity and seconds up;
  // fxlist the one playing (0 none), and the limits and wait steps the page
  // and the apps offer.
  {
    const FxState &f = this->fx_();
    const ::espn::FxNames &names = ::espn::fx_names();
    JsonArray fxl = doc["fxlists"].to<JsonArray>();
    for (uint8_t n = 0; n < f.store.count; n++) {
      const ::espn::FxList &l = f.store.list[n];
      JsonObject o = fxl.add<JsonObject>();
      o["n"] = l.name;
      o["shuffle"] = (l.flags & ::espn::FXLIST_SHUFFLE) != 0;
      JsonArray fx = o["fx"].to<JsonArray>();
      for (uint8_t i = 0; i < l.count; i++) {
        const ::espn::FxEntry &e = l.fx[i];
        JsonObject x = fx.add<JsonObject>();
        x["e"] = e.effect;
        x["p"] = names.palette_name != nullptr ? names.palette_name(e.palette) : std::string();
        x["s"] = e.speed;
        x["i"] = e.intensity;
        x["w"] = ::espn::kFxWaitSeconds[e.wait < ::espn::kFxWaitCount ? e.wait : ::espn::kFxWaitDefault];
      }
    }
    doc["fxlist"] = this->fx_player_.list;
    doc["fxlistmax"] = ::espn::kFxListMax;
    doc["fxmax"] = ::espn::kFxEntryMax;
    JsonArray waits = doc["fxwaits"].to<JsonArray>();
    for (uint16_t w : ::espn::kFxWaitSeconds)
      waits.add(w);
  }
  // The sport rows Playing offers, worked out from the favorites, and the one
  // playing ("" for none; list is then 0).
  JsonArray sports = doc["sports"].to<JsonArray>();
  uint8_t rows = this->sport_rows_();
  for (uint8_t row = 1; row <= ::espn::kSportCount; row++)
    if (::espn::sport_row_has(rows, row))
      sports.add(::espn::kSportKeys[row - 1]);
  uint8_t sport_row = this->sport_playing_();
  doc["sport"] = sport_row != 0 ? ::espn::kSportKeys[sport_row - 1] : "";
  // The tournament rows Playing offers now (tourney.h), key and name, and
  // the one playing ("" for none; list is then 0 and sport "").
  JsonArray tourneys = doc["tourneys"].to<JsonArray>();
  const uint8_t trows = this->tourney_rows_();
  for (uint8_t t = 1; t <= ::espn::kTourneyCount; t++)
    if ((trows >> (t - 1)) & 1u) {
      JsonObject o = tourneys.add<JsonObject>();
      o["k"] = ::espn::kTourneys[t - 1].key;
      o["n"] = ::espn::kTourneys[t - 1].name;
    }
  doc["tourney"] = ::espn::tourney_key(this->prefs_tourney_.tourney);
  doc["today"] = this->today_only();
  doc["jump"] = this->jump_to_action();
  doc["banner"] = this->score_banner();
  doc["favtake"] = this->favorites_take_over();
  // The owner's own leagues; a league button in use reads its one league
  // instead (live_only) and leaves these as they are.
  JsonArray live = doc["live"].to<JsonArray>();
  for (League l : this->own_live_leagues_())
    live.add(::espn::league_key(l));
  int live_only = this->held_league_();
  doc["live_only"] = live_only >= 0 ? ::espn::league_key((League) live_only) : "";
  doc["live_auto"] = ::espn::game_leagues(this->leagues_.live) == 0;
  char live_sports[::espn::kLiveSportsText];
  ::espn::live_sports_keys(this->live_sports(), live_sports);
  doc["livesp"] = live_sports;
  doc["games"] = this->games_at_once();
  doc["gameslook"] = (int) this->games_look();
  doc["tz"] = this->prefs_.tz_index;
  doc["tz_name"] = ::espn::kTimezones[this->prefs_.tz_index].name;
  doc["tz_iana"] = ::espn::kTimezones[this->prefs_.tz_index].iana;
  doc["tz_auto"] = this->tz_auto();
  doc["down"] = this->ticker_down_distance();
  doc["count"] = this->ticker_baseball_count();
  doc["match"] = this->ticker_soccer_stats();
  doc["play"] = this->ticker_last_play();
  doc["odds"] = this->ticker_odds();
  doc["leaders"] = this->ticker_leaders();
  doc["scores"] = this->ticker_scores();
  doc["catchup"] = this->catchup_on();
  doc["field"] = this->field_strip_on();
  doc["winbar"] = this->win_chance_on();
  // The score margin chart is gone; apps from before still read the key.
  doc["spark"] = false;
  doc["opp"] = this->opponent_splashes();
  doc["records"] = ::espn::records_live_word(this->records_live());
  this->team_state_(doc.as<JsonObject>());
  doc["celebrate"] = (int) this->celebrations();
  // The setup screen is up: a phone's setup walkthrough is open (walk.h).
  doc["walk"] = this->walk_open();
  doc["bigplays"] = this->big_plays();
  doc["best"] = this->best_game();
  doc["bootaddr"] = this->show_boot_address();
  doc["countdown"] = this->countdown_on();
  doc["top25"] = this->top25_on();
  doc["news"] = this->news_on();
  {
    // The owner's pictures (picture.h), and how big the next upload can be.
    ::espn::PicInfo slots[::espn::kPicSlots];
    this->pictures_.slots(slots);
    JsonArray pics = doc["pics"].to<JsonArray>();
    for (int s = 0; s < ::espn::kPicSlots; s++) {
      if (slots[s].kind == (uint8_t) ::espn::PicKind::NONE)
        continue;
      JsonObject p = pics.add<JsonObject>();
      p["s"] = s + 1;
      p["k"] = ::espn::pic_kind_name((::espn::PicKind) slots[s].kind);
      p["w"] = slots[s].w;
      p["h"] = slots[s].h;
      p["f"] = slots[s].frames;
      p["b"] = slots[s].bytes;
      p["id"] = slots[s].id;
    }
    doc["picroom"] = (uint32_t) this->pictures_.room();
  }
  doc["cdname"] = (const char *) this->countdown_.name;
  doc["cddate"] = ::espn::countdown_date_text(this->countdown_.ymd);
  doc["gameleaders"] = this->game_leaders_on();
  // The Between games list (cards.h): on is the owner's switch, ok whether
  // the card has something to show, and hint what it needs while ok is
  // false ("" for a card that always has something).
  JsonArray cards = doc["cards"].to<JsonArray>();
  for (const auto &r : ::espn::kCards) {
    JsonObject c = cards.add<JsonObject>();
    c["id"] = r.id;
    c["name"] = r.name;
    c["on"] = this->card_on(r.card);
    c["ok"] = this->card_ok_(r.card);
    c["hint"] = r.hint;
  }
  // The night schedule (night.h). night_now is what it is doing: "" (not
  // now), "dim", "off", "game" (its hours, held off by a live game) or
  // "skipped" (the owner turned it off for the rest of the night).
  this->load_night_();
  doc["night"] = this->night_.on != 0;
  doc["nightstart"] = ::espn::night_time_text(this->night_.start);
  doc["nightend"] = ::espn::night_time_text(this->night_.end);
  doc["nightscreen"] = this->night_.screen_off == 0;
  doc["nightlevel"] = this->night_.level;
  // "off" only while the schedule has the light off: one somebody else turned
  // off isn't the night's, and stays off in the morning.
  const bool night_mine = this->night_now_ != ::espn::Night::DARK || this->night_light_.off;
  doc["night_now"] = night_mine ? ::espn::night_word(this->night_now_) : "";
  // Game-day wake (wake.h). wake_now is what After the game is doing: ""
  // (nothing), "asleep" (it turned the panel off) or "clock".
  doc["wake"] = this->wake_.on != 0;
  doc["wakelead"] = this->wake_.lead;
  doc["after"] = ::espn::after_word(this->wake_.after);
  doc["holidayfx"] = this->wake_.noholiday == 0;
  doc["takeover"] = this->wake_.notake == 0;
  // The picked page a game of the owner's took the panel from, which comes
  // back after the final: "flights", "weather" or "".
  doc["takeback"] = this->take_from_ == 1 ? "flights" : this->take_from_ == 2 ? "weather" : "";
  doc["wake_now"] =
      ::espn::wake_word(this->wake_state_.asleep, this->wake_clock_, this->wake_smart_, this->wake_fx_, this->wake_fl_,
                        this->wake_wxp_);
  // The owner's rotation (rotation.h): its rows as rots= takes them, whether
  // it is on, the row up now (from 1, 0 none), whether a game has the panel
  // from it, whether a row is kept up until play, why the screen isn't what was
  // asked for (rot_wait_word), and how many rows it can have.
  char rots[::espn::kRotTextMax];
  int rot_row = 0;
  bool rot_game = false;
  bool rot_held = false;
  const char *rot_wait = "";
  this->rot_state_(rots, sizeof(rots), rot_row, rot_game, rot_held, rot_wait);
  doc["rots"] = (char *) rots;
  doc["rot"] = this->rotating();
  doc["rotrow"] = rot_row;
  doc["rotgame"] = rot_game;
  doc["rothold"] = rot_held;
  doc["rotwait"] = rot_wait;
  doc["rotrows"] = ::espn::kRotRows;
#if defined(USE_UPDATE)
  // Left out where nothing can be installed (the demo build), so the page
  // and the app hide the switch.
  doc["autoupd"] = this->auto_update();
#endif
#ifdef GAMEDAY_BETA_CHANNEL
  // Left out in the demo build, which has no beta channel; that hides the switch.
  doc["beta"] = this->follow_beta();
  // How "Check for updates" went: "checking", then "failed" or left out.
  if (const char *check = ::espn::update_check_word(this->update_check_))
    doc["update_check"] = check;
#endif
#ifdef USE_UPDATE
  // A release that rolled back here, after a manual install or an automatic
  // one; left out when there is none.
  if (this->update_mark_.failed[0] != '\0')
    doc["update_failed"] = (const char *) this->update_mark_.failed;
#endif
#if defined(USE_UPDATE)
  // The release waiting is marked important (update_nudge.h); left out
  // otherwise, and with nothing waiting.
  if (this->update_important_)
    doc["update_important"] = true;
  // When the ticker last started saying so, Unix seconds (the device page's
  // Diagnostics); left out until it has since this start.
  if (this->nudge_day_.since > 0)
    doc["update_shown"] = this->nudge_day_.since;
#endif
#ifdef USE_STORAGE_AREA
  // The picture storage couldn't be added over Wi-Fi (storage_move.cpp), and
  // what tries again: "restart" or "update". Left out otherwise.
  if (const auto stopped = storage_area::move_stopped(); stopped != storage_area::MoveStopped::NO)
    doc["storage_move"] = stopped == storage_area::MoveStopped::NEXT_START ? "restart" : "update";
#endif
  // The message card (message.h). msgread is the list's last read, left out
  // with no address or before the first: its HTTP status (0 for no answer, or
  // for a web page in the file's place, with page true) and, once a read got
  // to the end of the file, how many entries it holds.
  doc["msg"] = this->msg_text_;
  doc["msgurl"] = this->msg_url_;
  doc["msgevery"] = this->msg_every_;
  if (!this->msg_src_().empty() && this->msg_status_ >= 0) {
    JsonObject mr = doc["msgread"].to<JsonObject>();
    mr["status"] = this->msg_status_;
    if (this->msg_web_page_)
      mr["page"] = true;
    if (this->msg_total_ > 0 || this->msg_eof_)
      mr["entries"] = this->msg_total_;
  }
  // The weather card (weather.h): the town as typed and the switch; wx is
  // left out until a town is set. place is "" until the lookup finds one
  // (with lookup 200 and no place, Open-Meteo knows no such town); lookup
  // and read are the last HTTP statuses (0 no answer, -1 none yet or
  // waiting); read_s the seconds since the last good forecast read, and the
  // forecast itself, left out before the first. wait_s, while a failed read
  // or lookup waits to try again, is how long until it does; held says a
  // game the panel follows is live, so the read waits for it to end. src is
  // whose days it shows, "nws" (the National Weather Service, nws.h),
  // "open-meteo", or "pirate" or "tomorrow" (the owner's own, weather_own.h); nws, for a
  // town in the US once it was asked, is the Weather Service's last HTTP
  // status, and own the owner's source's, so a fallback says why.
  doc["town"] = (const char *) this->wx_.town;
  if (this->town_guessed_())
    doc["townguess"] = 1;  // from the internet address: the device page asks if it's right
  doc["wxon"] = this->weather_on();
  // The Weather page (weather_page.h) is up on a lit screen, so the forecast
  // is read for it with the card off too.
  doc["wxpage"] = this->wxp_on_;
  doc["wxunit"] = this->wx_.unit;
  doc["wxline"] = this->wx_page_.line;
  doc["wxlook"] = ::espn::wx_look_from_stored(this->wx_page_.look);
  doc["wxsrc"] = this->wx_own_.saved.src;
  doc["wxkey_set"] = this->wx_own_.saved.has_key();  // never the key itself
  doc["clklook"] = this->clock_look();
  doc["clkdate"] = this->wake_.clock_nodate == 0;
  doc["clkwx"] = this->wake_.clock_wx != 0;
  // Every leaderboard sport's leagues, "golf:pga,lpga", and the leagues the
  // page and the apps draw as chips. lbleagues has its own key so the backup
  // never copies the list (settings_doc.h settings_from_state).
  char lb_text[::espn::kLeaderboardsText];
  ::espn::leaderboards_text(this->leaderboards_, lb_text);
  doc["leaderboards"] = (char *) lb_text;
  JsonArray lb = doc["lbleagues"].to<JsonArray>();
  for (const auto &info : ::espn::kLeagues) {
    if (!::espn::leaderboard_sport(info.sport))
      continue;
    JsonObject o = lb.add<JsonObject>();
    o["key"] = info.key;
    o["name"] = ::espn::leaderboard_name(info.league);
    o["sport"] = ::espn::kSportKeys[(int) info.sport];
  }
  const bool wx_f = this->wx_fahrenheit_();
  if (this->wx_.town[0] != '\0') {
    JsonObject wx = doc["wx"].to<JsonObject>();
    wx["place"] = (const char *) this->wx_.place;
    wx["lat"] = this->wx_.lat;
    wx["lon"] = this->wx_.lon;
    wx["lookup"] = this->wx_lookup_status_;
    wx["read"] = this->wx_status_;
    if (this->wx_fail_ms_ != 0)
      wx["wait_s"] = this->wx_wait_s_();
    // The same three for the forecast ("weather" or "offline"), while there is none to show.
    const ::espn::Trouble wx_trouble = this->wx_trouble_();
    if (wx_trouble != ::espn::Trouble::NONE) {
      JsonObject wt = wx["trouble"].to<JsonObject>();
      put_trouble(wt, wx_trouble, this->net_.net(), this->wx_wait_s_());
    }
    if (this->weather_on() && this->wx_live_held_())
      wx["held"] = true;
    if (this->nws_here_() && this->nws_.status != -1)
      wx["nws"] = this->nws_.status;
    if (this->wx_own_.saved.has_key() && this->wx_own_.reads.status != -1)
      wx["own"] = this->wx_own_.reads.status;
    if (this->wx_forecast_.valid) {
      const ::espn::WxForecast f = this->wx_now_();
      wx["read_s"] = (millis() - this->wx_read_ms_) / 1000;
      wx["unit"] = wx_f ? "F" : "C";
      wx["temp"] = ::espn::wx_deg(f.t10, wx_f);
      wx["hi"] = ::espn::wx_deg(f.today.hi10, wx_f);
      wx["lo"] = ::espn::wx_deg(f.today.lo10, wx_f);
      wx["code"] = f.code;
      wx["cond"] = ::espn::wx_words(f.code, true);
      wx["night"] = f.night;
      wx["src"] = f.own != 0 ? ::espn::wx_src_key(f.own) : f.nws ? "nws" : "open-meteo";
      JsonArray days = wx["days"].to<JsonArray>();
      for (const auto &n : f.next) {
        JsonObject d = days.add<JsonObject>();
        d["d"] = ::espn::weekday_text(n.wday);
        d["hi"] = ::espn::wx_deg(n.hi10, wx_f);
        d["lo"] = ::espn::wx_deg(n.lo10, wx_f);
        d["code"] = n.code;
      }
    }
  }
  // The next game's forecast on the board (weather.h), before the start:
  // src "espn" for the event's own, or "nws" (a venue in the US) or
  // "open-meteo" for the panel's at the venue's place with read, the last read's HTTP status (0 no answer, -1
  // none yet). temp and cond once there is one, in unit.
  {
    const GameSnapshot &g = this->game_;
    const bool espn_has = g.weather_f != ::espn::kNoWeatherF;
    const ::espn::WxKicks::Slot *slot = g.valid ? this->kick_slot_(g) : nullptr;
    if (g.valid && g.state == GameState::PRE && (espn_has || slot != nullptr)) {
      JsonObject k = doc["kick"].to<JsonObject>();
      k["src"] = espn_has ? "espn" : slot->hour.nws ? "nws" : "open-meteo";
      k["unit"] = wx_f ? "F" : "C";
      if (espn_has) {
        k["temp"] = ::espn::wx_deg(g.weather_f * 10, wx_f);
        k["cond"] = ::espn::espn_wx_words(g.weather);
      } else {
        k["place"] = g.venue_place;
        k["read"] = this->kick_status_;
        if (slot->hour.valid && millis() - slot->read_ms < ::espn::kWxKickStaleMs) {
          k["temp"] = ::espn::wx_deg(slot->hour.t10, wx_f);
          k["cond"] = ::espn::wx_words(slot->hour.code, true);
        }
      }
    }
  }
  // The Flights page (flights.h): its settings, the adsb.lol key only as
  // whether one is set, and fl, what the page is doing. on: it is up on a
  // lit screen, so it reads. src: where its planes come from now,
  // "receiver" or "adsblol". n: the planes it has from the last read (the
  // nearest 16), heard: all of them within the distance. read_s: seconds
  // since that read, -1 for none since the start. wait_s: what is left of
  // adsb.lol's wait after a failure. err: the last read's failure, "none",
  // "net" (no answer), "limit" (adsb.lol's limit) or "http". place: the
  // weather town it centers on, "" for none. radius: the distance as the
  // page says it. far: no plane within it, so the reads look farther out
  // (flempty 0). watch: not up, but reading for a rare plane to take the
  // panel (flrare 2). hold: why none may take it now (rare_hold_word), "none"
  // when one may or flrare isn't 2. iss_up: the Space Station's elevation from home in whole
  // degrees, -90 with no fresh position or fliss off; the page shows it
  // over 10. flempty: an empty sky's page, 0 looks farther out, 1 the
  // weather, 2 the clock. fliss: whether the Space Station shows. fllooks:
  // the looks that take turns; fllook, from before it, the one picked or 0.
  // flside: beside the radar, 0 one plane in full, 1 the closest planes.
  // flevery: minutes between reads of adsb.lol, 3 to 30; half that with a key.
  doc["flrad"] = this->fl_.rad;
  doc["flface"] = this->fl_.face;
  doc["fllook"] = this->fl_.look;
  {
    char looks[::espn::kFlLooksText];
    ::espn::fl_looks_text(this->fl_looks_.looks, looks, sizeof(looks));
    doc["fllooks"] = looks;
  }
  doc["flside"] = this->fl_looks_.side;
  doc["flrare"] = this->fl_.rare;
  doc["flkind"] = this->fl_.kind;
  doc["flempty"] = this->fl_.empty;
  doc["fliss"] = this->fl_.no_iss == 0;
  doc["flevery"] = ::espn::fl_every(this->fl_.every);
  doc["flrx"] = (const char *) this->fl_.rx;
  doc["flkey_set"] = this->fl_.key[0] != '\0';
  {
    const bool fresh = this->fl_read_ms_ != 0 && millis() - this->fl_read_ms_ < this->fl_stale_ms_();
    char radius[16];
    this->fl_radius_text_(radius, sizeof(radius));
    JsonObject fl = doc["fl"].to<JsonObject>();
    fl["on"] = this->fl_on_;
    fl["src"] = this->fl_receiver_() ? "receiver" : "adsblol";
    fl["n"] = fresh ? this->fl_data_.sky.n : 0;
    fl["heard"] = fresh ? this->fl_data_.sky.heard : 0;
    fl["read_s"] = this->fl_read_ms_ != 0 ? (int32_t) ((millis() - this->fl_read_ms_) / 1000) : -1;
    fl["wait_s"] = this->fl_wait_s_();
    fl["err"] = ::espn::fl_err_word(this->fl_err_);
    fl["place"] = (const char *) this->wx_.place;
    fl["radius"] = (const char *) radius;
    fl["far"] = this->fl_data_.far;
    fl["watch"] = this->fl_data_.watch;
    fl["hold"] = ::espn::rare_hold_word(this->fl_data_.hold);
    const ::espn::IssLook iss = this->fl_iss_now_(millis());
    fl["iss_up"] = (int) lroundf(iss.up_deg);
  }
  // The F1 page (racing.h): its settings, and f1, what the page is doing.
  // on: it is up on a lit screen, so it reads. gp: the race weekend ESPN
  // lists, "" before the first read. session: the session followed now
  // ("RACE", "QUALIFYING", "FP1"), "" between sessions. lap: the session's
  // lap, 0 for none. cars: the cars in its running order. read_s: seconds
  // since the last round that read, -1 for none. over: the session is over
  // and its result read (racing.h f1_over); the page shows it however old
  // read_s is. fails: failed reads in a row. scene: the scene on screen, "track", "ribbon", "battle", "driver", "fly",
  // or "" for the running order or a moment. drivers: the codes to pick the
  // one to follow from (f1_follow_codes), there before any read.
  {
    char scenes[40];
    ::espn::f1_scenes_text(this->f1_data_.prefs.scenes, scenes, sizeof(scenes));
    doc["f1scenes"] = (const char *) scenes;
    doc["f1moments"] = this->f1_data_.prefs.moments != 0;
    doc["f1driver"] = (const char *) this->f1_data_.prefs.driver;
    doc["f1look"] = this->f1_data_.prefs.look;
    const F1Data &d = this->f1_data_;
    const int s = this->f1_session_(d);
    JsonObject f1 = doc["f1"].to<JsonObject>();
    f1["on"] = this->f1_data_.on;
    f1["gp"] = d.week.valid ? (const char *) d.week.name : "";
    const bool followed = s >= 0 && d.race.comp == d.week.s[s].comp;
    f1["session"] = s >= 0 ? ::espn::f1_session_word(d.week.s[s]) : "";
    f1["lap"] = followed ? d.race.lap : 0;
    f1["cars"] = followed ? d.race.n : 0;
    f1["read_s"] = this->f1_data_.round_ok_ms != 0 ? (int32_t) ((millis() - this->f1_data_.round_ok_ms) / 1000) : -1;
    f1["over"] = ::espn::f1_over(d.week, s, d.race, d.round_ok_ms);
    f1["fails"] = std::max(this->f1_data_.fail.b.streak, this->f1_data_.week_fail.b.streak);
    f1["scene"] = d.dir.scene != ::espn::F1Scene::COUNT ? ::espn::f1_scene_key(d.dir.scene) : "";
    JsonArray drivers = f1["drivers"].to<JsonArray>();
    ::espn::f1_follow_codes(d.week, [&drivers](const char *code) { drivers.add(code); });
  }
#if RACING_BOARDS()
  for (const BoardData &d : this->boards_.of)
    this->board_state_(d, doc);
#endif
  // The UFC page (ufc.h): what the owner follows (ufc_settings.h), ufccards,
  // "main", "maincard", "all" or "off", and ufcfighters, "4285679:Israel
  // Adesanya,..."; and ufc, what the page is doing. on: it is up on a lit
  // screen, so it reads. card: the event ESPN lists, "" before the first
  // read or with none. bouts: its bouts. The bout on the board, all "" or 0
  // for none (with bouts over 0, the owner follows none of them): red and
  // blue, the fighters' names; state, "scheduled", "prefight", "walkout",
  // "intro", "live", "break", "end", "final" or "canceled"; round, the round
  // on or the one it ended in; clock, seconds left in the round now (when it
  // ended, for a final); title, a title fight; ahead, the bouts before it
  // once the card is under way. read_s: seconds since the last read that
  // worked, -1 for none. fails: failed reads in a row.
  {
    const UfcFeed &d = this->ufc_up_();
    doc["ufccards"] = ::espn::ufc_cards_key(this->ufc_.follow.cards);
    doc["ufcfighters"] = (const char *) this->ufc_.fighters;
#if LEAGUE_PFL()
    doc["pflcards"] = ::espn::ufc_cards_key(::espn::pfl_cards(this->ufc_.follow));  // PFL's Fight cards, the same words
#endif
    JsonObject u = doc["ufc"].to<JsonObject>();
    u["on"] = this->ufc_.on;
    u["card"] = d.card.valid ? (const char *) d.card.name : "";
    u["bouts"] = d.card.valid ? d.card.n : 0;
    const int pick = d.card.valid ? this->ufc_pick_() : -1;
    const ::espn::UfcBout *b = pick >= 0 ? &d.card.bout[pick] : nullptr;
    u["red"] = b != nullptr ? (const char *) b->red.name : "";
    u["blue"] = b != nullptr ? (const char *) b->blue.name : "";
    u["state"] = b != nullptr ? ::espn::ufc_state_key(b->state) : "";
    u["round"] = b != nullptr ? b->round : 0;
    u["clock"] = b != nullptr ? ::espn::ufc_clock_left(*b, d.ok_ms, millis()) : 0;
    u["title"] = b != nullptr && this->ufc_.info.bout == b->id && this->ufc_.info.title;
    u["ahead"] = b != nullptr ? ::espn::ufc_ahead(d.card, pick) : 0;
    u["read_s"] = d.ok_ms != 0 ? (int32_t) ((millis() - d.ok_ms) / 1000) : -1;
    u["fails"] = d.fail.b.streak;
  }
  // The golf page (golf_page.h): the scenes picked, "board,golfer", and
  // golfpage, what the page is doing. on: it is up on a lit screen, so its
  // tours are read. scene: the scene on screen, "board", "golfer", "course" or "holecam", ""
  // for a message (no scores yet, the event not started). look: the look the
  // leaderboard has on this screen, golflook's 1 or 2, also when that is 0.
  {
    char scenes[48];
    ::espn::golf_scenes_text(this->golf_page_.prefs.scenes, scenes, sizeof(scenes));
    doc["golfscenes"] = (const char *) scenes;
    doc["golflook"] = this->golf_page_.prefs.look;
    doc["golfmoments"] = this->golf_page_.prefs.moments_off == 0;
    JsonObject gp = doc["golfpage"].to<JsonObject>();
    gp["on"] = this->golf_page_.on;
    const ::espn::GolfScene sc = this->golf_page_.ps.scene;
    gp["scene"] = this->golf_page_.on && sc != ::espn::GolfScene::COUNT ? ::espn::golf_scene_key(sc) : "";
    gp["look"] = (int) this->golf_look_();
  }
  // The game events (ha_events.h): the webhook's address, "" for none, the
  // reminder's lead in minutes, whether flash took the two, and with an
  // address, how the posts went: the last one's HTTP status (0 for no
  // answer), the posts that got a 2xx, the events never posted, and whether
  // the last one had a task to post it (hook.h HookPosts).
  doc["hook"] = this->hook_url_;
  doc["pregame"] = this->pregame_min_;
  doc["hooksaved"] = this->hook_saved_;
  if (!this->hook_url_.empty() && this->hook_posts_.status >= 0) {
    JsonObject hr = doc["hookpost"].to<JsonObject>();
    hr["status"] = this->hook_posts_.status;
    hr["sent"] = this->hook_posts_.sent;
    hr["dropped"] = this->hook_posts_.dropped;
    hr["started"] = this->hook_posts_.started;
  }
  // The test events since boot, and whether Home Assistant was connected for
  // the last one. Left out until there is one.
  if (this->event_tests_ != 0) {
    JsonObject et = doc["eventtest"].to<JsonObject>();
    et["n"] = this->event_tests_;
    et["ha"] = this->event_test_ha_;
  }
  doc["misses"] = this->misses_;
  // The Wi-Fi wants a sign-in (captive.h); the page and the app say how to
  // get the panel onto a network that works.
  doc["captive"] = this->captive_;
  // Whose problem it is (trouble.h), left out while scores come through: s
  // is "offline" or "espn", head the headline and text the line under it, left out
  // until the internet has been checked.
  const ::espn::Trouble trouble = this->score_trouble_();
  if (trouble != ::espn::Trouble::NONE && (this->misses_ >= kMissesShown || !this->no_game_why_().empty())) {
    JsonObject t = doc["trouble"].to<JsonObject>();
    put_trouble(t, trouble, this->net_.net(), 0);
  }
  doc["espn_kb"] = (uint32_t) (this->espn_bytes() / 1000);
  doc["espn_reads"] = this->espn_requests();
  doc["stale_s"] = this->stale_seconds_();
  // The clock came from ESPN's Date header (to within a second or two) and no
  // time server has answered yet; left out once one has.
  if (this->clock_approx_)
    doc["clock_approx"] = true;
  doc["fallback"] = this->live_fallback_;
  doc["recap"] = this->recap_on_;
  // Favorites take over has the board on this favorite's game; left out otherwise.
  if (this->live_mode_() && this->live_fav_ >= 0 && this->live_fav_ < (int) this->fav_.size()) {
    JsonObject favlock = doc["favlock"].to<JsonObject>();
    put_team(favlock, (uint8_t) this->fav_[this->live_fav_].team->league, this->fav_[this->live_fav_].team->espn_id);
  }

  JsonObject game = doc["game"].to<JsonObject>();
  game["s"] = g.valid ? ::espn::state_name(g.state) : "NOT_FOUND";
  // The board's reason for being empty ("Waiting on ESPN"), so the page and
  // the app say what the panel says. Left out when the board has its default.
  std::string why = this->no_game_why_();
  if (!why.empty())
    game["why"] = why;
  const ::espn::Team *first = this->fallback_team_();
  uint8_t league = this->live_mode_() && this->schedule_.valid ? this->schedule_.league
                   : first != nullptr                         ? (uint8_t) first->league
                                                              : (uint8_t) League::NFL;
  if (this->favorites_mode_() && this->fav_shown_ >= 0)
    league = (uint8_t) this->fav_[this->fav_shown_].team->league;
  if (this->recap_on_ && this->recap_step_ < this->recap_cards_.size() &&
      (this->recap_cards_[this->recap_step_].kind == ::espn::RecapKind::FINAL ||
       this->recap_cards_[this->recap_step_].kind == ::espn::RecapKind::LATER))
    league = this->recap_days_[this->recap_cards_[this->recap_step_].day].league;
#ifdef GAMEDAY_DEMO
  if (this->demo_playing_())
    league = this->demo_league_();
#endif
  game["l"] = ::espn::league_key((League) league);
  game["ta"] = g.team_abbr;
  game["ti"] = g.team_id;
  game["ts"] = ::espn::board_team_score(g);
  game["oa"] = g.opp_abbr;
  game["oi"] = g.opp_id;
  game["os"] = ::espn::board_opp_score(g);
  game["tr"] = g.team_record;
  game["or"] = g.opp_record;
  game["p"] = g.possession;
  game["tt"] = g.team_timeouts;
  game["ot"] = g.opp_timeouts;
  game["rz"] = g.is_red_zone;
  game["tv"] = g.tv;
  game["venue"] = g.venue;
  game["gn"] = g.game_name;
  game["odds"] = g.odds;
  game["ou"] = g.over_under;
  game["detail"] = g.short_detail;
  game["done"] = g.completed;
  game["kick"] = g.kickoff_epoch;
  if (g.time_tbd)
    game["tbd"] = true;
  game["lp"] = g.last_play;
  game["dd"] = g.down_distance;
  if (f != nullptr) {
    game["c"] = f->clock_text;
    game["d"] = f->down_distance;
    game["k"] = f->kickoff;
    char color[8];
    snprintf(color, sizeof(color), "%06X", (unsigned) f->team_color);
    game["tc"] = color;
    snprintf(color, sizeof(color), "%06X", (unsigned) f->opponent_color);
    game["oc"] = color;
    doc["status"] = f->status_text;
    doc["clock"] = f->clock;
    doc["splash"] = f->splash_text;
    snprintf(color, sizeof(color), "%06X", (unsigned) f->splash_color);
    doc["splash_color"] = color;
  }
  game["id"] = g.event_id;
  // The panel holds this game's leaders (game_leaders.h), from its last
  // summary read at halftime or the final.
  const ::espn::LeadersBook::Entry *led = this->leaders_.find(g.event_id);
  game["leaders"] = led != nullptr && led->leaders.valid && led->leaders.any();
  if (g.sport != ::espn::Sport::FOOTBALL) {
    game["sport"] = (int) g.sport;
    if (f != nullptr) {
      game["sit"] = f->situation;
      game["outs"] = f->outs;
      game["bases"] = f->bases;
    }
  }
  JsonArray next = doc["next"].to<JsonArray>();
  if (this->favorites_mode_()) {
    // One row per favorite: its next game, or the one in progress.
    doc["shown"] = this->fav_shown_ >= 0 ? (int) this->fav_[this->fav_shown_].slot : 0;
    doc["locked"] = this->fav_locked_;
    for (const auto &e : this->fav_) {
      if (this->fav_off_(e))
        continue;  // a button-only team has a row only while its button is in use
      JsonObject o = next.add<JsonObject>();
      o["slot"] = e.slot;
      JsonObject t = o["t"].to<JsonObject>();
      put_team(t, (uint8_t) e.team->league, e.team->espn_id);
      if (!e.game.valid) {
        // Only a read that named no game means none is scheduled; before the
        // first answer the row has nothing to say yet.
        if (e.sched.valid && e.sched.event_id.empty())
          o["none"] = true;
        continue;
      }
      o["id"] = e.game.event_id;
      o["s"] = ::espn::state_name(e.game.state);
      o["kick"] = e.game.kickoff_epoch;
      if (e.game.time_tbd)
        o["tbd"] = true;
      o["oi"] = e.game.opp_id;
      o["oa"] = e.game.opp_abbr;
      o["ts"] = ::espn::board_team_score(e.game);
      o["os"] = ::espn::board_opp_score(e.game);
      o["tv"] = e.game.tv;
      o["detail"] = e.game.short_detail;
      o["done"] = e.game.completed;
    }
  }
  for (const auto &u : this->upcoming_) {
    JsonObject o = next.add<JsonObject>();
    o["id"] = u.event_id;
    o["kick"] = u.kickoff_epoch;
    if (u.time_tbd)
      o["tbd"] = true;
    o["oi"] = u.opp_id;
    o["oa"] = u.opp_abbr;
    o["on"] = u.opp_name;
    o["home"] = u.home;
    o["neutral"] = u.neutral;
    o["tv"] = u.tv;
  }
  PsString out;
  serializeJson(doc, out);
  std::lock_guard<std::mutex> lock(this->state_mutex_);
  this->state_json_ = std::move(out);
  this->sched_backup_ = sched_backup;
  this->live_backup_ = this->leagues_.live;
}

PsString GamedayComponent::current_state_json_(uint32_t *sched_backup) {
  std::lock_guard<std::mutex> lock(this->state_mutex_);
  if (sched_backup != nullptr)
    *sched_backup = this->sched_backup_;
  return this->state_json_;
}

void GamedayComponent::health_json_(PsString &out) {
  ::espn::Health h{};
  h.uptime_s = esp_timer_get_time() / 1000000;
  h.start = this->start_reason_;
  h.boots = boot_log.boots;
  h.fault = (::espn::Restart) boot_log.fault;
  h.fault_ago = ::espn::boot_log_fault_ago(boot_log, (int64_t) ::time(nullptr), h.uptime_s);
  h.heap_kb = heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024.0f;
  h.block_kb = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL) / 1024.0f;
  h.psram_kb = heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024.0f;
#ifdef USE_WIFI
  auto *w = wifi::global_wifi_component;
  h.wifi = w != nullptr && w->is_connected();
  if (h.wifi)
    h.rssi = w->wifi_rssi();
#endif
  const uint32_t at = this->espn_status_.shown_ms();
  h.espn_status = this->espn_status_.shown();
  h.espn_ago = at == 0 ? -1 : (int64_t) ((millis() - at) / 1000);
  const uint32_t silent = this->espn_status_.silent_ms();
  h.espn_out = silent == 0 ? 0 : (int64_t) ((millis() - silent) / 1000);
#ifdef ESPHOME_PROJECT_VERSION
  h.version = ESPHOME_PROJECT_VERSION;
#else
  h.version = "";
#endif
  h.built = (int64_t) App.get_build_time();
#if defined(GAMEDAY_BETA_CHANNEL)
  h.channel = this->follow_beta() ? "beta" : "stable";
#elif defined(USE_UPDATE)
  h.channel = "stable";
#else
  h.channel = "none";
#endif
  // Written straight into the reply: this runs on the web server task, whose
  // stack is small.
  static constexpr size_t HEALTH_MAX = 384, GUARD_MAX = 96;
  const size_t from = out.size();
  out.resize(from + HEALTH_MAX + GUARD_MAX);
  char *p = &out[from];
  int n = ::espn::health_json(p, HEALTH_MAX, h);
  if (n <= 0 || n >= (int) HEALTH_MAX) {
    out.resize(from);
    out += "{}";
    return;
  }
  // The heat and power keys go in over its closing brace (guard.h)
  int g = ::espn::guard_json_keys(p + n - 1, GUARD_MAX, this->heat_.last_c, this->heat_.hot,
                                  this->power_log_.brownouts, this->power_dipped_);
  out.resize(from + n - 1 + (g > 0 && g < (int) GUARD_MAX ? g : 0));
  out += '}';
}

// Every loop for the link going down or up, every WIFI_SAMPLE_INTERVAL for
// the signal.
void GamedayComponent::wifi_tick_() {
#ifdef USE_WIFI
  auto *w = wifi::global_wifi_component;
  if (w == nullptr)
    return;
  const bool up = w->is_connected();
  const uint32_t now_ms = millis();
  const bool sample = now_ms - this->wifi_sample_ms_ >= WIFI_SAMPLE_INTERVAL;
  if (up == this->wifi_up_ && !sample)
    return;
  const uint32_t now_s = (uint32_t) (esp_timer_get_time() / 1000000);
  std::lock_guard<std::mutex> lock(this->wifi_mutex_);
  if (up != this->wifi_up_) {
    this->wifi_up_ = up;
    // The page shows the signal as soon as the link is back, not at the next sample.
    this->wifi_rssi_ = up ? w->wifi_rssi() : 0;
    if (up) {
      this->wifi_hist_.up(now_s);
      this->wifi_reason_seen_ = wifi_reason_seq.load();
    } else {
      // A link lost with no disconnect event (the IP went) has no cause.
      const int reason = wifi_reason_seq.load() != this->wifi_reason_seen_ ? wifi_reason.load() : 0;
      const ::espn::WifiCause cause = ::espn::wifi_cause(reason);
      this->wifi_hist_.down(now_s, cause);
      ESP_LOGI(TAG, "Wi-Fi lost: %s (reason %d), %u drop(s) since start", ::espn::wifi_cause_key(cause), reason,
               (unsigned) this->wifi_hist_.total());
    }
  }
  if (sample) {
    this->wifi_sample_ms_ = now_ms;
    this->wifi_rssi_ = up ? w->wifi_rssi() : 0;
    this->wifi_hist_.sample(now_s, up, this->wifi_rssi_);
  }
#endif
}

void GamedayComponent::ages_json_(PsString &out) const {
  // On the web server task, while the main loop can record a read. Each time
  // is copied once, and before the clock is read: one recorded after the
  // clock would be ahead of it, and its age would wrap to 4,294,967 s.
  const uint32_t wx_ms = this->wx_read_ms_;
  const uint32_t fl_ms = this->fl_read_ms_;
  const uint32_t f1_ms = this->f1_data_.round_ok_ms;
  const uint32_t ufc_ms = this->ufc_up_().ok_ms;
#if RACING_BOARDS()
  uint32_t board_ms[::espn::kBoards], moved_ms[::espn::kBoards];
  for (uint8_t i = 0; i < ::espn::kBoards; i++) {
    board_ms[i] = this->boards_.of[i].round_ok_ms;
    moved_ms[i] = this->boards_.of[i].since_ms;
  }
#endif
  const uint32_t now = millis();
#if RACING_BOARDS()
  char buf[152 + 64 * ::espn::kBoards];  // ages_json's widest is 144 characters, board_ages_add's 59 more a board
#else
  char buf[152];
#endif
  ::espn::ages_json(buf, sizeof(buf), ::espn::read_age_s(wx_ms, now), this->wx_wait_s_(),
                    ::espn::read_age_s(fl_ms, now), this->fl_wait_s_(), ::espn::read_age_s(f1_ms, now),
                    ::espn::read_age_s(ufc_ms, now));
#if RACING_BOARDS()
  for (uint8_t i = 0; i < ::espn::kBoards; i++)
    ::espn::board_ages_add(buf, sizeof(buf), ::espn::kBoardSeries[i]->key, ::espn::read_age_s(board_ms[i], now),
                           ::espn::read_age_s(moved_ms[i], now));
#endif
  out += buf;
}

void GamedayComponent::wifi_json_(PsString &out) {
  const uint32_t now_s = (uint32_t) (esp_timer_get_time() / 1000000);
  std::lock_guard<std::mutex> lock(this->wifi_mutex_);
  this->wifi_hist_.json(out, now_s, this->wifi_up_, this->wifi_rssi_);
}

// ---- banner and message card (message.h) -------------------------------------

// Each line through panel_text() on its own, which would make the line breaks
// spaces.
static std::string board_lines(const std::string &text) {
  std::string out;
  size_t p = 0;
  while (p <= text.size()) {
    size_t nl = text.find('\n', p);
    if (nl == std::string::npos)
      nl = text.size();
    if (!out.empty())
      out += '\n';
    out += panel_text(text.substr(p, nl - p));
    p = nl + 1;
  }
  return out;
}

void GamedayComponent::say(const std::string &text, int secs, uint8_t mark) {
  this->say_text_ = board_lines(::espn::message_clean(text, ::espn::kMsgTextMax, true));
  this->say_secs_ = ::espn::clamp_say_secs(secs);
  this->say_roll_ms_ = 0;  // the page says how long it rolls when it goes up
  this->say_mark_ = mark;
  this->say_ms_ = millis();
  this->say_on_ = !this->say_text_.empty();
  if (this->say_text_.empty())
    ESP_LOGI(TAG, "Banner down");
  else
    ESP_LOGI(TAG, "Banner for %ds: %s", this->say_secs_, this->say_text_.c_str());
  this->fire_action_("say");  // firmware/pages/message.yaml
}

void GamedayComponent::load_msg_() {
  this->msg_pref_ = global_preferences->make_preference<PrefsMsg>(fnv1_hash("gameday_msg_v1"));
  PrefsMsg p{};
  if (!this->msg_pref_.load(&p))
    return;  // nothing set: no card
  p.text[sizeof(p.text) - 1] = '\0';
  p.url[sizeof(p.url) - 1] = '\0';
  // Saved before the message was cleaned of bytes that aren't UTF-8.
  this->msg_text_ = ::espn::message_clean(p.text, ::espn::kMsgTextMax, true);
  this->msg_url_ = ::espn::msg_url_ok(p.url) ? p.url : "";
  this->msg_every_ = (uint8_t) ::espn::clamp_msg_every(p.every);
  this->msg_reset_();
}

void GamedayComponent::load_nick_() {
  this->nick_pref_ = global_preferences->make_preference<PrefsNick>(fnv1_hash("gameday_nick_v1"));
  PrefsNick p{};
  if (!this->nick_pref_.load(&p))
    return;  // never named
  p.text[sizeof(p.text) - 1] = '\0';
  this->nick_ = ::espn::message_clean(::espn::utf8_only(p.text), ::espn::kNickMax, false);
}

void GamedayComponent::set_nick_(const std::string &nick) {
  if (nick == this->nick_)
    return;
  this->nick_ = nick;
  PrefsNick p{};
  strncpy(p.text, nick.c_str(), sizeof(p.text) - 1);
  this->nick_pref_.save(&p);
  this->sync_prefs_();
  ESP_LOGI(TAG, "Nickname: %s", nick.empty() ? "(none)" : nick.c_str());
  this->rebuild_state_(&this->last_fields_);
}

// Any of the three; a null pointer or a negative every leaves that one as it is.
void GamedayComponent::set_msg_(const std::string *text, const std::string *url, int every) {
  bool reset = false;
  if (text != nullptr && *text != this->msg_text_) {
    this->msg_text_ = *text;
    reset = true;
  }
  if (url != nullptr && *url != this->msg_url_) {
    this->msg_url_ = *url;
    reset = true;
  }
  if (every >= 0 && every != this->msg_every_) {
    this->msg_every_ = (uint8_t) every;
    reset = true;
  }
  if (!reset)
    return;
  PrefsMsg p{};
  strncpy(p.text, this->msg_text_.c_str(), sizeof(p.text) - 1);
  strncpy(p.url, this->msg_url_.c_str(), sizeof(p.url) - 1);
  p.every = this->msg_every_;
  this->msg_pref_.save(&p);
  this->sync_prefs_();
  // A list address can carry a sharing key, so the log only says one is set.
  ESP_LOGI(TAG, "Message card: %s, every %u min", !this->msg_url_.empty() ? "a list address"
                                                  : !this->msg_text_.empty() ? "own text" : "off",
           (unsigned) this->msg_every_);
  this->msg_reset_();
  this->rebuild_state_(&this->last_fields_);
}

// The list starts over from the top, and the card comes up at the next
// chance between games rather than after a full wait.
void GamedayComponent::msg_reset_() {
  this->msg_list_.clear();
  this->msg_list_.shrink_to_fit();
  this->msg_from_ = 0;
  this->msg_n_ = 0;
  this->msg_eof_ = false;
  this->msg_list_ms_ = 0;
  this->msg_pos_ = 0;
  this->msg_read_due_ = false;
  this->msg_fail_ms_ = 0;
  this->msg_status_ = -1;
  this->msg_web_page_ = false;
  this->msg_total_ = 0;
  if (this->msg_src_().empty() && !this->msg_text_.empty()) {
    // The saved text is the whole list.
    this->msg_list_.assign(this->msg_text_.data(), this->msg_text_.size());
    this->msg_n_ = ::espn::msg_count(this->msg_list_);
    this->msg_eof_ = true;
    this->msg_total_ = this->msg_n_;
  }
  if (this->msg_shown_)
    this->msg_show_("");
  this->msg_since_ms_ = millis() - (uint32_t) this->msg_every_ * 60u * 1000u;
}

void GamedayComponent::msg_show_(const std::string &page) {
  if (page == this->msg_card_) {
    // The same page again (a one-page list holding the board): leave it be,
    // so a page that rolls isn't sent back to its top.
    this->msg_since_ms_ = millis();
    return;
  }
  this->msg_card_ = page;
  this->msg_shown_ = !page.empty();
  this->msg_since_ms_ = millis();
  if (!page.empty())
    this->msg_roll_ms_ = 0;  // the page says how long it rolls when it goes up
  this->fire_action_("msg");  // gd_msg_card in firmware/pages/gameday-live.yaml
}

// Not over a live game, the demo, a splash, a final's ten seconds (fifteen with
// another favorite's game next), the panel's trouble line or the Game Day card.
bool GamedayComponent::card_between_(uint32_t now, bool over_fx) const {
  return !this->gdcard_shown_ && this->board_between_(now, over_fx);
}

bool GamedayComponent::board_between_(uint32_t now, bool over_fx) const {
  // Nobody sees a card on a dark screen or under another page.
  const ::espn::CardTurns turns =
      ::espn::card_turns(this->showing_, this->sport_page_(), this->fx_has_screen_(), this->keep_up());
  if (this->standby_ || turns == ::espn::CardTurns::NONE || (turns == ::espn::CardTurns::OVER_EFFECT && !over_fx))
    return false;
  const bool trouble = ::espn::msg_trouble(this->misses_, this->captive_,
                                           ::espn::clock_late(this->clock_set_(), this->since_join_ms_()));
  return !this->demo_playing_() && this->last_fields_.game_state != "IN" && !trouble && !this->sport_.wins.on &&
         !this->sport_.wins.plain_up() && !this->fav_final_then_game_() &&
         (this->splash_ms_ == 0 || now - this->splash_ms_ >= this->splash_hold_ms_);
}

bool GamedayComponent::msg_covers_() const {
  return this->card_on(::espn::Card::MESSAGE) && this->card_ok_(::espn::Card::MESSAGE) &&
         ::espn::msg_covers(this->msg_every_, this->msg_from_, this->msg_n_, this->msg_fail_ms_ != 0);
}

void GamedayComponent::msg_tick_() {
  const uint32_t now = millis();
  if (now - this->msg_tick_ms_ < 250)
    return;
  this->msg_tick_ms_ = now;
  const bool on = this->card_on(::espn::Card::MESSAGE) && this->card_ok_(::espn::Card::MESSAGE);
  // A sport or Keep score came up over a card that keeps the effect between games down.
  // Hiding the card would bring the effect back, and that the card again, so
  // it stays, on the same entries, and has its full time after.
  if (on && this->msg_holds_() && this->fx_has_screen_() &&
      (this->sport_page_() != ::espn::SportUp::NONE || this->keep_up())) {
    this->msg_since_ms_ = now;
    return;
  }
  // A list to put in place of After the game's page, read while the page is up
  if (on && (this->wake_fl_ || this->wake_wxp_ || this->wake_smart_) && !this->msg_src_().empty() &&
      !this->msg_read_due_ && !(this->busy_ && this->job_.need_msg) &&
      ::espn::msg_read_behind(this->msg_every_, this->msg_covers_(),
                              this->msg_fail_ms_ == 0 ? UINT32_MAX : now - this->msg_fail_ms_,
                              this->msg_list_ms_ == 0 ? UINT32_MAX : now - this->msg_list_ms_)) {
    this->msg_read_due_ = true;
    this->msg_read_from_ = 0;
  }
  // Nor over the news, Top 25, picture or season card: the message waits for them to come down.
  const bool between = this->card_between_(now, true) && !this->news_shown_ &&
                       now - this->news_since_ms_ >= ::espn::kMsgPageMs && !this->list_card_up_() &&
                       !this->pic_shown_ && now - this->pic_since_ms_ >= ::espn::kMsgPageMs && !this->season_shown_;
  const uint32_t page_ms = std::max(::espn::kMsgPageMs, this->msg_roll_ms_);
  ::espn::MsgTurn turn =
      ::espn::msg_turn(on, between, this->msg_shown_, now - this->msg_since_ms_, this->msg_every_, page_ms);
  if (turn == ::espn::MsgTurn::NONE)
    return;
  if (turn == ::espn::MsgTurn::HIDE) {
    this->msg_show_("");
    return;
  }
  const uint32_t per = ::espn::kMsgPageLines;
  const bool url = !this->msg_src_().empty();
  const bool may_read = url && (this->msg_fail_ms_ == 0 || now - this->msg_fail_ms_ >= ::espn::kMsgRetryMs);
  const bool stale = may_read && this->msg_list_ms_ != 0 && now - this->msg_list_ms_ >= ::espn::kMsgRefreshMs;
  ::espn::MsgPage page =
      ::espn::msg_next_page(this->msg_pos_, this->msg_from_, this->msg_n_, this->msg_eof_, stale, per);
  if (page.read) {
    // The card waits for the read; a page already up stays until it lands.
    if (may_read && !(this->busy_ && this->job_.need_msg)) {
      this->msg_read_due_ = true;
      this->msg_read_from_ = page.next;
    } else if (!may_read && this->msg_shown_ && !this->msg_covers_()) {
      this->msg_show_("");  // the last read failed: nothing new until the retry
    }  // over After the game's page the entries up stay until then, not an empty board
    return;
  }
  if (page.count == 0) {
    if (this->msg_shown_)
      this->msg_show_("");
    return;
  }
  this->msg_pos_ = page.next;
  const std::string entries = ::espn::msg_entries(this->msg_list_, page.first - this->msg_from_, page.count);
  this->msg_show_(board_lines(entries));
}

// ---- the Game Day card (gameday_card.h) -----------------------------------------

// Its turn every kGamedayCardEveryMin, between games with no other card up
// (nor 10 s after the message, news or picture card), for one page.
void GamedayComponent::gdcard_tick_() {
  const uint32_t now = millis();
  if (now - this->gdcard_tick_ms_ < 250)
    return;
  this->gdcard_tick_ms_ = now;
  const bool between = this->board_between_(now) && !this->msg_shown_ &&
                       now - this->msg_since_ms_ >= ::espn::kMsgPageMs && !this->news_shown_ &&
                       now - this->news_since_ms_ >= ::espn::kMsgPageMs && !this->list_card_up_() &&
                       !this->pic_shown_ && now - this->pic_since_ms_ >= ::espn::kMsgPageMs && !this->season_shown_;
  ::espn::MsgTurn turn = ::espn::msg_turn(this->card_on(::espn::Card::GAMEDAY), between, this->gdcard_shown_,
                                          now - this->gdcard_since_ms_, ::espn::kGamedayCardEveryMin,
                                          ::espn::kMsgPageMs);
  if (turn == ::espn::MsgTurn::NONE)
    return;
  this->gdcard_show_(turn == ::espn::MsgTurn::SHOW);
}

void GamedayComponent::gdcard_show_(bool up) {
  if (up == this->gdcard_shown_)
    return;
  if (!up)
    this->gdcard_wording_ = (this->gdcard_wording_ + 1) % ::espn::kGamedayCardWordings;
  this->gdcard_shown_ = up;
  this->gdcard_since_ms_ = millis();
  if (up)
    ESP_LOGI(TAG, "Game Day card: wording %d", this->gdcard_wording_ + 1);
  this->fire_action_("gameday_card");  // gd_gameday_card in firmware/pages/gameday-live.yaml
}

void GamedayComponent::start_msg_job_() {
  this->msg_read_due_ = false;
  ::espn::reset_in_place(this->job_);
  this->job_.generation = this->generation_;
  this->job_.need_msg = true;
  this->job_.msg_url = this->msg_src_();
  this->job_.msg_from = this->msg_read_from_;
  this->start_worker_();
}

// Worker task. Keeps entries [msg_from, msg_from + kMsgChunkLines) and stops
// reading as soon as it has them.
void GamedayComponent::run_msg_job_() {
  Job &j = this->job_;
  std::vector<http_request::Header> headers = {{"User-Agent", USER_AGENT}, {"Accept", "text/plain"}};
  auto container = this->http_->get(j.msg_url, headers, {"content-type"});
  if (container == nullptr) {
    ESP_LOGW(TAG, "Message list: no answer from the list address");
    return;
  }
  j.msg_status = container->status_code;
  if (container->status_code != 200) {
    ESP_LOGW(TAG, "Message list: HTTP %d from the list address", container->status_code);
    container->end();
    return;
  }
  const std::string type = container->get_response_header("content-type");
  auto read = [&](auto &reader) {
    uint8_t buf[512];
    bool more = true;
    bool complete = false;
    // A server that trickles its file out is cut off well inside the loop's
    // WORKER_DEADLINE, so this task is never written off: MSG_READ_LIMIT or
    // the job's own limit, whichever ends first, and the slot's abort.
    ::espn::ReadPace pace(millis());
    this->bound_read_(pace);
    pace.tighten_limit(millis(), MSG_READ_LIMIT);
    while (more && reader.bytes() < ::espn::kMsgReadMaxBytes) {
      const size_t ask = pace.ask(millis(), sizeof(buf));
      if (ask == 0)
        break;
      int n = container->read(buf, ask);
      pace.got(n, millis());
      if (n <= 0) {
        complete = n == 0 && container->is_read_complete();
        break;
      }
      more = reader.feed((const char *) buf, (size_t) n);
    }
    container->end();
    if (::espn::msg_web_page(type, reader.head())) {
      ESP_LOGW(TAG, "Message list: the list address opens a web page, not a text file");
      j.msg_status = 0;
      j.msg_page = true;
      return;
    }
    // A file longer than the read allows ends there: the next page is the top.
    if (more && (complete || reader.bytes() >= ::espn::kMsgReadMaxBytes))
      reader.finish();
    else if (more && reader.kept() == 0)
      return;  // cut off with nothing to show: a failed read
    j.msg_ok = true;
    j.msg_eof = reader.eof();
    j.msg_n = reader.kept();
    j.msg_seen = reader.seen();
    j.msg_list = std::move(reader.list());
  };
  ::espn::MsgReader<PsString> reader(j.msg_from, ::espn::kMsgChunkLines);
  read(reader);
}

void GamedayComponent::apply_msg_job_() {
  Job &j = this->job_;
  if (j.msg_url != this->msg_src_())
    return;  // the address changed meanwhile; msg_reset_ has started over
  const uint32_t now = millis();
  this->msg_status_ = j.msg_status;
  this->msg_web_page_ = j.msg_page;
  if (!j.msg_ok) {
    this->msg_fail_ms_ = now == 0 ? 1 : now;
    // Show what is on hand again until the retry.
    this->msg_pos_ = this->msg_from_;
    this->rebuild_state_(&this->last_fields_);
    return;
  }
  this->msg_fail_ms_ = 0;
  this->msg_list_ = std::move(j.msg_list);
  this->msg_from_ = j.msg_from;
  this->msg_n_ = j.msg_n;
  this->msg_eof_ = j.msg_eof;
  this->msg_list_ms_ = now == 0 ? 1 : now;
  this->msg_pos_ = j.msg_from;
  if (j.msg_eof)
    this->msg_total_ = j.msg_seen;
  ESP_LOGI(TAG, "Message list: entries %u to %u%s", (unsigned) j.msg_from + 1, (unsigned) (j.msg_from + j.msg_n),
           j.msg_eof ? ", the end of the file" : "");
  this->rebuild_state_(&this->last_fields_);
}


// ---- The Top 25 card (rankings.h) -------------------------------------------

// A college team among the favorites, or Live games reading a college
// league. A panel with nothing picked yet follows every league, which isn't
// following college, so it gets no card; so does Live games with no league
// picked and no favorites, which reads the same leagues (every_league_).
// Bits, not scan_leagues_()'s lists: the card asks every 250 ms.
uint8_t GamedayComponent::top25_slots_() const {
  if (this->every_league_())
    return 0;
  // The leagues live_leagues_() lists, less the ones it takes from the
  // favorites: those count here in any mode.
  const int held = this->held_league_();
  const ::espn::LeagueMask sport = this->sport_list_();
  const ::espn::LeagueMask live = held >= 0 ? ::espn::league_bit((uint8_t) held) : sport != 0 ? sport : this->leagues_.live;
  const ::espn::LeagueMask leagues = this->fav_league_bits_() | ::espn::scan_league_bits(this->effective_mode_(), live);
  uint8_t slots = 0;
  for (uint8_t s = 0; s < 2; s++)
    if (leagues & ::espn::league_bit(::espn::top25_slot_league(s)))
      slots |= (uint8_t) (1u << s);
  return slots;
}

void GamedayComponent::top25_hide_() {
  if (!this->top25_shown_)
    return;
  this->top25_shown_ = false;
  this->top25_head_.clear();
  for (int c = 0; c < 2; c++) {
    this->top25_col_[c].clear();
    this->top25_rank_[c].clear();
  }
  this->top25_since_ms_ = ::espn::ms_stamp(millis());  // 0 is never (top25_tick_)
  this->fire_action_("top25");  // gd_top25_card in firmware/pages/gameday-live.yaml
}

void GamedayComponent::top25_show_() {
  const League l = ::espn::top25_slot_league(this->top25_slot_);
  const ::espn::Poll &p = this->top25_[this->top25_slot_];
  this->top25_shown_ = true;
  this->top25_head_ = ::espn::top25_header(l, p);
  for (uint32_t c = 0; c < 2; c++) {
    const bool used = c < this->top25_cols_;
    this->top25_col_[c] = used ? ::espn::top25_column(l, p, this->top25_page_, this->top25_cols_, c) : std::string();
    this->top25_rank_[c] = used ? ::espn::top25_ranks(p, this->top25_page_, this->top25_cols_, c) : std::string();
  }
  this->top25_since_ms_ = ::espn::ms_stamp(millis());  // 0 is never (top25_tick_)
  this->fire_action_("top25");
}

void GamedayComponent::top25_tick_() {
  const uint32_t now = millis();
  if (now - this->top25_tick_ms_ < 250)
    return;
  this->top25_tick_ms_ = now;
  // Between games only, as the message card (msg_tick_), and not over it,
  // the news card, the picture card or the season card.
  const bool between = this->top25_on() && this->clock_set_() && this->card_between_(now) && !this->msg_shown_ &&
                       !this->news_shown_ && !this->pic_shown_ && !this->season_shown_ && !this->golf_shown_() &&
                       !this->champ_shown_();
  const uint8_t slots = between ? this->top25_slots_() : 0;
  if (slots == 0) {
    this->top25_hide_();
    return;
  }
  // A poll the panel follows that has never been read, or not for a day.
  if (!this->top25_read_due_ && !(this->busy_ && this->job_.need_top25)) {
    for (uint8_t s = 0; s < 2; s++) {
      if (!(slots & (1u << s)))
        continue;
      const bool may_read = this->top25_fail_ms_[s] == 0 || now - this->top25_fail_ms_[s] >= ::espn::kTop25RetryMs;
      if (may_read && (this->top25_read_ms_[s] == 0 || now - this->top25_read_ms_[s] >= ::espn::kTop25ReadMs)) {
        this->top25_read_due_ = true;
        this->top25_read_slot_ = s;
        break;
      }
    }
  }
  const int64_t epoch = (int64_t) this->time_->now().timestamp;
  if (this->top25_shown_) {
    if (now - this->top25_since_ms_ < ::espn::kTop25PageMs)
      return;
    if (this->top25_page_ + 1 < this->top25_pages_ && (slots & (1u << this->top25_slot_)) &&
        ::espn::top25_fresh(this->top25_[this->top25_slot_], epoch)) {
      this->top25_page_++;
      this->top25_show_();
    } else {
      this->top25_hide_();
    }
    return;
  }
  // The first turn comes a minute after the card could first take one.
  if (this->top25_since_ms_ == 0)
    this->top25_since_ms_ = (now - ::espn::kTop25EveryMs + 60u * 1000u) | 1u;
  if (now - this->top25_since_ms_ < ::espn::kTop25EveryMs)
    return;
  uint8_t ready = 0;
  for (uint8_t s = 0; s < 2; s++)
    if ((slots & (1u << s)) && ::espn::top25_fresh(this->top25_[s], epoch))
      ready |= (uint8_t) (1u << s);
  const int next = ::espn::top25_next(ready, this->top25_slot_);
  if (next < 0)
    return;
  this->top25_slot_ = next;
  this->top25_page_ = 0;
  this->top25_pages_ = ::espn::top25_pages(this->top25_[next], this->top25_cols_);
  ESP_LOGI(TAG, "Top 25: a turn, %s, %u pages",
           ::espn::top25_header(::espn::top25_slot_league(next), this->top25_[next]).c_str(),
           (unsigned) this->top25_pages_);
  this->top25_show_();
}

void GamedayComponent::start_top25_job_() {
  this->top25_read_due_ = false;
  ::espn::reset_in_place(this->job_);
  this->job_.generation = this->generation_;
  this->job_.need_top25 = true;
  this->job_.top25_slot = this->top25_read_slot_;
  this->start_worker_();
}

// Worker task. About 28 KB, streamed through the parse's filter.
void GamedayComponent::run_top25_job_() {
  Job &j = this->job_;
  EspnFetch fetch;
  auto container = this->open_(::espn::rankings_url(::espn::top25_slot_league(j.top25_slot)), &fetch);
  if (container == nullptr)
    return;
  ContainerReader reader(container, this->espn_bytes_, nullptr, &fetch);
  this->bound_read_(reader.pace());
  j.top25_ok = ::espn::parse_rankings(reader.source(), j.top25_poll);
  container->end();
  j.top25_bytes = (uint32_t) reader.total();
  if (!j.top25_ok)
    ESP_LOGW(TAG, "Top 25: parse failed after %u bytes", (unsigned) reader.total());
}

void GamedayComponent::apply_top25_job_() {
  Job &j = this->job_;
  const uint8_t s = j.top25_slot;
  const uint32_t now = millis() == 0 ? 1 : millis();
  if (!j.top25_ok) {
    this->top25_fail_ms_[s] = now;  // kTop25RetryMs is longer than any Retry-After ESPN has sent
    return;
  }
  this->top25_fail_ms_[s] = 0;
  this->top25_read_ms_[s] = now;
  // A turn on the old poll ends here; the next turn shows the new one.
  if (this->top25_shown_ && this->top25_slot_ == (int) s)
    this->top25_hide_();
  this->top25_[s] = std::move(j.top25_poll);
  ESP_LOGI(TAG, "Top 25: %s, %u teams (%u bytes)",
           ::espn::top25_header(::espn::top25_slot_league(s), this->top25_[s]).c_str(),
           (unsigned) this->top25_[s].rows.size(), (unsigned) j.top25_bytes);
}

// ---- Other games' scores on the ticker (score_strip.h) ------------------------

void GamedayComponent::set_ticker_scores(bool on) {
  if (on == this->ticker_scores())
    return;
  if (!on) {
    // Off: the lists go, unless games at once are picked from them, and the
    // next time it's on every league reads afresh.
    if (this->games_at_once() == 1) {
      ::espn::reset_in_place(this->strip_.games);
      this->strip_.reads = {};
    }
    this->strip_.turn = 0;
  }
  ESP_LOGI(TAG, "Ticker: other games' scores %s", on ? "on" : "off");
  this->set_ticker8_(TICK8_SCORES, on);
  this->ticker_put_();
}

// The board's league, then each favorite's (strip_add_league). None while Live
// games switches too fast for a day read to fit (strip_has_gap): the ticker
// then runs only the board's own line, not scores nothing reads again.
size_t GamedayComponent::strip_leagues_(uint8_t out[::espn::kStripKept]) const {
  if (this->live_mode_() && !this->live_fallback_) {
    const bool on_fav = this->take_over_() && this->live_fav_ >= 0;
    const bool held = on_fav && this->prefs4_.collide == 0;
    if (!::espn::strip_has_gap(::espn::rotate_on_timer(held, on_fav, this->best_game()), this->rotate_s()))
      return 0;
  }
  size_t n = 0;
  ::espn::strip_add_league((uint8_t) this->board_league_(), out, n);
  for (uint8_t i = 0; i < FAV_MAX; i++)
    if (this->fav_counts_(i))
      ::espn::strip_add_league(this->fav_league_(i), out, n);
  return n;
}

int GamedayComponent::strip_due_() const {
  // Two or four games at once are picked from these days too, also while the
  // board has no game of its own. In Live games they come from its own look
  // at the leagues.
  const bool games = this->games_spots_() > 1 && !this->live_mode_() && !this->standby_ && this->power_on_ &&
                     this->showing_now_() == ::espn::Showing::BOARD;
  if (!this->clock_set_() || (!(this->ticker_scores() && this->strip_.board) && !games))
    return -1;
  uint8_t lg[::espn::kStripKept];
  const size_t n = this->strip_leagues_(lg);
  return ::espn::strip_due(this->strip_.reads, lg, n, this->strip_.games, millis(),
                           (int64_t) this->time_->timestamp_now());
}

void GamedayComponent::start_strip_job_(uint8_t league) {
  ::espn::reset_in_place(this->job_);
  this->job_.generation = this->generation_;
  this->job_.need_strip = true;
  this->job_.strip_league = league;
  this->strip_cut_switch_ = false;
  this->start_worker_();
}

// Worker task. A league's whole day: 227 KB for an NFL Sunday, about 750 KB
// for a college football Saturday, streamed through the parse's filter. The
// main loop stops it if the board's own read comes due first. It reads on
// the task's kept connection, the one the board's game reads use: a read
// beside it would close it (open_), and the next game read would connect
// again. A read stopped partway closes it anyway (EspnConn::Reply::end).
void GamedayComponent::run_strip_job_() {
  Job &j = this->job_;
  const uint32_t t0 = millis();
  EspnFetch fetch;
  auto container = this->open_(::espn::scan_url((League) j.strip_league, (int64_t) this->time_->timestamp_now()),
                               &fetch, this->kept_conn_());
  if (container == nullptr)
    return;
  ContainerReader reader(container, this->espn_bytes_, &this->job_moot_, &fetch);
  this->bound_read_(reader.pace());
  j.strip_ok = ::espn::parse_strip_day(reader.source(), j.strip_league, j.strip_games
#if LEAGUE_PWHL()
                                       , (int64_t) this->time_->timestamp_now()
#endif
                                       ) &&
               !this->job_moot_;
  container->end();
  j.strip_bytes = (uint32_t) reader.total();
  j.strip_ms = millis() - t0;
}

// Worker task. One of two or four games on the screen, by its own document as
// the board's game is read, on the same connection.
void GamedayComponent::run_games_job_() {
  Job &j = this->job_;
  const ::espn::LeagueInfo *info = ::espn::league_info((League) j.games_league);
  if (info == nullptr)
    return;
  char id[12];
  snprintf(id, sizeof(id), "%u", (unsigned) j.games_event);
  EspnFetch fetch;
  auto container = this->open_(::espn::event_url((League) j.games_league, id, j.games_comp), &fetch, this->kept_conn_());
  if (container == nullptr)
    return;
  ContainerReader reader(container, this->espn_bytes_, &this->job_moot_, &fetch);
  this->bound_read_(reader.pace());
  j.game_ok = ::espn::parse_event(reader.source(), info->sport, j.games_away, j.game, id);
  container->end();
#if LEAGUE_PWHL()
  if (j.game_ok)
    ::espn::pwhl_hold_level(j.game, (int64_t) this->time_->timestamp_now());
#endif
  if (!j.game_ok)
    ESP_LOGW(TAG, "Games at once: %s not read (%s)", id, reader.stats());
}

// Worker task. The game's summary, as fetch_leaders_ reads it, for its list
// of scores. Parsed in catchup_read.cpp, away from this file's literal pool.
void GamedayComponent::run_catchup_job_() {
  Job &j = this->job_;
  const uint32_t t0 = millis();
  EspnFetch fetch;
  auto container = this->open_(::espn::summary_url((League) j.catch_league, j.catch_event), &fetch);
  if (container == nullptr)
    return;
  ContainerReader reader(container, this->espn_bytes_, &this->job_moot_, &fetch);
  this->bound_read_(reader.pace());
  j.catchup_ok = ::espn::parse_catchup_from(reader.source(), j.catch_event.c_str(), j.catch_home, j.catchup) &&
                 !reader.aborted() && !reader.timed_out();
  // The last of a slow one can land after the main loop has called it off, with
  // no request left to stop at
  if (this->job_moot_)
    j.catchup_ok = false;
  container->end();
  ESP_LOGI(TAG, "What did I miss: %s, %u score(s) in %u ms (%s)", j.catchup_ok ? "read" : "not read",
           (unsigned) j.catchup.n, (unsigned) (millis() - t0), reader.stats());
}

void GamedayComponent::apply_strip_job_() {
  Job &j = this->job_;
  uint8_t lg[::espn::kStripKept];
  const size_t n = this->strip_leagues_(lg);
  const char *name = ::espn::league_key((League) j.strip_league);
  const uint32_t now = millis() == 0 ? 1 : millis();
  ::espn::StripRead *r = ::espn::strip_read_entry(this->strip_.reads, lg, n, j.strip_league, now);
  if (this->job_moot_) {
    this->strip_.cuts++;
    if (this->strip_cut_switch_) {
      // Stopped for Alternate's flip: tried again after kStripRetryMs, as a
      // failed read, since the next gap at a short Switch every ends the same.
      if (r != nullptr) {
        r->fail_ms = now;
        r->wait_ms = ::espn::kStripRetryMs;
      }
      ESP_LOGI(TAG, "Scores: %s day read stopped after %u ms for the switch, again in %u s (%u so far)", name,
               (unsigned) j.strip_ms, (unsigned) (::espn::kStripRetryMs / 1000), (unsigned) this->strip_.cuts);
      return;
    }
    // Stopped for the board's read: due again at the next gap, unless that
    // keeps happening (a link too slow for a day in the gap).
    if (r != nullptr && ::espn::strip_cut(*r, now, random_uint32())) {
      ESP_LOGW(TAG, "Scores: %s day read stopped after %u ms, %u in a row, again in %u s", name,
               (unsigned) j.strip_ms, (unsigned) r->cuts, (unsigned) (r->wait_ms / 1000));
      return;
    }
    ESP_LOGI(TAG, "Scores: %s day read stopped after %u ms, the board's read goes first (%u so far)", name,
             (unsigned) j.strip_ms, (unsigned) this->strip_.cuts);
    return;
  }
  if (r == nullptr)
    return;  // no longer followed
  if (!j.strip_ok) {
    const uint32_t wait = ::espn::strip_failed(*r, now, j.throttled, j.retry_after_ms, random_uint32());
    ESP_LOGW(TAG, "Scores: %s day read failed after %u bytes%s, again in %u s (%u in a row)", name,
             (unsigned) j.strip_bytes, j.throttled ? ", ESPN is refusing" : "", (unsigned) (wait / 1000),
             (unsigned) r->fails.streak);
    return;
  }
  ::espn::strip_read_ok(*r, now);
  ::espn::StripList &v = this->strip_.games;
  ::espn::strip_drop_old(this->strip_.reads, v, j.strip_league);
  this->strip_mark_(j.strip_games);
  size_t live = 0;
  for (const auto &g : j.strip_games)
    live += g.state == ::espn::StripState::LIVE ? 1 : 0;
  const size_t games = j.strip_games.size();
  ::espn::strip_add_day(v, j.strip_games);
  ESP_LOGI(TAG, "Scores: %s day, %u game(s), %u live (%u bytes in %u ms); %u kept", name,
           (unsigned) games, (unsigned) live, (unsigned) j.strip_bytes, (unsigned) j.strip_ms,
           (unsigned) v.size());
  this->ticker_put_();
}

void GamedayComponent::strip_mark_(::espn::StripList &v) const {
  for (auto &g : v) {
    g.fav = false;
    for (uint8_t i = 0; i < FAV_MAX && !g.fav; i++)
      g.fav = this->fav_counts_(i) && ::espn::same_clubs(this->fav_league_(i), g.league) &&
              (this->fav_id_(i) == g.away_id || this->fav_id_(i) == g.home_id);
    if (g.tbd) {
      snprintf(g.status, sizeof g.status, "TBD");
    } else if (g.state == ::espn::StripState::LATER) {
      struct tm k = ESPTime::from_epoch_local((time_t) g.kickoff).to_c_tm();
      char b[12];
      strftime(b, sizeof b, "%I:%M %p", &k);
      snprintf(g.status, sizeof g.status, "%s", b[0] == '0' ? b + 1 : b);
    }
  }
}

// The games in memory take the change now, not at their next day read (up to
// 15 minutes away).
void GamedayComponent::strip_remark_() {
  if (this->strip_.games.empty())
    return;
  this->strip_mark_(this->strip_.games);
  ::espn::strip_sort(this->strip_.games);
  this->ticker_put_();
}

// emit_: whether the board shows a game, and whose, so the strip leaves it out.
void GamedayComponent::strip_board_(const GameSnapshot &g, bool shows_game) {
  this->strip_.board = shows_game && g.valid && g.state != GameState::NOT_FOUND;
  this->strip_.a = g.team_id;
  this->strip_.b = g.opp_id;
}

void GamedayComponent::ticker_draw(lv_obj_t *lbl, const std::string &own, float speed) {
  this->strip_.lbl = lbl;
  this->strip_.speed = speed;
  if (own != this->strip_.own.c_str())
    this->strip_.own.assign(own.c_str(), own.size());
  this->ticker_put_();
}

// The ticker's pace (scroll_speed.h's ticker_anim_ms) for the characters the
// panel draws: a recolored line's color commands take no room.
static uint32_t ticker_anim_ms(size_t visible, float speed) {
  return (uint32_t) ((visible + ::espn::kScrollGapChars) * ::espn::scroll_ms_per_char(speed));
}

void GamedayComponent::ticker_speed(float speed) {
  this->strip_.speed = speed;
  lv_obj_t *lbl = this->strip_.lbl;
  if (lbl == nullptr)
    return;
  const char *cur = lv_label_get_text(lbl);
  size_t len = 0;
  if (cur != nullptr)
    len = lv_label_get_recolor(lbl) ? ::espn::strip_visible_len(cur) : ::espn::utf8_chars(cur);
  lv_obj_set_style_anim_duration(lbl, ticker_anim_ms(len, speed), LV_PART_MAIN);
  // Back to the start at the new pace.
  lv_label_set_long_mode(lbl, LV_LABEL_LONG_CLIP);
  lv_label_set_long_mode(lbl, LV_LABEL_LONG_SCROLL_CIRCULAR);
}

// Puts the ticker's line up when it changed: the board's own line, and with
// the scores on, this pass's other games. LVGL keeps the scroll's place
// through a new text, so a pass that changes as a lap ends starts clean.
void GamedayComponent::ticker_put_() {
  lv_obj_t *lbl = this->strip_.lbl;
  if (lbl == nullptr)
    return;
  Strip &st = this->strip_;
  const bool on = this->ticker_scores() && st.board && !this->recap_on_ && !this->demo_playing_();
  uint8_t lg[::espn::kStripKept];
  const size_t n = on ? this->strip_leagues_(lg) : 0;
  ::espn::strip_show(st.reads, st.games, lg, n, millis(), (int64_t) this->time_->timestamp_now());
  const char *text = st.own.c_str();
  bool rc = false;
  if (on) {
    ::espn::StripBuf buf(st.line, sizeof st.line);
    rc = ::espn::strip_line(text, st.games, st.a, st.b, st.turn, buf);
    if (rc)
      text = st.line;
  }
  const char *cur = lv_label_get_text(lbl);
  if (cur != nullptr && strcmp(text, cur) == 0 && lv_label_get_recolor(lbl) == rc)
    return;
  lv_obj_set_style_anim_duration(
      lbl, ticker_anim_ms(rc ? ::espn::strip_visible_len(text) : ::espn::utf8_chars(text), st.speed), LV_PART_MAIN);
  lv_label_set_recolor(lbl, rc);
  lv_label_set_text(lbl, text);
  this->strip_.still_ms = millis();
}

// Each loop: when a lap of the ticker ends (its scroll's time drops back),
// the next pass of other games goes up. A line that fits doesn't scroll, so
// it turns on a clock.
void GamedayComponent::strip_tick_() {
  lv_obj_t *lbl = this->strip_.lbl;
  if (lbl == nullptr || !this->ticker_scores() || !this->strip_.board ||
      ::espn::strip_others(this->strip_.games, this->strip_.a, this->strip_.b) <= ::espn::kStripPerPass)
    return;
  lv_anim_t *a = lv_anim_get(lbl, nullptr);
  bool lap = false;
  if (a != nullptr) {
    lap = this->strip_.act >= 0 && a->act_time < this->strip_.act;
    this->strip_.act = a->act_time;
  } else {
    this->strip_.act = -1;
    lap = millis() - this->strip_.still_ms >= ::espn::kStripStillTurnMs;
  }
  if (!lap)
    return;
  this->strip_.turn++;
  this->ticker_put_();
}

// One big game across four modules in a row: the ticker is wider than the
// celebration, the score banner and the cards that cover the middle of the
// screen, so it hides while one is up instead of showing its two ends.
void GamedayComponent::ticker_cover_() {
  lv_obj_t *lbl = this->strip_.lbl;
  if (lbl == nullptr)
    return;
  bool covered = false;
  if (lv_obj_get_style_width(lbl, LV_PART_MAIN) > card_w()) {
    lv_obj_t *board = lv_obj_get_parent(lbl);
    lv_obj_t *page = lv_obj_get_parent(board);
    const uint32_t n = lv_obj_get_child_count(page);
    for (uint32_t i = 0; i < n && !covered; i++) {
      lv_obj_t *over = lv_obj_get_child(page, (int32_t) i);
      covered = over != board && !lv_obj_is_hidden(over);
    }
  }
  if (covered == this->strip_.covered)
    return;
  this->strip_.covered = covered;
  if (covered)
    lv_obj_set_style_text_opa(lbl, LV_OPA_TRANSP, LV_PART_MAIN);
  else
    lv_obj_remove_local_style_prop(lbl, LV_STYLE_TEXT_OPA, LV_PART_MAIN);
}

// ---- The golf card (golf.h) --------------------------------------------------

void GamedayComponent::load_leaderboards_() {
  this->lb_pref_ = global_preferences->make_preference<uint32_t>(fnv1_hash("gameday_leaderboards_v1"));
  if (this->lb_pref_.load(&this->leaderboards_)) {
    this->leaderboards_ &= ::espn::leaderboard_mask_all();
    return;
  }
  // First boot with the blob: a test build's Golf card tours move over once.
  this->leaderboards_ = 0;
  for (int s = 0; s < ::espn::kGolfSlots; s++)
    if (this->prefs10_.old_golf_tours & (1u << s))
      this->leaderboards_ |= ::espn::league_bit32(::espn::golf_slot_league(s));
  if (this->prefs10_.old_golf_tours != 0) {
    char text[::espn::kLeaderboardsText];
    ::espn::leaderboards_text(this->leaderboards_, text);
    ESP_LOGI(TAG, "Leaderboards: %s, from the Golf card's tours", text);
    this->prefs10_.old_golf_tours = 0;
    this->pref10_.save(&this->prefs10_);
  }
  this->lb_pref_.save(&this->leaderboards_);
}

void GamedayComponent::set_leaderboards_(uint32_t mask) {
  mask &= ::espn::leaderboard_mask_all();
  if (mask == this->leaderboards_)
    return;
  this->leaderboards_ = mask;
  this->lb_pref_.save(&this->leaderboards_);
  this->sync_prefs_();
  if (this->golf_ != nullptr)
    this->golf_->since_ms = 0;  // a new tour's first turn comes a minute from now
  char text[::espn::kLeaderboardsText];
  ::espn::leaderboards_text(mask, text);
  ESP_LOGI(TAG, "Leaderboards: %s", text);
  this->rebuild_state_(&this->last_fields_);
}

// ---- Followed athletes' names (fav_names.h) -----------------------------------

void GamedayComponent::load_fav_names_() {
  this->fav_names_pref_ = global_preferences->make_preference<::espn::FavNames>(fnv1_hash("gameday_favnames_v1"));
  auto *n = new (::espn::psram_alloc(sizeof(::espn::FavNames))) ::espn::FavNames();
  if (this->fav_names_pref_.load(n)) {
    ::espn::fav_names_end(*n);
    this->fav_names_ = n;
    return;
  }
  ::espn::psram_free(n);  // none kept yet: made with the first name
}

bool GamedayComponent::put_fav_name_(uint8_t league, uint32_t id, const std::string &name) {
  if (!::espn::athlete_league(league) || name.empty())
    return false;
  if (this->fav_names_ == nullptr)
    this->fav_names_ = new (::espn::psram_alloc(sizeof(::espn::FavNames))) ::espn::FavNames();
  std::array<std::pair<uint8_t, uint32_t>, FAV_MAX> favs{};  // an unused one has id 0, which no athlete has
  for (uint8_t i = 0; i < FAV_MAX; i++)
    favs[i] = {this->fav_league_(i), this->fav_id_(i)};
  return ::espn::fav_name_put(*this->fav_names_, league, id, name, favs);
}

void GamedayComponent::put_fav_names_(const std::vector<::espn::TeamRef> &teams, const std::vector<std::string> &names) {
  bool changed = false;
  for (size_t i = 0; i < teams.size() && i < names.size(); i++)
    changed = this->put_fav_name_(teams[i].league, teams[i].id, names[i]) || changed;
  if (!changed)
    return;
  this->fav_names_pref_.save(this->fav_names_);
  this->sync_prefs_();
  this->rebuild_state_(&this->last_fields_);
}

// The tours the card shows: the ones picked in the leaderboards setting, and
// each tour a followed golfer plays on (a golfer has no team entry, so the
// favorites entries never carry one).
uint8_t GamedayComponent::golf_slots_() const {
  uint8_t slots = 0;
  for (uint8_t s = 0; s < ::espn::kGolfSlots; s++)
    if (this->leaderboards_ & ::espn::league_bit32(::espn::golf_slot_league(s)))
      slots |= (uint8_t) (1u << s);
  for (uint8_t i = 0; i < FAV_MAX; i++) {
    if (this->fav_id_(i) == 0)
      continue;
    int s = ::espn::golf_slot((League) this->fav_league_(i));
    if (s >= 0)
      slots |= (uint8_t) (1u << s);
  }
  return slots;
}

GamedayComponent::GolfCard &GamedayComponent::golf_card_() {
  if (this->golf_ == nullptr)
    this->golf_ = new (::espn::psram_alloc(sizeof(GolfCard))) GolfCard();
  return *this->golf_;
}

void GamedayComponent::golf_free_() {
  if (this->golf_ == nullptr)
    return;
  this->golf_hide_();
  this->golf_card_free_();
  this->golf_->~GolfCard();
  ::espn::psram_free(this->golf_);
  this->golf_ = nullptr;
  this->golf_read_due_ = false;
}

void GamedayComponent::golf_hide_() {
  if (this->golf_ == nullptr || !this->golf_->shown)
    return;
  GolfCard &c = *this->golf_;
  if (c.step == 0) {
    // The next turn moves from the board this one was seen to show
    const ::espn::GolfCardRow *left = ::espn::golf_card_left(c.turn, millis() - c.turn_ms);
    for (uint8_t i = 0; i < ::espn::kGolfCardLines; i++)
      c.last[c.slot][i] = left[i];
  }
  c.shown = false;
  c.head[0] = '\0';
  c.since_ms = ::espn::ms_stamp(millis());  // 0 is never (golf_tick_)
  this->fire_action_("golf");  // gd_golf_card in firmware/pages/gameday-live.yaml
}

void GamedayComponent::golf_show_() {
  GolfCard &c = this->golf_card_();
  const ::espn::GolfBoard &b = c.board[c.slot];
  c.shown = true;
  ::espn::golf_header(b, c.head);
  // The followed golfers of this tour, in the favorites' order, for their colours
  uint32_t follow[FAV_MAX];
  size_t n = 0;
  for (uint8_t i = 0; i < FAV_MAX; i++)
    if (this->fav_id_(i) != 0 && (League) this->fav_league_(i) == b.league)
      follow[n++] = this->fav_id_(i);
  // The picture's rows (golf_card_look.h). The turn's first step takes the
  // top three and what the tour's last turn showed of the same event, to
  // move from; each step after it takes the third row.
  ::espn::GolfCardTurn &turn = c.turn;
  uint8_t name_x = 11;
  if (c.step == 0) {
    ::espn::GolfCardRow (&last)[::espn::kGolfCardLines] = c.last[c.slot];
    ::espn::golf_card_rows(b, 0, this->golf_wide_, follow, n, turn.now, name_x);
    const bool same_event = c.last_event[c.slot] == b.event_id;
    turn.changed = same_event && ::espn::golf_card_changed(last, turn.now);
    for (uint8_t i = 0; i < ::espn::kGolfCardLines; i++) {
      turn.was[i] = turn.changed ? last[i] : ::espn::GolfCardRow{};
      last[i] = turn.now[i];
    }
    c.last_event[c.slot] = b.event_id;
    turn.third = turn.now[2];
    turn.name_x = name_x;
    c.turn_ms = millis();
  }
  ::espn::GolfCardRow step_rows[::espn::kGolfCardLines];
  ::espn::golf_card_rows(b, c.step, this->golf_wide_, follow, n, step_rows, name_x);
  turn.third_was = turn.third;
  turn.third = step_rows[2];
  // A long place in the third row moves a single panel's names over
  turn.name_x = name_x > turn.name_x ? name_x : turn.name_x;
  c.since_ms = ::espn::ms_stamp(millis());  // 0 is never (golf_tick_)
  this->fire_action_("golf");
}

void GamedayComponent::golf_tick_() {
  const uint32_t now = millis();
  // The card's picture moves twenty times a second while it is up
  if (this->golf_ != nullptr && this->golf_->shown && now - this->golf_->frame_ms >= 50)
    this->golf_card_frame_();
  if (now - this->golf_tick_ms_ < 250)
    return;
  this->golf_tick_ms_ = now;
  // The golf page up reads its tours whatever the card does, and the tours
  // of the golfers followed are read so the Scoreboard knows when one is on
  // the course (sport_turn.h).
  const uint8_t up_slots = this->golf_page_.on ? this->golf_page_slots_() : 0;
  const uint8_t page_slots = up_slots | (this->sport_look_() ? this->golf_watch_slots_() : 0);
  const uint8_t card_slots = this->golf_on() ? this->golf_slots_() : 0;
  uint8_t slots = card_slots | page_slots;
  if (slots == 0) {
    // No tour on: the boards go, unless a read for one is under way, or
    // Golf is the picked page and only dark or left for a while: it shows
    // the board it had when it comes back, a final included.
    if (this->golf_pinned() || (this->busy_ && this->job_.need_golf))
      this->golf_hide_();
    else
      this->golf_free_();
    return;
  }
  GolfCard &c = this->golf_card_();
  // The card: between games only, as the Top 25 card, and not over it or
  // the other between-games cards. The page needs a clock for its reads.
  const bool between = up_slots == 0 && this->clock_set_() && this->time_ != nullptr && this->card_between_(now) &&
                       !this->msg_shown_ && !this->news_shown_ && !this->pic_shown_ && !this->season_shown_ &&
                       !this->top25_shown_ && !this->champ_shown_();
  if (!between)
    this->golf_hide_();
  if (!between && (page_slots == 0 || !this->clock_set_() || this->time_ == nullptr))
    return;
  if (!between)
    slots = page_slots;
  // A tour the panel follows whose board is due: never read, read long
  // enough ago for where its event stands, or a failed read's retry.
  const int64_t epoch = (int64_t) this->time_->now().timestamp;
  if (!this->golf_read_due_ && !(this->busy_ && this->job_.need_golf)) {
    for (uint8_t s = 0; s < ::espn::kGolfSlots; s++) {
      if (!(slots & (1u << s)))
        continue;
      const bool may_read = c.fail_ms[s] == 0 || now - c.fail_ms[s] >= ::espn::kGolfRetryMs;
      if (may_read && (c.read_ms[s] == 0 || now - c.read_ms[s] >= ::espn::golf_read_ms(c.board[s]))) {
        this->golf_read_due_ = true;
        c.read_slot = s;
        break;
      }
    }
  }
  if (!between)
    return;  // only the page's reads
  if (c.shown) {
    // A turn that moves from the last one gives its first step the time
    const uint32_t extra = c.step == 0 && c.turn.changed ? ::espn::kGolfChangeMs : 0;
    if (now - c.since_ms < ::espn::golf_card_step_ms(c.board[c.slot]) + extra)
      return;
    if (c.step + 1 < c.steps && (slots & (1u << c.slot)) && ::espn::golf_fresh(c.board[c.slot], epoch)) {
      c.step++;
      this->golf_show_();
    } else {
      this->golf_hide_();
    }
    return;
  }
  // The first turn comes a minute after the card could first take one.
  if (c.since_ms == 0)
    c.since_ms = (now - ::espn::kGolfEveryMs + 60u * 1000u) | 1u;
  if (now - c.since_ms < ::espn::kGolfEveryMs)
    return;
  uint8_t ready = 0;
  for (uint8_t s = 0; s < ::espn::kGolfSlots; s++)
    if ((slots & (1u << s)) && ::espn::golf_fresh(c.board[s], epoch))
      ready |= (uint8_t) (1u << s);
  const int next = ::espn::golf_next(ready, c.slot);
  if (next < 0)
    return;
  if (!this->golf_card_room_()) {
    c.since_ms = ::espn::ms_stamp(now);  // the board keeps the screen; tried again at the next turn
    return;
  }
  c.slot = next;
  c.step = 0;
  c.steps = ::espn::golf_card_steps(c.board[next]);
  this->golf_show_();
  ESP_LOGI(TAG, "Golf: a turn, %s, %u steps", c.head, (unsigned) c.steps);
}

void GamedayComponent::start_golf_job_(bool page_read) {
  this->golf_read_due_ = false;
  const uint8_t slot = this->golf_card_().read_slot;
  ::espn::reset_in_place(this->job_);
  this->job_.generation = this->generation_;
  this->job_.need_golf = true;
  this->job_.golf_slot = slot;
  this->job_.golf_fav_n = (uint8_t) this->golf_fav_ids_(::espn::golf_slot_league(slot), this->job_.golf_favs.data());
  const ::espn::GolfBoard &kept = this->golf_card_().board[slot];
  this->job_.golf_course_event = kept.course_event;
  this->job_.golf_course_id = kept.course_id;
  this->job_.golf_courses = kept.courses;
  this->job_.golf_cut = kept.cut;
  // The moments compare every golfer read to read, so the read keeps the
  // whole field with Moments on while the Golf page is up or the Scoreboard
  // reads for it (sport_tick_): waiting for its turn with a live game, or for
  // a followed golfer to tee off. A read without the field is a gap in the
  // moments' memory.
  this->job_.golf_keep_field = this->golf_page_.prefs.moments_off == 0 &&
                               (this->golf_page_.on || (this->sport_board_() && this->golf_watch_slots_() != 0));
  this->job_.golf_page = page_read;
  this->golf_body_ = false;
  this->golf_stop_decided_ = false;
  this->start_worker_();
}

// The tour's followed golfers, by ESPN athlete id, into ids[FAV_MAX].
size_t GamedayComponent::golf_fav_ids_(League league, uint32_t *ids) const {
  size_t n = 0;
  for (uint8_t i = 0; i < FAV_MAX; i++)
    if (this->fav_id_(i) != 0 && (League) this->fav_league_(i) == league)
      ids[n++] = this->fav_id_(i);
  return n;
}

void GamedayComponent::run_golf_job_() {
  Job &j = this->job_;
  const uint32_t t0 = millis();
  // Asked for gzip like every other ESPN read: the PGA Tour's document is
  // about 600 KB as text and a tenth of that compressed. The main loop stops
  // it if the board's own read comes due first (golf_read_stop).
  EspnFetch fetch;
  auto container = this->open_(::espn::golf_url(::espn::golf_slot_league(j.golf_slot)), &fetch);
  if (container == nullptr)
    return;
  this->golf_body_ = true;  // the answer is arriving: the main loop may stop it now
  ContainerReader reader(container, this->espn_bytes_, &this->job_moot_, &fetch);
  this->bound_read_(reader.pace());
  // Through espn_parse.cpp (ByteSource), as the season read: the golf parse
  // instantiated here put this file's literal pool out of reach of its code
  // ("l32r: literal target out of range" linking the Waveshare build,
  // ESPHome 2026.11.2 / xtensa-esp-elf 14.2.0, 2026-12-06).
  j.golf_ok = ::espn::parse_golf_from(reader, ::espn::golf_slot_league(j.golf_slot), j.golf_favs.data(), j.golf_fav_n,
                                      j.golf_board, j.golf_keep_field);
  this->golf_body_ = false;
  container->end();
  j.golf_bytes = (uint32_t) reader.total();
  j.golf_ms = millis() - t0;
  // Stopped before the end of the answer: apply_golf_job_ says so. A stop
  // that came after the whole answer was in keeps the read.
  j.golf_stopped = reader.aborted();
  if (j.golf_stopped)
    return;
  if (!j.golf_ok) {
    ESP_LOGW(TAG, "Golf: parse failed after %u bytes", (unsigned) reader.total());
    return;
  }
  ::espn::GolfBoard &b = j.golf_board;
  if (b.event_id != 0 && b.event_id == j.golf_course_event) {
    b.course_event = j.golf_course_event;
    b.course_id = j.golf_course_id;
    b.courses = j.golf_courses;
    b.cut = j.golf_cut;
    if (::espn::golf_cut_read_due(b)) {
      if (::espn::golf_cut_try(b, this->read_time_up_()))
        this->read_golf_courses_();
      else
        ESP_LOGW(TAG, "Golf: no time left to read event %u for the cut, tried again with the next read",
                 (unsigned) b.event_id);
    }
  } else if (b.event_id != 0) {
    this->read_golf_courses_();
  }
  j.golf_ms = millis() - t0;
}

// The event's leaderboard, for the course and the cut the scoreboard
// document doesn't have. Once an event, and again after the cut round
// (golf_cut_read_due): a first read that fails leaves course_event at 0, so
// the next board read tries again. The filter keeps only the courses, the
// cut and the status, so the golfers in it (about 400 KB as text for a DP
// World Tour field, 36 KB gzipped) are read past, not kept.
void GamedayComponent::read_golf_courses_() {
  Job &j = this->job_;
  ::espn::GolfBoard &b = j.golf_board;
  EspnFetch fetch;
  auto container = this->open_(::espn::golf_leaderboard_url(b.league, b.event_id), &fetch);
  if (container == nullptr)
    return;
  ContainerReader reader(container, this->espn_bytes_, &this->job_moot_, &fetch);
  this->bound_read_(reader.pace());
  uint32_t id = 0;
  uint8_t courses = 0;
  ::espn::GolfBoardCut cut = b.cut;
  const bool ok = ::espn::parse_golf_courses_from(reader, id, courses, cut);
  container->end();
  if (this->job_moot_) {
    j.golf_stopped = true;  // the whole read is dropped (apply_golf_job_), the cut's try with it
    return;
  }
  if (!ok) {
    ESP_LOGW(TAG, "Golf: course read for event %u (read %u for the cut) failed after %u bytes",
             (unsigned) b.event_id, (unsigned) b.cut.tries, (unsigned) reader.total());
    if (::espn::golf_cut_gave_up(b))
      ESP_LOGW(TAG, "Golf: no cut from ESPN for event %u after %u reads, no cut line film", (unsigned) b.event_id,
               (unsigned) b.cut.tries);
    return;
  }
  ::espn::golf_course_read_done(b, id, courses, cut);
  if (b.cut.round == 0)
    ESP_LOGI(TAG, "Golf: event %u is on course %u, %u in all, no cut, %u bytes", (unsigned) b.event_id,
             (unsigned) b.course_id, (unsigned) b.courses, (unsigned) reader.total());
  else
    ESP_LOGI(TAG, "Golf: event %u is on course %u, %u in all, cut %s%d after round %u (read %u for it), %u bytes",
             (unsigned) b.event_id, (unsigned) b.course_id, (unsigned) b.courses, b.cut.made ? "" : "not made ",
             (int) b.cut.score, (unsigned) b.cut.round, (unsigned) b.cut.tries, (unsigned) reader.total());
  if (::espn::golf_cut_gave_up(b))
    ESP_LOGW(TAG, "Golf: no cut from ESPN for event %u after %u reads, no cut line film", (unsigned) b.event_id,
             (unsigned) b.cut.tries);
}

void GamedayComponent::apply_golf_job_() {
  Job &j = this->job_;
  const uint8_t s = j.golf_slot;
  const uint32_t now = millis() == 0 ? 1 : millis();
  // Every tour went off while the read ran: the card stays unmade.
  if (this->golf_ == nullptr && this->golf_slots_() == 0)
    return;
  GolfCard &c = this->golf_card_();
  if (j.golf_stopped) {
    // Stopped for the board's read, or a change the board made: due again
    // at the next gap, as it was.
    ESP_LOGI(TAG, "Golf: tour read stopped after %u ms, the board's read goes first", (unsigned) j.golf_ms);
    this->golf_cut_ = true;
    return;
  }
  this->golf_cut_ = false;
  if (!j.golf_ok) {
    c.fail_ms[s] = now;
    return;
  }
  c.fail_ms[s] = 0;
  // A golfer followed or dropped while the read ran: favorites_changed_
  // cleared read_ms for that, so leave it clear and the tour reads again
  // with the new list on its next turn.
  uint32_t favs[FAV_MAX];
  size_t fav_n = this->golf_fav_ids_(::espn::golf_slot_league(s), favs);
  c.read_ms[s] = ::espn::golf_same_favs(j.golf_favs.data(), j.golf_fav_n, favs, fav_n) ? now : 0;
  // A turn on the old board ends here; the next turn shows the new one.
  if (c.shown && c.slot == (int) s)
    this->golf_hide_();
  // PSRAM figures too: the boards and every read's document live there.
  char head[::espn::kGolfHead];
  ::espn::golf_header(j.golf_board, head);
  ESP_LOGI(TAG, "Golf: %s %s, %u of %u golfers (%u bytes in %u ms), PSRAM free %u KB, largest block %u KB", head,
           j.golf_board.event, (unsigned) j.golf_board.rows.size(), (unsigned) j.golf_board.field,
           (unsigned) j.golf_bytes, (unsigned) j.golf_ms, (unsigned) (heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024),
           (unsigned) (heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM) / 1024));
  this->golf_find_moments_(s, j.golf_board);
  ::espn::golf_take(c.board[s], std::move(j.golf_board),
                    this->time_ != nullptr ? (int64_t) this->time_->now().timestamp : 0);
  // A followed golfer added without a name (an app that sends none) takes
  // ESPN's from the board. A kept name is never replaced, so flash is
  // written once per golfer.
  const ::espn::GolfBoard &b = c.board[s];
  bool named = false;
  for (const auto &r : b.rows)
    if (r.favorite && r.name[0] != 0 && this->fav_name_((uint8_t) b.league, r.id)[0] == '\0')
      named = this->put_fav_name_((uint8_t) b.league, r.id, r.name) || named;
  if (named) {
    this->fav_names_pref_.save(this->fav_names_);
    this->sync_prefs_();
    this->rebuild_state_(&this->last_fields_);
  }
}

// ---- The news card (news.h) -------------------------------------------------

std::vector<::espn::NewsSource> GamedayComponent::news_sources_() const {
  std::vector<::espn::NewsSource> out;
  if (this->favorites_mode_()) {
    for (const auto &e : this->fav_)
      if (e.team != nullptr && this->fav_in_list_(e.slot - 1))
        out.push_back({e.team->league, e.team->espn_id, e.team->abbr});
    if (!out.empty())
      return out;
  }
  for (League l : this->scan_leagues_())
    out.push_back({l, 0, ""});
  return out;
}

// The headlines go, and the card comes up at the next chance between games.
void GamedayComponent::news_reset_() {
  this->news_list_.clear();
  this->news_list_.shrink_to_fit();
  this->news_n_ = 0;
  this->news_list_ms_ = 0;
  this->news_fail_ms_ = 0;
  this->news_pos_ = 0;
  this->news_read_due_ = false;
  if (this->news_shown_)
    this->news_show_("");
  this->news_since_ms_ = millis() - (uint32_t) ::espn::kNewsEveryMin * 60u * 1000u;
}

void GamedayComponent::news_show_(const std::string &headline) {
  this->news_since_ms_ = millis();
  if (headline == this->news_card_)
    return;
  this->news_card_ = headline;
  this->news_head_ = headline.empty() ? std::string() : this->news_src_head_;
  this->news_shown_ = !headline.empty();
  if (this->news_shown_) {
    this->news_roll_ms_ = 0;  // the page says how long it rolls when it goes up
    ESP_LOGD(TAG, "News card: %s: %s", this->news_head_.c_str(), headline.c_str());
  }
  this->fire_action_("news");  // gd_news_card in firmware/pages/gameday-live.yaml
}

void GamedayComponent::news_tick_() {
  const uint32_t now = millis();
  if (now - this->news_tick_ms_ < 250)
    return;
  this->news_tick_ms_ = now;
  // Nor over the message card (and 10 s after it), the Top 25 card, the
  // picture card (and 10 s after it) or the season card.
  const bool between = this->card_between_(now) && !this->msg_shown_ &&
                       now - this->msg_since_ms_ >= ::espn::kMsgPageMs && !this->list_card_up_() &&
                       !this->pic_shown_ && now - this->pic_since_ms_ >= ::espn::kMsgPageMs && !this->season_shown_;
  const uint32_t page_ms = std::max(::espn::kMsgPageMs, this->news_roll_ms_);
  ::espn::MsgTurn turn = ::espn::msg_turn(this->news_on(), between, this->news_shown_, now - this->news_since_ms_,
                                          ::espn::kNewsEveryMin, page_ms);
  if (turn == ::espn::MsgTurn::NONE)
    return;
  if (turn != ::espn::MsgTurn::SHOW) {
    this->news_show_("");
    return;
  }
  // The card's turn. It waits for a read on its way.
  if (this->news_read_due_ || (this->busy_ && this->job_.need_news))
    return;
  std::vector<::espn::NewsSource> sources = this->news_sources_();
  const bool followed = std::find(sources.begin(), sources.end(), this->news_src_) != sources.end();
  if (!sources.empty() && ::espn::news_read_due(now, this->news_list_ms_, followed, this->news_fail_ms_)) {
    this->news_read_due_ = true;
    return;
  }
  if (!::espn::news_showable(this->news_n_, followed)) {
    // Nothing to show: look again in half a minute rather than every tick.
    this->news_since_ms_ = now - ((uint32_t) ::espn::kNewsEveryMin * 60u * 1000u - 30u * 1000u);
    return;
  }
  const uint32_t at = this->news_pos_ % this->news_n_;
  this->news_pos_ = (at + 1) % this->news_n_;
  this->news_show_(panel_text(::espn::msg_entries(this->news_list_, at, 1)));
}

void GamedayComponent::start_news_job_() {
  this->news_read_due_ = false;
  ::espn::NewsSource src;
  // The next source in turn: a read that fails moves on to the next one too.
  if (!::espn::news_source(this->news_sources_(), this->news_reads_++, src))
    return;
  const ::espn::LeagueInfo *info = ::espn::league_info(src.league);
  ::espn::reset_in_place(this->job_);
  this->job_.generation = this->generation_;
  this->job_.need_news = true;
  this->job_.news_src = src;
  this->job_.news_head = ::espn::news_header(src.abbr, info != nullptr ? info->prefix : "");
  this->start_worker_();
}

// Worker task.
void GamedayComponent::run_news_job_() {
  Job &j = this->job_;
  std::string url = ::espn::news_url(j.news_src.league, j.news_src.id);
  EspnFetch fetch;
  auto container = this->open_(url, &fetch);
  if (container == nullptr)
    return;
  ContainerReader reader(container, this->espn_bytes_, nullptr, &fetch);
  this->bound_read_(reader.pace());
  j.news_n = ::espn::parse_news(reader.source(), j.news_list);
  container->end();
  j.news_bytes = (uint32_t) reader.total();
  if (j.news_n < 0)
    ESP_LOGW(TAG, "News: parse failed after %u bytes", (unsigned) j.news_bytes);
}

void GamedayComponent::apply_news_job_() {
  Job &j = this->job_;
  if (!this->news_on())
    return;  // turned off meanwhile
  const uint32_t now = millis();
  if (j.news_n <= 0) {
    // The headlines on hand stay up until the retry, which reads the next
    // source: a feed with nothing in it counts as a failed read.
    if (j.news_n == 0)
      ESP_LOGW(TAG, "News: no headlines for %s", j.news_head.c_str());
    this->news_fail_ms_ = now == 0 ? 1 : now;
    return;
  }
  this->news_fail_ms_ = 0;
  this->news_list_ = std::move(j.news_list);
  this->news_n_ = (uint32_t) j.news_n;
  this->news_src_ = j.news_src;
  this->news_src_head_ = j.news_head;
  this->news_list_ms_ = now == 0 ? 1 : now;
  this->news_pos_ = 0;
  ESP_LOGI(TAG, "News: %u headlines for %s (%u bytes)", (unsigned) this->news_n_, j.news_head.c_str(),
           (unsigned) j.news_bytes);
}

// ---- The schedule and season recap cards (season.h) -------------------------

const ::espn::LeagueInfo *GamedayComponent::season_league_(const FavEntry &e) const {
  if (e.team == nullptr || !this->fav_in_list_(e.slot - 1))
    return nullptr;
  const ::espn::LeagueInfo *info = ::espn::league_info(e.team->league);
  return info != nullptr && ::espn::season_cards(*info) ? info : nullptr;  // not MLB: a 2.8 MB season schedule
}

bool GamedayComponent::season_any_() const {
  if (!this->favorites_mode_())
    return false;
  for (const auto &e : this->fav_)
    if (this->season_league_(e) != nullptr)
      return true;
  return false;
}

std::vector<GamedayComponent::SeasonTeam> GamedayComponent::season_teams_() const {
  std::vector<SeasonTeam> out;
  if (!this->favorites_mode_())
    return out;
  const int64_t tnow = this->clock_set_() ? (int64_t) this->time_->timestamp_now() : 0;
  for (const auto &e : this->fav_) {
    const ::espn::LeagueInfo *info = this->season_league_(e);
    if (info == nullptr)
      continue;
    // Between seasons by the Favorites clock's rule (offseason.h).
    bool polled = e.game.valid && e.game.event_id == e.sched.event_id;
    int64_t kick = polled ? e.game.kickoff_epoch : e.sched.kickoff_epoch;
    bool off = ::espn::fav_off_season(e.sched.valid, !e.sched.event_id.empty(), polled, e.game.state, kick, tnow,
                                      ::espn::season_horizon(info->sport)) == 1;
    out.push_back({e.team, off, e.sched.team_record});
  }
  return out;
}

// With add, a team not read yet gets an entry; one per team followed, and a
// team no longer followed makes room.
GamedayComponent::SeasonEntry *GamedayComponent::season_entry_(League league, uint32_t id, bool add) {
  for (auto &e : this->season_)
    if (e.league == league && e.id == id)
      return &e;
  if (!add)
    return nullptr;
  if (this->season_.size() >= FAV_MAX)
    this->season_.erase(this->season_.begin());
  this->season_.emplace_back();
  this->season_.back().league = league;
  this->season_.back().id = id;
  return &this->season_.back();
}

void GamedayComponent::season_show_(const std::string &head, const std::string &body) {
  this->season_since_ms_ = millis();
  if (head == this->season_head_ && body == this->season_body_)
    return;
  this->season_head_ = head;
  this->season_body_ = head.empty() ? std::string() : body;
  this->season_shown_ = !head.empty();
  if (this->season_shown_) {
    this->season_roll_ms_ = 0;  // the page says how long it rolls when it goes up
    ESP_LOGI(TAG, "Season card: %s", head.c_str());
  }
  this->fire_action_("season");  // gd_season_card in firmware/pages/gameday-live.yaml
}

void GamedayComponent::season_tick_() {
  const uint32_t now = millis();
  if (now - this->season_tick_ms_ < 250)
    return;
  this->season_tick_ms_ = now;
  const bool sched_on = this->card_on(::espn::Card::SCHEDULE), recap_on = this->card_on(::espn::Card::RECAP);
  // Nor over the message, news or picture card (or 10 s after any), or the
  // Top 25 card.
  const bool between = this->clock_set_() && this->card_between_(now) && !this->msg_shown_ &&
                       now - this->msg_since_ms_ >= ::espn::kMsgPageMs && !this->news_shown_ &&
                       now - this->news_since_ms_ >= ::espn::kMsgPageMs && !this->list_card_up_() &&
                       !this->pic_shown_ && now - this->pic_since_ms_ >= ::espn::kMsgPageMs;
  const uint32_t page_ms = std::max(::espn::kMsgPageMs, this->season_roll_ms_);
  ::espn::MsgTurn turn = ::espn::msg_turn(sched_on || recap_on, between, this->season_shown_,
                                          now - this->season_since_ms_, ::espn::kSeasonEveryMin, page_ms);
  if (turn == ::espn::MsgTurn::NONE)
    return;
  if (turn != ::espn::MsgTurn::SHOW) {
    this->season_show_("", "");
    return;
  }
  // The cards' turn: the next team with something to show. It waits for a
  // read on its way.
  if (this->season_read_due_ || (this->busy_ && this->job_.need_season))
    return;
  const std::vector<SeasonTeam> teams = this->season_teams_();
  const int64_t epoch = (int64_t) this->time_->timestamp_now();  // time_ is set: between needs clock_set_()
  for (size_t k = 0; k < teams.size(); k++) {
    const size_t i = (this->season_pos_ + k) % teams.size();
    const SeasonTeam &t = teams[i];
    if (t.off_season ? !recap_on : !sched_on)
      continue;
    const ::espn::LeagueInfo *info = ::espn::league_info(t.team->league);  // set: season_teams_ checked it
    const bool soccer = info->sport == ::espn::Sport::SOCCER;
    const bool results = soccer && t.off_season;
    SeasonEntry *e = this->season_entry_(t.team->league, t.team->espn_id);
    const bool same_kind = e == nullptr || e->read_ms == 0 || e->off == t.off_season;
    if (::espn::season_read_due(now, e != nullptr ? e->read_ms : 0, e != nullptr ? e->fail_ms : 0, same_kind,
                                ::espn::season_big(*info))) {
      this->season_read_due_ = true;
      this->season_read_league_ = t.team->league;
      this->season_read_id_ = t.team->espn_id;
      this->season_read_results_ = results;
      this->season_read_off_ = t.off_season;
      this->season_pos_ = (uint32_t) i;
      return;
    }
    // The read failed, or it's from the other half of the season and not
    // due again yet: the next team, and this one again later.
    if (e == nullptr || e->read_ms == 0 || e->off != t.off_season)
      continue;
    const std::vector<::espn::SeasonGame> up = ::espn::season_upcoming(e->read, epoch);
    ::espn::SeasonCard c = ::espn::season_card(t.off_season, sched_on, recap_on, !up.empty(),
                                               ::espn::season_recap_ready(e->read, t.record));
    if (c == ::espn::SeasonCard::NONE)
      continue;
    this->season_pos_ = (uint32_t) ((i + 1) % teams.size());
    const std::string abbr = panel_text(t.team->abbr);
    if (c == ::espn::SeasonCard::RECAP) {
      this->season_show_(::espn::recap_header(abbr, e->read.year),
                         panel_text(::espn::recap_body(e->read, info->sport, t.record,
                                                       ::espn::college_hockey(info->league))));
      return;
    }
    const bool wide = this->top25_cols_ == 2;  // the page's layout (tt_apply_layout)
    std::string body;
    for (const auto &g : up) {
      int64_t at = g.time_tbd ? ::espn::tbd_day_epoch(g.kickoff_epoch) : g.kickoff_epoch;
      struct tm kick = ESPTime::from_epoch_local((time_t) at).to_c_tm();
      ::espn::SeasonGame shown = g;
      shown.opp = panel_text(g.opp);
      shown.tv = panel_text(g.tv);
      body += (body.empty() ? "" : "\n") + ::espn::schedule_line(kick, shown, wide);
    }
    this->season_show_(::espn::schedule_header(abbr), body);
    return;
  }
  // Nothing to show: look again in half a minute rather than every tick.
  this->season_since_ms_ = now - ((uint32_t) ::espn::kSeasonEveryMin * 60u * 1000u - 30u * 1000u);
}

void GamedayComponent::start_season_job_() {
  this->season_read_due_ = false;
  ::espn::reset_in_place(this->job_);
  this->job_.generation = this->generation_;
  this->job_.need_season = true;
  this->job_.season_league = this->season_read_league_;
  this->job_.season_id = this->season_read_id_;
  this->job_.season_results = this->season_read_results_;
  this->job_.season_off = this->season_read_off_;
  this->start_worker_();
}

// Worker task. About 200 to 400 KB (on 10/31: NFL 292 KB, college 389 KB,
// Premier League 255 KB, MLS fixtures 186 KB), and up to 1.9 MB for
// basketball and hockey (season_cards), streamed through the parse's
// filter into a PSRAM document (about 1 KB a game: 83 KB for a whole NHL
// season on the host, tests/heap_budget.cpp's season_nhl). With nothing
// ahead in the regular season, the postseason's too: under 15 KB for a
// college football team on 12/12/2026.
void GamedayComponent::run_season_job_() {
  Job &j = this->job_;
  const uint32_t start = millis();
  if (this->job_moot_) {
    j.season_cut = true;  // a change came while the task started
    return;
  }
  bool opened = false, timed_out = false, post_failed = false;
  // One schedule document into out, both under the job's time limit
  // (bound_read_). False when it didn't open or parse, or the reader stopped.
  auto read = [&](const std::string &url, ::espn::SeasonRead &out) -> bool {
    EspnFetch fetch;
    auto container = this->open_(url, &fetch);
    if (container == nullptr)
      return false;
    opened = true;
    ContainerReader reader(container, this->espn_bytes_, &this->job_moot_, &fetch);
    this->bound_read_(reader.pace());
    const bool ok = ::espn::parse_season_from(reader, j.season_id, out);
    container->end();
    j.season_bytes += (uint32_t) reader.total();
    j.season_cut = j.season_cut || reader.aborted();
    timed_out = timed_out || reader.timed_out();
    return ok && !reader.aborted() && !reader.timed_out();
  };
  j.season_ok = read(::espn::season_url(j.season_league, j.season_id, j.season_results), j.season_read);
  // Nothing ahead in the regular season: the bowl or playoff game is on the
  // postseason's list (season_wants_post). Its failure fails the read, so it
  // comes again after a failed read's wait (season_read_due), not a good one's.
  if (j.season_ok &&
      ::espn::season_wants_post(j.season_read, ::espn::league_sport(j.season_league), j.season_off)) {
    ::espn::SeasonRead post;
    j.season_ok = read(::espn::season_post_url(j.season_league, j.season_id), post);
    post_failed = !j.season_ok;
    if (j.season_ok) {
      ESP_LOGI(TAG, "Season: team %u, %u postseason game(s) ahead", (unsigned) j.season_id,
               (unsigned) post.next.size());
      ::espn::season_take_post(j.season_read, post);
    }
  }
  j.season_ms = millis() - start;
  if (!opened)
    return;
  if (j.season_cut) {
    j.season_ok = false;
    ESP_LOGI(TAG, "Season: stopped after %u bytes for a settings change", (unsigned) j.season_bytes);
  } else if (timed_out) {
    j.season_ok = false;
    ESP_LOGW(TAG, "Season: gave up after %u s with %u bytes read", (unsigned) (j.season_ms / 1000),
             (unsigned) j.season_bytes);
  } else if (post_failed) {
    ESP_LOGW(TAG, "Season: postseason read failed after %u bytes in all", (unsigned) j.season_bytes);
  } else if (!j.season_ok) {
    ESP_LOGW(TAG, "Season: parse failed after %u bytes", (unsigned) j.season_bytes);
  }
}

// Worker task. The winner's postseason schedule, 66 to 195 KB for the 2025
// season's title teams, of which the filter keeps a few hundred bytes a game.
void GamedayComponent::run_champ_job_() {
  Job &j = this->job_;
  EspnFetch fetch;
  auto container = this->open_(::espn::season_post_url(::espn::champ_league(j.champ.tourney), j.champ.id), &fetch);
  if (container == nullptr)
    return;
  ContainerReader reader(container, this->espn_bytes_, &this->job_moot_, &fetch);
  this->bound_read_(reader.pace());
  j.champ_ok = ::espn::parse_champ_road(reader, j.champ) && !reader.aborted() && !reader.timed_out();
  container->end();
}

void GamedayComponent::apply_season_job_() {
  Job &j = this->job_;
  const uint32_t now = millis() == 0 ? 1 : millis();
  SeasonEntry *e = this->season_entry_(j.season_league, j.season_id, true);
  if (!j.season_ok) {
    if (::espn::season_read_failed(j.season_ok, j.season_cut))
      e->fail_ms = now;
    return;
  }
  e->fail_ms = 0;
  e->read_ms = now;
  e->off = j.season_off;
  if (e->reads < UINT16_MAX)
    e->reads++;
  e->read = std::move(j.season_read);
#if LEAGUE_PWHL()
  e->read.pwhl = e->league == League::PWHL;
#endif
  ESP_LOGI(TAG, "Season: team %u, %u: %s, %u games ahead, playoffs: %s (%u bytes in %u ms, read %u)", (unsigned) e->id,
           (unsigned) e->read.year,
           ::espn::season_record(e->read, ::espn::league_sport(e->league), "", ::espn::college_hockey(e->league))
               .c_str(),
           (unsigned) e->read.next.size(), e->read.post ? ::espn::season_post_line(e->read).c_str() : "none",
           (unsigned) j.season_bytes, (unsigned) j.season_ms, (unsigned) e->reads);
}

// ---- The picture card (picture.h, picture_card.h) ---------------------------

// slot -1 takes the card down.
void GamedayComponent::picture_show_(int slot) {
  this->pic_since_ms_ = millis();
  if (slot < 0) {
    if (!this->pic_shown_)
      return;
    this->pictures_.hide();
    this->pic_shown_ = false;
  } else {
    this->pic_last_ = slot;
    const bool was = this->pic_shown_;
    // A picture that won't decode waits for the next turn, which tries the next one.
    this->pic_shown_ = this->pictures_.show(slot);
    if (this->pic_shown_)
      ESP_LOGI(TAG, "Picture card: picture %d, %ux%u, up for %u s", slot + 1, this->pictures_.width(),
               this->pictures_.height(), (unsigned) (this->pictures_.page_ms() / 1000));
    if (!this->pic_shown_ && !was)
      return;
  }
  this->fire_action_("picture");  // gd_picture_card in firmware/pages/gameday-live.yaml
}

void GamedayComponent::picture_tick_() {
  const uint32_t now = millis();
  // A GIF's frames keep their own time, checked every loop.
  if (this->pic_shown_ && this->pictures_.tick(now))
    this->fire_action_("picture_frame");
  if (now - this->pic_tick_ms_ < 250)
    return;
  this->pic_tick_ms_ = now;
  ::espn::PicInfo slots[::espn::kPicSlots];
  this->pictures_.slots(slots);
  // Deleted or replaced while it was up.
  if (this->pic_shown_ && slots[this->pictures_.shown_slot()].id != this->pictures_.shown_id()) {
    this->picture_show_(-1);
    return;
  }
  // Nor over the message or news card (or 10 s after either), the Top 25
  // card or the season card.
  const bool between = this->card_between_(now, true) && !this->msg_shown_ &&
                       now - this->msg_since_ms_ >= ::espn::kMsgPageMs && !this->news_shown_ &&
                       now - this->news_since_ms_ >= ::espn::kMsgPageMs && !this->list_card_up_() &&
                       !this->season_shown_;
  const int next = ::espn::pic_next_slot(slots, this->pic_last_);
  const bool on = next >= 0 && this->card_on(::espn::Card::PICTURE) && !this->rot_pictures_();
  ::espn::MsgTurn turn = ::espn::msg_turn(on, between, this->pic_shown_, now - this->pic_since_ms_,
                                          ::espn::kPicEveryMin, this->pictures_.page_ms());
  if (turn == ::espn::MsgTurn::NONE)
    return;
  this->picture_show_(turn == ::espn::MsgTurn::SHOW ? next : -1);
}

// GET ?slot=N: the file as uploaded. POST a PNG or GIF body: keep it in the
// first free slot. POST delete=N: delete that one. Slots count from 1 here.
void GamedayComponent::handle_picture_(AsyncWebServerRequest *request) {
  if (request->method() == HTTP_GET) {
    const int slot = atoi(request->arg("slot").c_str()) - 1;
    ::espn::PicInfo slots[::espn::kPicSlots];
    this->pictures_.slots(slots);
    ::espn::PsBytes file;
    if (slot < 0 || slot >= ::espn::kPicSlots || slots[slot].kind == (uint8_t)::espn::PicKind::NONE) {
      request->send(404, "application/json", "{\"error\":\"no picture there\"}");
      return;
    }
    // The slot has a picture, so a failed read is a short block or a flash
    // error, not an empty slot. 500, as the library's own short-of-memory
    // answer: ESPHome 2026.11's web server (web_server_idf.cpp) names only
    // 200, 204, 400, 401, 403, 404, 409 and 422, and sends any other as 500.
    if (!this->pictures_.read(slot, file)) {
      request->send(500, "application/json",
                    "{\"error\":\"The panel couldn't read that picture right now. Try again in a minute.\"}");
      return;
    }
    request->send(request->beginResponse(200, ::espn::pic_mime((::espn::PicKind) slots[slot].kind), file.data(),
                                          file.size()));
    return;
  }
  if (request->method() != HTTP_POST) {
    request->send(400, "application/json", "{\"error\":\"GET or POST\"}");
    return;
  }
  if (request->hasParam("delete")) {
    if (!this->pictures_.remove(atoi(request->arg("delete").c_str()) - 1)) {
      request->send(404, "application/json", "{\"error\":\"no picture there\"}");
      return;
    }
    this->defer([this]() { this->rebuild_state_(&this->last_fields_); });
    request->send(200, "application/json", "{\"ok\":true}");
    return;
  }
  PsString body;
  body.swap(this->picture_body_);
  const size_t length = request->contentLength();
#ifdef USE_STORAGE_AREA
  // While the library has pictures the four slots sit out, so a fifth
  // would never come up (a phone app still sends here). Answered before
  // the error string below, so this refusal takes no heap.
  if (this->media_ != nullptr && this->media_->ready() && this->media_->count() > 0) {
    ESP_LOGW(TAG, "Picture refused: the library has the pictures");
    request->send(400, "application/json",
                  "{\"error\":\"This panel keeps your pictures on the device page's Pictures tab.\"}");
    return;
  }
#endif
  std::string error;
  int slot = -1;
  if (length > ::espn::kPicMaxBytes) {
    error = "That file is too big; a picture can be up to 64 KB.";
  } else if (body.empty() || body.size() != length) {
    // Nothing came, or what came is left from an upload that broke off.
    error = "The upload broke off. Try again.";
  } else {
    error = this->pictures_.add(reinterpret_cast<const uint8_t *>(body.data()), body.size(), slot);
  }
  if (!error.empty()) {
    ESP_LOGW(TAG, "Picture refused: %s", error.c_str());
    // 400, not 413: ESPHome's web server sends any code it has no name for
    // as 500. The texts are ours, with no quotes to escape.
    request->send(400, "application/json", ("{\"error\":\"" + error + "\"}").c_str());
    return;
  }
  // Up next between games, so the owner sees it soon.
  this->defer([this, slot]() {
    this->picture_show_(-1);
    this->pic_last_ = slot - 1;
    this->pic_since_ms_ = millis() - (uint32_t) ::espn::kPicEveryMin * 60u * 1000u;
    this->rebuild_state_(&this->last_fields_);
  });
  request->send(200, "application/json", ("{\"ok\":true,\"slot\":" + std::to_string(slot + 1) + "}").c_str());
}

// ---- The preview mode (preview.h, pages/preview.yaml) ------------------------

// Web server task. POST a GDPV body: check it whole against the panel's size
// and hand it to the main loop. /stop ends the one playing.
void GamedayComponent::handle_preview_(AsyncWebServerRequest *request, bool stop) {
  if (request->method() != HTTP_POST) {
    request->send(400, "application/json", "{\"error\":\"POST only\"}");
    return;
  }
  if (stop) {
    {
      // One handed over and not yet taken by the loop doesn't start after this.
      std::lock_guard<std::mutex> lock(this->preview_mutex_);
      this->preview_next_.reset();
    }
    this->defer([this]() { this->preview_stop_("stopped"); });
    request->send(200, "application/json", "{\"ok\":true}");
    return;
  }
  const size_t length = request->contentLength();
  // The panel's own size: 64 tall, 64 wide a panel (panel_layout).
  const uint8_t cols = this->panels_ != nullptr && this->panels_->cols() > 0 ? this->panels_->cols() : 1;
  const uint16_t w = (uint16_t) (64 * cols), h = 64;
  // One buffer for the reply, the reason written in place after its head:
  // this runs on the web server task, whose stack is the tightest (web_stack.h).
  static constexpr char kHead[] = "{\"error\":\"";
  char reply[128];
  memcpy(reply, kHead, sizeof(kHead) - 1);
  char *err = reply + sizeof(kHead) - 1;
  const size_t err_size = sizeof(reply) - (sizeof(kHead) - 1) - 3;  // room for the closing quote and brace
  err[0] = '\0';
  ::espn::GdpvInfo info;
  bool ok;
  if (length > ::espn::kPreviewMaxBytes) {
    ok = ::espn::gdpv_check(nullptr, length, w, h, info, err, err_size);
  } else if (this->preview_in_.no_room()) {
    // No PSRAM block that big right now (preview.h preview_alloc).
    snprintf(err, err_size, "The panel is short of memory right now. Try again in a minute.");
    ok = false;
  } else if (const char *missing = ::espn::preview_body_missing(this->preview_in_, length)) {
    snprintf(err, err_size, "%s", missing);
    ok = false;
  } else {
    ok = ::espn::gdpv_check(this->preview_in_.data(), this->preview_in_.size(), w, h, info, err, err_size);
  }
  if (ok && this->preview_dark_.load()) {
    snprintf(err, err_size, "The panel's screen is dark right now, so there's nothing to see.");
    ok = false;
  }
  if (!ok) {
    this->preview_in_.reset();
    ESP_LOGW(TAG, "Preview refused: %s", err);
    // 400, not 413: ESPHome's web server sends any code it has no name for
    // as 500. The reasons are ours, with no quotes to escape.
    strcat(err, "\"}");
    request->send(400, "application/json", reply);
    return;
  }
  const int secs = ::espn::preview_seconds(request->hasParam("seconds") ? request->arg("seconds").c_str() : nullptr);
  {
    std::lock_guard<std::mutex> lock(this->preview_mutex_);
    // One the loop hasn't taken yet comes back here and is freed below.
    this->preview_next_.swap(this->preview_in_);
    this->preview_next_info_ = info;
    this->preview_next_secs_ = secs;
  }
  this->preview_in_.reset();
  this->defer([this]() { this->preview_take_(); });
  snprintf(reply, sizeof(reply), "{\"ok\":true,\"seconds\":%d}", secs);
  request->send(200, "application/json", reply);
}

// Main loop. Plays the preview handed over, in place of any playing.
void GamedayComponent::preview_take_() {
  ::espn::PreviewBody old;  // the one playing, freed once the screen points at the new one
  int secs;
  {
    std::lock_guard<std::mutex> lock(this->preview_mutex_);
    if (this->preview_next_.data() == nullptr)
      return;
    old.swap(this->preview_now_);
    this->preview_now_.swap(this->preview_next_);
    this->preview_info_ = this->preview_next_info_;
    secs = this->preview_next_secs_;
  }
  const uint32_t now = millis();
  this->preview_start_ms_ = now;
  this->preview_frame_ = 0;
  const uint32_t end = now + (uint32_t) secs * 1000u;
  this->preview_end_ms_.store(end == 0 ? 1 : end);
  ESP_LOGI(TAG, "Preview: %ux%u, %u frames at %u ms, for %d s", this->preview_info_.w, this->preview_info_.h,
           this->preview_info_.frames, this->preview_info_.frame_ms, secs);
  this->fire_action_("preview");  // gd_preview_show in pages/preview.yaml
}

// Main loop. Takes the preview down and frees it.
void GamedayComponent::preview_stop_(const char *why) {
  if (this->preview_now_.data() == nullptr)
    return;
  ::espn::PreviewBody old;
  old.swap(this->preview_now_);
  this->preview_end_ms_.store(0);
  ESP_LOGI(TAG, "Preview over (%s)", why);
  this->fire_action_("preview");  // hides it before old frees the frames
}

void GamedayComponent::preview_tick_() {
  const uint32_t now = millis();
  if (now - this->preview_dark_ms_ >= 250) {
    this->preview_dark_ms_ = now;
    this->preview_dark_.store(this->screen_dark());
  }
  if (this->preview_now_.data() == nullptr)
    return;
  if (this->preview_dark_.load()) {
    this->preview_stop_("the screen went dark");
    return;
  }
  if ((int32_t) (now - this->preview_end_ms_.load()) >= 0) {
    this->preview_stop_("its time is up");
    return;
  }
  const uint16_t frame = ::espn::preview_frame_at(this->preview_info_, now - this->preview_start_ms_);
  if (frame != this->preview_frame_) {
    this->preview_frame_ = frame;
    this->fire_action_("preview_frame");
  }
}

// The path without its query, read in place. url_to() copies it into a
// 513-byte buffer on the web server task's small stack, and our routes have
// nothing in them to URL-decode.
static StringRef request_path(AsyncWebServerRequest *request) {
  const char *uri = static_cast<httpd_req_t *>(*request)->uri;
  const char *query = strchr(uri, '?');
  return StringRef(uri, query != nullptr ? (size_t) (query - uri) : strlen(uri));
}

bool GamedayComponent::canHandle(AsyncWebServerRequest *request) const {
  return request_path(request).starts_with("/gameday/");
}

void GamedayComponent::handleRequest(AsyncWebServerRequest *request) {
  StringRef url = request_path(request);
  // A preview upload that broke off never gets here (the web server drops
  // the request), so the next request on this task frees what it left.
  if (this->preview_in_.partial() && url != StringRef("/gameday/preview"))
    this->preview_in_.reset();
  if (url == StringRef("/gameday/state") && request->method() == HTTP_GET) {
    PsString body = this->current_state_json_();
    // The cached document is rebuilt on changes; the health and Wi-Fi
    // numbers move all the time, so they go in fresh at its end.
    if (body.size() >= 2 && body.back() == '}') {
      body.pop_back();
      // Grown once: the health object is under 480 bytes, and the ages, the
      // preview, the unverified list and the keys under 340.
      body.reserve(body.size() + ::espn::kWifiJsonMax + 820);
      body += ",\"health\":";
      this->health_json_(body);
      body += ",\"wifi\":";
      this->wifi_json_(body);
      body += ",\"ages\":";
      this->ages_json_(body);
      // Only while a preview plays; its seconds left move every second.
      const uint32_t preview_end = this->preview_end_ms_.load();
      if (preview_end != 0) {
        char preview[40];
        ::espn::preview_json(preview, sizeof(preview), ::espn::preview_left_s(preview_end, millis()));
        body += ",\"preview\":";
        body += preview;
      }
      body += ",\"keep\":";
      body += ::espn::keep_state_json(this->keep_up());
      // Other tasks set these and a day clears them, with no rebuild for either.
      char unverified[::espn::kUnverifiedJsonMax];
      ::espn::unverified_json(unverified, ::espn::unverified_now(this->clock_set_()));
      if (unverified[0] != '\0') {
        body += ",\"unverified\":";
        body += unverified;
      }
      body += '}';
    }
    request->send(200, "application/json", body.c_str());
    return;
  }
#ifdef USE_LVGL
  // The screen as drawn: RGB565, little-endian, row by row. X-Frame-Size is
  // "WxH" and X-Frame-Seq counts the panel's redraws: a request that sends
  // back the seq it has (?seq=) gets 204 when nothing changed since. 409
  // while the copying starts, which takes one loop, or when every try at a
  // copy met a redraw under way (the web server sends only a few codes, and
  // anything else as 500). LVGL draws nothing while the screen is dark, and
  // Effects draws straight into the HUB75 display with LVGL paused, so then
  // there is no picture here, and the answer says which as JSON in place of
  // a stale one (screen_answer.h).
  if (url == StringRef("/gameday/screen") && request->method() == HTTP_GET) {
    const char *none = ::espn::screen_no_picture(this->mirror_.dark(), this->fx_page_is_("Effects") && !this->keep_up());
    if (none != nullptr) {
      request->send(200, "application/json", none);
      return;
    }
    if (!this->mirror_.asked(millis())) {
      request->send(409, "application/json", "{\"error\":\"starting\"}");
      return;
    }
    // Two buffers: the web server keeps a header's text until it sends.
    char num[12], size[16];
    snprintf(num, sizeof(num), "%u", (unsigned) this->mirror_.seq());
    if (request->arg("seq") == num) {
      request->send(204);
      return;
    }
    const uint8_t *pic = this->mirror_.snapshot();
    if (pic == nullptr) {
      request->send(409, "application/json", "{\"error\":\"starting\"}");
      return;
    }
    auto *res = request->beginResponse(200, "application/octet-stream", pic, this->mirror_.bytes());
    res->addHeader("X-Frame-Seq", num);
    snprintf(size, sizeof(size), "%dx%d", this->mirror_.width(), this->mirror_.height());
    res->addHeader("X-Frame-Size", size);
    // Another panel's page reads the two as well (panels_near.cpp)
    res->addHeader("Access-Control-Expose-Headers", "X-Frame-Seq, X-Frame-Size");
    res->addHeader("Cache-Control", "no-store");
    request->send(res);
    return;
  }
#endif
  // Free heap right now, in KiB, for bench and burn-in scripts. The Free Heap
  // sensors only read every 5 minutes so Home Assistant isn't logging them.
  if (url == StringRef("/gameday/heap") && request->method() == HTTP_GET) {
    // The stack figures are bytes each task has never touched since boot, the
    // margin left in its worst moment so far: the loop (16 KB, gameday-common.yaml),
    // this web server task (5,632 B, web_stack.h), the fetch tasks (16 KB) and the
    // Wi-Fi check (6 KB, start_probe_()); -1 before there is a reading. "min" is the least free internal heap since
    // boot (KiB), for the nightly watch: a reading every few minutes misses
    // the short dip each ESPN read makes. "reads" and "conns" are the ESPN
    // reads since boot and the connections they opened: a read on a kept
    // connection opens none. This handler runs on the web server task, whose
    // stack is the tightest, so the buffer stays at 176 (the longest reply is
    // 172 bytes).
    char body[176];
    const uint32_t fetch = this->fetch_stack_low_.load();
    const uint32_t probe = this->probe_stack_low_.load();
    snprintf(body, sizeof(body),
             "{\"internal\":%.1f,\"min\":%.1f,\"block\":%.1f,\"psram\":%.1f,\"loop_stack\":%d,"
             "\"web_stack\":%u,\"fetch_stack\":%d,\"probe_stack\":%d,\"reads\":%u,\"conns\":%u}",
             heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024.0f,
             heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL) / 1024.0f,
             heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL) / 1024.0f,
             heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024.0f,
             this->loop_task_ == nullptr ? -1 : (int) uxTaskGetStackHighWaterMark(this->loop_task_),
             (unsigned) uxTaskGetStackHighWaterMark(nullptr), fetch == UINT32_MAX ? -1 : (int) fetch,
             probe == UINT32_MAX ? -1 : (int) probe, (unsigned) this->espn_requests_.load(),
             (unsigned) this->espn_conns_.load());
    request->send(200, "application/json", body);
    return;
  }
  if (url == StringRef("/gameday/set") && request->method() == HTTP_POST) {
    this->handle_set_(request);
    return;
  }
  if (url == StringRef("/gameday/settings")) {
    this->handle_settings_(request);
    return;
  }
  if (url == StringRef("/gameday/action") && request->method() == HTTP_POST) {
    std::string name = request->arg("do");
    if (name.empty()) {
      request->send(400, "application/json", "{\"error\":\"do is required\"}");
      return;
    }
    bool known = name == "refresh" || name == "qc" || name == "say" || name == "regulatory" ||
                 name == "night_skip" || name == "night_resume" || name == "event_test";
#ifdef GAMEDAY_DEMO
    known = known || name == "demo" || name == "demo_stop";
#endif
    if (!known) {
      request->send(404, "application/json", "{\"error\":\"unknown action\"}");
      return;
    }
    if (name == "say") {
      std::string text = request->arg("text");
      int secs = atoi(request->arg("secs").c_str());
      this->defer([this, text, secs]() { this->say(text, secs); });
      request->send(200, "application/json", "{\"ok\":true}");
      return;
    }
    this->defer([this, name]() {
      if (name == "refresh")
        this->refresh_now();
      else if (name == "night_skip")
        this->night_skip("the device page");
      else if (name == "night_resume")
        this->night_resume();
      else if (name == "event_test")
        this->send_test_event_();
      else if (name == "qc")
        this->keep_end_();  // the QC screen has the panel to itself
#ifdef GAMEDAY_DEMO
      else if (name == "demo")
        this->start_demo((uint8_t) ::espn::DemoKind::PRO);
      else if (name == "demo_stop")
        this->stop_demo();
#endif
      this->fire_action_(name);
    });
    request->send(200, "application/json", "{\"ok\":true}");
    return;
  }
  if (url == StringRef("/gameday/picture")) {
    this->handle_picture_(request);
    return;
  }
  if (url == StringRef("/gameday/library")) {
    this->handle_library_(request);  // media_http.cpp
    return;
  }
  if (url == StringRef("/gameday/keep")) {
    this->handle_keep_(request);  // keep_score_screen.cpp
    return;
  }
  if (url == StringRef("/gameday/preview") || url == StringRef("/gameday/preview/stop")) {
    this->handle_preview_(request, url == StringRef("/gameday/preview/stop"));
    return;
  }
#ifdef GAMEDAY_DEMO
  if (url == StringRef("/gameday/demo")) {
    this->handle_demo_(request);
    return;
  }
#endif
#ifdef USE_GAMEDAY_SAVED_NETWORKS
  if (url == StringRef("/gameday/wifi")) {
    this->handle_wifi_(request);
    return;
  }
#endif
#ifdef USE_GAMEDAY_CRASH_REPORT
  auto *crash = crash_report::global_crash_report;
  if (url == StringRef("/gameday/crash") && crash != nullptr) {
    if (request->method() == HTTP_POST) {
      if (request->arg("clear") != "1") {
        request->send(400, "application/json", "{\"error\":\"clear=1 is required\"}");
        return;
      }
      crash->clear();
      request->send(200, "application/json", "{\"ok\":true}");
      return;
    }
    std::string body = crash->json();
    request->send(200, "application/json", body.c_str());
    return;
  }
  if (url == StringRef("/gameday/report") && crash != nullptr && request->method() == HTTP_GET) {
    this->handle_report_(request);
    return;
  }
#endif
  request->send(404, "application/json", "{\"error\":\"unknown route\"}");
}

#ifdef USE_GAMEDAY_SAVED_NETWORKS
// The saved networks, names only: a password never leaves the panel. The
// list is in the order the panel tries them, the last one that worked first.
// POST takes one of: forget=<ssid>; ssid= and password= (a form body, so the
// password stays out of the address) to save a network without joining it;
// switch=<ssid> to join a saved one now; scan=1 to look for the networks in
// range, which GET then marks seen.
void GamedayComponent::handle_wifi_(AsyncWebServerRequest *request) {
  auto *nets = saved_networks::global_saved_networks;
  if (nets == nullptr) {
    request->send(404, "application/json", "{\"error\":\"unknown route\"}");
    return;
  }
  if (request->method() == HTTP_POST) {
    if (request->hasArg("ssid")) {
      switch (nets->add(request->arg("ssid"), request->arg("password"))) {
        case saved_networks::AddResult::ADDED:
          request->send(200, "application/json", "{\"ok\":true,\"added\":true}");
          return;
        case saved_networks::AddResult::UPDATED:
          request->send(200, "application/json", "{\"ok\":true,\"added\":false}");
          return;
        case saved_networks::AddResult::ON_IT:
          request->send(400, "application/json", "{\"error\":\"The panel is on that network now.\"}");
          return;
        default:
          request->send(400, "application/json",
                        "{\"error\":\"A network name is 1 to 32 characters, a password up to 64.\"}");
          return;
      }
    }
    if (request->hasArg("switch")) {
      if (!nets->switch_to(request->arg("switch"))) {
        request->send(400, "application/json", "{\"error\":\"The panel can't switch to that network now.\"}");
        return;
      }
      request->send(200, "application/json", "{\"ok\":true}");
      return;
    }
    if (request->hasArg("scan")) {
      nets->scan();
      request->send(200, "application/json", "{\"ok\":true}");
      return;
    }
    std::string ssid = request->arg("forget");
    if (ssid.empty()) {
      request->send(400, "application/json", "{\"error\":\"forget, ssid, switch or scan is required\"}");
      return;
    }
    const saved_networks::Forgot forgot = nets->forget(ssid);
    if (forgot == saved_networks::Forgot::NOT_SAVED) {
      request->send(404, "application/json", "{\"error\":\"not a saved network\"}");
      return;
    }
    // moving: the panel leaves this network now for another saved one.
    request->send(200, "application/json",
                  forgot == saved_networks::Forgot::LEAVES ? "{\"ok\":true,\"moving\":true}"
                                                           : "{\"ok\":true,\"moving\":false}");
    return;
  }
  if (request->method() != HTTP_GET) {
    request->send(405, "application/json", "{\"error\":\"GET or POST\"}");
    return;
  }
  JsonDocument doc(::espn::detail::json_allocator());
  JsonArray list = doc["networks"].to<JsonArray>();
  for (const auto &e : nets->list()) {
    JsonObject o = list.add<JsonObject>();
    o["ssid"] = e.ssid;
    o["connected"] = e.connected;
    o["seen"] = e.seen;
  }
  // What the last scan found, for the Add network form to pick from.
  JsonArray nearby = doc["nearby"].to<JsonArray>();
  // n is a copy that ends with the call: as a char * its name is copied in.
  nets->each_nearby([&nearby](saved_networks::Nearby &n) {
    JsonObject o = nearby.add<JsonObject>();
    o["ssid"] = static_cast<char *>(n.ssid);
    o["rssi"] = n.rssi;
    if (n.open)
      o["open"] = true;
  });
  doc["max"] = (int) saved_networks::SavedNetworks::max();
  doc["scanning"] = nets->scanning();
  const std::string switching = nets->switching_ssid();
  if (!switching.empty())
    doc["switching"] = switching;
  const std::string failed = nets->switch_failed();
  if (!failed.empty())
    doc["failed"] = failed;
  std::string body;
  serializeJson(doc, body);
  request->send(200, "application/json", body.c_str());
}
#endif

void GamedayComponent::handle_set_(AsyncWebServerRequest *request) {
  std::vector<std::pair<std::string, std::string>> kv;
  for (const char *key : ::espn::kSetKeys)
    if (request->hasParam(key))
      kv.emplace_back(key, request->arg(key));
  if (kv.empty()) {
    request->send(400, "application/json", "{\"error\":\"nothing to set\"}");
    return;
  }
  // celebnow the panel won't play now refuses the whole request, with why,
  // as loop() last found it (celeb_now.h).
  const auto block = (::espn::CelebNowBlock) this->celeb_now_block_.load();
  if (block != ::espn::CelebNowBlock::NONE && request->hasParam("celebnow")) {
    char body[112];
    snprintf(body, sizeof(body), "{\"error\":\"%s\",\"why\":\"%s\"}", ::espn::celeb_now_words(block),
             ::espn::celeb_now_why(block));
    request->send(409, "application/json", body);
    return;
  }
  // The rotation's Show now, or a row to keep up, on a dark screen: refused as
  // the library's is
  if (this->preview_dark_.load() &&
      (request->hasParam("rotgo") || (request->hasParam("rothold") && request->arg("rothold") != "0"))) {
    request->send(409, "application/json",
                  "{\"error\":\"The panel's screen is dark right now, so there's nothing to see.\",\"why\":\"dark\"}");
    return;
  }
  this->defer([this, kv]() { this->apply_set_(kv); });
  request->send(200, "application/json", "{\"ok\":true}");
}

void GamedayComponent::apply_set_(const std::vector<std::pair<std::string, std::string>> &kv) {
  std::vector<::espn::SetOp> ops;
  ::espn::SetRequest request;
  for (const auto &p : kv) {
    ::espn::SetOp op;
    if (!request.take(p.first, p.second, op, FAV_MAX)) {
      // The key and the length only: the value can be the owner's town,
      // message text or nickname, and warnings go into the problem report.
      ESP_LOGW(TAG, "Ignoring %s: %u bytes that aren't a valid value", p.first.c_str(), (unsigned) p.second.size());
      continue;
    }
    ops.push_back(std::move(op));
  }
  // A team or mode picked from the page or the app is somebody wanting to
  // see the panel (a backup restored through apply_ops_ isn't, nor a
  // playlist edit, whose list= only names the one playing).
  bool lists = false, pick = false;
  for (const auto &op : ops) {
    lists = lists || op.kind == ::espn::SetKind::LISTS;
    pick = pick || op.kind == ::espn::SetKind::MODE || op.kind == ::espn::SetKind::FAVS ||
           op.kind == ::espn::SetKind::FAV_SLOT || op.kind == ::espn::SetKind::LIST ||
           op.kind == ::espn::SetKind::SPORT || op.kind == ::espn::SetKind::TOURNEY;
  }
  if (pick && !lists)
    this->night_skip("a team pick");
  // The setup screen answers a change made while it is up (walk.h), so it
  // needs the favorites from before.
  bool walk = this->walk_open();
  for (const auto &op : ops)
    walk = walk || op.kind == ::espn::SetKind::WALK;
  FavRefs before{};
  if (walk)
    before = this->fav_refs_fixed_();
  // A playlist or sport row picked here goes up on the board by name, in the
  // playlist's color and icon, as a remote button's does.
  this->apply_ops_(ops, !lists);
  if (walk)
    this->walk_set_(ops, before);
}

// A kTeams entry, nullptr for a golfer or a team the table doesn't have.
static const ::espn::Team *walk_team(uint8_t league, uint32_t id) {
  for (const auto &t : ::espn::kTeams)
    if ((uint8_t) t.league == league && t.espn_id == id)
      return &t;
  return nullptr;
}

GamedayComponent::FavRefs GamedayComponent::fav_refs_fixed_() const {
  FavRefs out{};
  for (uint8_t i = 0; i < FAV_MAX; i++)
    out[i] = {this->fav_league_(i), this->fav_id_(i)};
  return out;
}

void GamedayComponent::walk_set_(const std::vector<::espn::SetOp> &ops, const FavRefs &before) {
  const uint32_t now = millis();
  const bool was_open = this->walk_open();
  int want = -1;  // walk= in this request (0, 1 or 2), -1 for none
  bool favs = false, aside = false, celeb = false, dark = false, name = false, home = false;
  for (const auto &op : ops) {
    switch (op.kind) {
      case ::espn::SetKind::WALK:
        want = op.value;
        break;
      // Where is this scoreboard?: the panel says its new name.
      case ::espn::SetKind::NICK:
        name = true;
        break;
      // Where's home: the town, then the home teams Add all offers there. A
      // new town's count is the walkthrough's to say again.
      case ::espn::SetKind::TOWN:
        home = true;
        this->walk_.home_n = -1;
        this->walk_.offer_n = 0;
        break;
      case ::espn::SetKind::HOMETEAMS:
        home = true;
        break;
      // Use my location's home teams, offered on Where's home; none takes
      // the offer off.
      case ::espn::SetKind::OFFER:
        home = true;
        break;
      // Big moments: each tap plays a sample of what a score looks like.
      case ::espn::SetKind::CELEBRATE:
        celeb = true;
        break;
      case ::espn::SetKind::FAVS:
      case ::espn::SetKind::FAV_SLOT:
      case ::espn::SetKind::KEEPFAV:
        favs = true;
        break;
      // What the panel runs (the walkthrough's What's this panel for and
      // Between games): the real screen shows it, so the setup screen steps
      // aside until the next choice it answers.
      case ::espn::SetKind::WAKE:
      case ::espn::SetKind::AFTER:
        dark = true;  // a pick about going dark, answered below if it does
        aside = true;
        break;
      case ::espn::SetKind::MODE:
      case ::espn::SetKind::FAVTAKE:
      case ::espn::SetKind::CARDS:
        aside = true;
        break;
      default:
        break;
    }
  }
  if (want == 1) {
    if (!was_open || this->walk_.walk.ending) {
      this->walk_row_build_(nullptr);
      this->walk_.level = this->display_level();
      this->walk_.home_n = -1;
      this->walk_.offer_n = 0;
      this->walk_.slide_ms = 0;
      ESP_LOGI(TAG, "Setup screen up");
    }
    ::espn::walk_open(this->walk_.walk, now);
  }
  // After the town's reset above, so a count posted with its town stands.
  for (const auto &op : ops) {
    if (op.kind == ::espn::SetKind::HOMETEAMS)
      this->walk_.home_n = (int8_t) op.value;
    if (op.kind == ::espn::SetKind::OFFER)
      this->walk_offer_set_(op.teams);
  }
  // The offer up and some of it added: they slide into the row.
  const bool offered = this->walk_home_up_() && this->walk_.offer_n > 0;
  if (this->walk_open() && want != 2) {
    if (favs) {
      this->walk_row_build_(&before);
      if (offered && this->walk_.added_n > 0) {
        this->walk_.slide_ms = now != 0 ? now : 1;
        ESP_LOGI(TAG, "Setup screen: %u offered home teams added", (unsigned) this->walk_.added_n);
      }
      ::espn::walk_show(this->walk_.walk, ::espn::WalkView::TEAMS, now);
    } else if (name && !this->nick_.empty()) {
      // Until the next choice it answers, as every step's answer stays.
      ::espn::walk_show(this->walk_.walk, ::espn::WalkView::NAME, now);
    } else if (home && this->wx_.town[0] != '\0') {
      ::espn::walk_show(this->walk_.walk, ::espn::WalkView::HOME, now);
    } else if (dark && this->wake_.on && this->wake_.after == (uint8_t) ::espn::After::OFF) {
      // Nothing, dark until a game (or Game days only): the panel stays lit
      // until You're all set, so the setup screen says what it will do.
      this->walk_next_();
      ::espn::walk_show(this->walk_.walk, ::espn::WalkView::DARK, now);
    } else if (aside) {
      ::espn::walk_show(this->walk_.walk, ::espn::WalkView::ASIDE, now);
    } else if (celeb) {
      ::espn::walk_show(this->walk_.walk, ::espn::WalkView::SAMPLE, now, this->walk_sample_());
    } else {
      ::espn::walk_post(this->walk_.walk, now);
    }
  }
  if (want == 2) {
    // You're all set: ALL SET with every team, then the next game (or,
    // going dark, that again), then the setup screen goes by itself.
    this->walk_row_build_(nullptr);
    this->walk_next_();
    const bool fade = this->walk_dark_end_();
    const ::espn::WalkView then =
        fade ? ::espn::WalkView::DARK : this->walk_.next >= 0 ? ::espn::WalkView::NEXT : ::espn::WalkView::ALLSET;
    ::espn::walk_end(this->walk_.walk, now, then);
    // Confetti in the first two teams' colors, unless Celebrations is a
    // quick flash or nothing.
    ::espn::CelebPlan &p = this->walk_.plan;
    p = ::espn::CelebPlan{};
    if (this->celebrations() == ::espn::CelebLevel::FULL) {
      const auto &t = this->walk_.teams;
      const uint32_t c0 = this->walk_.n > 0 ? this->fav_color_(t[0].league, t[0].id) : 0;
      const uint32_t c1 = this->walk_.n > 1 ? this->fav_color_(t[1].league, t[1].id) : 0;
      p.kind = ::espn::CelebKind::WIN;
      p.color = ::espn::celeb_bright(c0 != 0 ? c0 : ::espn::kCelebNowPanelRgb);
      p.alt = c1 != 0 ? ::espn::celeb_bright(c1) : ::espn::celeb_alt_for(p.color);
      p.duration_ms = ::espn::kWalkAllSetMs;
    }
    ESP_LOGI(TAG, "Setup screen: You're all set, %u teams, then %s", (unsigned) this->walk_.n,
             fade ? "dark until the next game" : this->walk_.next >= 0 ? "the next game" : "the panel's own screen");
  }
  if (want == 0 && this->walk_open()) {
    ::espn::walk_close(this->walk_.walk);
    ESP_LOGI(TAG, "Setup screen down");
  }
  this->walk_offer_drop_();
  if (this->walk_open() != was_open)
    this->rebuild_state_(&this->last_fields_);
  if (this->walk_open() || was_open)
    this->fire_action_("walk");  // walk_draw (gameday-common.yaml)
}

void GamedayComponent::walk_row_build_(const FavRefs *before) {
  WalkScreen &r = this->walk_;
  r.n = 0;
  r.changed = nullptr;
  r.added = false;
  r.newest = -1;
  r.added_n = 0;
  for (uint8_t i = 0; i < FAV_MAX; i++) {
    const uint32_t id = this->fav_id_(i);
    const uint8_t league = this->fav_league_(i);
    const ::espn::Team *t = id == 0 || this->fav_solo_(i) ? nullptr : walk_team(league, id);
    if (t == nullptr)
      continue;
    // Made once a team: the URL in PSRAM, so redraws allocate nothing.
    if (!(r.teams[r.n] == ::espn::TeamRef{league, id}) || r.urls[r.n].empty()) {
      const std::string url = ::espn::team_logo_url(t->league, t->espn_id, t->abbr);
      r.urls[r.n].assign(url.data(), url.size());
      r.teams[r.n] = {league, id};
    }
    if (before != nullptr && std::find(before->begin(), before->end(), r.teams[r.n]) == before->end()) {
      r.added_n++;
      if (r.changed == nullptr) {
        r.changed = t->name;
        r.added = true;
        r.newest = r.n;
      }
    }
    r.n++;
  }
  if (before == nullptr || r.changed != nullptr)
    return;
  // Nothing new: a team taken off, if one was.
  const FavRefs now = this->fav_refs_fixed_();
  for (const auto &b : *before) {
    if (b.id == 0 || std::find(now.begin(), now.end(), b) != now.end())
      continue;
    const ::espn::Team *t = walk_team(b.league, b.id);
    if (t != nullptr) {
      r.changed = t->name;
      break;
    }
  }
}

void GamedayComponent::walk_offer_set_(const std::vector<::espn::TeamRef> &teams) {
  WalkScreen &r = this->walk_;
  r.offer_n = 0;
  r.slide_ms = 0;
  for (const auto &ref : teams) {
    const ::espn::Team *t = walk_team(ref.league, ref.id);
    if (t == nullptr || r.offer_n >= FAV_MAX)
      continue;
    // Made once a team, as the row's are: in PSRAM, so redraws allocate nothing.
    if (!(r.offer[r.offer_n] == ref) || r.offer_urls[r.offer_n].empty()) {
      const std::string url = ::espn::team_logo_url(t->league, t->espn_id, t->abbr);
      r.offer_urls[r.offer_n].assign(url.data(), url.size());
      r.offer[r.offer_n] = ref;
    }
    r.offer_n++;
  }
  ESP_LOGI(TAG, "Setup screen: %u home teams offered", (unsigned) r.offer_n);
}

void GamedayComponent::walk_offer_drop_() {
  WalkScreen &r = this->walk_;
  if (r.offer_n == 0 || ::espn::walk_offer_stays(r.walk, r.slide_ms != 0))
    return;
  r.offer_n = 0;
  ESP_LOGI(TAG, "Setup screen: the home teams offer is off, Where's home was left without adding them");
}

void GamedayComponent::walk_loop_() {
  if (!this->walk_open())
    return;
  const uint32_t now = millis();
  bool redraw = false;
  // A brightness move while it is up, from the walkthrough's slider: the
  // brightness screen, following the light.
  const uint8_t level = this->display_level();
  if (this->display_on() && level != this->walk_.level) {
    ::espn::walk_show(this->walk_.walk, ::espn::WalkView::BRIGHT, now);
    redraw = true;
  }
  this->walk_.level = level;
  const bool ending = this->walk_.walk.ending;
  const bool dark = ending && this->walk_.walk.then == ::espn::WalkView::DARK;
  if (::espn::walk_tick(this->walk_.walk, now)) {
    redraw = true;
    if (!this->walk_open()) {
      if (ending)
        ESP_LOGI(TAG, "Setup screen down: You're all set is over");
      else
        ESP_LOGI(TAG, "Setup screen down: no setup choice for %u s", (unsigned) (::espn::kWalkGiveUpMs / 1000));
      this->rebuild_state_(&this->last_fields_);
      // Nothing, dark until a game: the panel fades out, and Game-day wake
      // turns it back on before the next game, as After the game's Off does.
      if (dark && this->walk_dark_end_()) {
        ESP_LOGI(TAG, "Game-day wake: dark until the next game, turning the panel off");
        this->wake_state_.asleep = true;
        this->save_wake_state_();
        auto call = this->display_->turn_off();
        call.set_transition_length(2000);
        call.perform();
      }
    }
  }
  // A brightness move over Where's home, or the screen giving up, leaves it.
  this->walk_offer_drop_();
  // The logos it shows stay the cache's most recent, so none is dropped for
  // another (logo_cache.h pin keeps only the board's two).
  const ::espn::WalkView v = this->walk_.walk.view;
  const bool logos = v == ::espn::WalkView::TEAMS || v == ::espn::WalkView::ALLSET ||
                     v == ::espn::WalkView::NEXT || v == ::espn::WalkView::DARK;
  const bool offer = v == ::espn::WalkView::HOME && this->walk_.offer_n > 0;
  if ((logos || offer) && now - this->walk_.touch_ms >= 1000) {
    this->walk_.touch_ms = now;
    for (uint8_t i = 0; i < this->walk_.n; i++)
      this->logos_.get(this->walk_.urls[i]);
    for (uint8_t i = 0; offer && i < this->walk_.offer_n; i++)
      this->logos_.get(this->walk_.offer_urls[i]);
  }
  // Offered teams sliding into the row: a frame each loop, and once more in
  // place. Then the offer is spent.
  if (this->walk_.slide_ms != 0) {
    redraw = true;
    if (v != ::espn::WalkView::TEAMS || now - this->walk_.slide_ms >= ::espn::kWalkSlideMs) {
      this->walk_.slide_ms = 0;
      this->walk_.offer_n = 0;
    }
  }
  if (redraw)
    this->fire_action_("walk");  // walk_draw (gameday-common.yaml)
}

void GamedayComponent::walk_next_() {
  WalkScreen &r = this->walk_;
  r.next = -1;
  r.kick = 0;
  r.tbd = false;
  r.neutral = false;
  r.home = -1;
  r.opp[0] = 0;
  if (!this->clock_set_())
    return;
  const int64_t now = (int64_t) this->time_->timestamp_now();
  // The favorites' games ahead, as Game-day wake reads them: a game read
  // still before its start, else the schedule's next one.
  for (const auto &e : this->fav_) {
    if (e.solo || e.team == nullptr)
      continue;
    int64_t kick = 0;
    bool tbd = false;
    int8_t home = e.sched.home;
    bool neutral = e.sched.neutral;
    const std::string *opp = &e.sched.opp_abbr;
    if (e.game.valid && e.game.event_id == e.sched.event_id) {
      if (e.game.state != GameState::PRE)
        continue;
      kick = e.game.kickoff_epoch;
      tbd = e.game.time_tbd;
      home = e.game.team_home ? 1 : 0;
      neutral = e.game.neutral_site;
      opp = &e.game.opp_abbr;
    } else if (e.sched.valid && !e.sched.event_id.empty() && e.sched.kickoff_epoch > now) {
      kick = e.sched.kickoff_epoch;
      tbd = e.sched.time_tbd;
    } else {
      continue;
    }
    if (r.next >= 0 && kick >= r.kick)
      continue;
    const ::espn::TeamRef ref{(uint8_t) e.team->league, e.team->espn_id};
    for (uint8_t i = 0; i < r.n; i++)
      if (r.teams[i] == ref) {
        r.next = i;
        r.kick = kick;
        r.tbd = tbd;
        r.home = home;
        r.neutral = neutral;
        snprintf(r.opp, sizeof(r.opp), "%s", opp->c_str());
        break;
      }
  }
}

bool GamedayComponent::walk_dark_end_() {
  if (!this->wake_.on || this->wake_.after != (uint8_t) ::espn::After::OFF || !this->display_on())
    return false;
  // Between games: a game of the owner's live, near or just over keeps the
  // panel on.
  return ::espn::wake_between(this->wake_, this->wake_state_, this->wake_inputs_());
}

uint32_t GamedayComponent::walk_sample_() {
  WalkScreen &r = this->walk_;
  const ::espn::CelebLevel level = this->celebrations();
  if (level == ::espn::CelebLevel::OFF) {
    r.plan = ::espn::CelebPlan{};
    ESP_LOGI(TAG, "Setup screen: no celebrations");
    return ::espn::kWalkNoCelebMs;
  }
  // The first team's score as a real one plays it (celebrate_now_), the
  // panel's own with no team, cut to the sample's length.
  const bool team = r.n > 0;
  const uint8_t league = team ? r.teams[0].league : 0;
  r.plan = ::espn::celeb_now_plan(level, team, ::espn::league_sport((::espn::League) league),
                                  team ? this->fav_color_(league, r.teams[0].id) : 0);
  if (r.plan.duration_ms > ::espn::kWalkSampleMs)
    r.plan.duration_ms = ::espn::kWalkSampleMs;
  ESP_LOGI(TAG, "Setup screen: a sample of %s for %u ms", r.plan.text.c_str(), (unsigned) r.plan.duration_ms);
  return r.plan.duration_ms;
}

void GamedayComponent::apply_ops_(const std::vector<::espn::SetOp> &ops, bool announce, bool restore) {
  this->begin_batch_();  // the keys below share one flash write and one state build
  bool dirty = false;
  // The message card's keys are saved together, once.
  std::string msg_text, msg_url;
  uint8_t msg_keys = 0;
  int msg_every = -1;
  // So are the game events'.
  std::string hook_url;
  bool hook_url_set = false;
  int pregame = -1;
  // The weather's switch goes after its town, since a new town turns the
  // card on: "town=X&wxon=0" sets the town and leaves the card off.
  int wx_on = -1;
  // celebnow plays once the rest of the request is in.
  bool celeb_now = false;
  ::espn::TeamRef celeb_team;
  // So are the night schedule's.
  this->load_night_();
  ::espn::NightPrefs night = this->night_;
  ::espn::WakePrefs wake = this->wake_;
  PrefsFl fl = this->fl_;
  PrefsFlLooks fl_looks = this->fl_looks_;
  PrefsWxSrc wx_src = this->wx_own_.saved;
  PrefsF1 f1 = this->f1_data_.prefs;
#if RACING_BOARDS()
  ::espn::BoardDriver racer[::espn::kBoards];
  for (uint8_t i = 0; i < ::espn::kBoards; i++)
    racer[i] = this->boards_.of[i].driver;
#endif
  uint8_t golf_scenes = 0;  // the golf page's scenes, 0 for no change
  int golf_look = -1;       // its look, -1 for no change
  int golf_moments = -1;   // the golf page's moments on (1) or off (0), -1 for no change
  ::espn::UfcFollow ufc = this->ufc_.follow;
  // list= with lists= names the playlist playing after the change (a rename
  // loses it by name); it doesn't switch to Favorite teams, as list= alone does.
  // sport= picking a sport row takes over list= in the same request (the
  // page sends list=0 with it); sport=none with list= leaves it to list=.
  bool with_lists = false, sport_pick = false;
  int keep_list = -1, post_mode = -1;
  for (const auto &op : ops) {
    if (op.kind == ::espn::SetKind::MODE)
      post_mode = op.value;
    with_lists = with_lists || op.kind == ::espn::SetKind::LISTS;
    // A tournament row picked takes the place of a list the same way.
    sport_pick = sport_pick || ((op.kind == ::espn::SetKind::SPORT || op.kind == ::espn::SetKind::TOURNEY) &&
                                op.value != 0);
    if (op.kind == ::espn::SetKind::LIST)
      keep_list = op.value;
  }
  for (const auto &op : ops) {
    switch (op.kind) {
      case ::espn::SetKind::MODE:
        this->clear_held_(true);  // a mode picked lets go of a button in use
        this->set_mode_((uint8_t) op.value);
        break;
      case ::espn::SetKind::ROTATE:
        this->set_rotate_minutes(op.value);
        break;
      case ::espn::SetKind::ROTSEC:
        this->set_rotate_seconds(op.value);
        break;
      case ::espn::SetKind::LOCKON:
        this->set_lockon_minutes(op.value);
        break;
      case ::espn::SetKind::RELEASE:
        this->set_release_seconds(op.value);
        break;
      case ::espn::SetKind::TV_DELAY:
        this->set_tv_delay(op.value);
        break;
      case ::espn::SetKind::TV_SYNC:
        this->tv_sync(op.on);
        break;
      case ::espn::SetKind::TV_PICK:
        this->tv_pick(op.value);
        break;
      case ::espn::SetKind::TV_REJECT:
        this->tv_reject();
        break;
      case ::espn::SetKind::COLLIDE:
        this->set_collision_alternate(op.on);
        break;
      case ::espn::SetKind::TODAY:
        this->set_today_only(op.on);
        break;
      case ::espn::SetKind::JUMP:
        this->set_jump_to_action(op.on);
        break;
      case ::espn::SetKind::BANNER:
        this->set_score_banner(op.on);
        break;
      case ::espn::SetKind::FAVTAKE:
        this->set_favorites_take_over(op.on);
        break;
      case ::espn::SetKind::LIVE:
        this->set_live_mask_(op.mask);
        break;
      case ::espn::SetKind::LIVESP:
        this->set_live_sports((uint8_t) op.mask);
        break;
      case ::espn::SetKind::GAMES:
        this->set_games_at_once(op.value);
        break;
      case ::espn::SetKind::GAMES_LOOK:
        this->set_games_look(op.value);
        break;
      case ::espn::SetKind::FAVS: {
        for (const auto &bad : op.refused)
          ESP_LOGW(TAG, "Bad favorite '%s'", bad.c_str());
        std::vector<std::pair<uint8_t, uint32_t>> list;
        for (const auto &t : op.teams)
          list.emplace_back(t.league, t.id);
        this->set_favorites_(list, restore);
        this->put_fav_names_(op.teams, op.names);
        break;
      }
      case ::espn::SetKind::FAV_SLOT:
        this->set_favorite_(op.slot, op.team.league, op.team.id);
        break;
      case ::espn::SetKind::LISTS:
        this->set_lists_(::espn::parse_lists(op.text, FAV_MAX), keep_list, restore);
        break;
      case ::espn::SetKind::KEEPFAV:
        this->keep_favorite_(op.team.league, op.team.id);
        break;
      case ::espn::SetKind::CELEB_NOW:
        celeb_now = true;
        celeb_team = op.team;
        break;
      case ::espn::SetKind::WALK:
      case ::espn::SetKind::HOMETEAMS:
      case ::espn::SetKind::OFFER:
        break;  // apply_set_'s, around the rest of the request (walk_set_)
      case ::espn::SetKind::REMOTE: {
        ::espn::RemoteTarget t;
        if (::espn::remote_parse(op.text, t))
          this->set_remote_(op.slot, t);
        break;
      }
      case ::espn::SetKind::LIST:
        if (with_lists || sport_pick)
          break;  // set_lists_ or the sport row took it
        if (op.value > this->prefs9_.count)
          ESP_LOGW(TAG, "No playlist %d", op.value);
        else
          this->set_active_list_((uint8_t) op.value, announce && (op.value != this->prefs9_.active ||
                                                                  this->prefs9_.sport != 0 || this->prefs_tourney_.tourney != 0 ||
                                                                  !this->favorites_mode_()));
        break;
      case ::espn::SetKind::SPORT:
        if (op.value != 0)
          this->set_sport_row_((uint8_t) op.value,
                               announce && (op.value != this->prefs9_.sport || !this->favorites_mode_()));
        else if (keep_list < 0 && this->prefs9_.sport != 0 &&
                 ::espn::sport_stop_keeps_mode(post_mode, (uint8_t) Mode::FAVORITES)) {
          this->stop_sport_row_();
          dirty = true;  // nothing else rebuilds the state when the mode is the one it was
        }
        else if (keep_list < 0 && this->prefs9_.sport != 0)
          this->set_active_list_(0, announce);
        break;
      case ::espn::SetKind::TOURNEY:
        // As sport: none stops the row playing, keeping a mode the same post set.
        if (op.value != 0)
          this->set_tourney_row_((uint8_t) op.value,
                                 announce && (op.value != this->prefs_tourney_.tourney || !this->favorites_mode_()));
        else if (keep_list < 0 && this->prefs_tourney_.tourney != 0 &&
                 ::espn::sport_stop_keeps_mode(post_mode, (uint8_t) Mode::FAVORITES)) {
          this->stop_sport_row_();
          dirty = true;
        }
        else if (keep_list < 0 && this->prefs_tourney_.tourney != 0)
          this->set_active_list_(0, announce);
        break;
      case ::espn::SetKind::TZ:
        this->select_timezone(::espn::kTimezones[op.value].name);
        break;
      case ::espn::SetKind::TZ_AUTO:
        this->set_tz_auto(op.on);
        dirty = true;
        break;
      case ::espn::SetKind::DOWN:
        this->set_ticker_down_distance(op.on);
        break;
      case ::espn::SetKind::COUNT:
        this->set_ticker_baseball_count(op.on);
        break;
      case ::espn::SetKind::MATCH:
        this->set_ticker_soccer_stats(op.on);
        break;
      case ::espn::SetKind::PLAY:
        this->set_ticker_last_play(op.on);
        break;
      case ::espn::SetKind::ODDS:
        this->set_ticker_odds(op.on);
        break;
      case ::espn::SetKind::LEADERS:
        this->set_ticker_leaders(op.on);
        break;
      case ::espn::SetKind::CATCHUP:
        this->set_catchup(op.on);
        break;
      case ::espn::SetKind::SCORES:
        this->set_ticker_scores(op.on);
        break;
      case ::espn::SetKind::FIELD:
        this->set_field_strip(op.on);
        break;
      case ::espn::SetKind::WINBAR:
        this->set_win_chance(op.on);
        break;
      case ::espn::SetKind::SPARK:
        // The score margin chart is gone. Apps from before still send it.
        break;
      case ::espn::SetKind::OPP:
        this->set_opponent_splashes(op.on);
        break;
      case ::espn::SetKind::BIGPLAYS:
        this->set_big_plays(op.on);
        break;
      case ::espn::SetKind::TEAM_UP:
        this->set_team_(op.value, nullptr);
        dirty = true;
        break;
      case ::espn::SetKind::TEAM_WORD:
        this->set_team_(-1, &op.text);
        dirty = true;
        break;
      case ::espn::SetKind::TEAM_ASK:
        this->set_team_(-1, nullptr, op.on ? 0 : 1);
        dirty = true;
        break;
      case ::espn::SetKind::RECORDS:
        this->set_records_live((::espn::RecordsLive) op.value);
        break;
      case ::espn::SetKind::FX_LISTS:
        this->set_fx_lists_(op.text, restore);
        break;
      case ::espn::SetKind::FX_LIST:
        if (op.value > this->fx_().store.count)
          ESP_LOGW(TAG, "No effect playlist %d", op.value);
        else
          this->play_fx_list_((uint8_t) op.value);
        break;
      case ::espn::SetKind::ROTS:
        this->set_rotations_(op.text);
        break;
      case ::espn::SetKind::ROT:
        this->set_rotation_(op.on);
        break;
      case ::espn::SetKind::ROT_GO:
        this->rot_show_now_(op.value, op.text, false);
        break;
      case ::espn::SetKind::ROT_HOLD:
        if (op.value == 0)
          this->rot_play_on_();
        else
          this->rot_show_now_(op.value, op.text, true);
        break;
      case ::espn::SetKind::CELEBRATE:
        this->set_celebrations((::espn::CelebLevel) op.value);
        break;
      case ::espn::SetKind::BEST:
        this->set_best_game(op.on);
        break;
      case ::espn::SetKind::BOOTADDR:
        this->set_show_boot_address(op.on);
        break;
      case ::espn::SetKind::COUNTDOWN:
        this->set_countdown(op.on);
        break;
      case ::espn::SetKind::TOP25:
        this->set_top25(op.on);
        break;
      case ::espn::SetKind::NEWS:
        this->set_news(op.on);
        break;
      case ::espn::SetKind::GAMELEADERS:
        this->set_game_leaders(op.on);
        break;
      case ::espn::SetKind::CARDS:
        for (const auto &id : op.refused)
          ESP_LOGW(TAG, "Between games: no card %s here, leaving it", id.c_str());
        for (const auto &r : ::espn::kCards)
          if (op.mask & ::espn::card_bit(r.card))
            this->set_card(r.card, (op.value & ::espn::card_bit(r.card)) != 0);
        break;
      case ::espn::SetKind::CD_NAME:
        this->set_custom_countdown_name(op.text);
        break;
      case ::espn::SetKind::CD_DATE:
        this->set_custom_countdown_day(op.ymd);
        break;
      case ::espn::SetKind::AUTOUPD:
        this->set_auto_update(op.on);
        break;
      case ::espn::SetKind::BETA:
        this->set_follow_beta(op.on);
        break;
      case ::espn::SetKind::PANELS:
        if (this->panels_ != nullptr)
          this->panels_->set_shape((uint8_t) op.value, (uint8_t) op.mask);
        dirty = true;  // a saved shape shows before the restart, so the page's read back finds it
        break;
      case ::espn::SetKind::BIG:
        if (this->panels_ != nullptr)
          this->panels_->set_big((uint8_t) op.value);
        dirty = true;  // a screen that doesn't restart for it reports the new word right away
        break;
      case ::espn::SetKind::SERPENTINE:
        if (this->panels_ != nullptr)
          this->panels_->set_serpentine(op.on);
        dirty = true;  // one row doesn't restart for it, so the state says so now
        break;
      case ::espn::SetKind::MSG:
        msg_text = op.text;
        msg_keys |= 1;
        break;
      case ::espn::SetKind::MSGURL:
        msg_url = op.text;
        msg_keys |= 2;
        break;
      case ::espn::SetKind::MSGEVERY:
        msg_every = op.value;
        break;
      case ::espn::SetKind::NICK:
        this->set_nick_(op.text);
        break;
      case ::espn::SetKind::ADDR:
        this->set_addr_(op.text);
        break;
      case ::espn::SetKind::HOOK:
        hook_url = op.text;
        hook_url_set = true;
        break;
      case ::espn::SetKind::PREGAME:
        pregame = op.value;
        break;
      case ::espn::SetKind::TOWN:
        this->set_town(op.text);
        break;
      case ::espn::SetKind::WXON:
        wx_on = op.on ? 1 : 0;
        break;
      case ::espn::SetKind::WXUNIT:
        this->set_wx_unit((uint8_t) op.value);
        break;
      case ::espn::SetKind::WXLINE:
        this->set_wx_line((::espn::WxHold) op.value);
        break;
      case ::espn::SetKind::WXLOOK:
        this->set_wx_look((uint8_t) op.value);
        break;
      case ::espn::SetKind::WXSRC:
        wx_src.src = (uint8_t) op.value;
        break;
      case ::espn::SetKind::WXKEY:
        // wxsrc comes first in a request (kSetKeys), so this is its key
        if (char *key = wx_src.key()) {
          memset(key, 0, ::espn::kFlTextMax + 1);
          memcpy(key, op.text.data(), std::min(op.text.size(), (size_t) ::espn::kFlTextMax));
        }
        break;
      case ::espn::SetKind::LEADERBOARDS: {
        for (const auto &bad : op.refused)
          ESP_LOGW(TAG, "Leaderboards: no %s here, leaving it", bad.c_str());
        ::espn::LeaderboardsText t;
        t.on = (uint32_t) op.value;
        t.named = op.named;
        this->set_leaderboards_(::espn::leaderboards_apply(this->leaderboards_, t));
        break;
      }
      case ::espn::SetKind::NIGHT:
        night.on = op.on ? 1 : 0;
        break;
      case ::espn::SetKind::NIGHT_START:
        night.start = (uint16_t) op.value;
        break;
      case ::espn::SetKind::NIGHT_END:
        night.end = (uint16_t) op.value;
        break;
      case ::espn::SetKind::NIGHT_SCREEN:
        night.screen_off = op.on ? 0 : 1;
        break;
      case ::espn::SetKind::NIGHT_LEVEL:
        night.level = (uint8_t) op.value;
        break;
      case ::espn::SetKind::WAKE:
        wake.on = op.on ? 1 : 0;
        break;
      case ::espn::SetKind::WAKE_LEAD:
        wake.lead = (uint8_t) op.value;
        break;
      case ::espn::SetKind::AFTER:
        wake.after = (uint8_t) op.value;
        break;
      case ::espn::SetKind::HOLIDAYFX:
        wake.noholiday = op.on ? 0 : 1;
        break;
      case ::espn::SetKind::TAKEOVER:
        wake.notake = op.on ? 0 : 1;
        break;
      case ::espn::SetKind::CLOCK_LOOK:
        wake.clock_look = ::espn::clk_look_saved((uint8_t) op.value);
        break;
      case ::espn::SetKind::CLOCK_DATE:
        wake.clock_nodate = op.on ? 0 : 1;
        break;
      case ::espn::SetKind::CLOCK_WX:
        wake.clock_wx = op.on ? 1 : 0;
        break;
      case ::espn::SetKind::FL_RADIUS:
        fl.rad = (uint8_t) op.value;
        break;
      case ::espn::SetKind::FL_FACE:
        fl.face = (uint8_t) op.value;
        break;
      case ::espn::SetKind::FL_LOOK:
        fl_looks.looks = ::espn::fl_looks_of_pick((uint8_t) op.value);
        fl.look = (uint8_t) op.value;
        break;
      case ::espn::SetKind::FL_LOOKS:
        fl_looks.looks = (uint8_t) op.mask;
        fl.look = ::espn::fl_pick_of_looks(fl_looks.looks);
        break;
      case ::espn::SetKind::FL_SIDE:
        fl_looks.side = (uint8_t) op.value;
        break;
      case ::espn::SetKind::FL_RARE:
        fl.rare = (uint8_t) op.value;
        break;
      case ::espn::SetKind::FL_KIND:
        fl.kind = (uint8_t) op.value;
        break;
      case ::espn::SetKind::FL_EMPTY:
        fl.empty = (uint8_t) op.value;
        break;
      case ::espn::SetKind::FL_ISS:
        fl.no_iss = op.on ? 0 : 1;
        break;
      case ::espn::SetKind::FL_EVERY:
        fl.every = (uint8_t) op.value;
        break;
      case ::espn::SetKind::FL_RX:
        memset(fl.rx, 0, sizeof(fl.rx));
        memcpy(fl.rx, op.text.data(), std::min(op.text.size(), sizeof(fl.rx) - 1));
        break;
      case ::espn::SetKind::FL_KEY:
        memset(fl.key, 0, sizeof(fl.key));
        memcpy(fl.key, op.text.data(), std::min(op.text.size(), sizeof(fl.key) - 1));
        break;
      case ::espn::SetKind::F1_SCENES:
        f1.scenes = (uint8_t) (op.mask & ::espn::kF1AllScenes);
        break;
      case ::espn::SetKind::F1_MOMENTS:
        f1.moments = op.on ? 1 : 0;
        break;
      case ::espn::SetKind::F1_LOOK:
        f1.look = (uint8_t) op.value;
        break;
      case ::espn::SetKind::F1_DRIVER:
        memset(f1.driver, 0, sizeof(f1.driver));
        memcpy(f1.driver, op.text.data(), std::min(op.text.size(), sizeof(f1.driver) - 1));
        break;
      case ::espn::SetKind::GOLF_SCENES:
        golf_scenes = (uint8_t) op.mask;
        break;
      case ::espn::SetKind::GOLF_LOOK:
        golf_look = op.value;
        break;
      case ::espn::SetKind::GOLF_MOMENTS:
        golf_moments = op.on ? 1 : 0;
        break;
      case ::espn::SetKind::UFC_CARDS:
        ufc.cards = (uint8_t) op.value;
        break;
      case ::espn::SetKind::UFC_FIGHTERS:
        ::espn::ufc_fighters_from(op.text, ufc);
        break;
#if LEAGUE_PFL()
      case ::espn::SetKind::PFL_CARDS:
        ::espn::pfl_cards_set(ufc, (uint8_t) op.value);
        break;
#endif
#if LEAGUE_NASCAR()
      case ::espn::SetKind::NASCAR_DRIVER:
        ::espn::board_driver_from(op.text, racer[::espn::board_at(::espn::SportUp::NASCAR)]);
        break;
#endif
#if LEAGUE_INDYCAR()
      case ::espn::SetKind::INDYCAR_DRIVER:
        ::espn::board_driver_from(op.text, racer[::espn::board_at(::espn::SportUp::INDYCAR)]);
        break;
#endif
    }
  }
  if (::espn::night_keep_hours(night, this->night_))
    ESP_LOGW(TAG, "Night schedule: start and end can't be the same time; keeping %s to %s",
             ::espn::night_clock12(night.start).c_str(), ::espn::night_clock12(night.end).c_str());
  this->set_night_(night);
  this->set_wake_(wake);
  this->set_fl_(fl);
  this->set_fl_looks_(fl_looks);
  this->set_wx_src_(wx_src);
  this->set_f1_(f1);
#if RACING_BOARDS()
  for (uint8_t i = 0; i < ::espn::kBoards; i++)
    this->set_board_driver_(this->boards_.of[i], racer[i]);
#endif
  if (golf_scenes != 0)
    this->set_golf_scenes_(golf_scenes);
  if (golf_look >= 0)
    this->set_golf_look_((uint8_t) golf_look);
  if (golf_moments >= 0)
    this->set_golf_moments_(golf_moments == 1);
  this->set_ufc_follow_(ufc);
  if (hook_url_set || pregame >= 0)
    this->set_hook_(hook_url_set ? &hook_url : nullptr, pregame);
  if (wx_on >= 0)
    this->set_weather(wx_on == 1);
  if (msg_keys != 0 || msg_every >= 0)
    this->set_msg_((msg_keys & 1) ? &msg_text : nullptr, (msg_keys & 2) ? &msg_url : nullptr, msg_every);
  if (dirty)
    this->rebuild_state_(&this->last_fields_);
  this->end_batch_();
  if (celeb_now)
    this->celebrate_now_(celeb_team.league, celeb_team.id);
}

// The import's body, or a picture's, arrives here in pieces before
// handleRequest. The web server hands over a body that isn't a form on its
// own path (the form posts of /gameday/set never come here), one request at
// a time.
void GamedayComponent::handleBody(AsyncWebServerRequest *request, uint8_t *data, size_t len, size_t index,
                                  size_t total) {
  if (request_path(request) == StringRef("/gameday/preview")) {
    this->preview_in_.add(data, len, index, total);
    return;
  }
  if (request_path(request) == StringRef("/gameday/library")) {
    this->library_body_(data, len, index, total);  // written to a file as it arrives
    return;
  }
  if (request_path(request) == StringRef("/gameday/picture")) {
    if (index == 0) {
      PsString().swap(this->picture_body_);
      if (total <= ::espn::kPicMaxBytes)
        this->picture_body_.reserve(total);
    }
    if (total <= ::espn::kPicMaxBytes)
      this->picture_body_.append((const char *) data, len);
    return;
  }
  if (request_path(request) != StringRef("/gameday/settings"))
    return;
  if (index == 0) {
    PsString().swap(this->settings_body_);
    if (total <= ::espn::kSettingsMaxBytes)
      this->settings_body_.reserve(total);
  }
  if (total <= ::espn::kSettingsMaxBytes)
    this->settings_body_.append((const char *) data, len);
}

void GamedayComponent::handle_settings_(AsyncWebServerRequest *request) {
  if (request->method() == HTTP_GET) {
    // From the cached state document, built on the main loop, so nothing
    // here reads a setting while the loop changes it.
    uint32_t sched = 0;
    PsString state = this->current_state_json_(&sched);
    JsonDocument in(::espn::detail::json_allocator());
    // Before the first build the document is "{}", and a backup of it would be empty.
    if (deserializeJson(in, state.data(), state.size()) != DeserializationError::Ok || in["mode"].isNull()) {
      request->send(500, "application/json", "{\"error\":\"not ready\"}");
      return;
    }
    JsonDocument out(::espn::detail::json_allocator());
    int brightness = this->display_ != nullptr ? (int) this->display_level() : -1;
    int scroll =
        this->scroll_number_ != nullptr && this->scroll_number_->has_state() ? (int) this->scroll_number_->state : -1;
    ::espn::LeagueMask live;  // not in the state: its live list is what the panel scans now
    {
      // Last: a pick the main loop applies while the state is read above is in.
      std::lock_guard<std::mutex> lock(this->state_mutex_);
      live = this->live_backup_;
    }
    ::espn::settings_from_state(in.as<JsonObjectConst>(), live, brightness, scroll, out, sched);
    PsString body;  // a few KB with 16 favorites and their playlists
    serializeJson(out, body);
    request->send(200, "application/json", body.c_str());
    return;
  }
  if (request->method() != HTTP_POST) {
    request->send(400, "application/json", "{\"error\":\"GET or POST\"}");
    return;
  }
  PsString body;
  body.swap(this->settings_body_);
  size_t length = request->contentLength();
  // 400, not 413: ESPHome's web server sends any code it has no name for as 500.
  if (length > ::espn::kSettingsMaxBytes) {
    request->send(400, "application/json", "{\"error\":\"That file is too big to be a settings backup.\"}");
    return;
  }
  ::espn::SettingsImport in;
  {
    JsonDocument doc(::espn::detail::json_allocator());
    // A body left from a request that broke off doesn't match this one's length.
    if (body.empty() || body.size() != length ||
        deserializeJson(doc, body.data(), body.size()) != DeserializationError::Ok) {
      in.error = "Not a settings backup.";
    } else {
      ::espn::SettingsTarget target;
      target.name = this->hostname();
      {
        // The nickname and address from the cached state document: this runs on
        // the web server's task, and the main loop owns both.
        JsonDocument filter(::espn::detail::json_allocator()), state(::espn::detail::json_allocator());
        filter["nick"] = true;
        filter["addr"] = true;
        PsString json = this->current_state_json_();
        if (deserializeJson(state, json.data(), json.size(), DeserializationOption::Filter(filter)) == DeserializationError::Ok) {
          target.nick = state["nick"] | "";
          target.addr = state["addr"] | "";
        }
      }
      target.fav_max = FAV_MAX;
      if (this->panels_ != nullptr) {
        target.panels = this->panels_->cols();
        target.max_panels = this->panels_->max_cols();
        target.big = this->panels_->big();
        target.serpentine = this->panels_->serpentine();
        target.rows = this->panels_->rows();
        target.max_rows = this->panels_->max_rows();
      }
#if defined(USE_UPDATE)
      target.autoupd = true;
#endif
#ifdef GAMEDAY_BETA_CHANNEL
      target.beta = true;
#endif
      target.brightness = this->display_ != nullptr;
      target.scroll = this->scroll_number_ != nullptr;
      ::espn::parse_settings(doc.as<JsonVariantConst>(), target, in);
    }
  }
  std::string reply = ::espn::settings_reply(in);
  if (!in.error.empty()) {
    ESP_LOGW(TAG, "Settings import refused: %s", in.error.c_str());
    request->send(400, "application/json", reply.c_str());
    return;
  }
  this->defer([this, in]() { this->apply_settings_(in); });
  request->send(200, "application/json", reply.c_str());
}

void GamedayComponent::apply_settings_(const ::espn::SettingsImport &in) {
  ESP_LOGI(TAG, "Settings import: %u settings, %u left out", (unsigned) in.ops.size(), (unsigned) in.skipped.size());
  // The key and the length only: an entry's value can be a list name or a
  // refused link, and warnings go into the problem report. The import's
  // reply already listed them in full for the owner.
  for (const auto &s : in.skipped) {
    const size_t eq = s.find('=');
    if (eq == std::string::npos)
      ESP_LOGW(TAG, "Left out of the import: %s", s.c_str());
    else
      ESP_LOGW(TAG, "Left out of the import: %.*s, %u bytes", (int) eq, s.c_str(), (unsigned) (s.size() - eq - 1));
  }
  for (const auto &k : in.kept)
    ESP_LOGI(TAG, "Kept this panel's own %s", k.c_str());
  // One flash write for the whole restore, the Display light's brightness and
  // Scroll Speed included, so a panel unplugged right after "Restored" keeps it.
  // One state build too, so no reader gets a half-restored document.
  this->begin_batch_();
  this->apply_ops_(in.ops, false, in.backup);
  // A restored pick lets go of a schedule's playlist, as on a new panel: the
  // next tick starts the hours again and goes back to the restored pick when
  // they end. Left on, the schedule takes the restored pick for one made
  // during the hours and stays off until its next hours.
  const bool on_now = this->scheduled_now_() == this->prefs10_.sched_applied;
  if (::espn::sched_lets_go(::espn::settings_picks(in), this->prefs10_.sched_applied, this->prefs9_.active,
                            this->sched_other_(), this->prefs9_.sport, this->prefs_tourney_.tourney, on_now)) {
    Prefs10 &p = this->prefs10_;
    const ::espn::SchedBack keep = ::espn::sched_let_go_playing(
        p.sched_applied, this->prefs9_.active, this->prefs9_.sport, this->prefs_tourney_.tourney,
        ::espn::schedule_back({(uint8_t) p.sched_before, p.sched_sport, p.sched_tourney}, this->sport_rows_(),
                              this->tourney_rows_()),
        on_now);
    if (keep.list != this->prefs9_.active || keep.sport != this->prefs9_.sport ||
        keep.tourney != this->prefs_tourney_.tourney)
      this->save_playing_(keep.list, keep.sport, keep.tourney);
    p.sched_applied = p.sched_before = 0;
    p.sched_sport = p.sched_mode = p.sched_tourney = p.sched_pending = 0;
    this->pref10_.save(&p);
    ESP_LOGI(TAG, "Schedule: restored pick, the hours start again");
    this->rebuild_state_(&this->last_fields_);
  }
  if (in.brightness >= 0)
    this->set_display_level(in.brightness);
  if (in.scroll >= 0 && this->scroll_number_ != nullptr)
    this->scroll_number_->make_call().set_value((float) in.scroll).perform();
  this->sync_gate_.request();
  this->end_batch_();
}

}  // namespace gameday
}  // namespace esphome
