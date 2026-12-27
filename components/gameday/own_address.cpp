// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#include "esphome/core/defines.h"

// The owner's own address for the panel (own_address.h), over mDNS. The mdns
// component answers to a second name (a "delegated host") but doesn't check
// that it is free, so the panel asks the network first: before it saves a
// name, and again at each start before it answers to the saved one. The
// answer holds one IP address, so it is changed when the panel's changes.

#include "gameday.h"

#include <cstring>

#include "esphome/components/network/util.h"
#include "esphome/core/application.h"
#include "esphome/core/log.h"

#ifdef USE_MDNS
#include <mdns.h>
#endif

namespace esphome {
namespace gameday {

static const char *const TAG = "gameday";

#ifdef USE_MDNS
// How long the others have to say a name is theirs.
static constexpr uint32_t ASK_MS = 2000;

// ip as panels_self_ has it, the first number of the address on top.
static mdns_ip_addr_t addr_of(uint32_t ip) {
  mdns_ip_addr_t a{};
  a.addr.type = ESP_IPADDR_TYPE_V4;
  a.addr.u_addr.ip4.addr = __builtin_bswap32(ip);
  return a;
}
#endif

// The name for SiteGuard, which reads it on the web server task with no lock.
// The main loop writes the copy that isn't shown and then shows it, so a
// reader never sees one half written: the next change is a search (seconds) away.
void GamedayComponent::addr_show_() {
  OwnAddr &own = this->own_addr_;
  own.shown_at ^= 1;
  ::espn::addr_copy(own.shown[own.shown_at], own.a.saved);
  own.guard.store(own.shown[own.shown_at]);
}

void GamedayComponent::load_addr_() {
  OwnAddr &own = this->own_addr_;
  own.pref = global_preferences->make_preference<PrefsAddr>(fnv1_hash("gameday_addr_v1"));
  PrefsAddr p{};
  if (own.pref.load(&p)) {
    p.text[sizeof(p.text) - 1] = '\0';
    if (::espn::addr_ok(p.text))
      ::espn::addr_copy(own.a.saved, p.text);
  }
  this->addr_show_();
}

void GamedayComponent::save_addr_(const char *name) {
  OwnAddr &own = this->own_addr_;
#ifdef USE_MDNS
  if (own.a.answering)
    mdns_delegate_hostname_remove(own.a.saved);
#endif
  own.a.answering = false;
  own.a.saved_taken = false;
  ::espn::addr_copy(own.a.saved, name);
  PrefsAddr p{};
  ::espn::addr_copy(p.text, name);
  own.pref.save(&p);
  this->sync_prefs_();
  this->addr_show_();
}

void GamedayComponent::set_addr_(const std::string &name) {
  OwnAddr &own = this->own_addr_;
  if (::espn::addr_want(own.a, name.c_str(), App.get_name().c_str())) {
    this->save_addr_("");
    ESP_LOGI(TAG, "Own address: removed");
  }
  this->rebuild_state_(&this->last_fields_);
}

void GamedayComponent::addr_tick_() {
#ifdef USE_MDNS
  OwnAddr &own = this->own_addr_;
  const uint32_t now = millis();
  const uint32_t ip = this->near_.self.ip;  // panels_self_ writes it, on this loop
  if (!this->near_.announced || ip == 0 || !network::is_connected())
    return;  // until mDNS has started and the panel is on a network
  if (own.a.answering && own.a.ip != ip) {
    mdns_ip_addr_t at = addr_of(ip);
    if (mdns_delegate_hostname_set_address(own.a.saved, &at) == ESP_OK)
      own.a.ip = ip;
  }
  if (own.search == nullptr) {
    const char *ask = ::espn::addr_to_ask(own.a, now);
    if (*ask == '\0' || (own.asked_ms != 0 && now - own.asked_ms < ASK_MS))
      return;
    own.asked_ms = now == 0 ? 1 : now;
    own.asked_ip = ip;
    ::espn::addr_copy(own.a.asked, ask);
    own.search = mdns_query_async_new(own.a.asked, nullptr, nullptr, MDNS_TYPE_A, ASK_MS, 3, nullptr);
    return;  // none when memory is short: asked again after ASK_MS
  }
  mdns_result_t *found = nullptr;
  uint8_t count = 0;
  if (!mdns_query_async_get_results(static_cast<mdns_search_once_t *>(own.search), 0, &found, &count))
    return;
  // Its own address isn't somebody else: some routers repeat what the panel
  // said on the other half of the network.
  bool taken = false;
  for (const mdns_result_t *r = found; r != nullptr; r = r->next)
    for (const mdns_ip_addr_t *a = r->addr; a != nullptr; a = a->next)
      taken = taken || a->addr.type != ESP_IPADDR_TYPE_V4 || __builtin_bswap32(a->addr.u_addr.ip4.addr) != ip;
  mdns_query_results_free(found);
  mdns_query_async_delete(static_cast<mdns_search_once_t *>(own.search));
  own.search = nullptr;
  if (!taken && (own.asked_ip != ip || now - own.asked_ms > 2 * ASK_MS))
    return;  // the network went away meanwhile, so silence says nothing: ask again
  const ::espn::AddrStep step = ::espn::addr_heard(own.a, taken, now);
  if (step == ::espn::AddrStep::SAVE) {
    char name[::espn::kAddrMax + 1];
    ::espn::addr_copy(name, own.a.wanted);
    own.a.wanted[0] = '\0';
    this->save_addr_(name);
  }
  if (step != ::espn::AddrStep::NOTHING) {
    mdns_ip_addr_t at = addr_of(ip);
    own.a.answering = mdns_delegate_hostname_add(own.a.saved, &at) == ESP_OK;
    own.a.ip = ip;
  }
  // The name itself stays out of the log, which goes into the problem report.
  ESP_LOGI(TAG, "Own address: %s", taken ? "taken by another device" : own.a.answering ? "answering" : "not started");
  this->rebuild_state_(&this->last_fields_);
#endif
}

}  // namespace gameday
}  // namespace esphome
