// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// What the owner follows on the UFC page (ufc.h): how much of each fight
// card, and fighters by name. Apart from the page so the set request parser
// (set_request.h) reads them without the bout code.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

#include "fav_names.h"
#include "league_switches.h"

namespace espn {

// Fight cards: the bouts of a card that show whoever is in them. MAIN is the
// default, and what a panel that never saved the setting has.
enum class UfcCards : uint8_t { MAIN, MAIN_CARD, ALL, OFF, COUNT };
inline constexpr const char *kUfcCardsKeys[] = {"main", "maincard", "all", "off"};

inline const char *ufc_cards_key(uint8_t cards) {
  return cards < (uint8_t) UfcCards::COUNT ? kUfcCardsKeys[cards] : kUfcCardsKeys[0];
}

// The setting's word to its value, -1 for one this firmware doesn't have
inline int ufc_cards_from(const std::string &v) {
  for (int i = 0; i < (int) UfcCards::COUNT; i++)
    if (v == kUfcCardsKeys[i])
      return i;
  return -1;
}

constexpr uint8_t kUfcFightersMax = 8;

struct UfcFollowed {
  uint32_t id;  // ESPN's athlete id, 0 for an empty slot
  char name[kAthleteNameMax];
} __attribute__((packed));

// Saved as one blob under its own key (gameday.h UfcData)
struct UfcFollow {
  uint8_t cards;  // UfcCards
  uint8_t pfl;    // PFL's Fight cards: 0 off, else a UfcCards plus one, so a panel that never saved it has it off
  uint8_t spare[2];
  UfcFollowed fighter[kUfcFightersMax];  // the ones followed first, then empty slots
} __attribute__((packed));
static_assert(sizeof(UfcFollow) == 228,
              "UfcFollow is saved: a new size needs a new preference key or a migration, not a new number");

// Every fighter as text: ten digits, a colon, the name and a comma each
constexpr size_t kUfcFightersText = kUfcFightersMax * (10 + 1 + kAthleteNameMax) + 1;

inline bool ufc_follows_fighter(const UfcFollow &f, uint32_t id) {
  for (const auto &e : f.fighter)
    if (id != 0 && e.id == id)
      return true;
  return false;
}

// "4285679:Israel Adesanya,4300149:Roman Kopylov" into the fighters, ""
// for none. Each needs its ESPN id and a name, since the panel has no table
// to look one up in; a repeat drops out. False, with f left as it was, for
// anything else or more than kUfcFightersMax. The names go through strings,
// made and freed with the one request (athlete_name_clean says why).
inline bool ufc_fighters_from(const std::string &v, UfcFollow &f) {
  UfcFollow out = f;
  memset(out.fighter, 0, sizeof(out.fighter));
  uint8_t n = 0;
  size_t start = 0;
  while (start < v.size()) {
    size_t end = v.find(',', start);
    if (end == std::string::npos)
      end = v.size();
    uint64_t id = 0;
    size_t i = start;
    for (; i < end && v[i] >= '0' && v[i] <= '9' && i - start < 10; i++)
      id = id * 10 + (uint64_t) (v[i] - '0');
    if (id == 0 || id > UINT32_MAX || i >= end || v[i] != ':')
      return false;
    const std::string name = athlete_name_clean(v.substr(i + 1, end - i - 1));
    if (name.empty())
      return false;
    start = end + 1;
    if (ufc_follows_fighter(out, (uint32_t) id))
      continue;
    if (n == kUfcFightersMax)
      return false;
    out.fighter[n].id = (uint32_t) id;
    memcpy(out.fighter[n].name, name.data(), name.size());
    n++;
  }
  f = out;
  return true;
}

// The fighters as ufc_fighters_from reads them
inline void ufc_fighters_text(const UfcFollow &f, char *out, size_t n) {
  size_t o = 0;
  out[0] = '\0';
  for (const auto &e : f.fighter) {
    if (e.id == 0)
      continue;
    const int k = snprintf(out + o, n - o, "%s%u:%s", o != 0 ? "," : "", (unsigned) e.id, e.name);
    if (k < 0 || (size_t) k >= n - o) {
      out[o] = '\0';  // no room for this one: the whole ones stay
      return;
    }
    o += (size_t) k;
  }
}

#if LEAGUE_PFL()
// PFL's Fight cards as a UfcCards, and set from one
inline uint8_t pfl_cards(const UfcFollow &f) { return f.pfl == 0 ? (uint8_t) UfcCards::OFF : (uint8_t) (f.pfl - 1); }
inline void pfl_cards_set(UfcFollow &f, uint8_t cards) {
  f.pfl = cards >= (uint8_t) UfcCards::OFF ? 0 : (uint8_t) (cards + 1);
}
#endif

// After a load: a choice this firmware has, and names that end inside their
// slots, whatever flash held.
inline void ufc_follow_check(UfcFollow &f) {
  if (f.cards >= (uint8_t) UfcCards::COUNT)
    f.cards = (uint8_t) UfcCards::MAIN;
#if LEAGUE_PFL()
  if (f.pfl > (uint8_t) UfcCards::OFF)
    f.pfl = 0;
#endif
  for (auto &e : f.fighter)
    e.name[kAthleteNameMax - 1] = '\0';
}

}  // namespace espn
