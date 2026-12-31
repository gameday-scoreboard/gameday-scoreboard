// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#include "esphome/core/defines.h"

// The owner's own address for the panel (own_address.h), over mDNS. The mdns
// component answers to a second name (a "delegated host") but doesn't check
// that it is free, so the panel asks the network first: before it saves a
// name, and again before it answers to the saved one: at each start, and each
// time it joins a network or gets another IP address.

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

void GamedayComponent::own_address(char (&to)[::espn::kAddrMax + 1]) {
  std::lock_guard<std::mutex> lock(this->own_addr_.shown_lock);
  ::espn::addr_copy(to, this->own_addr_.shown);
}

void GamedayComponent::addr_show_() {
  std::lock_guard<std::mutex> lock(this->own_addr_.shown_lock);
  ::espn::addr_copy(this->own_addr_.shown, this->own_addr_.a.saved);
}

void GamedayComponent::load_addr_() {
  OwnAddr &own = this->own_addr_;
  own.pref = global_preferences->make_preference<PrefsAddr>(fnv1_hash("gameday_addr_v1"));
  own.try_pref = global_preferences->make_preference<PrefsAddr>(fnv1_hash("gameday_addr_try_v1"));
  PrefsAddr p{};
  if (own.pref.load(&p)) {
    p.text[sizeof(p.text) - 1] = '\0';
    if (::espn::addr_ok(p.text))
      ::espn::addr_copy(own.a.saved, p.text);
  }
  this->addr_show_();
  PrefsAddr t{};
  if (own.try_pref.load(&t) && t.text[0] != '\0') {
    t.text[sizeof(t.text) - 1] = '\0';
    ::espn::addr_resume(own.a, t.text);
    t = PrefsAddr{};
    own.try_pref.save(&t);  // once: another restart before the answer keeps it again
  }
}

bool GamedayComponent::keep_addr_try_() {
  const char *name = ::espn::addr_pending(this->own_addr_.a);
  if (*name == '\0')
    return false;
  PrefsAddr p{};
  ::espn::addr_copy(p.text, name);
  return this->own_addr_.try_pref.save(&p);
}

// True once name is in flash. A write that failed stays queued in ESPHome's
// preferences, so the name before it goes back in its place.
bool GamedayComponent::save_addr_(const char *name) {
  OwnAddr &own = this->own_addr_;
  PrefsAddr p{};
  ::espn::addr_copy(p.text, name);
  // load_addr_'s erase of the name kept over a restart goes to flash first: still
  // queued when the power goes, it would bring that name back over this change.
  if (own.try_pref.sync() && own.pref.save(&p) && own.pref.sync())
    return true;
  p = PrefsAddr{};
  ::espn::addr_copy(p.text, own.a.saved);
  own.pref.save(&p);
  ESP_LOGW(TAG, "Own address: couldn't save the change");
  return false;
}

#ifdef USE_MDNS
// Stops the panel answering to name. With no memory for it now, addr_tick_
// tries again.
static void drop_name(::espn::OwnAddress &a, const char *name) {
  if (mdns_delegate_hostname_remove(name) != ESP_OK)
    ::espn::addr_copy(a.gone, name);
}
#endif

// Puts name, which is in flash, in place of the one the panel answered to.
void GamedayComponent::use_addr_(const char *name) {
  OwnAddr &own = this->own_addr_;
#ifdef USE_MDNS
  if (own.a.answering)
    drop_name(own.a, own.a.saved);
#endif
  ::espn::addr_left(own.a);
  ::espn::addr_copy(own.a.saved, name);
  this->addr_show_();
}

void GamedayComponent::set_addr_(const std::string &name) {
  OwnAddr &own = this->own_addr_;
  if (::espn::addr_want(own.a, name.c_str(), App.get_name().c_str())) {
    own.a.unsaved = !this->save_addr_("");
    if (!own.a.unsaved) {
      this->use_addr_("");
      ESP_LOGI(TAG, "Own address: removed");
    }
  }
  this->rebuild_state_(&this->last_fields_);
}

#ifdef USE_MDNS
// Has the panel answer to name at ip. The call says ESP_OK for a name the mdns
// task then had no memory for, so the task is asked whether it has it.
static bool answer_to(const char *name, uint32_t ip) {
  mdns_ip_addr_t at = addr_of(ip);
  return mdns_delegate_hostname_add(name, &at) == ESP_OK && mdns_hostname_exists(name);
}
#endif

void GamedayComponent::addr_tick_() {
#ifdef USE_MDNS
  OwnAddr &own = this->own_addr_;
  const uint32_t now = millis();
  // panels_self_ writes it, on this loop. 0 until mDNS has started and the
  // panel is on a network.
  const uint32_t ip = this->near_.announced && network::is_connected() ? this->near_.self.ip : 0;
  if (ip != own.ip) {
    // Off the network, or on another one, where something else can have the
    // name: the panel stops answering to it and asks again.
    const bool answered = own.a.answering;
    if (answered && mdns_delegate_hostname_remove(own.a.saved) != ESP_OK)
      return;  // no memory for it: tried again on the next loop
    ::espn::addr_left(own.a);
    own.ip = ip;
    own.void_search = true;
    if (answered)
      this->rebuild_state_(&this->last_fields_);
  }
  if (ip == 0)
    return;
  if (*::espn::addr_to_drop(own.a) != '\0' && mdns_delegate_hostname_remove(own.a.gone) == ESP_OK)
    own.a.gone[0] = '\0';
  if (own.search == nullptr) {
    const char *ask = ::espn::addr_to_ask(own.a, now);
    if (*ask == '\0' || (own.asked_ms != 0 && now - own.asked_ms < ASK_MS))
      return;
    own.asked_ms = now == 0 ? 1 : now;
    own.void_search = false;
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
  bool taken = false, first = true;
  for (const mdns_result_t *r = found; r != nullptr; r = r->next)
    for (const mdns_ip_addr_t *a = r->addr; a != nullptr; a = a->next) {
      const uint32_t other = a->addr.type == ESP_IPADDR_TYPE_V4 ? __builtin_bswap32(a->addr.u_addr.ip4.addr) : 0;
      if (other == ip)
        continue;
      taken = true;
      first = first && ip < other;
    }
  mdns_query_results_free(found);
  mdns_query_async_delete(static_cast<mdns_search_once_t *>(own.search));
  own.search = nullptr;
  // Asked on the network before this one, or so long ago that the network may
  // have gone meanwhile and silence says nothing: ask again.
  if (own.void_search || (!taken && now - own.asked_ms > 2 * ASK_MS))
    return;
  const ::espn::AddrStep step = ::espn::addr_heard(own.a, taken, now, first);
  // Asked once more after it began to answer (kAddrCheckMs)
  const bool again = own.a.answering && strcmp(own.a.asked, own.a.saved) == 0;
  bool answers = again;  // to the name this step was about
  if (step == ::espn::AddrStep::GIVE_UP) {
    drop_name(own.a, own.a.saved);
    answers = false;
  } else if (step == ::espn::AddrStep::ANSWER) {
    answers = answer_to(own.a.saved, ip);
    if (answers)
      ::espn::addr_answers(own.a, now);
  } else if (step == ::espn::AddrStep::SAVE && answer_to(own.a.wanted, ip)) {
    // The name before it goes only now that the panel answers to this one and
    // the flash has it.
    if (this->save_addr_(own.a.wanted)) {
      this->use_addr_(own.a.wanted);
      own.a.wanted[0] = '\0';
      ::espn::addr_answers(own.a, now);
      answers = true;
    } else {
      drop_name(own.a, own.a.wanted);
      own.a.unsaved = true;
    }
  }
  // The name itself stays out of the log, which goes into the problem report.
  ESP_LOGI(TAG, "Own address: %s",
           taken ? (answers ? "another device answers to it too" : "taken by another device")
           : answers ? "answering"
                     : "not started");
  this->rebuild_state_(&this->last_fields_);
#endif
}

}  // namespace gameday
}  // namespace esphome
