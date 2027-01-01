// The set keys that belong to a league no owner build has on
// (league_switches.h). The fixtures in tests/fixtures/api, which the apps'
// tests read, leave them out until the league is turned on.
#pragma once

#include <cstring>

inline bool owner_key(const char *k) {
  return strcmp(k, "nascardriver") != 0 && strcmp(k, "indycardriver") != 0 && strcmp(k, "pflcards") != 0;
}
