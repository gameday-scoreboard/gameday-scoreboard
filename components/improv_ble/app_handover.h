// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#pragma once

// What improv_ble decides about a network sent from the app over Bluetooth:
// which one to go back to, whether the panel joined it, and what the 30 second
// limit does. Plain C++ with no ESPHome in it: the host stand-in for
// improv_ble (tests/wifi_stubs/) calls these too, so test_saved_networks runs
// the decisions the panel does. Not part of upstream's improv_ble.

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace wifi_list {

// ap, or other when ap has no name. ESPHome's get_sta() is blank while it
// rescans between tries, and in setup after "Reset Wi-Fi".
template<typename Ap> Ap named_or(const Ap &ap, const Ap &other) { return ap.get_ssid().empty() ? other : ap; }

// Whether a connected panel is on the network the app sent, so it is saved and
// reported. joined_since: the panel joined a network after the app sent its
// own. Until then "connected" is the link it had before, still up for a
// moment, and with a new password for the same network only that tells them
// apart. on_air: the network it is on now. sent: the app's.
inline bool on_sent_network(bool joined_since, const char *on_air, const char *sent) {
  return joined_since && strcmp(on_air, sent) == 0;
}

// Whether that join used the app's password. Not when the hotspot page saved
// the same network meanwhile: the panel can be on it with the page's password,
// and the app's, a typo, would replace the one that works. joined: the
// driver's field, which has no terminator when it is full.
template<size_t N> bool on_sent_password(const uint8_t (&joined)[N], const char *sent) {
  return strncmp(reinterpret_cast<const char *>(joined), sent, N) == 0;
}

// Whether the panel got on another network while the app's was being tried:
// one saved on the hotspot page meanwhile. The limit then has nothing to give
// up on, and going back to the network from before would take a working panel
// off Wi-Fi.
inline bool on_another_network(bool joined_since, bool connected, const char *on_air, const char *sent) {
  return joined_since && connected && on_air[0] != '\0' && strcmp(on_air, sent) != 0;
}

// What the live list becomes when the limit is up.
enum class LiveList : uint8_t {
  AS_IS,   // the saved networks were handed back, or a newer one is in it
  BEFORE,  // the network the setup began on
  SETUP,   // the setup network, which has no name (setup_network.h)
};
// The network to join then.
enum class JoinNow : uint8_t {
  NOTHING,
  BEFORE,  // the network the setup began on
  FRONT,   // the first in the live list
};
struct GoBack {
  LiveList live;
  JoinNow join;
};
// What saved_networks did with the live list when the limit was up.
enum class HandedBack : uint8_t {
  NOTHING,   // left it alone: in setup, or nothing saved
  NETWORKS,  // put back what the app's replaced: the saved networks, or one typed before it on a new panel
  TYPED,     // kept the network typed on the hotspot page during the app's try, which goes on being tried
};

// The limit is up and the panel isn't on another network. setup_mode: this is
// the boot after "Reset Wi-Fi". had_network: there was a network when the app
// sent its own. hand_back(): saved_networks' part. trying_unsaved(): a network
// typed on the hotspot page is being tried and isn't saved yet.
template<typename HandBack, typename TryingUnsaved>
GoBack go_back(bool setup_mode, bool had_network, HandBack &&hand_back, TryingUnsaved &&trying_unsaved) {
  const bool was_unsaved = trying_unsaved();
  const HandedBack handed = hand_back();
  // Typed on the hotspot page during this try, so newer than the app's and the
  // one the owner waits for. ESPHome is trying it already, or does once the
  // app's join ends, and joining the network from before would end that.
  if (handed == HandedBack::TYPED)
    return {LiveList::AS_IS, JoinNow::NOTHING};
  const bool handed_back = handed == HandedBack::NETWORKS;
  // Back to setup, with the setup network in memory. After "Reset Wi-Fi" that
  // is what keeps a panel in setup (components/saved_networks): Bluetooth and
  // the hotspot stay up, the app can send the name and password again, and
  // gd_setup_window takes the panel back to its saved networks once the owner
  // has gone. A new panel, with nothing to go back to, gets it too: upstream's
  // clear_sta() leaves no network, and ESPHome 2026.12.2 looks at a join only
  // while it has one (WiFiComponent::loop(), has_sta()). On Wi-Fi that takes
  // over 30 seconds to let the panel in, the radio then got on unnoticed:
  // nothing was saved and the panel stayed in setup, on every try.
  if (setup_mode || !had_network)
    return {handed_back ? LiveList::AS_IS : LiveList::SETUP, JoinNow::NOTHING};
  // Back to the network the panel had, which is still the one saved in flash.
  // Upstream clears the list here, which left a panel with a wrong password
  // offline until a power cycle and kept the offline restart in
  // gameday-common.yaml from firing. The setup narrowed the live list to the
  // new network, so the other saved ones come back too. With no list handed
  // back (every saved network forgotten) the live list is still the app's
  // failed network, and ESPHome's retries would try only that.
  //
  // A setup that began during the hotspot page's minute began on the network
  // typed there. Handing the list back ended that try (saved_networks
  // apply_()), and joining it again now would count its wrong password against
  // the saved networks. The front saved network instead, as the hotspot
  // minute's end does.
  return {handed_back ? LiveList::AS_IS : LiveList::BEFORE,
          was_unsaved && !trying_unsaved() ? JoinNow::FRONT : JoinNow::BEFORE};
}

}  // namespace wifi_list
