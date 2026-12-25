// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The racing page for a series whose feed has the running order alone:
// NASCAR's Cup and IndyCar. No gaps and no circuit, so in place of F1's scenes
// it is a board: each car's place, its number in a box and its driver's
// surname.
//
// Where each fact comes from:
// - The races, their times and states and the drivers' names: ESPN's site
//   scoreboard, asked for by date. Asked without dates it stays on the race
//   before until late in the week, and has no time for the next.
// - The order, each car's number and make, and the lap: the same core API
//   documents F1's rounds read. There is no flag and no count of laps to go.
// - The points: ESPN's standings.
//
// ESPN moves the order and the lap together, every 10 to 25 minutes of a
// NASCAR race (Talladega, October 2026), so the board never shows the order
// without saying which lap it is from, and how long ago it came once the panel
// has seen it move. How often it moves IndyCar's isn't known.
// Pure, with no ESPHome includes, so the host tests compile it directly.
#pragma once

#include "league_switches.h"
#include "racing.h"
#include "racing_big.h"

#if RACING_BOARDS()

#include <algorithm>
#include <ctime>
#include <string>

#include "fav_names.h"
#include "live_sports.h"
#include "race_tracks.h"
#include "racing_cars.h"
#include "sport_turn.h"
#if LEAGUE_NASCAR()
#include "nascar_car_art.h"
#include "nascar_paint.h"
#endif
#if LEAGUE_INDYCAR()
#include "indycar_car_art.h"
#include "indycar_paint.h"
#endif

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize("Os")
#endif

namespace espn {

// ---- The series ------------------------------------------------------------

// A race's name as ESPN has it, and as the board says it.
struct BoardSay {
  const char *has, *say;
};

// What a board has of its own for each series, beside its reads.
struct BoardSeries : RacingSeries {
  const char *key;     // its block in the state, and the followed driver's preference
  const char *driver;  // the followed driver's key in the state and in a setting
  SportUp up;
  uint8_t chip;            // its Live games bit (live_sports.h)
  int64_t ahead_s;         // races this far ahead are asked for: the off season and more
  const char *next_what;   // over the next race's name
  const char *front[2];    // left off the front of a race's name
  const BoardSay *say;     // the names said another way, up to one with no `has`
  const PaintRow *paint;
  uint8_t paints;
  const CarArt *art;
  const RaceTrack *track;
};

// A race rain stops or puts off can run days late, and ESPN keeps it under
// its first date: Texas 2020 started on a Sunday and ended that Wednesday.
constexpr int64_t kBoardRaceS = 4 * 24 * 3600;

// A round a minute is plenty: ESPN moves NASCAR's order every ten or more. A
// race runs three to four hours; a panel that didn't see it end keeps its
// result up until five after its start.
#if LEAGUE_NASCAR()
inline constexpr BoardSay kNascarSay[] = {{"CIRCUIT OF THE AMERICAS", "COTA"},
                                          {"WORLD WIDE TECHNOLOGY", "WWT RACEWAY"},
                                          {"BOWMAN GRAY", "BOWMAN GRAY"},
                                          {" CLASH", "CLASH"},
                                          {nullptr, nullptr}};
// The off season is 14 weeks, November to February.
inline constexpr BoardSeries kNascarSeries{
    {"nascar-premier", "NASCAR", false, false, 60 * 1000, 300 * 1000, 5 * 3600, kBoardRaceS},
    "nascar",
    "nascardriver",
    SportUp::NASCAR,
    kLiveNascar,
    110 * 86400,
    "NASCAR CUP",
    {"NASCAR CUP SERIES ", "AT "},
    kNascarSay,
    kNascarPaint,
    sizeof(kNascarPaint) / sizeof(kNascarPaint[0]),
    &kNascarCar,
    kNascarTracks};
#endif

#if LEAGUE_INDYCAR()
// Its road course race is INDIANAPOLIS too, without the 500.
inline constexpr BoardSay kIndycarSay[] = {{"INDIANAPOLIS 500", "INDY 500"}, {"INDIANAPOLIS", "INDY GP"},
                                           {"ST. PETERSBURG", "ST. PETE"},   {"WASHINGTON", "WASHINGTON"},
                                           {"MILWAUKEE RACE 1", "MILWAUKEE 1"}, {"MILWAUKEE RACE 2", "MILWAUKEE 2"},
                                           {nullptr, nullptr}};
// The off season is 26 weeks, September to March. How often ESPN moves this
// order in a race isn't known: none has been recorded yet.
inline constexpr BoardSeries kIndycarSeries{
    {"irl", "INDYCAR", false, false, 60 * 1000, 300 * 1000, 5 * 3600, kBoardRaceS},
    "indycar",
    "indycardriver",
    SportUp::INDYCAR,
    kLiveIndycar,
    200 * 86400,
    "INDYCAR",
    {"GRAND PRIX OF ", ""},
    kIndycarSay,
    kIndycarPaint,
    sizeof(kIndycarPaint) / sizeof(kIndycarPaint[0]),
    &kIndycarCar,
    kIndycarTracks};
#endif

inline constexpr const BoardSeries *kBoardSeries[] = {
#if LEAGUE_NASCAR()
    &kNascarSeries,
#endif
#if LEAGUE_INDYCAR()
    &kIndycarSeries,
#endif
};
constexpr uint8_t kBoards = sizeof(kBoardSeries) / sizeof(kBoardSeries[0]);

// Where a series is in kBoardSeries, and so in the component's boards; -1 for
// a page that isn't a board's.
constexpr int board_at(SportUp up) {
  for (uint8_t i = 0; i < kBoards; i++)
    if (kBoardSeries[i]->up == up)
      return i;
  return -1;
}

// ---- Where the reads go ----------------------------------------------------

// The races that could still be running, then the next: four, so the Daytona
// qualifiers on one night and the 500 after them leave room for it. ESPN lists
// the oldest first.
inline void board_races_url(char *out, size_t n, const BoardSeries &series, int64_t now) {
  char day[2][12];
  const time_t at[2] = {(time_t) (now - kBoardRaceS), (time_t) (now + series.ahead_s)};
  for (int i = 0; i < 2; i++) {
    struct tm utc;
    gmtime_r(&at[i], &utc);
    strftime(day[i], sizeof(day[i]), "%Y%m%d", &utc);
  }
  snprintf(out, n, "%sracing/%s/scoreboard?dates=%s-%s&limit=4", current_site_root(), series.path, day[0], day[1]);
}

// The standings sit beside the site root, not under it: /apis/v2/ in place
// of /apis/site/v2/.
inline void board_points_url(char *out, size_t n, const RacingSeries &series) {
  const char *root = current_site_root();
  const char *site = strstr(root, "/site/v2/");
  if (site != nullptr)
    snprintf(out, n, "%.*s%sracing/%s/standings", (int) (site - root), root, site + 5, series.path);
  else
    snprintf(out, n, "%sracing/%s/standings", root, series.path);
}

// ---- Names -----------------------------------------------------------------

// A driver's surname in capitals: "Ricky Stenhouse Jr." is STENHOUSE, "Shane
// van Gisbergen" VAN GISBERGEN.
inline void board_surname(char *out, size_t n, const char *full) {
  char up[48];
  detail::f1_upper(up, sizeof(up), full);
  auto last = [&up]() {
    char *sp = strrchr(up, ' ');
    return sp != nullptr ? sp + 1 : up;
  };
  char *s = last();
  if (s != up && (!strcmp(s, "JR.") || !strcmp(s, "JR") || !strcmp(s, "SR.") || !strcmp(s, "II") || !strcmp(s, "III") ||
                  !strcmp(s, "IV"))) {
    s[-1] = '\0';
    s = last();
  }
  if (s - up >= 5 && !strncmp(s - 5, " VAN ", 5))
    s -= 4;
  snprintf(out, n, "%s", s);
}

// A surname two drivers share gets its initial: "Z SMITH". `shared` says so.
inline void board_name(char *out, size_t n, const char *full, bool shared) {
  char s[kRacerMax];
  board_surname(s, sizeof(s), full);
  char first = 0;
  detail::f1_fold(full, &first);
  if (shared && first != 0)
    snprintf(out, n, "%c %.*s", first, (int) n - 3, s);
  else
    snprintf(out, n, "%s", s);
}

// A race's name on the board: its track, or the name it is known by.
inline void board_race_name(char *out, size_t n, const char *name, const BoardSeries &series) {
  char up[64];
  detail::f1_upper(up, sizeof(up), name);
  for (const BoardSay *k = series.say; k->has != nullptr; k++)
    if (strstr(up, k->has) != nullptr) {
      snprintf(out, n, "%s", k->say);
      return;
    }
  const char *s = up;
  for (const char *front : series.front)
    if (!strncmp(s, front, strlen(front)))
      s += strlen(front);
  snprintf(out, n, "%s", s);
}

// As many letters of a surname as fit: one that is too long loses its VAN or
// its initial, and one still too long slides a letter at a time to its end and
// back.
inline void board_fit(char *out, size_t n, const char *name, int letters, uint32_t now_ms) {
  const char *sp = strrchr(name, ' ');
  if ((int) strlen(name) > letters && sp != nullptr)
    name = sp + 1;
  const int over = (int) strlen(name) - letters;
  if (letters > 0 && over > 0) {
    constexpr int kHold = 5;  // steps at each end
    const int there = over + kHold, t = (int) (now_ms / 400 % (uint32_t) (2 * there));
    const int gone = std::clamp((t < there ? t : t - there) - kHold + 1, 0, over);
    name += t < there ? gone : over - gone;
  }
  snprintf(out, n, "%.*s", letters > 0 ? letters : 0, name);
}

// ---- Reading ESPN's documents ----------------------------------------------

// Each is one function in flash, where every o["a"]["b"] written out compiles
// to code of its own.

// What to keep of a document, as JSON: far less of it than the code that builds the same.
constexpr char kBoardRacesKeep[] =
    R"({"events":[{"name":true,"competitions":[{"id":true,"date":true,"status":{"type":{"state":true,"name":true}},)"
    R"("competitors":[{"id":true,"athlete":{"displayName":true}}]}]}]})";
constexpr char kBoardPointsKeep[] =
    R"({"children":[{"standings":{"season":true,"entries":[{"athlete":{"id":true,"displayName":true},)"
    R"("stats":[{"name":true,"value":true}]}]}}]})";
constexpr size_t kBoardKeepMax = 192;
static_assert(sizeof(kBoardRacesKeep) <= kBoardKeepMax && sizeof(kBoardPointsKeep) <= kBoardKeepMax);

// Read as the lengths of text in espn_parse_impl.h are, so no reader is built for it alone.
__attribute__((noinline)) inline void board_filter(JsonDocument &filter, const char *keep) {
  char text[kBoardKeepMax];
  const size_t n = strlen(keep);
  memcpy(text, keep, n);
  deserializeJson(filter, text, n);
}

// A field's text, or the one inside it; "" for none.
__attribute__((noinline)) inline const char *board_text(JsonObjectConst o, const char *key, const char *in = nullptr) {
  JsonVariantConst v = o[key];
  if (in != nullptr)
    v = v[in];
  return v | "";
}

// A driver's id: beside the name, or in the standings with it.
__attribute__((noinline)) inline uint32_t board_id(JsonObjectConst driver) {
  JsonVariantConst id = driver["id"];
  return detail::f1_id(id.isNull() ? driver["athlete"]["id"] : id);
}

// A driver's name on the board, with an initial when another of them has the surname.
__attribute__((noinline)) inline void board_name_of(char *out, size_t n, JsonObjectConst driver, JsonArrayConst all) {
  const char *full = board_text(driver, "athlete", "displayName");
  const uint32_t id = board_id(driver);
  char mine[kRacerMax], other[kRacerMax];
  board_surname(mine, sizeof(mine), full);
  bool shared = false;
  for (JsonObjectConst o : all) {
    if (shared || board_id(o) == id)
      continue;
    board_surname(other, sizeof(other), board_text(o, "athlete", "displayName"));
    shared = !strcmp(mine, other);
  }
  board_name(out, n, full, shared);
}

// ---- The races -------------------------------------------------------------

// ESPN gives a race whose time isn't set midnight in New York. Midday on that
// day is the same date everywhere in the country.
inline bool board_no_time(int64_t start) {
  const int64_t s = start % 86400;
  return s == 4 * 3600 || s == 5 * 3600;
}

// The scoreboard's races as the page's sessions, one each, and the names of
// everyone entered, the race followed now first. True for a scoreboard
// document, even one with no race.
template<typename TInput>
bool parse_board_races(TInput &input, int64_t now, F1Weekend &out, const BoardSeries &series) {
  JsonDocument filter(detail::json_allocator());
  board_filter(filter, kBoardRacesKeep);
  JsonDocument doc(detail::json_allocator());
  DeserializationError err = deserializeJson(doc, input, DeserializationOption::Filter(filter),
                                             DeserializationOption::NestingLimit(20));
  if (err || !doc["events"].is<JsonArrayConst>())
    return false;
  F1Weekend w;
  w.series = &series;
  JsonArrayConst entries[kF1Sessions];
  for (JsonObjectConst e : doc["events"].as<JsonArrayConst>()) {
    if (w.ns >= kF1Sessions)
      break;
    JsonObjectConst r = e["competitions"][0];
    F1Session &x = w.s[w.ns];
    x.comp = detail::racing_id(r["id"]);
    x.start = detail::f1_time(board_text(r, "date"));
    if (x.comp == 0 || x.start == 0)
      continue;
    x.kind = F1Kind::RACE;
    // ESPN calls a race that didn't run "post" too
    const char *status = board_text(r["status"], "type", "name");
    if (!strcmp(status, "STATUS_CANCELED"))
      continue;
    x.state = f1_state(board_text(r["status"], "type", "state"));
    // Put off, or over without a finish: the page doesn't come up for its
    // first time, only once ESPN has it under way
    if (!strcmp(status, "STATUS_POSTPONED") || (x.state == F1State::POST && !board_finished(status))) {
      x.state = F1State::PRE;
      x.day_only = true;
    }
    if (x.state == F1State::PRE && board_no_time(x.start)) {
      x.day_only = true;
      x.start += 12 * 3600;
    }
    board_race_name(x.name, sizeof(x.name), board_text(e, "name"), series);
    entries[w.ns++] = r["competitors"];
  }
  w.valid = true;
  const int on = f1_active(w, now), next = f1_next_session(w, now);
  const int first = on >= 0 ? on : next;
  if (first >= 0) {
    w.event = w.s[first].comp;
    snprintf(w.name, sizeof(w.name), "%s", w.s[first].name);
  }
  // The race followed, then all of them: a name already in is passed over
  for (int k = first < 0 ? 0 : -1; k < w.ns; k++) {
    const JsonArrayConst entered = entries[k < 0 ? first : k];
    for (JsonObjectConst d : entered) {
      const uint32_t id = board_id(d);
      bool known = id == 0 || board_text(d, "athlete", "displayName")[0] == '\0' || w.nn >= kF1Cars;
      for (uint8_t i = 0; i < w.nn && !known; i++)
        known = w.names[i].id == id;
      if (known)
        continue;
      F1Name &nm = w.names[w.nn++];
      nm.id = id;
      board_name_of(nm.code, sizeof(nm.code), d, entered);
    }
  }
  out = w;
  return true;
}

// Whether a read that lists no race is ESPN having a bad moment: the last one
// had a race on, near or late. Taken as true, it would end the race on the page
// and not look again for six hours (f1_watch_every).
inline bool board_lost_races(const F1Weekend &was, const F1Weekend &w, int64_t now) {
  return was.valid && w.ns == 0 && (f1_active(was, now) >= 0 || f1_watch_every(was, now) <= kF1WeekendMs);
}

// Two reads this close saw a race end; further apart, it could have ended at
// any time between them.
constexpr uint32_t kBoardSawEndMs = 15 * 60 * 1000;

// What the last read, `ago_ms` before this one, knew that this one can't: when
// a race still running then was first seen over. Not known, its result stays up
// by the race's start instead (f1_result_s).
inline void board_keep_ended(const F1Weekend &was, F1Weekend &w, int64_t now, uint32_t ago_ms) {
  for (uint8_t i = 0; i < w.ns; i++) {
    F1Session &x = w.s[i];
    for (uint8_t k = 0; k < was.ns && x.state == F1State::POST; k++) {
      const F1Session &p = was.s[k];
      if (p.comp != x.comp)
        continue;
      if (p.state == F1State::POST)
        x.ended_min = p.ended_min;
      else if (p.state == F1State::IN && ago_ms <= kBoardSawEndMs && now > x.start && now - x.start < kBoardRaceS)
        x.ended_min = (uint16_t) ((now - x.start) / 60);
    }
  }
}

// A race stopped partway can be over in its own status too, minutes before the
// scoreboard is read again: it is where its last lap left it, with no winner.
// One that never started stays over (board_put_off).
inline void board_stopped(F1Status &s) {
  if (s.state == F1State::POST && !s.finished && s.lap > 0)
    s.state = F1State::IN;
}

// Cars entered that aren't in the race: ESPN gives them neither a place nor a
// grid slot (four of 45 at Daytona in 2026).
inline void board_drop_unplaced(F1Order &o) {
  uint8_t n = 0;
  for (uint8_t i = 0; i < o.n; i++)
    if (o.e[i].order != 0 || o.e[i].grid != 0)
      o.e[n++] = o.e[i];
  o.n = n;
}

// ---- How old the order is --------------------------------------------------

// What the board shows, as a number that changes with it.
inline uint32_t board_sum(const F1Race &r) {
  uint32_t h = 2166136261u;
  auto mix = [&h](uint32_t v) { h = (h ^ v) * 16777619u; };
  mix(r.lap);
  mix((uint32_t) r.state);
  for (uint8_t i = 0; i < r.n; i++)
    mix(r.car[i].id);
  return h;
}

constexpr uint32_t kBoardGapMs = 60 * 60 * 1000;

// When the order last moved, at the latest. A lap past every one read so far
// (top_lap) came since the last round, so the order is no older than that. 0
// for not known: an order first read (cars before: 0) could be any age, and so
// could one that changed with no new lap. ESPN can answer with an old copy, and
// the newer one coming back after it is not new either. After an hour with no
// round, "at the latest" says nothing: a race can resume the next day.
inline uint32_t board_since(uint32_t since_ms, uint16_t &top_lap, uint8_t cars_before, uint16_t lap, bool changed,
                            uint32_t last_ok_ms, uint32_t now_ms) {
  if (cars_before > 0 && !changed)
    return since_ms;
  const bool moved = cars_before > 0 && lap > top_lap;
  if (moved || cars_before == 0)
    top_lap = lap;
  return moved && now_ms - last_ok_ms < kBoardGapMs ? last_ok_ms : 0;
}

// Adds the board's part to /gameday/state's ages, the object in buf: seconds
// since the last round that read, and since the order last moved at the
// latest, -1 for not known. At most 59 characters more for "indycar".
inline void board_ages_add(char *buf, size_t n, const char *key, int32_t read_s, int32_t moved_s) {
  const size_t len = strlen(buf);
  if (len > 0)  // from its closing brace
    snprintf(buf + len - 1, n - (len - 1), ",\"%s_read_s\":%ld,\"%s_moved_s\":%ld}", key, (long) read_s, key,
             (long) moved_s);
}

// "12 MIN AGO", never less than it is; "" when not known.
inline void board_age_text(char *out, size_t n, uint32_t since_ms, uint32_t now_ms) {
  out[0] = '\0';
  if (since_ms == 0)
    return;
  const uint32_t min = (now_ms - since_ms + 59999) / 60000;
  if (min < 100)
    snprintf(out, n, "%u MIN AGO", (unsigned) (min > 0 ? min : 1));
  else
    snprintf(out, n, "%u HR AGO", (unsigned) ((min + 59) / 60));
}

// ---- The followed driver ---------------------------------------------------

// By ESPN's athlete id, since two drivers can share a surname, with the name
// to show it by. Saved: a new size needs a new preference key.
struct BoardDriver {
  uint32_t id{0};
  char name[kAthleteNameMax]{};
};

// "4480:Chris Buescher"; "" for none. False, with d as it was, for anything
// else.
inline bool board_driver_from(const std::string &v, BoardDriver &d) {
  BoardDriver out;
  if (!v.empty()) {
    uint64_t id = 0;
    size_t i = 0;
    for (; i < v.size() && i < 10 && v[i] >= '0' && v[i] <= '9'; i++)
      id = id * 10 + (uint64_t) (v[i] - '0');
    if (id == 0 || id > UINT32_MAX || i >= v.size() || v[i] != ':')
      return false;
    const std::string name = athlete_name_clean(v.substr(i + 1));
    if (name.empty())
      return false;
    out.id = (uint32_t) id;
    snprintf(out.name, sizeof(out.name), "%s", name.c_str());
  }
  d = out;
  return true;
}

inline void board_driver_text(const BoardDriver &d, char *out, size_t n) {
  out[0] = '\0';
  if (d.id != 0)
    snprintf(out, n, "%u:%s", (unsigned) d.id, d.name);
}

// ---- The points ------------------------------------------------------------

// Read once a race is over, for its page, then as often as this.
constexpr uint32_t kBoardPointsMs = 30 * 60 * 1000;

constexpr uint8_t kBoardPoints = 12;  // the most rows a screen has

struct BoardPoint {
  uint32_t id{0};
  uint16_t points{0};
  uint8_t rank{0};
  char name[kRacerMax]{};
};

struct BoardPoints {
  uint16_t season{0};
  uint8_t n{0};
  // The first twelve, and the followed driver after them when further down
  BoardPoint row[kBoardPoints + 1]{};
};

// ESPN's standings. False for another document, or one with no one in it.
template<typename TInput> bool parse_board_points(TInput &input, uint32_t follow, BoardPoints &out) {
  JsonDocument filter(detail::json_allocator());
  board_filter(filter, kBoardPointsKeep);
  JsonDocument doc(detail::json_allocator());
  DeserializationError err = deserializeJson(doc, input, DeserializationOption::Filter(filter),
                                             DeserializationOption::NestingLimit(20));
  JsonObjectConst standings = doc["children"][0]["standings"];
  JsonArrayConst all = standings["entries"];
  if (err || all.size() == 0)
    return false;
  BoardPoints p;
  p.season = (uint16_t) detail::f1_id(standings["season"]);
  for (JsonObjectConst x : all) {
    const uint32_t id = board_id(x);
    if (id == 0 || p.n > kBoardPoints || (p.n == kBoardPoints && id != follow))
      continue;
    BoardPoint &r = p.row[p.n];
    r = BoardPoint{};
    r.id = id;
    for (JsonObjectConst v : x["stats"].as<JsonArrayConst>()) {
      const char *name = board_text(v, "name");
      const int value = (int) (v["value"] | 0.0f);  // ESPN writes 2501.0
      if (!strcmp(name, "championshipPts"))
        r.points = (uint16_t) (value > 0 && value < 65536 ? value : 0);
      else if (!strcmp(name, "rank"))
        r.rank = (uint8_t) (value > 0 && value < 100 ? value : 0);
    }
    if (r.rank == 0)
      continue;
    board_name_of(r.name, sizeof(r.name), x, all);
    p.n++;
  }
  if (p.n == 0)
    return false;
  out = p;
  return true;
}

// The race that was over last, by its start; 0 for none in the read.
inline RacingId board_last_over(const F1Weekend &w) {
  int last = -1;
  for (uint8_t i = 0; i < w.ns; i++)
    if (w.s[i].state == F1State::POST && (last < 0 || w.s[i].start > w.s[last].start))
      last = i;
  return last >= 0 ? w.s[last].comp : 0;
}

// Whether points read when `read_for` was the last race over were read before
// the one that is now ended. Points read after it can still be without it for
// a while: ESPN adds it later, and nothing in them says when.
inline bool board_points_old(const F1Weekend &w, RacingId read_for) {
  const RacingId last = board_last_over(w);
  return last != 0 && last != read_for;
}

// Whether the points get a turn. Beside a race they wait until it is over in
// both reads (f1_over): until then they are from before it.
inline bool board_points_shown(const F1Weekend &w, RacingId read_for, bool live, bool over) {
  return (!live || over) && !board_points_old(w, read_for);
}

// Whether a race's own status calls it over while the scoreboard, read less
// often, has it still to come: it was put off, and its order is only the grid.
inline bool board_put_off(const F1Session &x, const F1Race &r) {
  return x.state == F1State::PRE && r.state == F1State::POST;
}

// The firmware's entry points (espn_parse.cpp), as racing.h's are.
bool parse_board_races_from(ByteSource &input, int64_t now, F1Weekend &out, const BoardSeries &series);
bool parse_board_points_from(ByteSource &input, uint32_t follow, BoardPoints &out);

// ---- The board -------------------------------------------------------------

inline const char *board_make_word(RaceMake m) {
  switch (m) {
    case RaceMake::TOYOTA:
      return "TOYOTA";
    case RaceMake::CHEVROLET:
      return "CHEVY";
    case RaceMake::FORD:
      return "FORD";
    case RaceMake::HONDA:
      return "HONDA";
    default:
      return "";
  }
}

struct ShowState;  // what the scenes keep (racing_show.h)

// What the page is given beyond F1PageIn.
struct BoardIn {
  const BoardSeries *series{kBoardSeries[0]};
  const char *race{""};               // the race on the board, "DAYTONA 500"
  const BoardPoints *points{nullptr};
  uint32_t since_ms{0};  // board_since
};

// SCENE is racing_show.h's.
enum class BoardView : uint8_t { SCENE, ORDER, POINTS, NEXT };

constexpr uint32_t kBoardViewMs = 10000;
constexpr uint32_t kBoardSceneMs = 15000;  // a race's scene, and the grid's, whose camera goes down all of it
constexpr uint32_t kBoardFrameMs = 66;     // 15 frames a second while a scene moves

// How far into its turn the page is with its turns run for up_ms, and how
// long that turn is.
inline void board_turn_at(bool live, F1State state, uint32_t up_ms, uint32_t &into, uint32_t &len) {
  const bool grid = live && state == F1State::PRE;
  len = grid || (live && state == F1State::IN) ? kBoardSceneMs : kBoardViewMs;
  into = up_ms % (grid ? kBoardSceneMs + kBoardViewMs : len);
  if (grid && into >= kBoardSceneMs) {  // the order's
    into -= kBoardSceneMs;
    len = kBoardViewMs;
  }
}

// How long the page's turns have run. They start again when a race comes, goes
// green or ends, so its winner is always the first thing after it. They start
// again when its points are in: those wait for the scoreboard to have the race
// over too (f1_over), which can be a minute later, and their read can fail and
// be tried again. Until then its result hasn't been shown (`shown`). With the
// page down the turns wait: a turn less than half seen starts again when the page
// is back, and any other is followed by the next, so a page up for half a
// minute at a time still gets through all of them.
struct BoardClock {
  uint32_t ms{0}, drawn_ms{0};
  uint32_t run_ms{0};  // drawn of the board's run (board_turn), the time away left out
  RacingId shown{0};   // the race whose result has had a run to itself
  RacingId comp{0};
  F1State state{F1State::PRE};
  bool live{false};
  bool done{false};  // over with its points in, since the turns last started

  // The board is picked to go up: a new run, unless it is still in one.
  void pick() {
    if (this->run_ms >= kBoardRunMs)
      this->run_ms = 0;
  }

  // At each frame: how long the turns have run. is_done: the race is over in
  // both reads and the points read after it are in (board_points_shown).
  uint32_t tick(uint32_t now_ms, bool is_live, bool is_done, const F1Race &r) {
    const RacingId c = is_live ? r.comp : 0;
    const F1State s = is_live ? r.state : F1State::PRE;
    const uint32_t gone = this->drawn_ms != 0 ? now_ms - this->drawn_ms : 0;
    const bool now_done = is_live && is_done;
    if (is_live != this->live || c != this->comp || s != this->state || (now_done && !this->done)) {
      this->ms = this->run_ms = 0;
      this->done = now_done;
    } else if (gone <= 1000) {  // a frame is drawn every 200 ms or sooner
      this->ms += gone;
      this->run_ms += gone;
    } else {
      uint32_t into, len;
      board_turn_at(is_live, s, this->ms, into, len);
      this->ms += into * 2 < len ? 0 - into : len - into;
    }
    this->live = is_live;
    this->comp = c;
    this->state = s;
    this->drawn_ms = now_ms != 0 ? now_ms : 1;
    if (this->done && this->run_ms >= kBoardRunMs)
      this->shown = c;
    return this->ms;
  }
};

// A race under way is its scenes. On the grid the scene and the order take
// turns; once the race is over the winner, the result, the points and the
// next race do; with no race followed, the last two.
inline BoardView board_view(bool live, F1State state, bool points, bool next, uint32_t up_ms) {
  if (live && state == F1State::IN)
    return BoardView::SCENE;
  if (live && state == F1State::PRE)
    return up_ms % (kBoardSceneMs + kBoardViewMs) < kBoardSceneMs ? BoardView::SCENE : BoardView::ORDER;
  BoardView turn[4];
  uint8_t n = 0;
  if (live) {
    turn[n++] = BoardView::SCENE;
    turn[n++] = BoardView::ORDER;
  }
  if (points)
    turn[n++] = BoardView::POINTS;
  if (next)
    turn[n++] = BoardView::NEXT;
  return n > 0 ? turn[up_ms / kBoardViewMs % n] : BoardView::NEXT;
}

namespace detail {

inline CarPaint board_paint(const BoardIn &b, const F1Car &c) {
  return car_paint(b.series->paint, b.series->paints, c.num, c.make);
}

constexpr uint32_t kBoardTurnMs = 4000;

// Twelve rows on three modules and up, six on one or two.
inline uint8_t board_rows(const F1Frame &f) { return f.w >= 192 || f.h >= 128 ? 12 : 6; }

inline void board_row_at(const F1Frame &f, uint8_t k, int &x0, int &x1, int &y) {
  const int cols = f.w >= 192 ? 2 : 1, wide = f.w >= 256 ? 123 : f.w >= 192 ? 93 : f.w - 1;
  x0 = cols == 2 ? k / 6 * (f.w - wide - 1) : 0;
  x1 = x0 + wide;
  y = f.h >= 128 ? 10 + k * 10 : 10 + (cols == 2 ? k % 6 : k) * 9;
}

// The race or the season at the left, what goes with it at the right. One
// module has room for one of them at a time.
inline void board_header(F1Frame &f, const char *left, const char *a, const char *b, uint32_t now_ms) {
  const char *turn[3] = {left, a, b};
  const uint32_t t = now_ms / kBoardTurnMs;
  if (f.w < 128) {
    const uint32_t n = b[0] != '\0' ? 3 : a[0] != '\0' ? 2 : 1;
    f1_text(f, 0, 0, turn[t % n], t % n == 0 ? kF1White : kF1Grey);
    return;
  }
  char right[26];
  if (f.w >= 192 && b[0] != '\0')
    snprintf(right, sizeof(right), "%s  %s", a, b);
  else
    snprintf(right, sizeof(right), "%s", b[0] != '\0' && t % 2 == 1 ? b : a);
  char fit[26];
  const int room = (f.w - f1_text_w(right, F1Font::F8)) / 5 - 1;
  snprintf(fit, sizeof(fit), "%.*s", room, left);
  f1_text(f, 0, 0, fit, kF1White);
  f1_text(f, f.w, 0, right, kF1Grey, F1Font::F8, F1Align::RIGHT);
}

// A place, and the x its row goes on from.
inline int board_place(F1Frame &f, int x0, int y, int place) {
  char t[8];
  snprintf(t, sizeof(t), "%d", place);
  const bool narrow = f.w < 128;
  f1_text(f, x0 + (narrow || place > 9 ? 0 : 2), y, t, kF1Grey);
  return x0 + (narrow && place < 10 ? 6 : narrow ? 11 : 10);
}

// The car at index i on a row from x0 to x1: its place, its number on its
// color and its driver.
inline void board_row(F1Frame &f, const F1PageIn &in, const BoardIn &b, int i, int x0, int x1, int y) {
  const bool narrow = f.w < 128;
  const F1Car &c = in.race->car[i];
  const int bx = board_place(f, x0, y, i + 1), bw = narrow ? 12 : 15;
  const uint32_t box = car_dot_rgb(board_paint(b, c));
  f1_rect(f, bx, y, bx + bw - 1, y + 7, box);
  f1_text(f, bx + (bw - f1_text_w(c.num, F1Font::F8) + 1) / 2, y, c.num, f1_ink(box));
  const int nx = bx + bw + (narrow ? 1 : 3);
  if (nx + 5 > x1)
    return;
  char name[kRacerMax];
  board_fit(name, sizeof(name), c.code, (x1 + 2 - nx) / 5, in.now_ms);
  f1_text(f, nx, y, name, i == in.follow ? kF1Yellow : kF1White);
  const char *make = f1_big(f) ? board_make_word(c.make) : "";
  if (nx + f1_text_w(name, F1Font::F8) + 3 <= x1 + 1 - f1_text_w(make, F1Font::F8))
    f1_text(f, x1 + 1, y, make, kF1Grey, F1Font::F8, F1Align::RIGHT);
}

// Row k of `rows`: the running order, the followed car last when it is
// further down.
inline int board_row_car(const F1PageIn &in, int k, int rows) {
  return k == rows - 1 && in.follow >= rows ? in.follow : k;
}

// The lap the order is from, and how old it is.
inline void board_lap_text(char (&lap)[12], char (&age)[16], const F1PageIn &in, const BoardIn &b) {
  const F1Race &r = *in.race;
  age[0] = '\0';
  if (r.state == F1State::POST) {
    snprintf(lap, sizeof(lap), "FINISH");
  } else if (r.state == F1State::PRE || r.lap == 0) {
    snprintf(lap, sizeof(lap), "GRID");
  } else {
    snprintf(lap, sizeof(lap), "LAP %u", (unsigned) r.lap);
    board_age_text(age, sizeof(age), b.since_ms, in.now_ms);
  }
}

inline void board_order(F1Frame &f, const F1PageIn &in, const BoardIn &b) {
  char lap[12], age[16];
  board_lap_text(lap, age, in, b);
  board_header(f, b.race, lap, age, in.now_ms);
  const uint8_t rows = board_rows(f);
  for (uint8_t k = 0; k < rows && k < in.race->n; k++) {
    int x0, x1, y;
    board_row_at(f, k, x0, x1, y);
    board_row(f, in, b, board_row_car(in, k, rows), x0, x1, y);
  }
}

inline void board_points(F1Frame &f, const BoardPoints &p, uint32_t follow, uint32_t now_ms) {
  char t[26];
  snprintf(t, sizeof(t), "%u POINTS", (unsigned) p.season);
  board_header(f, t, "", "", now_ms);
  uint8_t mine = 255;
  for (uint8_t i = 0; i < p.n && follow != 0; i++)
    if (p.row[i].id == follow)
      mine = i;
  const uint8_t rows = board_rows(f);
  for (uint8_t k = 0; k < rows && k < p.n; k++) {
    const uint8_t i = k == rows - 1 && mine != 255 && mine >= rows ? mine : k;
    const BoardPoint &r = p.row[i];
    int x0, x1, y;
    board_row_at(f, k, x0, x1, y);
    const int nx = board_place(f, x0, y, r.rank) + (f.w < 128 ? 0 : 3);
    snprintf(t, sizeof(t), "%u", (unsigned) r.points);
    f1_text(f, x1 + 1, y, t, kF1Grey, F1Font::F8, F1Align::RIGHT);
    char name[kRacerMax];
    board_fit(name, sizeof(name), r.name, (x1 + 1 - f1_text_w(t, F1Font::F8) - nx) / 5, now_ms);
    f1_text(f, nx, y, name, i == mine ? kF1Yellow : kF1White);
  }
}

}  // namespace detail

}  // namespace espn

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif

#endif  // RACING_BOARDS()
