// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The F1 page: a Grand Prix weekend from ESPN's public API, as the race the
// page's scenes draw (racing_page.h).
//
// Where each fact comes from:
// - The weekend (its sessions, their times and states, the drivers' names)
//   and the season's calendar: ESPN's site scoreboard for racing/f1, one
//   read every few minutes.
// - During a session, one round of reads every kF1RoundMs: the competition
//   document on ESPN's core API (the running order, each car's number, team
//   colour and grid slot), the competition's status (lap, flag, state), and
//   the statistics of up to kF1StatReads drivers (gap to the leader, laps,
//   pit stops), the ones the scenes on screen need most, oldest first
//   (f1_pick_reads). A round's reads share one TLS connection, closed when
//   the round ends: 22 reads take about 2 s on one connection and 17 s with
//   a new one each.
//
// ESPN runs about a minute behind the race. It has no interval to the car
// ahead, tyres, pit lane, safety car or car positions on track: the gap
// ribbon and the track map are drawn from the gap to the leader, and the
// track map places each car by that gap and the leader's lap time.
//
// Fixed-size throughout, so a read allocates nothing outside its JSON
// document. Pure, with no ESPHome includes, so the host tests compile it.
#pragma once

#include <ArduinoJson.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "espn_parse.h"
#include "in_place.h"
#include "league_switches.h"
#include "racing_settings.h"
#include "weather.h"

// Runs a few times a second at most: built for size, as flights.h is.
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize("Os")
#endif

namespace espn {

// ---- Sizes and timing ------------------------------------------------------

// A series whose feed has the running order alone gets a board of its own
// (racing_board.h). With none switched on, every size below is as F1 needs it.
#define RACING_BOARDS() (LEAGUE_NASCAR() || LEAGUE_INDYCAR())
inline constexpr bool kRacingBoards = RACING_BOARDS();

// One copy in flash of a helper that every series calls. With F1 alone the
// compiler picks, as it always has.
#if RACING_BOARDS()
#define RACING_SHARED __attribute__((noinline))
#else
#define RACING_SHARED
#endif

// 22 on F1's 2026 grid; the 2026 Daytona 500 listed 45
constexpr uint8_t kF1Cars = kRacingBoards ? 48 : 24;
// A driver on the page: F1's three letters, or a surname
constexpr size_t kRacerMax = kRacingBoards ? 16 : 4;
constexpr uint8_t kF1Sessions = 6;   // FP1 to the race, or a sprint weekend's six
constexpr size_t kF1NameMax = 28;    // "SAUDI ARABIAN GRAND PRIX" and its end
// One round of reads during a session starts this long after the last
// began. Each round is 2 + kF1StatReads reads on one connection.
constexpr uint32_t kF1RoundMs = 10 * 1000;
// Driver statistics read per round: the whole 2026 grid, so every gap is
// at most one round old. Set from the read bench's numbers on MoonHub75 and
// Waveshare (22 reads on one connection: 1.9 s a round).
constexpr uint8_t kF1StatReads = 22;
// A bit per statistics read in a round, which read (f1_stat_mark).
using F1StatMask = uint32_t;
static_assert(kF1StatReads <= 32, "F1StatMask holds a bit per statistics read");
// The weekend read: every 10 min, every minute near a session's start or
// while one runs (to see the next one), at once when the page comes up.
constexpr uint32_t kF1WeekendMs = 10 * 60 * 1000;
constexpr uint32_t kF1WeekendNearMs = 60 * 1000;
constexpr int64_t kF1NearS = 15 * 60;
// Rounds start this long before a session's listed start, so lights out
// isn't missed, and go on this long after it ends (the podium, the result).
constexpr int64_t kF1LeadS = 3 * 60;
constexpr int64_t kF1AfterS = 60 * 60;
// ESPN's season calendar ends a Grand Prix's weekend this long after lights
// out: Las Vegas 2026 at 07:00Z for a 04:00Z race, Qatar 19:00Z for 16:00Z,
// Abu Dhabi 16:00Z for 13:00Z, and every 2027 race the same.
constexpr int64_t kF1CalendarAfterRaceS = 3 * 3600;
// A round older than this isn't drawn as live: the page says it is waiting.
constexpr uint32_t kF1StaleMs = 120 * 1000;
// Once a session is over, its result is read again this often.
constexpr uint32_t kF1OverMs = 5 * 60 * 1000;
// Director: each scene stays up this long before the next.
constexpr uint32_t kF1SceneMs = 15 * 1000;
// The battle cam keeps its pair at least this long once picked.
constexpr uint32_t kF1BattleHoldMs = 20 * 1000;
// The leader's lap, when two lap starts haven't been seen yet.
constexpr uint32_t kF1LapDefaultMs = 90 * 1000;
// A car whose laps stood still while the leader did this many is out.
constexpr uint8_t kF1OutLaps = 3;
// An out car is still read this often, so one that goes back out after its
// stop is seen racing again.
constexpr uint32_t kF1OutReadMs = 60 * 1000;

// ---- The series ------------------------------------------------------------

// ESPN's event and competition ids: F1's have nine digits, NASCAR's twelve.
using RacingId = uint64_t;

// A racing series, and where ESPN's feed for it differs: the reads, the
// weekend and its timing below go by the one they are given.
struct RacingSeries {
  const char *path;   // its name in ESPN's addresses
  const char *title;  // the page's word for it with no race to name
  bool sessions;      // a weekend has sessions of a type each (f1_kind); false: one race
  bool gaps;          // each driver's statistics (gap, laps, stops) are there to read; false: the order alone
  uint32_t round_ms;  // a round of reads starts this long after the last began
  uint32_t stale_ms;  // a round older than this isn't drawn as live
  int64_t result_s;   // a session's result stays up until this long after its start
  int64_t late_s{4 * 3600};  // one still "pre" this long after its listed start won't run then
};
inline constexpr RacingSeries kF1Series{"f1", "F1", true, true, kF1RoundMs, kF1StaleMs, 2 * 3600 + kF1AfterS};

// ---- Where the reads go ----------------------------------------------------

// ESPN's site scoreboard for a series and its core API, under the same roots
// as every other read, so a bench build that moves them (set_site_root,
// set_core_root) points the page at a recorded race too.
inline void f1_weekend_url(char *out, size_t n, const RacingSeries &series = kF1Series) {
  snprintf(out, n, "%sracing/%s/scoreboard", current_site_root(), series.path);
}

// What a round reads: 0 the competition (the running order), 1 its status,
// 2 one driver's statistics.
inline void f1_url(char *out, size_t n, int what, RacingId event, RacingId comp, uint32_t driver = 0,
                   const RacingSeries &series = kF1Series) {
  int w = snprintf(out, n, "%sracing/leagues/%s/events/%llu/competitions/%llu", current_core_root(), series.path,
                   (unsigned long long) event, (unsigned long long) comp);
  if (w < 0 || (size_t) w >= n)
    return;
  if (what == 1)
    snprintf(out + w, n - (size_t) w, "/status");
  else if (what == 2)
    snprintf(out + w, n - (size_t) w, "/competitors/%u/statistics", (unsigned) driver);
}

// ---- What a weekend is -----------------------------------------------------

enum class F1Kind : uint8_t { OTHER, PRACTICE, QUALI, SPRINT, RACE };
enum class F1State : uint8_t { PRE, IN, POST };
enum class F1Flag : uint8_t { NONE, GREEN, YELLOW, SC, VSC, RED, CHECKER };

// A race the cars race: lights out, overtakes, a chequered flag.
inline bool f1_racing(F1Kind k) { return k == F1Kind::RACE || k == F1Kind::SPRINT; }

struct F1Session {
  RacingId comp{0};  // ESPN's competition id
  int64_t start{0};  // epoch seconds
  F1Kind kind{F1Kind::OTHER};
  F1State state{F1State::PRE};
  char abbr[8]{};  // ESPN's "FP1", "Qual", "Race", for the page: f1_session_word
#if RACING_BOARDS()
  bool day_only{false};     // ESPN has the race's day but no time yet: start is midday on it
  uint16_t ended_min{0};    // minutes past start when the race was first seen over, 0 for not seen
  char name[kF1NameMax]{};  // "DAYTONA 500"
#endif
};

struct F1Name {
  uint32_t id{0};  // ESPN's athlete id, the competitor id in the core API
  char code[kRacerMax]{};  // "NOR", "STENHOUSE"
};

struct F1Weekend {
  const RacingSeries *series{&kF1Series};
  bool valid{false};
  RacingId event{0};    // ESPN's event id
  uint32_t circuit{0};  // ESPN's circuit id
  char name[kF1NameMax]{};  // "QATAR GRAND PRIX", sponsors left off
  F1Session s[kF1Sessions]{};
  uint8_t ns{0};
  F1Name names[kF1Cars]{};
  uint8_t nn{0};
  // The season calendar's next Grand Prix after this weekend: its name and
  // its race's start (the calendar's end date less kF1CalendarAfterRaceS),
  // 0 for none.
  char next_name[kF1NameMax]{};
  int64_t next_race{0};
};

// ---- Names -----------------------------------------------------------------

namespace detail {

// One UTF-8 letter as its plain capital, for a driver's code and a Grand
// Prix's name: "ü" is U, "é" is E. Returns the bytes used; *out is 0 for
// anything that isn't a letter.
inline size_t f1_fold(const char *p, char *out) {
  const unsigned char c = (unsigned char) p[0];
  if (c < 0x80) {
    *out = (char) ((c >= 'a' && c <= 'z') ? c - 32 : c);
    return 1;
  }
  if (c == 0xC3 && p[1] != '\0') {
    // Latin-1 letters U+00C0 to U+00FF: the plain letter each is built on
    static const char kBase[] = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTSAAAAAAACEEEEIIIIDNOOOOOxOUUUUYTY";
    const unsigned char d = (unsigned char) p[1];
    *out = (d >= 0x80 && d <= 0xBF) ? kBase[d - 0x80] : 0;
    if (*out == 'x')
      *out = 0;
    return 2;
  }
  *out = 0;
  size_t n = 1;
  while ((((unsigned char) p[n]) & 0xC0) == 0x80)
    n++;
  return n;
}

// Upper case, accents folded, anything else dropped but single spaces.
inline void f1_upper(char *dst, size_t n, const char *src) {
  size_t o = 0;
  for (const char *p = src; *p != '\0' && o + 1 < n;) {
    char c;
    p += f1_fold(p, &c);
    if (c == ' ' && (o == 0 || dst[o - 1] == ' '))
      continue;
    if (c != 0 && (c == ' ' || c == '-' || c == '.' || c == '\'' || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')))
      dst[o++] = c;
  }
  while (o > 0 && dst[o - 1] == ' ')
    o--;
  dst[o] = '\0';
}

}  // namespace detail

// The three-letter code F1 uses, from ESPN's names: the first three
// letters of the surname ("K. Antonelli" is ANT, "N. Hülkenberg" HUL).
// The surname is what follows the initial in shortName, else the last word
// of displayName.
inline void f1_code(char out[4], const char *short_name, const char *display_name) {
  out[0] = '\0';
  const char *src = nullptr;
  if (short_name != nullptr) {
    const char *dot = strstr(short_name, ". ");
    if (dot != nullptr)
      src = dot + 2;
  }
  if (src == nullptr && display_name != nullptr) {
    const char *sp = strrchr(display_name, ' ');
    src = sp != nullptr ? sp + 1 : display_name;
  }
  if (src == nullptr)
    return;
  size_t o = 0;
  for (const char *p = src; *p != '\0' && o < 3;) {
    char c;
    p += detail::f1_fold(p, &c);
    if (c >= 'A' && c <= 'Z')
      out[o++] = c;
  }
  out[o] = '\0';
}

// The calendar's places take one or two words. Keep both for places like
// Las Vegas, even when the sponsor in front is new.
inline void f1_gp_name(char *dst, size_t n, const char *label) {
  char up[64];
  detail::f1_upper(up, sizeof(up), label != nullptr ? label : "");
  char *gp = strstr(up, " GRAND PRIX");
  const bool grand_prix = gp != nullptr;
  if (gp == nullptr)
    gp = strstr(up, " GP");
  if (gp == nullptr) {
    snprintf(dst, n, "%s", up);
    return;
  }
  *gp = '\0';
  const char *place = up;
  auto first_is = [](const char *s, const char *w) {
    const size_t k = strlen(w);
    return strncmp(s, w, k) == 0 && (s[k] == ' ' || s[k] == '\0');
  };
  while (true) {
    const char *sp = strchr(place, ' ');
    if (sp == nullptr)
      break;
    const bool sponsor = first_is(place, "AIRWAYS") || first_is(place, "AIRLINES") || first_is(place, "AIR") ||
                         first_is(place, "CRUISES") || first_is(place, "1");
    const bool prefix = grand_prix && (strchr(sp + 1, ' ') != nullptr || first_is(place, "HEUER") ||
                                       first_is(place, "AWS") || first_is(place, "HEINEKEN"));
    if (strlen(place) <= 14 && !sponsor && !prefix)
      break;
    place = sp + 1;
  }
  const size_t len = strlen(place);
  if (grand_prix && len + sizeof(" GP") > n)
    snprintf(dst, n, "%s", n >= sizeof("GP") ? "GP" : "");
  else
    snprintf(dst, n, "%s%s", place, grand_prix && len + sizeof(" GRAND PRIX") <= n ? " GRAND PRIX" : " GP");
}

// "FP1", "QUALIFYING", "SPRINT", "RACE": the session as the page names it.
inline const char *f1_session_word(const F1Session &s) {
  switch (s.kind) {
    case F1Kind::RACE:
      return "RACE";
    case F1Kind::SPRINT:
      return "SPRINT";
    case F1Kind::QUALI:
      return strstr(s.abbr, "S") == s.abbr ? "SPRINT QUALI" : "QUALIFYING";
    default:
      return s.abbr[0] != '\0' ? s.abbr : "SESSION";
  }
}

// ESPN's session type: abbreviation "Race", "Qual", "FP1" to "FP3", and on
// sprint weekends "SS" or "SQ" (the sprint's qualifying) and "SR" (the
// sprint, with no text; Miami 2026 and every 2027 sprint).
inline F1Kind f1_kind(const char *abbr, const char *text) {
  auto has = [](const char *s, const char *w) { return s != nullptr && strstr(s, w) != nullptr; };
  if (has(abbr, "Qual") || has(text, "Qual") || has(text, "Shootout") || (abbr && (!strcmp(abbr, "SS") || !strcmp(abbr, "SQ"))))
    return F1Kind::QUALI;
  if (has(abbr, "Sprint") || has(text, "Sprint") || (abbr && !strcmp(abbr, "SR")))
    return F1Kind::SPRINT;
  if (has(abbr, "Race") || has(text, "Race"))
    return F1Kind::RACE;
  if (has(abbr, "FP") || has(text, "Practice"))
    return F1Kind::PRACTICE;
  return F1Kind::OTHER;
}

RACING_SHARED inline F1State f1_state(const char *state) {
  if (state != nullptr && strcmp(state, "in") == 0)
    return F1State::IN;
  if (state != nullptr && strcmp(state, "post") == 0)
    return F1State::POST;
  return F1State::PRE;
}

inline F1Flag f1_flag(const char *flag) {
  if (flag == nullptr || flag[0] == '\0')
    return F1Flag::NONE;
  if (!strcmp(flag, "GREEN"))
    return F1Flag::GREEN;
  if (!strcmp(flag, "CHECKER") || !strcmp(flag, "CHECKERED"))
    return F1Flag::CHECKER;
  if (!strcmp(flag, "RED"))
    return F1Flag::RED;
  if (strstr(flag, "VIRTUAL") != nullptr || !strcmp(flag, "VSC"))
    return F1Flag::VSC;
  if (strstr(flag, "SAFETY") != nullptr || !strcmp(flag, "SC"))
    return F1Flag::SC;
  if (strstr(flag, "YELLOW") != nullptr || !strcmp(flag, "CAUTION"))
    return F1Flag::YELLOW;
  return F1Flag::NONE;
}

namespace detail {

inline RacingId racing_id(JsonVariantConst v) {
  if (v.is<const char *>())
    return (RacingId) strtoull(v.as<const char *>(), nullptr, 10);
  return v | (RacingId) 0;
}

inline uint32_t f1_id(JsonVariantConst v) {
  if (v.is<const char *>())
    return (uint32_t) strtoul(v.as<const char *>(), nullptr, 10);
  return v | 0u;
}

inline uint32_t f1_rgb(const char *hex) {
  if (hex == nullptr || strlen(hex) != 6)
    return 0xFFFFFF;
  char *end = nullptr;
  const unsigned long v = strtoul(hex, &end, 16);
  return (end != nullptr && *end == '\0') ? (uint32_t) v : 0xFFFFFF;
}

inline int64_t f1_time(const char *iso) { return parse_iso8601_z(iso); }

}  // namespace detail

// ---- The weekend read ------------------------------------------------------

namespace detail {

inline void fill_f1_weekend_filter(JsonDocument &f) {
  JsonObject root = f.to<JsonObject>();
  keep(keep_each(keep_each(root, "leagues"), "calendar"), {"label", "startDate", "endDate"});
  JsonObject ev = keep_each(root, "events");
  keep(ev, {"id", "name", "endDate"});
  keep(keep_in(ev, "circuit"), {"id"});
  JsonObject c = keep_each(ev, "competitions");
  keep(c, {"id", "date"});
  keep(keep_in(c, "type"), {"abbreviation", "text"});
  keep(keep_in(keep_in(c, "status"), "type"), {"state"});
  JsonObject a = keep_each(c, "competitors");
  keep(a, {"id"});
  keep(keep_in(a, "athlete"), {"shortName", "displayName"});
}

}  // namespace detail

// ESPN's site scoreboard for a series: the weekend it lists (events[0]),
// and the season calendar's next Grand Prix after `now` once that weekend
// is over. True for a scoreboard document, even one with no event.
template<typename TInput>
bool parse_f1_weekend(TInput &input, int64_t now, F1Weekend &out, const RacingSeries &series = kF1Series) {
  JsonDocument filter(detail::json_allocator());
  detail::fill_f1_weekend_filter(filter);
  JsonDocument doc(detail::json_allocator());
  DeserializationError err = deserializeJson(doc, input, DeserializationOption::Filter(filter),
                                             DeserializationOption::NestingLimit(20));
  if (err || !doc["events"].is<JsonArrayConst>())
    return false;
  F1Weekend w;
  w.series = &series;
  JsonObjectConst e = doc["events"][0];
  int64_t end = 0;
  if (!e.isNull()) {
    w.event = detail::racing_id(e["id"]);
    w.circuit = detail::f1_id(e["circuit"]["id"]);
    f1_gp_name(w.name, sizeof(w.name), e["name"] | "");
    end = detail::f1_time(e["endDate"] | (const char *) nullptr);
    for (JsonObjectConst s : e["competitions"].as<JsonArrayConst>()) {
      if (w.ns >= kF1Sessions)
        break;
      F1Session &x = w.s[w.ns];
      x.comp = detail::racing_id(s["id"]);
      if (x.comp == 0)
        continue;
      x.start = detail::f1_time(s["date"] | (const char *) nullptr);
      const char *ab = s["type"]["abbreviation"] | "";
      x.kind = series.sessions ? f1_kind(ab, s["type"]["text"] | "") : F1Kind::RACE;
      snprintf(x.abbr, sizeof(x.abbr), "%s", ab);
      detail::clean_chars(x.abbr);  // the state has it
      x.state = f1_state(s["status"]["type"]["state"] | "");
      w.ns++;
    }
    // The drivers' names, the latest session's first: a practice session
    // can list a reserve driver the race doesn't.
    JsonArrayConst comps = e["competitions"].as<JsonArrayConst>();
    for (int k = (int) comps.size() - 1; k >= 0; k--)
      for (JsonObjectConst d : comps[k]["competitors"].as<JsonArrayConst>()) {
        const uint32_t id = detail::f1_id(d["id"]);
        if (id == 0 || w.nn >= kF1Cars)
          continue;
        bool known = false;
        for (uint8_t i = 0; i < w.nn && !known; i++)
          known = w.names[i].id == id;
        if (known)
          continue;
        F1Name &nm = w.names[w.nn];
        nm.id = id;
        f1_code(nm.code, d["athlete"]["shortName"] | (const char *) nullptr,
                d["athlete"]["displayName"] | (const char *) nullptr);
        if (nm.code[0] != '\0')
          w.nn++;
      }
  }
  // The next Grand Prix: the first on the calendar still to end that starts
  // after this weekend's race (the event's end date is its race's start).
  JsonArrayConst calendar = doc["leagues"][0]["calendar"];
  for (JsonObjectConst x : calendar) {
    const int64_t cal_end = detail::f1_time(x["endDate"] | (const char *) nullptr);
    const int64_t first = detail::f1_time(x["startDate"] | (const char *) nullptr);
    if (cal_end <= now || (end != 0 && first <= end))
      continue;
    f1_gp_name(w.next_name, sizeof(w.next_name), x["label"] | "");
    w.next_race = cal_end - kF1CalendarAfterRaceS;
    break;
  }
  w.valid = true;
  out = w;
  return true;
}

// ---- The drivers to follow -------------------------------------------------

// The grid's codes, so Follow has drivers to pick before any read: the panel
// reads the weekend only once F1 is followed, and ESPN names nobody until a
// weekend's first session. ESPN's 22 at Abu Dhabi 2026, the season's last
// race, who are also the 2027 grid Formula 1 announced on 2026-11-26. Each
// is what f1_code makes of ESPN's name, so the race finds the driver by it.
inline constexpr char kF1Grid[][4] = {"ALB", "ALO", "ANT", "BEA", "BOR", "BOT", "CAM", "COL", "GAS", "HAD", "HAM",
                                      "HUL", "LAW", "LEC", "LIN", "NOR", "PER", "PIA", "RUS", "SAI", "STR", "VER"};

// The codes Follow lists, each once: add(const char *) for this weekend's
// drivers, then for the rest of the grid.
template<typename F> void f1_follow_codes(const F1Weekend &w, F &&add) {
  for (uint8_t i = 0; i < w.nn; i++)
    add((const char *) w.names[i].code);
  for (const char *code : kF1Grid) {
    bool listed = false;
    for (uint8_t i = 0; i < w.nn && !listed; i++)
      listed = strcmp(w.names[i].code, code) == 0;
    if (!listed)
      add(code);
  }
}

// ---- A session's reads -----------------------------------------------------

// Who built the car, in a series that says.
enum class RaceMake : uint8_t { NONE, TOYOTA, CHEVROLET, FORD, HONDA };

inline RaceMake race_make(const char *s) {
  return !strcmp(s, "Toyota") ? RaceMake::TOYOTA
         : !strcmp(s, "Chevrolet") ? RaceMake::CHEVROLET
         : !strcmp(s, "Ford") ? RaceMake::FORD
         : !strcmp(s, "Honda") ? RaceMake::HONDA
                               : RaceMake::NONE;
}

struct F1Entry {
  uint32_t id{0};
  uint8_t order{0};  // ESPN's running order, 0 when it has none yet
  uint8_t grid{0};   // startOrder
  char num[4]{};     // the car's number
#if RACING_BOARDS()
  RaceMake make{RaceMake::NONE};
#endif
  uint32_t rgb{0xFFFFFF};
};

struct F1Order {
  F1Entry e[kF1Cars]{};
  uint8_t n{0};
};

// The competition document: every car, its running order and grid slot.
template<typename TInput> bool parse_f1_order(TInput &input, F1Order &out) {
  JsonDocument filter(detail::json_allocator());
  JsonObject c = filter["competitors"][0].to<JsonObject>();
  c["id"] = true;
  c["order"] = true;
  c["startOrder"] = true;
  c["vehicle"]["number"] = true;
  c["vehicle"]["teamColor"] = true;
  if (kRacingBoards)
    c["vehicle"]["manufacturer"] = true;
  JsonDocument doc(detail::json_allocator());
  DeserializationError err = deserializeJson(doc, input, DeserializationOption::Filter(filter),
                                             DeserializationOption::NestingLimit(10));
  if (err || !doc["competitors"].is<JsonArrayConst>())
    return false;
  F1Order o;
  for (JsonObjectConst x : doc["competitors"].as<JsonArrayConst>()) {
    if (o.n >= kF1Cars)
      break;
    F1Entry &e = o.e[o.n];
    e.id = detail::f1_id(x["id"]);
    if (e.id == 0)
      continue;
    const int ord = x["order"] | 0, grid = x["startOrder"] | 0;
    e.order = (uint8_t) (ord > 0 && ord <= 99 ? ord : 0);
    e.grid = (uint8_t) (grid > 0 && grid <= 99 ? grid : 0);
    snprintf(e.num, sizeof(e.num), "%s", x["vehicle"]["number"] | "");
    e.rgb = detail::f1_rgb(x["vehicle"]["teamColor"] | (const char *) nullptr);
#if RACING_BOARDS()
    e.make = race_make(x["vehicle"]["manufacturer"] | "");
#endif
    o.n++;
  }
  out = o;
  return true;
}

struct F1Status {
  uint16_t lap{0};
  F1Flag flag{F1Flag::NONE};
  F1State state{F1State::PRE};
#if RACING_BOARDS()
  bool finished{true};  // false: "post", and not for a finish (board_finished)
#endif
};

#if RACING_BOARDS()
// Whether ESPN's name for a race it has as "post" is a finish: one that was
// stopped, put off or canceled is "post" too.
inline bool board_finished(const char *status) { return status[0] == '\0' || !strcmp(status, "STATUS_FINAL"); }
#endif

namespace detail {

inline void fill_f1_status_filter(JsonDocument &f) {
  JsonObject root = f.to<JsonObject>();
  keep(root, {"period", "flag"});
  JsonObject type = keep_in(root, "type");
  keep(type, {"state"});
  if (kRacingBoards)
    keep(type, {"name"});
}

}  // namespace detail

// The competition's status: the lap (period), the flag and the state.
template<typename TInput> bool parse_f1_status(TInput &input, F1Status &out) {
  JsonDocument filter(detail::json_allocator());
  detail::fill_f1_status_filter(filter);
  JsonDocument doc(detail::json_allocator());
  DeserializationError err = deserializeJson(doc, input, DeserializationOption::Filter(filter),
                                             DeserializationOption::NestingLimit(10));
  if (err || !doc["type"]["state"].is<const char *>())
    return false;
  F1Status s;
  const int lap = doc["period"] | 0;
  s.lap = (uint16_t) (lap > 0 && lap < 1000 ? lap : 0);
  s.flag = f1_flag(doc["flag"] | "");
  s.state = f1_state(doc["type"]["state"]);
#if RACING_BOARDS()
  s.finished = board_finished(doc["type"]["name"] | "");
#endif
  out = s;
  return true;
}

struct F1Stat {
  int32_t gap_ms{-1};  // gapToLeader (behindTime after the session), -1 when ESPN has none (the leader, a lapped car)
  uint8_t place{0};
  uint16_t laps{0};  // lapsCompleted
  int8_t behind{-1};  // behindLaps: laps down, -1 when ESPN has none (a car on the lead lap, some reads of a lapped one)
  uint8_t pits{0};  // pitsTaken
};

namespace detail {

inline void fill_f1_stat_filter(JsonDocument &f) {
  keep(keep_each(keep_each(keep_in(f.to<JsonObject>(), "splits"), "categories"), "stats"), {"name", "value"});
}

}  // namespace detail

// One driver's statistics.
template<typename TInput> bool parse_f1_stat(TInput &input, F1Stat &out) {
  JsonDocument filter(detail::json_allocator());
  detail::fill_f1_stat_filter(filter);
  JsonDocument doc(detail::json_allocator());
  DeserializationError err = deserializeJson(doc, input, DeserializationOption::Filter(filter),
                                             DeserializationOption::NestingLimit(10));
  if (err || !doc["splits"]["categories"].is<JsonArrayConst>())
    return false;
  F1Stat s;
  // Once a session is over ESPN drops gapToLeader and gives the same gap
  // as behindTime (Abu Dhabi 2026, the race and qualifying).
  int32_t behind_ms = -1;
  JsonArrayConst cats = doc["splits"]["categories"];
  for (JsonObjectConst cat : cats)
    for (JsonObjectConst x : cat["stats"].as<JsonArrayConst>()) {
      const char *name = x["name"] | "";
      const double v = x["value"] | -1.0;
      if (!std::isfinite(v) || v < 0)
        continue;
      if (!strcmp(name, "gapToLeader") && v < 24.0 * 3600 * 1000)
        s.gap_ms = (int32_t) v;
      else if (!strcmp(name, "behindTime") && v < 24.0 * 3600 * 1000)
        behind_ms = (int32_t) v;
      else if (!strcmp(name, "place") && v < 100)
        s.place = (uint8_t) v;
      else if (!strcmp(name, "lapsCompleted") && v < 1000)
        s.laps = (uint16_t) v;
      else if (!strcmp(name, "behindLaps") && v < 100)
        s.behind = (int8_t) v;
      else if (!strcmp(name, "pitsTaken") && v < 100)
        s.pits = (uint8_t) v;
    }
  if (s.gap_ms < 0)
    s.gap_ms = behind_ms;
  out = s;
  return true;
}

// The firmware's entry points, reading the HTTP reply through the same
// ByteSource as the weather reads. Compiled once, in espn_parse.cpp, for the
// reason weather.h gives.
bool parse_f1_weekend_from(ByteSource &input, int64_t now, F1Weekend &out, const RacingSeries &series = kF1Series);
bool parse_f1_order_from(ByteSource &input, F1Order &out);
bool parse_f1_status_from(ByteSource &input, F1Status &out);
bool parse_f1_stat_from(ByteSource &input, F1Stat &out);

// ---- The race the scenes draw ----------------------------------------------

struct F1Car {
  uint32_t id{0};
  char num[4]{};
  char code[kRacerMax]{};  // "NOR", or the car number until the names are read
  uint32_t rgb{0xFFFFFF};
  uint8_t order{0};
  uint8_t grid{0};
#if RACING_BOARDS()
  RaceMake make{RaceMake::NONE};
#endif
  // From the driver's statistics, when read
  uint32_t stat_ms{0};  // millis() of the last read, 0 for never
  int32_t gap_ms{-1};
  uint8_t place{0};
  uint16_t laps{0};
  uint8_t pits{0};
  uint16_t laps_lap{0};  // the race's lap when `laps` last moved
  uint8_t down{0};      // laps down as of this car's last read (f1_laps_down)
  bool out{false};
};

enum class F1MomentKind : uint8_t { NONE, LIGHTS, OVERTAKE, FINISH };

struct F1Moment {
  F1MomentKind kind{F1MomentKind::NONE};
  uint32_t at_ms{0};
  uint8_t pos{0};       // OVERTAKE: the place won
  uint32_t a{0}, b{0};  // OVERTAKE: who passed whom; FINISH: unused
  uint32_t podium[3]{};
};

constexpr uint8_t kF1Moments = 4;

struct F1Race {
  RacingId comp{0};
  F1Kind kind{F1Kind::OTHER};
  F1State state{F1State::PRE};
  F1Flag flag{F1Flag::NONE};
  uint16_t lap{0};
  F1Car car[kF1Cars]{};
  uint8_t n{0};  // car[] in running order: order, then grid before the start
  // When the leader's current lap began (millis), and the last lap's length
  uint32_t lap_ms{0};
  uint32_t lap_len_ms{kF1LapDefaultMs};
  uint32_t read_ms{0};  // the last round that read the order
  // The last round began with the cars known, so it could pick their
  // statistics. The first round after f1_begin can't: it reads no gaps.
  bool picked{false};
  // Moments not yet played, oldest first
  F1Moment moment[kF1Moments]{};
  uint8_t nm{0};
  // Overtakes already told, so a pair swapping back and forth on ESPN's
  // reads doesn't play twice in a minute
  uint32_t told_a{0}, told_b{0}, told_ms{0};
  // The battle cam's pair, kept kF1BattleHoldMs once picked
  uint32_t bat_a{0}, bat_b{0}, bat_ms{0};
};

inline F1Car *f1_find(F1Race &r, uint32_t id) {
  for (uint8_t i = 0; i < r.n; i++)
    if (r.car[i].id == id)
      return &r.car[i];
  return nullptr;
}
inline const F1Car *f1_find(const F1Race &r, uint32_t id) {
  for (uint8_t i = 0; i < r.n; i++)
    if (r.car[i].id == id)
      return &r.car[i];
  return nullptr;
}

// A followed driver by code ("NOR"), -1 when not in the field.
inline int f1_index_of(const F1Race &r, const char *code) {
  if (code == nullptr || code[0] == '\0')
    return -1;
  for (uint8_t i = 0; i < r.n; i++)
    if (strcmp(r.car[i].code, code) == 0)
      return i;
  return -1;
}

inline void f1_push_moment(F1Race &r, const F1Moment &m) {
  if (r.nm == kF1Moments) {  // the oldest goes
    memmove(&r.moment[0], &r.moment[1], sizeof(F1Moment) * (kF1Moments - 1));
    r.nm--;
  }
  r.moment[r.nm++] = m;
}

inline void f1_pop_moment(F1Race &r) {
  if (r.nm == 0)
    return;
  memmove(&r.moment[0], &r.moment[1], sizeof(F1Moment) * (kF1Moments - 1));
  r.nm--;
  r.moment[r.nm] = F1Moment{};
}

// Starts a session's race over: a new competition clears every car.
inline void f1_begin(F1Race &r, RacingId comp, F1Kind kind) {
  if (r.comp == comp)
    return;
  reset_in_place(r);
  r.comp = comp;
  r.kind = kind;
}

// The leader's laps done: its statistics when read, else the lap it is on less one.
inline uint16_t f1_leader_laps(const F1Race &r) {
  if (r.n > 0 && r.car[0].stat_ms != 0 && r.car[0].laps > 0)
    return r.car[0].laps;
  return r.lap > 0 ? (uint16_t) (r.lap - 1) : 0;
}

// The gap the page may show for car i, in ms; -1 for none. ESPN's own
// numbers disagree for about 30 s after a pass or a stop (the driver's place
// isn't the running order yet), and then the gap is left blank rather than
// shown smaller than the car ahead's (Decision on the F1 source, 12/2).
inline int32_t f1_gap(const F1Race &r, uint8_t i) {
  if (i >= r.n)
    return -1;
  // Down the order from the leader, each gap against the last one shown.
  int32_t floor = 0, shown = 0;
  for (uint8_t j = 1; j <= i; j++) {
    const F1Car &c = r.car[j];
    shown = -1;
    if (c.stat_ms == 0 || c.gap_ms < 0 || c.out)
      continue;
    if (c.place != 0 && c.order != 0 && c.place != c.order)
      continue;
    if (c.gap_ms < floor)
      continue;
    shown = floor = c.gap_ms;
  }
  return shown;
}

// Laps down, for a car ESPN gives no gap, as of the car's own last read
// (f1_apply_stat). Not the leader's laps now less the car's: the leader's
// new lap can land before the car's next read, and the car would read one
// lap too many until then (LAW +2L above BOR +1L, recorded Qatar race).
inline uint8_t f1_laps_down(const F1Race &r, uint8_t i) {
  if (i == 0 || i >= r.n || r.car[i].stat_ms == 0 || r.car[i].gap_ms >= 0)
    return 0;
  return r.car[i].down;
}

// The competition document's order, merged into the race. Cars keep what
// their statistics said; new cars come in, gone ones go. Returns true when
// the running order changed. With a followed driver's id in `follow`, an
// overtake for that driver counts as a moment wherever it is.
inline bool f1_apply_order(F1Race &r, const F1Order &o, const F1Weekend *w, uint32_t now_ms, uint32_t follow = 0) {
  // Each car's place before, and the cars sorted where they are: a copy of
  // the race would be on the loop task's stack.
  struct Was {
    uint32_t id;
    uint8_t order;
  } before[kF1Cars];
  const uint8_t nb = r.n;
  for (uint8_t i = 0; i < nb; i++)
    before[i] = {r.car[i].id, r.car[i].order};
  auto was = [&before, nb](uint32_t id) -> const Was * {
    for (uint8_t i = 0; i < nb; i++)
      if (before[i].id == id)
        return &before[i];
    return nullptr;
  };
  // Cars the document no longer lists go
  uint8_t n = 0;
  for (uint8_t i = 0; i < nb; i++) {
    bool listed = false;
    for (uint8_t k = 0; k < o.n && !listed; k++)
      listed = o.e[k].id == r.car[i].id;
    if (listed && n++ != i)
      r.car[n - 1] = r.car[i];
  }
  uint8_t at[kF1Cars];  // each car's place in the document, which settles a tie
  for (uint8_t k = 0; k < o.n && k < kF1Cars; k++) {
    const F1Entry &e = o.e[k];
    uint8_t i = 0;
    while (i < n && r.car[i].id != e.id)
      i++;
    F1Car &c = r.car[i];
    if (i == n) {
      n++;
      c = F1Car{};
    }
    at[i] = k;
    c.id = e.id;
    c.order = e.order;
    c.grid = e.grid;
    c.rgb = e.rgb;
#if RACING_BOARDS()
    c.make = e.make;
#endif
    memcpy(c.num, e.num, sizeof(c.num));
    if (c.code[0] == '\0' || strcmp(c.code, c.num) == 0)
      snprintf(c.code, sizeof(c.code), "%s", e.num);
    if (w != nullptr)
      for (uint8_t j = 0; j < w->nn; j++)
        if (w->names[j].id == e.id)
          memcpy(c.code, w->names[j].code, sizeof(c.code));
  }
  for (uint8_t i = n; i < nb; i++)
    r.car[i] = F1Car{};
  // Running order; before ESPN has one (every order 0), the grid.
  auto key = [](const F1Car &c, uint8_t k) {
    return (c.order != 0 ? c.order : 100 + (c.grid != 0 ? c.grid : 99)) * 256 + k;
  };
  for (uint8_t i = 1; i < n; i++) {
    const F1Car t = r.car[i];
    const uint8_t tk = at[i];
    int j = i - 1;
    while (j >= 0 && key(r.car[j], at[j]) > key(t, tk)) {
      r.car[j + 1] = r.car[j];
      at[j + 1] = at[j];
      j--;
    }
    r.car[j + 1] = t;
    at[j + 1] = tk;
  }
  bool moved = n != nb;
  for (uint8_t i = 0; i < n && !moved; i++)
    moved = r.car[i].id != before[i].id;
  r.n = n;
  r.read_ms = now_ms;
  // An overtake: a car up one place, and the car now right behind it held
  // that place before. Only in a race, past the first lap (lap 1 reshuffles
  // the whole field), for the top 5 or the followed driver.
  if (moved && f1_racing(r.kind) && r.state == F1State::IN && r.lap >= 2) {
    for (uint8_t i = 0; i + 1 < r.n; i++) {
      const F1Car &a = r.car[i], &b = r.car[i + 1];
      const Was *pa = was(a.id), *pb = was(b.id);
      if (pa == nullptr || pb == nullptr || a.order == 0 || pa->order != a.order + 1 || pb->order != a.order)
        continue;
      if (a.out || b.out)
        continue;
      if (a.order > 5 && a.id != follow && b.id != follow)
        continue;
      const bool same = (r.told_a == a.id && r.told_b == b.id) || (r.told_a == b.id && r.told_b == a.id);
      if (same && now_ms - r.told_ms < 60 * 1000)
        continue;
      r.told_a = a.id;
      r.told_b = b.id;
      r.told_ms = now_ms;
      F1Moment m;
      m.kind = F1MomentKind::OVERTAKE;
      m.at_ms = now_ms;
      m.pos = a.order;
      m.a = a.id;
      m.b = b.id;
      f1_push_moment(r, m);
    }
  }
  return moved;
}

// The status read: the lap, the flag, the state. A new lap times the
// leader's last one, for the track map; lights out and the chequered flag
// are moments in a race.
inline void f1_apply_status(F1Race &r, const F1Status &s, uint32_t now_ms) {
  const F1State was = r.state;
  const F1Flag flag_was = r.flag;
  if (s.lap != r.lap && s.lap > 0) {
    if (r.lap_ms != 0 && s.lap == r.lap + 1) {
      // ESPN moves its lap number 40 to 130 s apart on 85 s laps (Qatar,
      // recorded), so the lap time is an average, a quarter for each new lap.
      uint32_t len = now_ms - r.lap_ms;
      if (len >= 40 * 1000 && len <= 240 * 1000) {
        len = std::min<uint32_t>(std::max<uint32_t>(len, 60 * 1000), 150 * 1000);
        r.lap_len_ms = (r.lap_len_ms * 3 + len) / 4;
      }
    }
    r.lap_ms = now_ms == 0 ? 1 : now_ms;
    r.lap = s.lap;
  }
  r.flag = s.flag;
  r.state = s.state;
  if (!f1_racing(r.kind))
    return;
  if (was == F1State::PRE && s.state == F1State::IN) {
    F1Moment m;
    m.kind = F1MomentKind::LIGHTS;
    m.at_ms = now_ms;
    f1_push_moment(r, m);
  }
  const bool done = s.state == F1State::POST || s.flag == F1Flag::CHECKER;
  const bool was_done = was == F1State::POST || flag_was == F1Flag::CHECKER;
  if (done && !was_done && was == F1State::IN) {
    F1Moment m;
    m.kind = F1MomentKind::FINISH;
    m.at_ms = now_ms;
    for (uint8_t i = 0; i < 3 && i < r.n; i++)
      m.podium[i] = r.car[i].id;
    f1_push_moment(r, m);
  }
}

// One round's status and order, the status first so an overtake counts its
// lap, and the podium of a flag in the round taken from the order. last_ok_ms
// is when the last round read, 0 for never. A round after a gap (the first
// since a restart, or the page back after more than stale_ms, the series' own)
// compares with a race read long ago or never, so what it would
// tell already happened: lights out at lap 30, a pass from half an hour ago.
// It keeps the race and leaves those moments out. Returns how many.
inline uint8_t f1_apply_round(F1Race &r, const F1Status &s, const F1Order &o, const F1Weekend *w, uint32_t now_ms,
                              uint32_t last_ok_ms, uint32_t follow = 0, uint32_t stale_ms = kF1StaleMs) {
  r.picked = r.n > 0;
  f1_apply_status(r, s, now_ms);
  f1_apply_order(r, o, w, now_ms, follow);
  // The flag's podium from the order read with it, not the one before
  for (uint8_t k = 0; k < r.nm; k++)
    if (r.moment[k].kind == F1MomentKind::FINISH && r.moment[k].at_ms == now_ms)
      for (uint8_t i = 0; i < 3 && i < r.n; i++)
        r.moment[k].podium[i] = r.car[i].id;
  if (last_ok_ms != 0 && now_ms - last_ok_ms <= stale_ms)
    return 0;
  const uint8_t left = r.nm;
  r.nm = 0;
  return left;
}

// One driver's statistics. A car whose laps stood still while the leader
// did kF1OutLaps more is out (ESPN's retirements are in a document per
// driver, too many reads to make), and stays out until it does another lap.
// ESPN takes laps off a retired car after the flag (Qatar 2026: Stroll 26 to
// 25, Alonso 36 to 34), which isn't one.
// Laps down are ESPN's own behindLaps, read with the car's laps. ESPN leaves
// it out of a few reads of a car with no gap (84 of 3,069 in the Qatar race);
// then they are the leader's laps as they stood at this read, less the car's.
// The leader is read last in a round, so its new lap counts for a car from
// the car's next read on.
inline void f1_apply_stat(F1Race &r, uint32_t id, const F1Stat &s, uint32_t now_ms) {
  F1Car *c = f1_find(r, id);
  if (c == nullptr)
    return;
  const bool lapped_on = c->stat_ms != 0 && s.laps > c->laps;
  if (c->stat_ms == 0 || s.laps != c->laps)
    c->laps_lap = r.lap;
  c->stat_ms = now_ms == 0 ? 1 : now_ms;
  c->gap_ms = s.gap_ms;
  c->place = s.place;
  c->laps = s.laps;
  c->pits = s.pits;
  const uint16_t lead = f1_leader_laps(r);
  c->down = s.behind >= 0 ? (uint8_t) s.behind : s.laps < lead ? (uint8_t) std::min(lead - s.laps, 255) : 0;
  const bool stood = f1_racing(r.kind) && r.state == F1State::IN && r.lap >= c->laps_lap + kF1OutLaps &&
                     c->laps + kF1OutLaps <= r.lap;
  c->out = stood || (c->out && !lapped_on);
}

// ---- Scenes ----------------------------------------------------------------

// Which drivers this round reads: the ones the scenes on screen need, the
// longest unread first, weighted by how much a scene leans on them: the
// followed driver and the cars either side of it most, then the top 10
// for the battle cam, then everyone for the gap ribbon and the track map.
// The leader's gap is always 0, so it is read only for its laps, last.
// cut_id, the driver whose reply was cut off last round, goes last of all:
// it would be the longest unread every time, and a cut ends the round.
inline uint8_t f1_pick_reads(const F1Race &r, uint8_t scenes, int follow, uint32_t now_ms, uint32_t *ids,
                             uint8_t max, uint32_t cut_id = 0) {
  const bool all = (scenes & ((1 << (uint8_t) F1Scene::TRACK) | (1 << (uint8_t) F1Scene::RIBBON) |
                              (1 << (uint8_t) F1Scene::FLY))) != 0;
  const bool battle = (scenes & (1 << (uint8_t) F1Scene::BATTLE)) != 0 && f1_racing(r.kind);
  const bool driver = (scenes & (1 << (uint8_t) F1Scene::DRIVER)) != 0;
  uint32_t score[kF1Cars]{};
  for (uint8_t i = 0; i < r.n; i++) {
    uint32_t w = 0;
    if (all)
      w = 2;
    if (battle && i < 10)
      w = 4;
    if (driver && follow >= 0 && (int) i >= follow - 1 && (int) i <= follow + 1)
      w = 8;
    if (i == 0 && w != 0)
      w = 1;
    if (w == 0 || (r.car[i].out && now_ms - r.car[i].stat_ms < kF1OutReadMs))
      continue;
    // Never read: first, in running order.
    const uint32_t age = r.car[i].stat_ms == 0 ? 0x00FFFFFFu - i : std::min<uint32_t>(now_ms - r.car[i].stat_ms, 0x00FFFFFFu) / 64;
    score[i] = r.car[i].id == cut_id && cut_id != 0 ? 1 : age * w + 1;
  }
  uint8_t k = 0;
  while (k < max) {
    int best = -1;
    for (uint8_t i = 0; i < r.n; i++)
      if (score[i] != 0 && (best < 0 || score[i] > score[best]))
        best = i;
    if (best < 0)
      break;
    ids[k++] = r.car[best].id;
    score[best] = 0;
  }
  return k;
}

// The battle cam's pair: the closest two cars on the lead lap in the top 10
// with a gap each, kept kF1BattleHoldMs once picked while still a pair.
// Returns the index of the car ahead, -1 for none.
inline int f1_pick_battle(F1Race &r, uint32_t now_ms) {
  int best = -1;
  int32_t best_gap = 0;
  int held = -1;
  for (uint8_t i = 0; i + 1 < r.n && i + 1 < 10; i++) {
    const int32_t ga = f1_gap(r, i), gb = f1_gap(r, i + 1);
    if (ga < 0 || gb < 0 || r.car[i].out || r.car[i + 1].out)
      continue;
    const int32_t d = gb - ga;
    if (r.car[i].id == r.bat_a && r.car[i + 1].id == r.bat_b)
      held = i;
    if (best < 0 || d < best_gap) {
      best = i;
      best_gap = d;
    }
  }
  if (held >= 0 && now_ms - r.bat_ms < kF1BattleHoldMs)
    return held;
  if (best >= 0 && (r.car[best].id != r.bat_a || r.car[best + 1].id != r.bat_b)) {
    r.bat_a = r.car[best].id;
    r.bat_b = r.car[best + 1].id;
    r.bat_ms = now_ms;
  }
  return best;
}

// Whether a scene has something to show for this session: the track map
// and the battle cam only in a race that is running (the battle cam needs
// a pair too), the gap ribbon once there are gaps, your driver when the
// followed driver is in the field.
inline bool f1_scene_fits(const F1Race &r, F1Scene s, int follow) {
  const bool live = r.state == F1State::IN;
  switch (s) {
    case F1Scene::TRACK:
      return f1_racing(r.kind) && live && r.lap >= 1;
    // Not past the flag: ESPN keeps the race "in" with no new lap, and a
    // road that has stopped is no picture
    case F1Scene::FLY:
      return f1_racing(r.kind) && live && r.lap >= 1 && r.flag != F1Flag::CHECKER;
    case F1Scene::RIBBON:
      for (uint8_t i = 1; i < r.n; i++)
        if (f1_gap(r, i) >= 0)
          return true;
      return false;
    case F1Scene::BATTLE:
      if (!f1_racing(r.kind) || !live || r.flag == F1Flag::CHECKER)
        return false;
      for (uint8_t i = 0; i + 1 < r.n && i + 1 < 10; i++)
        if (f1_gap(r, i) >= 0 && f1_gap(r, i + 1) >= 0)
          return true;
      return false;
    case F1Scene::DRIVER:
      return follow >= 0;
    default:
      return false;
  }
}

// How long a moment plays.
inline uint32_t f1_moment_ms(F1MomentKind k) {
  switch (k) {
    case F1MomentKind::LIGHTS:
      return 9000;
    case F1MomentKind::OVERTAKE:
      return 6000;
    case F1MomentKind::FINISH:
      return 14000;
    default:
      return 0;
  }
}

// The scene on screen. One scene picked: that one, always. Two or more:
// Director takes them in turn, kF1SceneMs each, skipping any with nothing
// to show. With Moments on, a moment cuts in when it happens and plays to
// its end. COUNT means none fits: the page shows the running order.
struct F1Director {
  F1Scene scene{F1Scene::COUNT};
  uint32_t since_ms{0};
  // The moment playing, and when it began; kind NONE for none
  F1Moment playing{};
  uint32_t play_ms{0};
};

inline void f1_direct(F1Director &d, F1Race &r, uint8_t scenes, bool moments, int follow, uint32_t now_ms) {
  scenes &= kF1AllScenes;
  if (d.playing.kind != F1MomentKind::NONE) {
    if (now_ms - d.play_ms < f1_moment_ms(d.playing.kind))
      return;
    d.playing = F1Moment{};
    d.since_ms = now_ms;  // the scene gets its full turn after the moment
  }
  if (moments && r.nm > 0) {
    // A moment older than a scene's turn is stale: ESPN is already a minute
    // late, and a queue of overtakes shouldn't run on past the next ones.
    while (r.nm > 0 && now_ms - r.moment[0].at_ms > kF1SceneMs)
      f1_pop_moment(r);
    if (r.nm > 0) {
      d.playing = r.moment[0];
      d.play_ms = now_ms;
      f1_pop_moment(r);
      return;
    }
  } else if (!moments) {
    r.nm = 0;
  }
  const uint8_t count = (uint8_t) F1Scene::COUNT;
  const bool cur_ok = d.scene != F1Scene::COUNT && (scenes & (1 << (uint8_t) d.scene)) != 0 &&
                      f1_scene_fits(r, d.scene, follow);
  if (cur_ok && (now_ms - d.since_ms < kF1SceneMs || __builtin_popcount(scenes) == 1))
    return;
  // The next picked scene that fits, after this one.
  const uint8_t from = d.scene == F1Scene::COUNT ? count - 1 : (uint8_t) d.scene;
  for (uint8_t k = 1; k <= count; k++) {
    const uint8_t s = (uint8_t) ((from + k) % count);
    if ((scenes & (1 << s)) != 0 && f1_scene_fits(r, (F1Scene) s, follow)) {
      if ((F1Scene) s != d.scene)
        d.since_ms = now_ms;
      d.scene = (F1Scene) s;
      return;
    }
  }
  d.scene = F1Scene::COUNT;
  d.since_ms = now_ms;
}

// A moment is on the page or about to be: a switch away from it would cut it
// off (sport_turn.h).
inline bool f1_moment_on(const F1Director &d, const F1Race &r, bool moments, uint32_t now_ms) {
  return (moments && r.nm > 0) ||
         (d.playing.kind != F1MomentKind::NONE && now_ms - d.play_ms < f1_moment_ms(d.playing.kind));
}

// ---- The weekend's timing --------------------------------------------------

// Whether ESPN says what time a session starts.
inline bool f1_timed(const F1Session &s) {
#if RACING_BOARDS()
  if (s.day_only)
    return false;
#endif
  return s.start != 0;
}

// How long after its start a session's result stays up. A race seen to end
// counts from then: one that rain stopped for hours ends late.
inline int64_t f1_result_s(const F1Weekend &w, [[maybe_unused]] const F1Session &s) {
#if RACING_BOARDS()
  if (s.ended_min != 0)
    return (int64_t) s.ended_min * 60 + kF1AfterS;
#endif
  return w.series->result_s;
}

// The session the page follows now: one running, else the next to start
// within kF1LeadS, else one that ended within kF1AfterS (its result). -1 for
// none: the page shows when the next session is.
RACING_SHARED inline int f1_active(const F1Weekend &w, int64_t now) {
  if (!w.valid)
    return -1;
  for (uint8_t i = 0; i < w.ns; i++)
    if (w.s[i].state == F1State::IN)
      return i;
  for (uint8_t i = 0; i < w.ns; i++)
    if (w.s[i].state == F1State::PRE && f1_timed(w.s[i]) && w.s[i].start - now <= kF1LeadS &&
        now - w.s[i].start < 4 * 3600)
      return i;
  // The last session that is over, while its result stays up (ESPN keeps a
  // race "in" ~18 min past the flag anyway).
  int last = -1;
  for (uint8_t i = 0; i < w.ns; i++)
    if (w.s[i].state == F1State::POST && w.s[i].start <= now && (last < 0 || w.s[i].start > w.s[last].start))
      last = i;
  if (last >= 0 && now - w.s[last].start < f1_result_s(w, w.s[last]))
    return last;
  return -1;
}

// The next session still to start in the weekend, -1 for none.
RACING_SHARED inline int f1_next_session(const F1Weekend &w, int64_t now) {
  int best = -1;
  for (uint8_t i = 0; i < w.ns; i++)
    if (w.s[i].state == F1State::PRE && w.s[i].start > now - kF1LeadS && (best < 0 || w.s[i].start < w.s[best].start))
      best = i;
  return best;
}

// How long until the weekend read is due again.
inline uint32_t f1_weekend_every(const F1Weekend &w, int64_t now) {
  if (!w.valid)
    return kF1WeekendNearMs;
  for (uint8_t i = 0; i < w.ns; i++) {
    if (w.s[i].state == F1State::IN)
      return kF1WeekendNearMs;
    if (w.s[i].state == F1State::PRE && f1_timed(w.s[i]) && w.s[i].start - now <= kF1NearS &&
        now - w.s[i].start < 4 * 3600)
      return kF1WeekendNearMs;
  }
  return kF1WeekendMs;
}

// With the page down, the Scoreboard reads the weekend only to see a
// session start (sport_turn.h). With none within kF1WatchDayS it waits until
// a day before the next one it knows of, or until kF1WatchNextGpS before the
// next Grand Prix's race on the calendar: ESPN's scoreboard moves to that
// weekend late on the Tuesday before. Never longer than kF1WatchMaxMs, so a
// moved session or a new season's calendar is seen the same day.
constexpr int64_t kF1WatchDayS = 24 * 3600;
constexpr int64_t kF1WatchNextGpS = 4 * 24 * 3600;
constexpr uint32_t kF1WatchMaxMs = 6u * 3600u * 1000u;

// How long until the weekend read is due again with the page down.
inline uint32_t f1_watch_every(const F1Weekend &w, int64_t now) {
  const uint32_t every = f1_weekend_every(w, now);
  if (!w.valid || every != kF1WeekendMs)
    return every;
  int64_t wake = INT64_MAX;  // when to read again
  for (uint8_t i = 0; i < w.ns; i++) {
    const F1Session &x = w.s[i];
    if (x.state == F1State::IN)
      return every;
    if (x.state != F1State::PRE || x.start == 0 || now - x.start >= w.series->late_s)
      continue;  // over, no time, or one ESPN never moved past "pre"
    if (x.start - now < kF1WatchDayS)
      return every;
    wake = std::min(wake, x.start - kF1WatchDayS);
  }
  if (w.next_race > now)
    wake = std::min(wake, w.next_race - kF1WatchNextGpS);
  if (wake == INT64_MAX)
    return kF1WatchMaxMs;
  if (wake - now <= (int64_t) (kF1WeekendMs / 1000))
    return every;
  if (wake - now >= (int64_t) (kF1WatchMaxMs / 1000))
    return kF1WatchMaxMs;
  return (uint32_t) (wake - now) * 1000u;
}

// How long after the weekend read that started at read_at the next is due,
// worked out at now. With the page up the weekend is read every few minutes
// from now; with it down the wait is the one worked out at the last read,
// as logged then, not one that shrinks as the next session nears.
inline uint32_t f1_week_wait(const F1Weekend &w, bool page_up, int64_t read_at, int64_t now) {
  return page_up ? f1_weekend_every(w, now) : f1_watch_every(w, read_at);
}

// Whether session s is over and its result read: the weekend and the
// session's own status both say "post", and a round that could ask for the
// drivers' statistics has read it; any round, for a series with none to ask for.
RACING_SHARED inline bool f1_over(const F1Weekend &w, int s, const F1Race &r, uint32_t round_ok_ms) {
  return s >= 0 && s < w.ns && w.s[s].state == F1State::POST && r.comp == w.s[s].comp &&
         r.state == F1State::POST && (r.picked || !w.series->gaps) && round_ok_ms != 0;
}

// How long after one round starts the next is due. An order without gaps can
// still move after ESPN calls the race over, so its rounds don't slow down.
inline uint32_t f1_round_every(bool over, const RacingSeries &series = kF1Series) {
  return over && series.gaps ? kF1OverMs : series.round_ms;
}

// The round's statistics reads that worked, a bit each.
inline void f1_stat_mark(F1StatMask &m, uint8_t i) {
  if (i < kF1StatReads)
    m |= (F1StatMask) 1u << i;
}
inline bool f1_stat_read(F1StatMask m, uint8_t i) { return i < kF1StatReads && (m & ((F1StatMask) 1u << i)) != 0; }
inline uint8_t f1_stat_count(F1StatMask m, uint8_t n) {
  uint8_t k = 0;
  for (uint8_t i = 0; i < n; i++)
    k += f1_stat_read(m, i) ? 1 : 0;
  return k;
}

// Whether a round's reads stop before the rest of its statistics: ESPN
// refused one (403 or 429), so the rest would only be refused too, or one
// got no answer at all or its reply was cut off (cut), so the rest would
// each wait out the timeout. A 404 or a 500 answers at once: the round
// goes on.
inline bool f1_round_stops(bool refused, int status, bool cut = false) { return refused || status <= 0 || cut; }

// A round's kth read, 0 or 1, as f1_url counts them: the order, then the
// status. A series with no gaps has a page that names the winner, from an
// order ESPN moves only now and then, so its status is read first: the order
// under a race that is over is then always read after its finish.
inline uint8_t f1_round_read(const RacingSeries &series, uint8_t k) { return series.gaps ? k : 1 - k; }

// Whether a round failed, so the next waits out a backoff (a refusal's
// longer one) instead of coming kF1RoundMs later. Its order or status
// didn't read; ESPN refused any read in it; or it asked for drivers'
// statistics and fewer than half came back, which would leave the gaps
// frozen while the running order kept moving.
inline bool f1_round_failed(bool order_ok, bool status_ok, bool refused, uint8_t asked, uint8_t got) {
  return !order_ok || !status_ok || refused || (asked > 0 && (uint16_t) got * 2 < asked);
}

// Whether the page draws the race as read, rather than waiting for timing:
// a round read within the series' stale_ms, or a session that is over (f1_over),
// whose result no longer changes and is read only every kF1OverMs.
inline bool f1_fresh(bool over, uint32_t round_ok_ms, uint32_t now_ms, const RacingSeries &series = kF1Series) {
  return round_ok_ms != 0 && (over || now_ms - round_ok_ms < series.stale_ms);
}

}  // namespace espn

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif
