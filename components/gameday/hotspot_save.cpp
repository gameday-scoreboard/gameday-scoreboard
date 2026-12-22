// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#include "esphome/core/defines.h"
#ifdef USE_CAPTIVE_PORTAL

// The hotspot page's Save and its bare address, in a file of their own like
// the problem report page (report_page.cpp), so gameday.cpp doesn't grow for
// a handler that only runs during setup.

#include "gameday.h"

#include <cstring>

#include <lwip/sockets.h>

#include "esphome/components/captive_portal/captive_portal.h"
#include "esphome/components/wifi/wifi_component.h"
#include "esphome/core/log.h"

#include "hotspot_page.h"

#ifdef USE_GAMEDAY_SAVED_NETWORKS
#include "esphome/components/saved_networks/saved_networks.h"
#endif

namespace esphome {
namespace gameday {

static const char *const TAG = "gameday";

// Whether the request came in on the hotspot. Told by the panel's own address
// on the connection, not by the phone's: some home routers hand out
// 192.168.4.x too, but the panel is never the hotspot's .1 there.
static bool on_hotspot(httpd_req_t *req) {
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

// Answers two requests while the hotspot page is up: its Save, and "/" on the
// hotspot, which gets the setup page where the web server would send the
// device page. A handler of its own because it has to be asked first: the web
// server claims "/" and is added before GamedayComponent's setup, and on a
// panel with no network saved the captive portal, which claims every GET, is
// added before both.
class HotspotHandler : public AsyncWebHandler {
 public:
  explicit HotspotHandler(GamedayComponent *parent) : parent_(parent) {}
  bool canHandle(AsyncWebServerRequest *request) const override {
    if (request->method() != HTTP_GET || captive_portal::global_captive_portal == nullptr ||
        !captive_portal::global_captive_portal->is_active())
      return false;
    httpd_req_t *req = *request;
    return path_is(req->uri, "/wifisave") || (path_is(req->uri, "/") && on_hotspot(req));
  }
  void handleRequest(AsyncWebServerRequest *request) override {
    if (path_is(static_cast<httpd_req_t *>(*request)->uri, "/wifisave")) {
      this->parent_->handle_hotspot_save_(request);
    } else {
      captive_portal::global_captive_portal->handleRequest(request);
    }
  }

 protected:
  GamedayComponent *parent_;
};

// Called as the components are configured, before any setup, so it is first
// in the web server's list.
void GamedayComponent::add_hotspot_handler_() {
  this->base_->add_handler_without_auth(new HotspotHandler(this));  // NOLINT(cppcoreguidelines-owning-memory)
}

// The answer to a Save with no network picked, or a name or password too
// long to keep: nothing was saved, and the button goes back to the list.
static const char NOT_SAVED_PAGE[] =
    "<!doctype html><html lang=en><head><meta charset=utf-8>"
    "<meta name=viewport content=\"width=device-width,initial-scale=1\"><title>Game Day</title><style>"
    "body{margin:0;padding:28px 18px;background:#0b0f14;color:#e8ecf1;font:17px/1.45 system-ui,sans-serif;"
    "text-align:center}h1{font-size:26px;margin:8px 0 12px}p{color:#b0b8c4;margin:0 auto 14px;max-width:340px}"
    "a.go{display:block;margin:26px auto;max-width:340px;padding:18px 12px;border-radius:14px;"
    "background:#ffd000;color:#000;font-size:21px;font-weight:700;text-decoration:none}"
    "</style></head><body><h1>Not saved</h1><p>Pick your Wi-Fi from the list, check its password, and tap Save "
    "again.</p><a class=go href=\"/\">Back to the list</a></body></html>";

// Saved the way ESPHome's own page saves it (captive_portal.cpp), on the
// main loop, and through the saved networks when the build has them, which
// refuse a blank name and put the others back if it doesn't connect; the
// reply is the page with the button to the panel.
void GamedayComponent::handle_hotspot_save_(AsyncWebServerRequest *request) {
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
  ESP_LOGI(TAG, "Hotspot page: saved '%s', answering with the button to the panel's page", ssid.c_str());
  request->send(200, "text/html", ::espn::hotspot_saved_page(ssid, this->hostname()).c_str());
}

}  // namespace gameday
}  // namespace esphome

#endif  // USE_CAPTIVE_PORTAL
