// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#include "esphome/core/defines.h"

// Finding the other Game Day panels on the network, and answering their
// device pages (GET and POST /gameday/panels). In a file of its own like the
// hotspot page's Save (hotspot_save.cpp), so gameday.cpp doesn't grow.
//
// Each panel announces itself over mDNS as a Game Day panel ("_gameday._tcp"),
// so a search hears from panels and nothing else: ESPHome's own service would
// bring an answer, into internal RAM, from every ESPHome device in the house.
// Nothing is searched for until a device page asks.

#include "gameday.h"

#include <cstdlib>
#include <cstring>

#include <esp_netif.h>

#include "esphome/components/web_server_base/origin.h"
#include "esphome/core/application.h"
#include "esphome/core/log.h"

#ifdef USE_MDNS
#include <mdns.h>
#endif

namespace esphome {
namespace gameday {

static const char *const TAG = "gameday";

#ifdef USE_MDNS
static const char *const SERVICE = "_gameday";
static const char *const PROTO = "_tcp";
#endif

// How often the panel's own line is written down for the web server task.
static constexpr uint32_t SELF_MS = 1000;

static bool path_is(const char *uri, const char *path) {
  const size_t n = strlen(path);
  return strncmp(uri, path, n) == 0 && (uri[n] == '\0' || uri[n] == '?');
}

// The two routes other panels' pages use. A handler of its own because
// ESPHome 2026.12 answers 403 to a page from any other address
// (GuardMiddlewareHandler, web_server_base.cpp), and its allowed_origins can't
// name every address a panel may get. This one checks the origin itself: a
// page on the home network may ask (panels_near.h origin_at_home), one on the
// internet gets the same 403.
class PanelsHandler : public AsyncWebHandler {
 public:
  explicit PanelsHandler(GamedayComponent *parent) : parent_(parent) {}
  bool canHandle(AsyncWebServerRequest *request) const override {
    const char *uri = static_cast<httpd_req_t *>(*request)->uri;
    return path_is(uri, "/gameday/panels") || path_is(uri, "/gameday/screen");
  }
  void handleRequest(AsyncWebServerRequest *request) override {
    if (!origin_ok_(request)) {
      request->send(403, "application/json", "{\"error\":\"not from this network\"}");
      return;
    }
    if (path_is(static_cast<httpd_req_t *>(*request)->uri, "/gameday/panels"))
      this->parent_->handle_panels_(request);
    else
      this->parent_->handleRequest(request);
  }

 protected:
  // Not inlined, so its header copies leave the web server task's small stack
  // before the answer is made.
  static bool __attribute__((noinline)) origin_ok_(AsyncWebServerRequest *request) {
    char origin[web_server_base::MAX_ORIGIN_LENGTH + 1], host[web_server_base::MAX_ORIGIN_LENGTH + 1];
    const size_t n = request->get_header_to("Origin", origin);
    if (n == 0)
      return true;  // not another page: this panel's own, an app or a script
    if (n == SIZE_MAX)
      return false;
    size_t h = request->get_header_to("Host", host);
    if (h == SIZE_MAX)
      h = 0;
    return web_server_base::is_origin_allowed(origin, n, host, h, nullptr) || ::espn::origin_at_home(origin);
  }
  GamedayComponent *parent_;
};

// Before the component adds itself, so these two routes come here first.
void GamedayComponent::add_panels_handler_() {
  auto *handler = new PanelsHandler(this);  // NOLINT(cppcoreguidelines-owning-memory)
#ifdef USE_WEBSERVER_AUTH
  // A build with a password on its page keeps it on these too, and other
  // panels' pages, which don't have it, list the panel as not answering.
  this->base_->add_handler(handler);
#else
  this->base_->add_handler_without_auth(handler);
#endif
}

void GamedayComponent::panels_tick_() {
  const uint32_t now = millis();
  if (this->near_.self_ms == 0 || now - this->near_.self_ms >= SELF_MS) {
    this->near_.self_ms = now == 0 ? 1 : now;
    this->panels_self_();
  }
#ifdef USE_MDNS
  PanelsNear &near = this->near_;
  if (!near.announced) {
    // Refused until the mdns component has started. No records of its own:
    // the page asks each panel for the rest.
    if (now - near.announce_ms < 1000)
      return;
    near.announce_ms = now;
    near.announced = mdns_service_add(nullptr, SERVICE, PROTO, 80, nullptr, 0) == ESP_OK;
    return;
  }
  if (near.search != nullptr) {
    mdns_result_t *found = nullptr;
    uint8_t count = 0;
    if (!mdns_query_async_get_results(static_cast<mdns_search_once_t *>(near.search), 0, &found, &count))
      return;
    {
      std::lock_guard<std::mutex> lock(this->state_mutex_);
      for (const mdns_result_t *r = found; r != nullptr; r = r->next) {
        for (const mdns_ip_addr_t *a = r->addr; a != nullptr; a = a->next) {
          if (a->addr.type != ESP_IPADDR_TYPE_V4)
            continue;
          ::espn::panel_heard(near.table, r->hostname, __builtin_bswap32(a->addr.u_addr.ip4.addr), now);
          break;
        }
      }
      near.table.searching = false;
    }
    mdns_query_results_free(found);
    mdns_query_async_delete(static_cast<mdns_search_once_t *>(near.search));
    near.search = nullptr;
    ESP_LOGD(TAG, "Panels search: %u answered", (unsigned) count);
    return;
  }
  bool due;
  {
    std::lock_guard<std::mutex> lock(this->state_mutex_);
    due = ::espn::panels_search_due(near.table, now);
    if (due)
      near.table.searched_ms = now == 0 ? 1 : now;
  }
  if (!due)
    return;
  near.search = mdns_query_async_new(nullptr, SERVICE, PROTO, MDNS_TYPE_PTR, ::espn::kPanelsWaitMs,
                                     ::espn::kPanelsMax, nullptr);
  std::lock_guard<std::mutex> lock(this->state_mutex_);
  near.table.searching = near.search != nullptr;
#endif
}

// What the lists say about this panel, copied under the lock because the web
// server task sends it.
void GamedayComponent::panels_self_() {
  // The connection in use, Wi-Fi or a cable; 0 while there is none.
  esp_netif_t *netif = esp_netif_get_default_netif();
  esp_netif_ip_info_t info{};
  const bool up = netif != nullptr && esp_netif_get_ip_info(netif, &info) == ESP_OK;
  const uint32_t ip = up ? __builtin_bswap32(info.ip.addr) : 0;
  const char *page = "Scoreboard";
  const FxState *f = this->fx_state_;
  if (f != nullptr && f->page != nullptr) {
    auto at = f->page->active_index();
    if (at.has_value())
      page = f->page->option_at(*at);
  }
#ifdef ESPHOME_PROJECT_VERSION
  const char *version = ESPHOME_PROJECT_VERSION;
#else
  const char *version = "";
#endif
  // ESPHome calls any other version an update, so a build newer than the
  // release would offer the older one.
  const char *update = "";
#ifdef GAMEDAY_BETA_CHANNEL
  if (this->beta_update_ != nullptr && this->beta_update_->state == update::UPDATE_STATE_AVAILABLE) {
    const char *latest = this->beta_update_->update_info.latest_version.c_str();
    if (::espn::version_newer(latest, version))
      update = latest;
  }
#endif
  std::lock_guard<std::mutex> lock(this->state_mutex_);
  ::espn::PanelSelf &me = this->near_.self;
  ::espn::panel_text(me.name, sizeof(me.name), App.get_name().c_str());
  ::espn::panel_text(me.nick, sizeof(me.nick), this->nick_.c_str());
  ::espn::panel_text(me.version, sizeof(me.version), version);
  ::espn::panel_text(me.update, sizeof(me.update), update);
  ::espn::panel_text(me.page, sizeof(me.page), page);
  ::espn::panel_text(me.line, sizeof(me.line), this->last_fields_.ha_status_text.c_str());
  me.ip = ip;
  me.w = this->panels_ != nullptr ? 64 * this->panels_->cols() : 0;
  me.h = this->panels_ != nullptr ? 64 * this->panels_->rows() : 0;
  me.on = this->display_on();
  me.dark = this->screen_dark();
  me.teamup = ::espn::team_up_word(this->team_.mode);
  me.teamask = !this->team_.answered;
}

// GET /gameday/panels: this panel and the others it has heard from. Asking is
// what starts a search, unless it's only after this panel (me=1), as other
// panels' pages are once they have its list. POST /gameday/panels, from this
// panel's page or another's: on=1|0, Panel on; teamup=off|split|same, Team up;
// teamask=0, its offer was answered.
void GamedayComponent::handle_panels_(AsyncWebServerRequest *request) {
  if (request->method() == HTTP_POST) {
    const std::string on = request->arg("on"), team = request->arg("teamup"), ask = request->arg("teamask");
    const int mode = team.empty() ? -1 : ::espn::team_up_parse(team);
    if (!team.empty() || !ask.empty()) {
      if (!on.empty() || (!team.empty() && mode < 0) || (!ask.empty() && ask != "0")) {
        request->send(400, "application/json", "{\"error\":\"teamup is off, split or same, and teamask is 0\"}");
        return;
      }
      this->defer([this, mode]() {
        this->set_team_(mode, nullptr, 1);
        this->rebuild_state_(&this->last_fields_);
      });
      request->send(200, "application/json", "{\"ok\":true}");
      return;
    }
    if (on != "1" && on != "0") {
      request->send(400, "application/json", "{\"error\":\"on is 1 or 0\"}");
      return;
    }
    this->defer([this, lit = on == "1"]() {
      // Lit by hand in the night's hours: the rest of the night is skipped,
      // as Panel on does on the panel's own page.
      if (lit && this->night_light_.off)
        this->night_skip("another panel's page");
      if (this->display_ != nullptr)
        this->display_->make_call().set_state(lit).perform();
    });
    request->send(200, "application/json", "{\"ok\":true}");
    return;
  }
  if (request->method() != HTTP_GET) {
    request->send(404, "application/json", "{\"error\":\"unknown route\"}");
    return;
  }
  const bool me_only = request->arg("me") == "1";
  // The buffer is the object's own, in PSRAM: only the web server task writes it.
  size_t n;
  {
    std::lock_guard<std::mutex> lock(this->state_mutex_);
    const uint32_t now = millis();
    if (!me_only)
      this->near_.table.asked_ms = now == 0 ? 1 : now;
    n = ::espn::panels_json(this->near_.json, sizeof(this->near_.json), this->near_.self, this->near_.table, now);
  }
  if (n == 0) {
    ESP_LOGW(TAG, "Panels list: too long to send");
    request->send(500, "application/json", "{\"error\":\"too many panels\"}");
    return;
  }
  request->send(200, "application/json", this->near_.json);
}

}  // namespace gameday
}  // namespace esphome
