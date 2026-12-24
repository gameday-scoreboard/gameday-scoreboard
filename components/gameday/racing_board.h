// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The racing page for a series whose feed has the running order alone:
// NASCAR's Cup. No gaps and no circuit, so in place of F1's scenes it is a
// board: each car's place, its number in a box and its driver's surname.
//
// Where each fact comes from:
// - The races, their times and states and the drivers' names: ESPN's site
//   scoreboard, asked for by date. Asked without dates it stays on the race
//   before until late in the week, and has no time for the next.
// - The order, each car's number and make, and the lap: the same core API
//   documents F1's rounds read. There is no flag and no count of laps to go.
// - The points: ESPN's standings.
//
// ESPN moves the order and the lap together, every 10 to 25 minutes of a race
// (Talladega, October 2026), so the board never shows the order without
// saying which lap it is from, and how long ago it came once the panel has
// seen it move.
// Pure, with no ESPHome includes, so the host tests compile it directly.
#pragma once

#include "league_switches.h"
#include "racing.h"
#include "racing_big.h"

#if LEAGUE_NASCAR()

#include <algorithm>
#include <string>

#include "fav_names.h"

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize("Os")
#endif

namespace espn {

// ---- The series ------------------------------------------------------------

// A race rain stops or puts off can run a day late, and ESPN keeps it under
// its first date.
constexpr int64_t kBoardRaceS = 48 * 3600;

// A round a minute is plenty for an order that moves every ten. A race runs
// three to four hours; a panel that didn't see it end keeps its result up
// until five after its start.
inline constexpr RacingSeries kNascarSeries{"nascar-premier", "NASCAR",   false,    false,
                                            60 * 1000,        300 * 1000, 5 * 3600, kBoardRaceS};

// ---- Where the reads go ----------------------------------------------------

// The off season is 14 weeks, November to February.
constexpr int64_t kBoardAheadS = 110 * 86400;

// The races that could still be running, then the next: three, so two on one
// night (the Daytona qualifiers) leave room for it. ESPN lists the oldest
// first.
inline void board_races_url(char *out, size_t n, const RacingSeries &series, int64_t now) {
  const WxCivil a = wx_civil(now - kBoardRaceS), b = wx_civil(now + kBoardAheadS);
  snprintf(out, n, "%sracing/%s/scoreboard?dates=%04lld%02u%02u-%04lld%02u%02u&limit=3", current_site_root(),
           series.path, a.year, a.month, a.day, b.year, b.month, b.day);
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
inline void board_race_name(char *out, size_t n, const char *name) {
  static constexpr struct {
    const char *has, *say;
  } kSay[] = {{"CIRCUIT OF THE AMERICAS", "COTA"}, {"WORLD WIDE TECHNOLOGY", "WWT RACEWAY"}, {" CLASH", "CLASH"}};
  char up[64];
  detail::f1_upper(up, sizeof(up), name);
  for (const auto &k : kSay)
    if (strstr(up, k.has) != nullptr) {
      snprintf(out, n, "%s", k.say);
      return;
    }
  const char *s = up;
  for (const char *front : {"NASCAR CUP SERIES ", "AT "})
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
bool parse_board_races(TInput &input, int64_t now, F1Weekend &out, const RacingSeries &series) {
  JsonDocument filter(detail::json_allocator());
  JsonObject ev = filter["events"][0].to<JsonObject>();
  ev["name"] = true;
  JsonObject c = ev["competitions"][0].to<JsonObject>();
  c["id"] = true;
  c["date"] = true;
  c["status"]["type"]["state"] = true;
  c["status"]["type"]["name"] = true;
  JsonObject a = c["competitors"][0].to<JsonObject>();
  a["id"] = true;
  a["athlete"]["displayName"] = true;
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
    x.start = detail::f1_time(r["date"] | (const char *) nullptr);
    if (x.comp == 0 || x.start == 0)
      continue;
    x.kind = F1Kind::RACE;
    // ESPN calls a race that didn't run "post" too
    const char *status = r["status"]["type"]["name"] | "";
    if (!strcmp(status, "STATUS_CANCELED"))
      continue;
    x.state = f1_state(r["status"]["type"]["state"] | "");
    // Nor is any other but a final one a finish: it was put off, so the page
    // doesn't come up for its first time, only once ESPN has it under way
    if (!strcmp(status, "STATUS_POSTPONED") ||
        (x.state == F1State::POST && status[0] != '\0' && strcmp(status, "STATUS_FINAL") != 0)) {
      x.state = F1State::PRE;
      x.day_only = true;
    }
    if (x.state == F1State::PRE && board_no_time(x.start)) {
      x.day_only = true;
      x.start += 12 * 3600;
    }
    board_race_name(x.name, sizeof(x.name), e["name"] | "");
    entries[w.ns++] = r["competitors"];
  }
  w.valid = true;
  const int on = f1_active(w, now), next = f1_next_session(w, now);
  const int first = on >= 0 ? on : next;
  if (first >= 0) {
    w.event = w.s[first].comp;
    snprintf(w.name, sizeof(w.name), "%s", w.s[first].name);
  }
  for (int k = 0; k < w.ns; k++) {
    // The race followed, then the others
    const int s = first < 0 ? k : k == 0 ? first : k <= first ? k - 1 : k;
    for (JsonObjectConst d : entries[s]) {
      const uint32_t id = detail::f1_id(d["id"]);
      const char *full = d["athlete"]["displayName"] | "";
      bool known = id == 0 || full[0] == '\0' || w.nn >= kF1Cars;
      for (uint8_t i = 0; i < w.nn && !known; i++)
        known = w.names[i].id == id;
      if (known)
        continue;
      char mine[kRacerMax], other[kRacerMax];
      board_surname(mine, sizeof(mine), full);
      bool shared = false;
      for (JsonObjectConst o : entries[s]) {
        if (shared || detail::f1_id(o["id"]) == id)
          continue;
        board_surname(other, sizeof(other), o["athlete"]["displayName"] | "");
        shared = !strcmp(mine, other);
      }
      F1Name &nm = w.names[w.nn++];
      nm.id = id;
      board_name(nm.code, sizeof(nm.code), full, shared);
    }
  }
  out = w;
  return true;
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
// latest, -1 for not known. At most 57 characters more for "nascar".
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
  JsonObject st = filter["children"][0]["standings"].to<JsonObject>();
  st["season"] = true;
  JsonObject e = st["entries"][0].to<JsonObject>();
  e["athlete"]["id"] = true;
  e["athlete"]["displayName"] = true;
  JsonObject s = e["stats"][0].to<JsonObject>();
  s["name"] = true;
  s["value"] = true;
  JsonDocument doc(detail::json_allocator());
  DeserializationError err = deserializeJson(doc, input, DeserializationOption::Filter(filter),
                                             DeserializationOption::NestingLimit(20));
  JsonArrayConst all = doc["children"][0]["standings"]["entries"];
  if (err || all.size() == 0)
    return false;
  BoardPoints p;
  p.season = (uint16_t) detail::f1_id(doc["children"][0]["standings"]["season"]);
  for (JsonObjectConst x : all) {
    const uint32_t id = detail::f1_id(x["athlete"]["id"]);
    if (id == 0 || p.n > kBoardPoints || (p.n == kBoardPoints && id != follow))
      continue;
    BoardPoint &r = p.row[p.n];
    r = BoardPoint{};
    r.id = id;
    for (JsonObjectConst v : x["stats"].as<JsonArrayConst>()) {
      const char *name = v["name"] | "";
      const int value = (int) (v["value"] | 0.0f);  // ESPN writes 2501.0
      if (!strcmp(name, "championshipPts"))
        r.points = (uint16_t) (value > 0 && value < 65536 ? value : 0);
      else if (!strcmp(name, "rank"))
        r.rank = (uint8_t) (value > 0 && value < 100 ? value : 0);
    }
    if (r.rank == 0)
      continue;
    const char *full = x["athlete"]["displayName"] | "";
    char mine[kRacerMax], other[kRacerMax];
    board_surname(mine, sizeof(mine), full);
    bool shared = false;
    for (JsonObjectConst o : all) {
      if (shared || detail::f1_id(o["athlete"]["id"]) == id)
        continue;
      board_surname(other, sizeof(other), o["athlete"]["displayName"] | "");
      shared = !strcmp(mine, other);
    }
    board_name(r.name, sizeof(r.name), full, shared);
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
bool parse_board_races_from(ByteSource &input, int64_t now, F1Weekend &out, const RacingSeries &series);
bool parse_board_points_from(ByteSource &input, uint32_t follow, BoardPoints &out);

// ---- The board -------------------------------------------------------------

// ESPN has no team colors for the Cup, and cars change paint by the week. A
// car known by one color for years has it; the rest wear their maker's.
inline uint32_t board_box_rgb(const char *num, RaceMake make) {
  static constexpr struct {
    uint8_t num;
    uint32_t rgb;
  } kCars[] = {{6, 0x1339C0},  {9, 0x2060FF},  {12, 0xFFD000}, {20, 0xFFC000}, {22, 0xFFD000},
               {38, 0xFF8000}, {43, 0x40A8E8}, {45, 0xD0102A}, {47, 0x1F5FD0}, {48, 0x8030D0}};
  const int n = atoi(num);
  for (const auto &c : kCars)
    if (c.num == n && num[0] != '0')
      return c.rgb;
  switch (make) {
    case RaceMake::TOYOTA:
      return 0xD0102A;
    case RaceMake::CHEVROLET:
      return 0xD89000;
    case RaceMake::FORD:
      return 0x1F5FD0;
    default:
      return 0x606060;
  }
}

inline const char *board_make_word(RaceMake m) {
  switch (m) {
    case RaceMake::TOYOTA:
      return "TOYOTA";
    case RaceMake::CHEVROLET:
      return "CHEVY";
    case RaceMake::FORD:
      return "FORD";
    default:
      return "";
  }
}

// What the page is given beyond F1PageIn.
struct BoardIn {
  const char *race{""};               // the race on the board, "DAYTONA 500"
  const BoardPoints *points{nullptr};
  uint32_t since_ms{0};  // board_since
};

enum class BoardView : uint8_t { ORDER, POINTS, NEXT };

// Once a race is over its result, the points and the next race take turns;
// with no race followed, the last two.
inline BoardView board_view(bool live, bool over, bool points, bool next, uint32_t now_ms) {
  if (live && !over)
    return BoardView::ORDER;
  const BoardView have[4] = {live ? BoardView::ORDER : BoardView::NEXT, live ? BoardView::ORDER : BoardView::POINTS,
                             BoardView::POINTS, BoardView::NEXT};
  BoardView turn[4];
  uint8_t n = 0;
  for (BoardView v : have)
    if (v == BoardView::ORDER || (v == BoardView::POINTS && points) || (v == BoardView::NEXT && next))
      turn[n++] = v;
  return n > 0 ? turn[now_ms / 10000 % n] : BoardView::NEXT;
}

namespace detail {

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

inline void board_order(F1Frame &f, const F1PageIn &in, const BoardIn &b) {
  const F1Race &r = *in.race;
  char lap[12], age[16] = "";
  if (r.state == F1State::POST) {
    snprintf(lap, sizeof(lap), "FINISH");
  } else if (r.state == F1State::PRE || r.lap == 0) {
    snprintf(lap, sizeof(lap), "GRID");
  } else {
    snprintf(lap, sizeof(lap), "LAP %u", (unsigned) r.lap);
    board_age_text(age, sizeof(age), b.since_ms, in.now_ms);
  }
  board_header(f, b.race, lap, age, in.now_ms);
  const bool narrow = f.w < 128;
  const uint8_t rows = board_rows(f);
  for (uint8_t k = 0; k < rows && k < r.n; k++) {
    const uint8_t i = k == rows - 1 && in.follow >= rows ? (uint8_t) in.follow : k;
    const F1Car &c = r.car[i];
    int x0, x1, y;
    board_row_at(f, k, x0, x1, y);
    const int bx = board_place(f, x0, y, i + 1), bw = narrow ? 12 : 15;
    const uint32_t box = board_box_rgb(c.num, c.make);
    f1_rect(f, bx, y, bx + bw - 1, y + 7, box);
    f1_text(f, bx + (bw - f1_text_w(c.num, F1Font::F8) + 1) / 2, y, c.num, f1_ink(box));
    const int nx = bx + bw + (narrow ? 1 : 3);
    char name[kRacerMax];
    board_fit(name, sizeof(name), c.code, (x1 + 2 - nx) / 5, in.now_ms);
    const uint32_t ink = (int) i == in.follow ? kF1Yellow : kF1White;
    f1_text(f, nx, y, name, ink);
    const char *make = f1_big(f) ? board_make_word(c.make) : "";
    if (nx + f1_text_w(name, F1Font::F8) + 3 <= x1 + 1 - f1_text_w(make, F1Font::F8))
      f1_text(f, x1 + 1, y, make, kF1Grey, F1Font::F8, F1Align::RIGHT);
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

// Draws one frame at any size. The messages and the next race are drawn as
// F1's page draws them.
inline F1Screen board_page_draw(F1Frame &f, F1PageIn in, const BoardIn &b, uint32_t follow, F1PageState &ps) {
  const bool live = in.live && in.race != nullptr && in.race->n > 0;
  const bool points = b.points != nullptr && b.points->n > 0;
  const BoardView v =
      board_view(live, live && in.race->state == F1State::POST, points, in.next_title[0] != '\0', in.now_ms);
  if (in.msg_title[0] != '\0' || v == BoardView::NEXT) {
    in.live = false;
    return f1_page_draw(f, in, ps);
  }
  f.nt = 0;
  if (f.px != nullptr)
    memset(f.px, 0, sizeof(uint16_t) * (f.stride > 0 ? f.stride : f.w) * f.h);
  if (v == BoardView::POINTS)
    detail::board_points(f, *b.points, follow, in.now_ms);
  else
    detail::board_order(f, in, b);
  return F1Screen::ORDER;
}

}  // namespace espn

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif

#endif  // LEAGUE_NASCAR()
