// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#include "esphome/core/defines.h"
#ifdef USE_CAPTIVE_PORTAL

// The hotspot page's Save, its bare address and its fix mode, in a file of
// their own like the problem report page (report_page.cpp), so gameday.cpp
// doesn't grow for handlers that only run on the hotspot.

#include "gameday.h"

#include <cstring>

#include <lwip/sockets.h>

#include "esphome/components/captive_portal/captive_portal.h"
#include "esphome/components/wifi/wifi_component.h"
#include "esphome/core/log.h"

#include "hotspot_page.h"
#include "site_guard.h"

#ifdef USE_GAMEDAY_SAVED_NETWORKS
#include "esphome/components/saved_networks/saved_networks.h"
#endif

namespace esphome {
namespace gameday {

static const char *const TAG = "gameday";

// Whether the request came in on the hotspot. Told by the panel's own address
// on the connection, not by the phone's: some home routers hand out
// 192.168.4.x too, but the panel is never the hotspot's .1 there.
bool on_hotspot(httpd_req_t *req) {
  sockaddr_storage local{};
  socklen_t len = sizeof(local);
  if (getsockname(httpd_req_to_sockfd(req), reinterpret_cast<sockaddr *>(&local), &len) != 0)
    return false;
  uint32_t addr = 0;
  if (local.ss_family == AF_INET)
    addr = reinterpret_cast<sockaddr_in *>(&local)->sin_addr.s_addr;
#if LWIP_IPV6
  // The server listens on IPv6, so an IPv4 connection's address is the last
  // four bytes of a mapped one (::ffff:192.168.4.1).
  else if (local.ss_family == AF_INET6)
    memcpy(&addr, reinterpret_cast<const uint8_t *>(&reinterpret_cast<sockaddr_in6 *>(&local)->sin6_addr) + 12,
           sizeof(addr));
#endif
  const esp_ip4_addr_t hotspot = wifi::global_wifi_component->wifi_soft_ap_ip();
  return addr != 0 && addr == hotspot.addr;
}

// The path is path, with or without a query. Read in place, as request_path
// in gameday.cpp does, to keep it off the HTTP task's stack.
static bool path_is(const char *uri, const char *path) {
  const size_t n = strlen(path);
  return strncmp(uri, path, n) == 0 && (uri[n] == '\0' || uri[n] == '?');
}

static bool portal_up() {
  return captive_portal::global_captive_portal != nullptr && captive_portal::global_captive_portal->is_active();
}

// The hotspot is up: the portal is, or the few seconds the hotspot outlasts it
// after a join.
static bool hotspot_up() {
  if (portal_up())
    return true;
#ifdef USE_GAMEDAY_SAVED_NETWORKS
  auto *nets = saved_networks::global_saved_networks;
  return nets != nullptr && nets->hotspot_held();
#else
  return false;
#endif
}

// A request on the hotspot under a name that isn't the panel's. The portal's
// DNS answers every name with the panel, so it is a phone's check for
// internet, or a website's page left open on the phone.
static bool other_name(AsyncWebServerRequest *request, GamedayComponent *parent) {
  if (!hotspot_up() || !on_hotspot(*request))
    return false;
  char own[::espn::kAddrMax + 1];
  parent->own_address(own);
  return !host_is_own(request, own);
}

// Whether a Save came from a page at the address it was sent to
// (site_guard.h). Not inlined, so the buffers leave the web server task's
// small stack before the network is saved.
static bool __attribute__((noinline)) from_own_page(AsyncWebServerRequest *request) {
  char host[::espn::kHostMax], referer[::espn::kRefererMax];
  const size_t n = request->get_header_to("Host", host);
  if (n == 0 || n == SIZE_MAX)
    return false;
  // A Referer is as long as the page's address. Only its start is compared,
  // so one cut to fit still answers.
  const esp_err_t err = httpd_req_get_hdr_value_str(*request, "Referer", referer, sizeof(referer));
  return (err == ESP_OK || err == ESP_ERR_HTTPD_RESULT_TRUNC) && ::espn::sent_by_own_page(host, referer);
}

#ifdef USE_GAMEDAY_SAVED_NETWORKS
// A page asked for on the hotspot of a panel that lost its saved network:
// "/", and the single names the captive portal would answer with its own page
// ("/wifi", a phone's "/generate_204"). The rest is the device page's:
// "/0.js", "/0.css", "/events", and "/sensor/<name>" and "/gameday/<name>" in
// two parts. /config.json is the portal's list of networks, which /wifi?list
// shows.
static bool is_hotspot_fix(AsyncWebServerRequest *request) {
  auto *nets = saved_networks::global_saved_networks;
  if (nets == nullptr || !(portal_up() || nets->hotspot_held()))
    return false;
  httpd_req_t *req = *request;
  const char *uri = req->uri;
  if (strcmp(uri, "/wifi?list") == 0) {
    // The portal answers it, and it is part of fixing the Wi-Fi too.
    nets->note_hotspot_list();
    return false;
  }
  if (path_is(uri, "/config.json") || path_is(uri, "/events") ||
      strncmp(uri, "/0.", 3) == 0)
    return false;
  const char *slash = uri[0] == '/' ? strchr(uri + 1, '/') : uri;
  if (slash != nullptr && slash < uri + strcspn(uri, "?"))
    return false;
  return on_hotspot(req) && nets->hotspot_fix(false).active;
}
#endif

// Answers the hotspot's requests: the page's Save, "/", which gets the setup
// page where the web server would send the device page, and every page of a
// panel that lost its saved network. A request under another name is sent to
// the hotspot's own address, so the setup page is only ever read there, and a
// page under a website's name never gets it. A handler of its own because it
// has to be asked first: the web server claims "/" and is added before
// GamedayComponent's setup, and on a panel with no network saved the captive
// portal, which claims every GET, is added before both.
class HotspotHandler : public AsyncWebHandler {
 public:
  explicit HotspotHandler(GamedayComponent *parent) : parent_(parent) {}
  bool canHandle(AsyncWebServerRequest *request) const override {
    if (request->method() != HTTP_GET)
      return false;
    if (other_name(request, this->parent_))
      return true;
#ifdef USE_GAMEDAY_SAVED_NETWORKS
    if (is_hotspot_fix(request))
      return true;
#endif
    httpd_req_t *req = *request;
    return portal_up() && (path_is(req->uri, "/wifisave") || (path_is(req->uri, "/") && on_hotspot(req)));
  }
  void handleRequest(AsyncWebServerRequest *request) override {
    if (other_name(request, this->parent_)) {
      request->redirect(::espn::HOTSPOT_HOME_URL);
      return;
    }
    if (portal_up() && path_is(static_cast<httpd_req_t *>(*request)->uri, "/wifisave")) {
      this->parent_->handle_hotspot_save_(request);
      return;
    }
#ifdef USE_GAMEDAY_SAVED_NETWORKS
    if (is_hotspot_fix(request)) {
      this->parent_->handle_hotspot_fix_(request);
      return;
    }
#endif
    captive_portal::global_captive_portal->handleRequest(request);
  }

 protected:
  GamedayComponent *parent_;
};

// Called as the components are configured, before any setup, so it is first
// in the web server's list after the site guard.
void GamedayComponent::add_hotspot_handler_() {
  this->base_->add_handler_without_auth(new HotspotHandler(this));  // NOLINT(cppcoreguidelines-owning-memory)
}

#ifdef USE_GAMEDAY_SAVED_NETWORKS
void GamedayComponent::handle_hotspot_fix_(AsyncWebServerRequest *request) {
  using wifi_list::TryState;
  auto *nets = saved_networks::global_saved_networks;
  const bool asking = path_is(static_cast<httpd_req_t *>(*request)->uri, "/wifitry");
  const auto fix = nets->hotspot_fix(asking);
  if (asking) {
    static const char *const STATES[] = {"none", "joining", "failed", "back"};
    char answer[sizeof(fix.ssid) + 10];
    snprintf(answer, sizeof(answer), "%s %s", STATES[(uint8_t) fix.state], fix.ssid);
    // The page may be open under another of the panel's addresses.
    httpd_resp_set_hdr(*request, "Access-Control-Allow-Origin", "*");
    request->send(200, "text/plain; charset=utf-8", answer);
    return;
  }
  PsString page;
  page.reserve(::espn::HOTSPOT_PAGE_MAX);
  if (fix.state == TryState::JOINING || fix.state == TryState::BACK) {
    ::espn::hotspot_joining_page(page, fix.ssid, this->hostname().c_str());
  } else {
    auto why = ::espn::FixReason::UNKNOWN;
    if (fix.state == TryState::FAILED) {
      why = ::espn::FixReason::DIDNT_JOIN;
    } else if (fix.reason == wifi_list::LostReason::NOT_SEEN) {
      why = ::espn::FixReason::NOT_SEEN;
    } else if (fix.reason == wifi_list::LostReason::JOIN_FAILS) {
      why = ::espn::FixReason::JOIN_FAILS;
    }
    // With the router off the page says the panel rejoins by itself, so it
    // keeps looking.
    if (why != ::espn::FixReason::NOT_SEEN)
      nets->note_hotspot_page();
    ::espn::hotspot_fix_form(page, fix.ssid, why);
  }
  httpd_resp_set_hdr(*request, "Cache-Control", "no-store");
  request->send(200, "text/html", page.c_str());
}
#endif

// The answer to a Save with no network picked, a name or password too long to
// keep, or one that didn't come from the panel's own page: nothing was saved,
// and the button goes back to the list.
static const char NOT_SAVED_PAGE[] =
    "<!doctype html><html lang=en><head><meta charset=utf-8>"
    "<meta name=viewport content=\"width=device-width,initial-scale=1\"><title>Game Day</title><style>"
    "body{margin:0;padding:28px 18px;background:#0b0f14;color:#e8ecf1;font:17px/1.45 system-ui,sans-serif;"
    "text-align:center}h1{font-size:26px;margin:8px 0 12px}p{color:#b0b8c4;margin:0 auto 14px;max-width:340px}"
    "a.go{display:block;margin:26px auto;max-width:340px;padding:18px 12px;border-radius:14px;"
    "background:#ffd000;color:#000;font-size:21px;font-weight:700;text-decoration:none}"
    "</style></head><body><h1>Not saved</h1><p>Pick your Wi-Fi from the list, check its password, and tap Save "
    "again.</p><a class=go href=\"/wifi?list\">Back to the list</a></body></html>";

// Saved the way ESPHome's own page saves it (captive_portal.cpp), on the
// main loop, and through the saved networks when the build has them, which
// refuse a blank name and put the others back if it doesn't connect; the
// reply is the page with the button to the panel. Only a Save from the
// panel's own page is taken.
void GamedayComponent::handle_hotspot_save_(AsyncWebServerRequest *request) {
  if (!from_own_page(request)) {
    ESP_LOGW(TAG, "Hotspot page: a Save that didn't come from the panel's own page; nothing saved");
    request->send(403, "text/html", NOT_SAVED_PAGE);
    return;
  }
  const std::string ssid = request->arg("ssid"), psk = request->arg("psk");
#ifdef USE_GAMEDAY_SAVED_NETWORKS
  auto *nets = saved_networks::global_saved_networks;
  const bool saved = nets != nullptr && nets->hotspot_save(ssid, psk);
#else
  // IEEE 802.11's limits, as the saved networks check them.
  const bool saved = !ssid.empty() && ssid.size() <= 32 && psk.size() <= 64;
  if (saved)
    this->defer([ssid, psk]() { wifi::global_wifi_component->save_wifi_sta(ssid, psk); });
#endif
  if (!saved) {
    ESP_LOGW(TAG, "Hotspot page: Save with no network picked, or a name or password too long; nothing saved");
    request->send(200, "text/html", NOT_SAVED_PAGE);
    return;
  }
#ifdef USE_GAMEDAY_SAVED_NETWORKS
  if (nets->hotspot_fix(false).active) {
    ESP_LOGI(TAG, "Hotspot page: trying '%s', and the page waits for it", ssid.c_str());
    // This answer is the page's first question, so a join before its next one
    // still finds it waiting
    nets->hotspot_fix(true);
    PsString page;
    page.reserve(::espn::HOTSPOT_PAGE_MAX);
    ::espn::hotspot_joining_page(page, ssid.c_str(), this->hostname().c_str());
    request->send(200, "text/html", page.c_str());
    return;
  }
#endif
  ESP_LOGI(TAG, "Hotspot page: joining '%s', answering with the button to the panel's page", ssid.c_str());
  request->send(200, "text/html", ::espn::hotspot_saved_page(ssid, this->hostname()).c_str());
}

}  // namespace gameday
}  // namespace esphome

#endif  // USE_CAPTIVE_PORTAL
