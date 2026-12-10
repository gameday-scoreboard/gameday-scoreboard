// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#include "esphome/core/defines.h"
#ifdef USE_CAPTIVE_PORTAL

// The hotspot page's Save, in a file of its own like the problem report
// page (report_page.cpp), so gameday.cpp doesn't grow for a handler that
// only runs during setup.

#include "gameday.h"

#include <cstring>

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

// GET /wifisave while the hotspot page is up. GamedayComponent's handler is
// added in setup, ahead of the captive portal's (added when the hotspot
// starts), so it answers in the portal's place. The path is read in place,
// as request_path in gameday.cpp does, to keep it off the HTTP task's stack.
bool GamedayComponent::is_hotspot_save_(AsyncWebServerRequest *request) {
  if (request->method() != HTTP_GET || captive_portal::global_captive_portal == nullptr ||
      !captive_portal::global_captive_portal->is_active())
    return false;
  const char *uri = static_cast<httpd_req_t *>(*request)->uri;
  static const char PATH[] = "/wifisave";
  return strncmp(uri, PATH, sizeof(PATH) - 1) == 0 && (uri[sizeof(PATH) - 1] == '\0' || uri[sizeof(PATH) - 1] == '?');
}

// Saved the way ESPHome's own page saves it (captive_portal.cpp), on the
// main loop, and through the saved networks when the build has them, which
// put the others back if it doesn't connect; the reply is the page with the
// button to the panel.
void GamedayComponent::handle_hotspot_save_(AsyncWebServerRequest *request) {
  const std::string ssid = request->arg("ssid"), psk = request->arg("psk");
  ESP_LOGI(TAG, "Hotspot page: saved '%s', answering with the button to the panel's page", ssid.c_str());
  this->defer([ssid, psk]() {
#ifdef USE_GAMEDAY_SAVED_NETWORKS
    if (saved_networks::global_saved_networks != nullptr) {
      saved_networks::global_saved_networks->hotspot_save(ssid, psk);
      return;
    }
#endif
    wifi::global_wifi_component->save_wifi_sta(ssid, psk);
  });
  request->send(200, "text/html", ::espn::hotspot_saved_page(ssid, this->hostname()).c_str());
}

}  // namespace gameday
}  // namespace esphome

#endif  // USE_CAPTIVE_PORTAL
