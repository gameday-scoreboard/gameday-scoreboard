// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// One golfer's rounds and hole scores from an ESPN golf scoreboard document
// (site.api.espn.com/apis/site/v2/sports/golf/<tour>/scoreboard). Header
// only, host tested in tests/test_golf_scores.cpp.
//
// What ESPN sends for a competitor:
//   athlete.flag.href   ".../countries/500/eng.png"; the last path part,
//                        without ".png", is the country code
//   linescores[]         one per round, keyed by `period` (1 to 4). A
//                        playoff or other entry (period 5, 402) is skipped.
//     displayValue       the round to par: "-4", "+2", "E" for even, "-"
//                        or missing for a round not played
//     linescores[]       one per hole played, in play order. `period` is the
//                        hole number, so a round started on the 10th tee
//                        lists 10 to 18 first (every one of the 422
//                        finished rounds of the 2026 RSM, 211 of them
//                        from the 10th); `value` is the strokes.
//       scoreType.displayValue  the hole to par: "-1", "E", "+2". It is
//                        "OTHER" past +3. These add up to the round's
//                        to-par, on whichever course the round was played
//                        (all 420 rounds of the 2026 RSM, both courses,
//                        and the 2026 Hero World Challenge live).
// A round with to-par and no holes (as the LPGA's CME Group Tour Championship
// sends), or `linescores: []`, comes back as rounds with no strokes.
//
// The scoreboard is 100 KB to 800 KB, so it is never parsed whole for this:
// the scoreboard read deserializes one golfer at a time, through a filter
// that fill_golf_competitor_filter() has added these fields to, and hands
// each golfer to parse_golf_competitor().
#pragma once

#include <ArduinoJson.h>

#include <array>
#include <climits>
#include <cstdint>
#include <cstdlib>
#include <cstring>

namespace espn {
namespace golf {

constexpr int kRounds = 4;
constexpr int kHoles = 18;
// round_to_par for a round not played.
constexpr int8_t kNotPlayed = INT8_MIN;

// Fixed size, no heap: a panel can keep a field of these in PSRAM.
struct GolfCompetitor {
  std::array<char, 12> id{};       // ESPN athlete id, "4585549"
  std::array<char, 4> country{};   // "eng", empty when ESPN sends no flag
  std::array<int8_t, kRounds> round_to_par{kNotPlayed, kNotPlayed, kNotPlayed, kNotPlayed};
  // strokes[r][h]: round r + 1, hole h + 1. 0 = not played.
  std::array<std::array<uint8_t, kHoles>, kRounds> strokes{};
  uint8_t current_round = 0;  // 1 to 4, the latest round with a hole played; 0 = none
  uint8_t thru = 0;           // holes played in current_round, 0 to 18
  // The tee current_round started on: the first hole ESPN lists for it,
  // since it lists them in play order (1 or 10, any hole for a shotgun).
  // A full card of 18 scores looks the same from either tee without it.
  // 0 = none.
  uint8_t start_hole = 0;
  // Each played hole's par on the course that round was played on, from
  // strokes minus ESPN's to-par for the hole: 2 bits a hole, 0 not known,
  // 1 to 3 for par 3 to 5. Read it with hole_par().
  std::array<uint8_t, (kRounds * kHoles * 2 + 7) / 8> hole_pars{};
};

// The par of hole h (0 to 17) in round r (0 to 3) as ESPN scored it; 0 when
// not known (hole not played, or no to-par sent for it).
inline uint8_t hole_par(const GolfCompetitor &g, int r, int h) {
  const int bit = (r * kHoles + h) * 2;
  const uint8_t code = static_cast<uint8_t>((g.hole_pars[bit >> 3] >> (bit & 7)) & 3);
  return code == 0 ? 0 : static_cast<uint8_t>(code + 2);
}

namespace detail {

// "-4" to -4, "+2" to 2, "E" to 0. "-", empty or missing is kNotPlayed, as
// is anything outside what a round can be.
inline int8_t to_par_value(const char *s) {
  if (s == nullptr || s[0] == '\0') return kNotPlayed;
  if (s[0] == 'E' && s[1] == '\0') return 0;
  if (s[0] == '-' && s[1] == '\0') return kNotPlayed;
  char *end = nullptr;
  long v = strtol(s, &end, 10);
  if (end == s || *end != '\0' || v < -60 || v > 99) return kNotPlayed;
  return static_cast<int8_t>(v);
}

// "https://a.espncdn.com/i/teamlogos/countries/500/eng.png" to "eng".
inline void country_from_flag(const char *href, std::array<char, 4> &out) {
  out.fill('\0');
  if (href == nullptr) return;
  const char *slash = strrchr(href, '/');
  const char *name = slash ? slash + 1 : href;
  const char *dot = strchr(name, '.');
  size_t len = dot ? static_cast<size_t>(dot - name) : strlen(name);
  if (len == 0 || len >= out.size()) return;
  memcpy(out.data(), name, len);
}

}  // namespace detail

namespace detail {

// A filter's object for every element of the list parent[key]: the one
// already there, else a new one. (`parent[key][0]` alone adds nothing to an
// empty list.) A list or element the filter already keeps whole (`true`)
// stays whole: the null object returned takes no keys.
inline JsonObject filter_element(JsonObject parent, const char *key) {
  if (parent[key] == true) return JsonObject();
  JsonArray list = parent[key].is<JsonArray>() ? parent[key].as<JsonArray>() : parent[key].to<JsonArray>();
  if (list.size() == 0) return list.add<JsonObject>();
  JsonVariant first = list[0];
  if (first == true) return JsonObject();
  return first.is<JsonObject>() ? first.as<JsonObject>() : first.to<JsonObject>();
}

}  // namespace detail

// Adds the fields parse_golf_competitor() reads to `c`, a filter for one
// entry of competitions[0].competitors. It only adds keys, so it can go
// into a filter that already keeps other fields of the golfer.
inline void fill_golf_competitor_filter(JsonObject c) {
  c["id"] = true;
  c["athlete"]["flag"]["href"] = true;
  JsonObject round = detail::filter_element(c, "linescores");
  round["period"] = true;
  round["displayValue"] = true;
  JsonObject hole = detail::filter_element(round, "linescores");
  hole["period"] = true;
  hole["value"] = true;
  hole["scoreType"]["displayValue"] = true;
}

// Fills `out` from one entry of competitions[0].competitors. False when the
// entry has no id.
inline bool parse_golf_competitor(JsonObjectConst c, GolfCompetitor &out) {
  out = GolfCompetitor{};
  const char *id = c["id"].as<const char *>();
  if (id == nullptr || id[0] == '\0') return false;
  strncpy(out.id.data(), id, out.id.size() - 1);
  detail::country_from_flag(c["athlete"]["flag"]["href"].as<const char *>(), out.country);

  for (JsonObjectConst round : c["linescores"].as<JsonArrayConst>()) {
    int r = round["period"] | 0;
    if (r < 1 || r > kRounds) continue;
    out.round_to_par[r - 1] = detail::to_par_value(round["displayValue"].as<const char *>());
    uint8_t played = 0;
    uint8_t first = 0;
    for (JsonObjectConst hole : round["linescores"].as<JsonArrayConst>()) {
      int h = hole["period"] | 0;
      JsonVariantConst value = hole["value"];
      if (h < 1 || h > kHoles || !value.is<float>()) continue;
      int strokes = static_cast<int>(value.as<float>() + 0.5f);
      if (strokes < 1 || strokes > 20) continue;
      if (first == 0) first = static_cast<uint8_t>(h);
      if (out.strokes[r - 1][h - 1] == 0) played++;
      out.strokes[r - 1][h - 1] = static_cast<uint8_t>(strokes);
      const int8_t hole_to_par = detail::to_par_value(hole["scoreType"]["displayValue"].as<const char *>());
      const int par = hole_to_par == kNotPlayed ? 0 : strokes - hole_to_par;
      const int bit = ((r - 1) * kHoles + (h - 1)) * 2;
      out.hole_pars[bit >> 3] &= static_cast<uint8_t>(~(3u << (bit & 7)));
      if (par >= 3 && par <= 5) out.hole_pars[bit >> 3] |= static_cast<uint8_t>((par - 2) << (bit & 7));
    }
    if (played > 0 && r >= out.current_round) {
      out.current_round = static_cast<uint8_t>(r);
      out.thru = played;
      out.start_hole = first;
    }
  }
  return true;
}

// Total to par after a round, for a golfer who played no such round.
constexpr int16_t kNoTotal = INT16_MIN;

// Total to par through `round` (1 to 4): the sum of rounds 1 to `round`.
// kNoTotal when any of them wasn't played (a missed cut, a withdrawal, a
// round not started) or is still being played: some holes in, not all 18.
// A round sent with no holes at all (the LPGA's) counts as soon as it has a
// to-par, so for those tours ask only about rounds the competition's status
// says are over.
inline int16_t total_after(const GolfCompetitor &g, int round) {
  if (round < 1 || round > kRounds) return kNoTotal;
  int16_t total = 0;
  for (int r = 0; r < round; r++) {
    if (g.round_to_par[r] == kNotPlayed) return kNoTotal;
    int holes = 0;
    for (uint8_t strokes : g.strokes[r]) holes += strokes > 0;
    if (holes > 0 && holes < kHoles) return kNoTotal;
    total = static_cast<int16_t>(total + g.round_to_par[r]);
  }
  return total;
}

// A place in the field after a round. place 0: no place (no total then).
struct GolfPlace {
  uint16_t place = 0;
  bool tied = false;
};

// Every golfer's total after each round, for places after each round (the
// climb chart): add each golfer as the scoreboard read hands them over, then
// ask for the drawn golfers' places. During a round, the place after it
// counts only the golfers who have finished it (total_after). One GolfField
// is one tournament: a tour's scoreboard can list two at once (the DP World
// Tour's Australian Open and Nedbank Golf Challenge, 12/3), so add only the
// golfers of the event being drawn, and clear() per event. 2 bytes a round a
// golfer, no ids, so the whole field is 1,412 B; kFieldMax (176) covers The
// Open's 156 and the Alfred Dunhill Links' 168.
class GolfField {
 public:
  static constexpr uint16_t kFieldMax = 176;

  // Starts a new field: call before each read's first golfer.
  void clear() {
    this->n_ = 0;
    this->complete_ = false;
    this->overflow_ = false;
  }
  uint16_t size() const { return this->n_; }
  // True once finish() has been called on a field that took every golfer.
  bool complete() const { return this->complete_; }

  // False when the field is full; that golfer is not counted, and the field
  // can't be complete until the next clear().
  bool add(const GolfCompetitor &g) {
    if (this->n_ >= kFieldMax) {
      this->overflow_ = true;
      this->complete_ = false;
      return false;
    }
    for (int r = 0; r < kRounds; r++) this->totals_[this->n_][r] = total_after(g, r + 1);
    this->n_++;
    this->complete_ = false;  // a golfer after finish(): not one whole read
    return true;
  }

  // Call when the read has handed over every golfer. A read that broke off
  // never calls it, so a part of the field gives no places.
  void finish() { this->complete_ = !this->overflow_; }

  // Place after `round` of `g`, one of the golfers added: 1 + the golfers
  // ahead of them, among the golfers with a total then; tied when another
  // golfer has the same total. No place (0) until the field is complete.
  GolfPlace place_after(const GolfCompetitor &g, int round) const {
    GolfPlace out;
    if (!this->complete_) return out;
    int16_t mine = total_after(g, round);
    if (mine == kNoTotal) return out;
    uint16_t ahead = 0, same = 0;
    for (uint16_t i = 0; i < this->n_; i++) {
      int16_t t = this->totals_[i][round - 1];
      if (t == kNoTotal) continue;
      if (t < mine) ahead++;
      if (t == mine) same++;
    }
    out.place = static_cast<uint16_t>(ahead + 1);
    out.tied = same > 1;
    return out;
  }

 private:
  std::array<std::array<int16_t, kRounds>, kFieldMax> totals_{};
  uint16_t n_ = 0;
  bool complete_ = false;
  bool overflow_ = false;
};

}  // namespace golf
}  // namespace espn
