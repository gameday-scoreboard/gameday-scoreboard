// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#ifdef USE_ESP32

#include "cert_trust.h"

#include <atomic>
#include <cstring>

#include <esp_crt_bundle.h>
#include <esp_err.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <mbedtls/ssl.h>
#include <mbedtls/x509_crt.h>

#include "esphome/core/log.h"

// Every HTTPS connection sets up its certificate check with
// esp_crt_bundle_attach. The build wraps it (-Wl,--wrap=esp_crt_bundle_attach,
// __init__.py), so cert_trust.h's rules see each certificate after ESP-IDF's
// own check has.

static_assert(espn::kCertNotTrusted == MBEDTLS_X509_BADCERT_NOT_TRUSTED, "mbedTLS changed a flag");
static_assert(espn::kCertBadMd == MBEDTLS_X509_BADCERT_BAD_MD, "mbedTLS changed a flag");
static_assert(espn::kCertVerifyFailed == MBEDTLS_ERR_X509_CERT_VERIFY_FAILED, "mbedTLS changed an error");

static const char *const TAG = "gameday.cert";

namespace {

// ESPHome's update check runs on a task of its own with this name.
const char *const UPDATE_TASK = "update_task";

// The handshake running on this task.
thread_local espn::CertCheck t_check;

// Seconds since the start of each source's last unverified read, 0 for none.
std::atomic<uint32_t> s_unverified_at[espn::kSources];
std::atomic<bool> s_update_refused{false};

uint32_t now_s() { return (uint32_t) (esp_timer_get_time() / 1000000) + 1; }

bool on_update_task() { return strcmp(pcTaskGetName(nullptr), UPDATE_TASK) == 0; }

}  // namespace

// ESP-IDF's own check (esp_crt_bundle.c). Not in its header.
extern "C" int esp_crt_verify_callback(void *buf, mbedtls_x509_crt *crt, int depth, uint32_t *flags);
extern "C" esp_err_t __real_esp_crt_bundle_attach(void *conf);

static int verify(void *buf, mbedtls_x509_crt *crt, int depth, uint32_t *flags) {
  const espn::Source source = espn::source_here();
  const int ret = t_check.step(esp_crt_verify_callback(buf, crt, depth, flags), depth, flags, source);
  if (t_check.refused() && on_update_task())
    s_update_refused = true;
  if (t_check.refused() && source == espn::Source::CLOCK && espn::clock_refusal.refused())
    ESP_LOGW(TAG, "Couldn't verify ESPN's server, so the clock isn't set from it");
  if (depth == 0 && t_check.unverified()) {
    const uint32_t now = now_s();
    if (!espn::unverified_lately(s_unverified_at[(int) source].exchange(now), now))
      ESP_LOGW(TAG, "Couldn't verify the server for %s, reading it anyway", espn::source_word(source));
  }
  return ret;
}

extern "C" esp_err_t __wrap_esp_crt_bundle_attach(void *conf) {
  const esp_err_t err = __real_esp_crt_bundle_attach(conf);
  if (err != ESP_OK || conf == nullptr)
    return err;
  t_check = {};
  // This look got as far as the server, so its own answer counts now
  if (on_update_task())
    s_update_refused = false;
  mbedtls_ssl_conf_verify(static_cast<mbedtls_ssl_config *>(conf), verify, nullptr);
  return ESP_OK;
}

namespace espn {

Unverified unverified_now(bool clock_set) {
  // Each time is read before the clock: one a read sets in between would be
  // ahead of it, and look long past.
  const auto lately = [](Source s) {
    const uint32_t at = s_unverified_at[(int) s].load();
    return unverified_lately(at, now_s());
  };
  return {lately(Source::SCORES), lately(Source::LOGOS), lately(Source::FORECAST),
          clock_refusal.last_read() && !clock_set, s_update_refused.load()};
}
bool handshake_unverified() { return t_check.unverified(); }
void forget_update_refusal() { s_update_refused = false; }

}  // namespace espn

#endif  // USE_ESP32
