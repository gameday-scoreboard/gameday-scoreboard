// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.

// Refuses requests sent to the panel under another website's name. ESPHome's
// web server refuses a page from another address by its Origin
// (GuardMiddlewareHandler, web_server_base.cpp, since 2026.12), by comparing
// it with the Host header. A website whose own name leads to the panel has
// the two the same, so the Host is checked here, for every route: ours,
// ESPHome's entities and the page itself.

#include "gameday.h"

#include "esphome/core/application.h"

#include "site_guard.h"

namespace esphome {
namespace gameday {

// Not inlined, so the header's copy leaves the web server task's small stack
// before the request goes on to its own handler.
static bool __attribute__((noinline)) host_ok(AsyncWebServerRequest *request) {
  char host[::espn::kHostMax];
  const size_t n = request->get_header_to("Host", host);
  if (n == 0)
    return true;
  return n != SIZE_MAX && ::espn::host_is_panel(host, App.get_name().c_str());
}

// Takes the requests to refuse and leaves the rest to the handlers after it.
class SiteGuard : public AsyncWebHandler {
 public:
  bool canHandle(AsyncWebServerRequest *request) const override {
    if (host_ok(request))
      return false;
#ifdef USE_CAPTIVE_PORTAL
    // A phone on the hotspot asks for its maker's own address to see whether
    // there is internet, and gets the setup page.
    if (on_hotspot(*request))
      return false;
#endif
    return true;
  }
  void handleRequest(AsyncWebServerRequest *request) override {
    request->send(403, "text/plain",
                  "This panel doesn't answer to that name. Use its IP address, or gameday-xxxxxx.local with "
                  "your panel's six characters.\n");
  }
};

// Called as the components are configured, before any other handler is added,
// so it is asked first.
void GamedayComponent::add_site_guard_() {
  this->base_->add_handler_without_auth(new SiteGuard());  // NOLINT(cppcoreguidelines-owning-memory)
}

}  // namespace gameday
}  // namespace esphome
