// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.

// Answers requests only at the panel's own addresses (site_guard.h), for every
// route: ours, ESPHome's entities and the page itself. On the hotspot a page
// asked for under another name is sent to the hotspot's own address. ESPHome's
// web server checks the Origin (GuardMiddlewareHandler, web_server_base.cpp).

#include "gameday.h"

#include <cstring>

#include "esphome/core/application.h"

#include "hotspot_page.h"
#include "site_guard.h"

namespace esphome {
namespace gameday {

// Not inlined, so the header's copy leaves the web server task's small stack
// before the request goes on to its own handler.
static bool __attribute__((noinline)) host_ok(AsyncWebServerRequest *request, const char *own) {
  char host[::espn::kHostMax];
  const size_t n = request->get_header_to("Host", host);
  if (n == 0)
    return true;
  return n != SIZE_MAX && ::espn::host_is_panel(host, App.get_name().c_str(), own);
}

// Takes the requests under another name and leaves the rest to the handlers
// after it.
class SiteGuard : public AsyncWebHandler {
 public:
  explicit SiteGuard(GamedayComponent *parent) : parent_(parent) {}
  bool canHandle(AsyncWebServerRequest *request) const override {
    char own[::espn::kAddrMax + 1];
    this->parent_->own_address(own);
    return !host_ok(request, own);
  }
  void handleRequest(AsyncWebServerRequest *request) override {
#ifdef USE_CAPTIVE_PORTAL
    // A phone on the hotspot asks for its maker's own address to see whether
    // there is internet, and the hotspot's DNS answers every name with the
    // panel. The setup page is only read at the hotspot's own address, so a
    // page under a website's name never gets it.
    httpd_req_t *req = *request;
    if (request->method() == HTTP_GET && strncmp(req->uri, "/gameday/", 9) != 0 && on_hotspot(req)) {
      request->redirect(::espn::HOTSPOT_HOME_URL);
      return;
    }
#endif
    request->send(403, "text/plain",
                  "This panel doesn't answer to that name. Use its IP address, or gameday-xxxxxx.local with "
                  "your panel's six characters.\n");
  }

 protected:
  GamedayComponent *parent_;
};

// Called as the components are configured, before any other handler is added,
// so it is asked first.
void GamedayComponent::add_site_guard_() {
  this->base_->add_handler_without_auth(new SiteGuard(this));  // NOLINT(cppcoreguidelines-owning-memory)
}

}  // namespace gameday
}  // namespace esphome
