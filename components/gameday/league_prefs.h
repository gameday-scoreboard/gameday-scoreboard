// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The saved league picks, Live games' own and each playlist's sports, with
// room for 64 leagues. Firmware up to v2026.12 kept 16 bits of each (Prefs7
// live_mask and Prefs13 in gameday.h), and those copies are still written on
// every change, so a panel that goes back to it keeps its picks.
//
// With no league past 15 picked, the old copies hold everything: a save writes
// them alone, as that firmware does, and a start reads them alone. This copy
// is first written when such a league is picked, not on the first start, since
// one more write in every save holds the main loop longer. It is written again
// with every change that has one before or after it (league_prefs_mark), so it
// also learns that the last one went. From then on it stays behind, unread.
//
// With one picked, the copies can disagree for two reasons, told apart by
// `pending`:
// - Older firmware ran and the owner changed a pick there. The last firmware
//   that knew a league decides it: leagues 0 to 15 as the old copy says, the
//   later ones, which older firmware can't show or change, as this one says.
// - The power went partway through a save. This copy goes first, marked
//   pending, and wins until it is written again without the mark, after the
//   old ones. The playlists themselves are written in between. A cut before
//   them brings back one the edit dropped with its leagues 0 to 15, but
//   without its own later ones. That loss is accepted.
// Two playlists can share a name, and then nothing says which is which after
// older firmware changed the list. Those lose their later leagues instead of
// one getting the other's (league_prefs_shared).
// Pure, no ESPHome includes, so the host tests cover it.
#pragma once

#include <cstdint>
#include <cstring>

#include "league_mask.h"
#include "playlists.h"
#include "set_request.h"

namespace espn {

struct LeaguePrefs {
  LeagueMask live;             // Live games: 0 = the leagues you follow
  LeagueMask lists[kListMax];  // the sports of playlist n + 1
  uint32_t names[kListMax];    // that playlist's name (list_name_hash)
  uint8_t count;               // how many playlists there were
  uint8_t pending;             // 1: the old copies may not be written yet
  uint8_t spare[6];
};
static_assert(sizeof(LeaguePrefs) == 208,
              "LeaguePrefs is saved: a new size needs a new preference key or a migration, not a new number");

using ListNames = const char (*)[kListNameMax];

inline uint32_t list_name_hash(const char (&name)[kListNameMax]) {
  uint32_t h = 2166136261u;
  for (char c : name)
    h = (h ^ (uint8_t) c) * 16777619u;
  return h;
}

// Whose sports playlist n takes from p: the one of its name, or the one it
// was renamed from in its place (list_renamed's rule). -1 for none.
inline int league_prefs_place(const LeaguePrefs &p, ListNames names, uint8_t count, uint8_t n) {
  const uint32_t name = list_name_hash(names[n]);
  if (n < p.count && p.names[n] == name)
    return n;
  for (uint8_t k = 0; k < p.count && k < kListMax; k++)
    if (p.names[k] == name)
      return k;
  if (p.count != count)
    return -1;
  for (uint8_t k = 0; k < count; k++)
    if (list_name_hash(names[k]) == p.names[n])
      return -1;  // playlist n of p is still there, under its own name
  return n;
}

// Whether another playlist of p, or of the ones now, has playlist n's name.
inline bool league_prefs_shared(const LeaguePrefs &p, ListNames names, uint8_t count, uint8_t n) {
  const uint32_t name = list_name_hash(names[n]);
  int then = 0, now = 0;
  for (uint8_t k = 0; k < p.count && k < kListMax; k++)
    then += p.names[k] == name;
  for (uint8_t k = 0; k < count && k < kListMax; k++)
    now += list_name_hash(names[k]) == name;
  return then > 1 || now > 1;
}

// The names playlists have now, for p.lists to belong to.
inline void league_prefs_name(LeaguePrefs &p, ListNames names, uint8_t count) {
  p.count = count;
  for (uint8_t n = 0; n < kListMax; n++)
    p.names[n] = n < count ? list_name_hash(names[n]) : 0;
}

constexpr LeagueMask kOldLeagues = 0xFFFF;  // the leagues the old copies have a bit for

// Whether the change from before to after needs this copy: a league the old
// ones can't hold is in either of them.
inline bool league_prefs_mark(const LeaguePrefs &before, const LeaguePrefs &after) {
  LeagueMask all = before.live | after.live;
  for (uint8_t n = 0; n < kListMax; n++)
    all |= before.lists[n] | after.lists[n];
  return (all & ~kOldLeagues) != 0;
}

// p as setup() uses it, from both saved copies. p is all zero when there was
// none to load. old_lists is nullptr when the old copy of the playlists'
// sports is missing or belongs to other playlists (list_names_sum). names and
// count are the playlists now. True when p has to be saved, marked.
inline bool league_prefs_load(LeaguePrefs &p, uint16_t old_live, const uint16_t *old_lists, ListNames names,
                              uint8_t count) {
  const LeaguePrefs saved = p;
  const bool cut = p.pending != 0;
  if (!cut && !league_prefs_mark(p, p))
    p = LeaguePrefs{};
  old_live = (uint16_t) live_mask_games(old_live);
  // None picked any more is "Leagues follow your favorites", which clears
  // every pick here too.
  if (!cut && (p.live & kOldLeagues) != old_live)
    p.live = old_live == 0 ? 0 : (p.live & ~kOldLeagues) | old_live;

  const LeaguePrefs was = p;
  league_prefs_name(p, names, count);
  const bool listed = was.count == p.count && memcmp(was.names, p.names, sizeof(p.names)) == 0;
  // A cut before the playlists themselves were written leaves the old copy theirs.
  const bool reached = cut && listed;
  // Older firmware changed the playlists: another list of names, or other
  // sports under the same ones, which two of one name trading places is too.
  bool edited = !listed;
  for (uint8_t n = 0; n < count && old_lists != nullptr && !reached; n++)
    edited = edited || (was.lists[n] & kOldLeagues) != old_lists[n];
  for (uint8_t n = 0; n < kListMax; n++) {
    int k = n < count ? league_prefs_place(was, names, count, n) : -1;
    if (k >= 0 && edited && league_prefs_shared(was, names, count, n))
      k = -1;
    p.lists[n] = k >= 0 ? was.lists[k] : 0;
    if (n < count && old_lists != nullptr && !reached)
      p.lists[n] = (p.lists[n] & ~kOldLeagues) | old_lists[n];
  }
  p.pending = 0;
  return (cut || league_prefs_mark(saved, p)) && memcmp(&saved, &p, sizeof(p)) != 0;
}

}  // namespace espn
