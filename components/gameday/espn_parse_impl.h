// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// Template bodies for the streaming parsers. Included from espn_parse.h.
#pragma once

#include <ArduinoJson.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "badge.h"
#include "best_game.h"
#include "hockey_colors.h"
#include "json_filter.h"
#include "message.h"
#include "news.h"
#include "score_strip.h"
#include "season.h"

namespace espn {
// Declared here too: best_game.h includes this file, so it may not have got to it yet.
inline int live_interest(const LiveGame &g);

namespace detail {

inline ArduinoJson::Allocator *&json_allocator_slot() {
  static ArduinoJson::Allocator *slot = nullptr;
  return slot;
}

// Where the component's JSON documents live. The firmware points this at
// PSRAM in GamedayComponent::setup(); host tests keep ArduinoJson's default.
inline ArduinoJson::Allocator *json_allocator() {
  ArduinoJson::Allocator *a = json_allocator_slot();
  return a != nullptr ? a : ArduinoJson::detail::DefaultAllocator::instance();
}

// Control characters become spaces. ArduinoJson writes most of them unescaped,
// and one in /gameday/state makes the whole document unreadable to the device
// page and the apps.
__attribute__((noinline)) inline void clean_chars(char *s) {
  for (; *s != '\0'; s++)
    if ((unsigned char) *s < 0x20 || *s == 0x7F)
      *s = ' ';
}

// A copy of the text, cleaned; "" for none
__attribute__((noinline)) inline std::string clean_text(const char *s) {
  std::string out(s != nullptr ? s : "");
  clean_chars(&out[0]);
  return out;
}

inline std::string str_or_empty(JsonVariantConst v) { return clean_text(v.as<const char *>()); }

// Text that starts with a team's abbreviation, as the boards write it. Four
// letters fit beside a logo, so the few of ESPN's that are longer change:
// scripts/build_teams.py SHORT_CODES is the same list.
inline void short_code([[maybe_unused]] std::string &text) {
#if LEAGUE_GLEAGUE()
  if (text.compare(0, 5, "RCITY") == 0)
    text.replace(0, 5, "RCR");
  else if (text.compare(0, 6, "VALLEY") == 0)
    text.replace(0, 6, "VAL");
#endif
#if LEAGUE_MCVB()
  if (text == "MERCY")
    text = "MRCY";
#endif
}

// A score, "21" or 21, kept to 0..999. strtol, not atoi: a number past
// int's range saturates instead of being undefined, and a huge score can't
// overflow the sums the splashes make from it.
inline int score_value(JsonVariantConst v) {
  long n = 0;
  if (v.is<const char *>())
    n = strtol(v.as<const char *>(), nullptr, 10);
  else if (v.is<long>())
    n = v.as<long>();
  return (int) (n < 0 ? 0 : n > 999 ? 999 : n);
}

// True when the competition says its kickoff time is not set yet
// (timeValid false). A document without the field has a real time.
inline bool time_tbd(JsonObjectConst comp) {
  JsonVariantConst v = comp["timeValid"];
  return v.is<bool>() && !v.as<bool>();
}

// The fields read from one event, whether it sits in a scoreboard's events
// array or is a single-event document's root. board_extras adds what the
// halftime and final boards need (line score, headline, the last play's
// details for the scoring log), each side's second color and the pre-game
// ticker's week and forecast:
// every league polls its game on its own (fetch_game_), so a whole day's
// scoreboard, up to 750 KB for college football, leaves them out.
inline void fill_event_filter(JsonObject ev, bool board_extras = true) {
  keep(ev, {"id", "date"});
  JsonObject st = keep_in(ev, "status");
  keep(st, {"displayClock", "period"});
  keep(keep_in(st, "type"), {"state", "completed", "shortDetail"});
  JsonObject comp = keep_each(ev, "competitions");
  keep(comp, {"timeValid", "neutralSite"});
  JsonObject sit = keep_in(comp, "situation");
  JsonObject last = keep_in(sit, "lastPlay");
  keep(last, {"id", "text", "scoreValue"});
  keep(keep_in(last, "drive"), {"description"});
  keep(keep_in(last, "probability"), {"homeWinPercentage", "awayWinPercentage"});
  keep(sit, {"downDistanceText", "shortDownDistanceText", "isRedZone", "possession", "yardLine", "down", "distance",
             "homeTimeouts", "awayTimeouts"});
  JsonObject c = keep_each(comp, "competitors");
  keep(c, {"id", "homeAway", "score", "winner"});
  keep(keep_each(c, "records"), {"summary"});
  keep(keep_in(c, "curatedRank"), {"current"});
  JsonObject team = keep_in(c, "team");
  keep(team, {"abbreviation", "color", "logo"});
  keep(keep_each(comp, "odds"), {"details", "overUnder"});
  keep(keep_each(comp, "broadcasts"), {"names"});
  JsonObject venue = keep_in(comp, "venue");
  keep(venue, {"fullName", "id"});
  keep(keep_each(comp, "notes"), {"headline"});
  if (!board_extras)
    return;
  keep(keep_in(last, "type"), {"text"});
  keep(last, {"statYardage"});
  keep(keep_in(last, "team"), {"id"});
  keep(keep_each(last, "athletesInvolved"), {"shortName"});
  keep(keep_each(c, "linescores"), {"value"});
  // The second color, for the letters of a side with no logo (badge.h).
  keep(team, {"alternateColor"});
  keep(keep_each(comp, "headlines"), {"shortLinkText"});
  keep(keep_in(ev, "season"), {"type"});
  keep(keep_in(ev, "week"), {"number"});
  keep(keep_in(ev, "weather"), {"temperature", "displayValue", "conditionId"});
  keep(venue, {"indoor"});
}

// The venue's city, for a forecast of the panel's own (weather.h). Only in
// the sports played outside: an arena's would only cost memory.
inline void fill_venue_place_filter(JsonObject ev) {
  keep(keep_in(keep_in(keep_each(ev, "competitions"), "venue"), "address"), {"city", "state", "country"});
}

inline void fill_scoreboard_filter(JsonDocument &f) { fill_event_filter(keep_each(f.to<JsonObject>(), "events"), false); }

inline void fill_baseball_filter(JsonObject ev) {
  JsonObject comp = keep_each(ev, "competitions");
  JsonObject sit = keep_in(comp, "situation");
  keep(sit, {"balls", "strikes", "outs", "onFirst", "onSecond", "onThird"});
  for (const char *who : {"batter", "pitcher"})
    keep(keep_in(keep_in(sit, who), "athlete"), {"shortName"});
  keep(keep_in(keep_in(sit, "lastPlay"), "type"), {"text"});
  JsonObject c = keep_each(comp, "competitors");
  keep(c, {"hits", "errors"});
  keep(keep_in(keep_each(c, "probables"), "athlete"), {"shortName"});
  keep(keep_in(comp, "series"), {"summary"});
#if LEAGUE_CBASE() || LEAGUE_CSOFT()
  keep(ev, {"uid"});
  keep(keep_in(c, "team"), {"location"});
#endif
}

inline void fill_upcoming_filter(JsonDocument &f) {
  JsonObject ev = keep_each(f.to<JsonObject>(), "events");
  keep(ev, {"id", "date"});
  JsonObject comp = keep_each(ev, "competitions");
  keep(comp, {"timeValid", "neutralSite"});
  keep(keep_in(keep_in(comp, "status"), "type"), {"state"});
  JsonObject c = keep_each(comp, "competitors");
  keep(c, {"homeAway"});
  keep(keep_in(c, "team"), {"id", "abbreviation", "shortDisplayName"});
  keep(keep_in(keep_each(comp, "broadcasts"), "media"), {"shortName"});
}

// A game's period. One no game gets to counts as not sent: code that goes
// through the periods one by one would otherwise run to 2147483647.
constexpr int kMaxPeriod = 99;
inline int game_period(JsonVariantConst v) {
  const int period = v | 0;
  return period < 0 || period > kMaxPeriod ? 0 : period;
}

#if LEAGUE_PWHL()
// ESPN's uid names the league, "s:70~l:24531~e:...": the PWHL.
inline bool pwhl_uid(const char *uid) { return uid != nullptr && strstr(uid, "~l:24531~") != nullptr; }

// A PWHL final whose last goal ESPN hasn't counted yet (pwhl_hold_level): to
// a day's list the game is still on, for as long as the board holds it. now
// 0: no limit.
inline bool pwhl_level_final(JsonObjectConst ev, int64_t now) {
  JsonObjectConst c = ev["competitions"][0];
  const int64_t kickoff = parse_iso8601_z(ev["date"].as<const char *>());
  return pwhl_uid(ev["uid"].as<const char *>()) && (ev["status"]["type"]["completed"] | false) &&
         score_value(c["competitors"][0]["score"]) == score_value(c["competitors"][1]["score"]) &&
         (now == 0 || now < pwhl_level_until(kickoff, game_period(ev["status"]["period"])));
}
#endif

// finals keeps what a finished game's card needs as well (the finals
// rotation, recap.h), pending what a game later today's card needs; without
// them the scan stays as lean as it was.
// tourney: a tournament row playing (tourney.h) also keeps what says which
// games count and what each is called, a few dozen bytes a game.
inline void fill_scan_filter(JsonDocument &f, bool finals = false, bool pending = false, bool tourney = false) {
  JsonObject ev = keep_each(f.to<JsonObject>(), "events");
  keep(ev, {"id", "date"});
  JsonObject st = keep_in(ev, "status");
  // Where each live game stands, for the best-game pick.
  keep(st, {"period", "clock"});
  JsonObject type = keep_in(st, "type");
  keep(type, {"state"});
#if LEAGUE_PWHL()
  keep(ev, {"uid"});  // pwhl_level_final
  keep(type, {"completed"});
#endif
  JsonObject comp = keep_each(ev, "competitions");
  keep(comp, {"timeValid"});
  // The G League's records depend on it too (snapshot_from_event).
  if (tourney || LEAGUE_GLEAGUE())
    keep(keep_in(ev, "season"), {"type"});
  if (tourney)
    keep(keep_each(comp, "notes"), {"headline"});
  JsonObject c = keep_each(comp, "competitors");
  keep(c, {"id", "homeAway", "score"});
  JsonObject team = keep_in(c, "team");
  keep(team, {"abbreviation", "conferenceId"});
  keep(keep_in(c, "curatedRank"), {"current"});
  if (!finals && !pending)
    return;
  keep(keep_each(c, "records"), {"summary"});
  keep(team, {"color"});
  if (pending) {
    keep(keep_each(comp, "broadcasts"), {"names"});
    keep(comp, {"neutralSite"});
  }
  if (!finals)
    return;
  keep(type, {"completed", "shortDetail"});
  keep(c, {"winner", "shootoutScore"});
}

inline void fill_team_filter(JsonDocument &f) {
  JsonObject team = keep_in(f.to<JsonObject>(), "team");
  keep(team, {"id", "color"});
  keep(keep_each(keep_in(team, "record"), "items"), {"summary"});
  keep(keep_in(team, "groups"), {"id"});
  JsonObject ne = keep_each(team, "nextEvent");
  keep(ne, {"id", "date"});
  JsonObject comp = keep_each(ne, "competitions");
  keep(comp, {"timeValid", "neutralSite"});
  keep(keep_in(keep_in(comp, "status"), "type"), {"state"});
  JsonObject c = keep_each(comp, "competitors");
  keep(c, {"id", "homeAway"});
  keep(keep_in(c, "team"), {"abbreviation"});
#if LEAGUE_CBASE() || LEAGUE_CSOFT()
  keep(keep_in(c, "team"), {"location"});
#endif
}

inline void fill_team_game_filter(JsonDocument &f) {
  JsonObject ev = keep_each(f.to<JsonObject>(), "events");
  keep(ev, {"id", "date"});
  keep(keep_in(keep_in(ev, "status"), "type"), {"state"});
  JsonObject comp = keep_each(ev, "competitions");
  keep(comp, {"timeValid"});
  keep(keep_each(comp, "competitors"), {"id"});
}

inline std::string format_over_under(JsonVariantConst v) {
  if (v.isNull())
    return "";
  float f = v.as<float>();
  char buf[16];
  // Range first: casting a float past int's range is undefined.
  if (f > -1e6f && f < 1e6f && f == (int) f)
    snprintf(buf, sizeof(buf), "%d", (int) f);
  else
    snprintf(buf, sizeof(buf), "%.1f", f);
  return buf;
}

inline bool has_letter(const char *s) {
  for (; s != nullptr && *s; s++)
    if (isalpha((unsigned char) *s))
      return true;
  return false;
}

// "76F Cloudy" from an event's forecast, "" when it has no temperature.
// ESPN sometimes puts a number in displayValue and the words in conditionId
// (RUTG at NU, 2026-10-24: "33" and "Clear"), so the words come from
// whichever of the two has letters. Words past 32 characters are cut at a
// space.
inline std::string weather_text(JsonObjectConst w) {
  JsonVariantConst t = w["temperature"];
  if (!t.is<float>())
    return "";
  float f = t.as<float>();
  if (!(f > -80.0f && f < 150.0f))  // NaN fails too
    return "";
  std::string out = std::to_string((int) (f < 0 ? f - 0.5f : f + 0.5f)) + "F";
  const char *words = w["displayValue"].as<const char *>();
  if (!has_letter(words))
    words = w["conditionId"].as<const char *>();
  if (!has_letter(words))
    return out;
  std::string text = clean_text(words);
  if (text.size() > 32) {
    size_t cut = text.rfind(' ', 32);
    text.resize(cut != std::string::npos && cut > 0 ? cut : 32);
  }
  return out + " " + text;
}

// ESPN's number for a venue, which it sends as text ("3687"): 0 for none, or
// for anything that isn't one to nine digits.
inline uint32_t venue_number(JsonVariantConst id) {
  if (id.is<uint32_t>())
    return id.as<uint32_t>() <= 999999999u ? id.as<uint32_t>() : 0;
  const char *s = id.as<const char *>();
  if (s == nullptr || s[0] == '\0')
    return 0;
  uint32_t n = 0;
  for (int i = 0; s[i] != '\0'; i++) {
    if (i >= 9 || s[i] < '0' || s[i] > '9')
      return 0;
    n = n * 10 + (uint32_t) (s[i] - '0');
  }
  return n;
}

// The venue as the weather lookup sends it (weather.h): "Evanston, IL", "San
// Diego, California", "London, England", from ESPN's address (the city, then
// the state, else the country). "" with no city.
constexpr size_t kVenuePlaceMax = 48;
inline std::string venue_place(const std::string &city, const std::string &state, const std::string &country) {
  if (city.empty())
    return "";
  const std::string &region = state.empty() ? country : state;
  // MLS writes "Miami, Florida" as the city, with its state in it
  std::string out = region.empty() || city.find(',') != std::string::npos ? city : city + ", " + region;
  return message_clean(utf8_only(out), kVenuePlaceMax, false);
}

#if LEAGUE_CBASE() || LEAGUE_CSOFT()
// College baseball and softball (sport_baseball.cpp).
void college_diamond(JsonObjectConst ev, GameSnapshot &s);
std::string school_letters(std::string name);
// A side ESPN sends with no letters takes them from its name.
inline void fill_letters(std::string &abbr, JsonObjectConst team) {
  if (abbr.empty())
    abbr = school_letters(str_or_empty(team["location"]));
}
#endif

inline bool snapshot_from_event(JsonObjectConst ev, uint32_t our_team_id, GameSnapshot &out) {
  GameSnapshot s;
  s.event_id = str_or_empty(ev["id"]);
  s.kickoff_epoch = parse_iso8601_z(ev["date"].as<const char *>());
  JsonObjectConst status = ev["status"];
  std::string state = str_or_empty(status["type"]["state"]);
  if (state == "in")
    s.state = GameState::IN;
  else if (state == "post")
    s.state = GameState::POST;
  else
    s.state = GameState::PRE;
  s.completed = status["type"]["completed"] | false;
  s.short_detail = str_or_empty(status["type"]["shortDetail"]);
  s.display_clock = str_or_empty(status["displayClock"]);
  s.period = game_period(status["period"]);

  JsonObjectConst comp = ev["competitions"][0];
  if (comp.isNull())
    return false;
  s.time_tbd = time_tbd(comp);
  s.neutral_site = comp["neutralSite"] | false;
  JsonObjectConst sit = comp["situation"];
  s.last_play = str_or_empty(sit["lastPlay"]["text"]);
  // A string of digits, "-89356481" in college football; 0 when it has none.
  s.play_id = (int64_t) strtoll(str_or_empty(sit["lastPlay"]["id"]).c_str(), nullptr, 10);
  s.down_distance = str_or_empty(sit["downDistanceText"]);
  s.short_down_distance = str_or_empty(sit["shortDownDistanceText"]);
  s.is_red_zone = sit["isRedZone"] | false;
  // Range-checked before the casts: ESPN's numbers are ints, but a document
  // with something else in them must not wrap.
  int yard = sit["yardLine"] | -1;
  s.yard_line = (uint8_t) (yard >= 0 && yard <= 100 ? yard : 255);
  int down = sit["down"] | 0;
  s.down = (uint8_t) (down >= 1 && down <= 4 ? down : 0);
  int dist = sit["distance"] | 0;
  s.distance = (uint8_t) (dist >= 0 && dist <= 100 ? dist : 0);
  std::string possession = str_or_empty(sit["possession"]);
  int home_to = sit["homeTimeouts"] | 0;
  int away_to = sit["awayTimeouts"] | 0;

  bool found_us = false;
  for (JsonObjectConst c : comp["competitors"].as<JsonArrayConst>()) {
    uint32_t id = (uint32_t) atol(str_or_empty(c["id"]).c_str());
    bool home = str_or_empty(c["homeAway"]) == "home";
    std::string abbr = str_or_empty(c["team"]["abbreviation"]);
#if LEAGUE_CBASE() || LEAGUE_CSOFT()
    fill_letters(abbr, c["team"]);
#endif
    short_code(abbr);
    int score = score_value(c["score"]);
    std::string record = str_or_empty(c["records"][0]["summary"]);
#if LEAGUE_GLEAGUE()
    // ESPN counts no game of the Tip-Off Tournament, November to mid-December:
    // a side stays "0-0" all through it, or at a stray "1-0". The NBA's Play-In
    // has its season type too, but 82 games in each record.
    if ((ev["season"]["type"] | 0) == 5 && record.size() < 4)
      record.clear();
#endif
    // ESPN's AP rank: 1 to 25, 99 (or nothing) when unranked
    int rank_v = c["curatedRank"]["current"] | 99;
    uint8_t rank = (uint8_t) (rank_v >= 1 && rank_v <= 25 ? rank_v : 99);
    std::string color = str_or_empty(c["team"]["color"]);
    std::string logo = dark_logo(c["team"]["logo"].as<const char *>());
    bool winner = c["winner"] | false;
    int timeouts = home ? home_to : away_to;
    bool ours = id == our_team_id;
    if (ours)
      found_us = true;
    std::string &t_abbr = ours ? s.team_abbr : s.opp_abbr;
    t_abbr = abbr;
    (ours ? s.team_id : s.opp_id) = id;
    (ours ? s.team_score : s.opp_score) = score;
    (ours ? s.team_record : s.opp_record) = record;
    (ours ? s.team_rank : s.opp_rank) = rank;
    (ours ? s.team_color : s.opp_color) = color;
    (ours ? s.team_alt : s.opp_alt) = badge_rgb(str_or_empty(c["team"]["alternateColor"]));
    (ours ? s.team_logo : s.opp_logo) = logo;
    (ours ? s.team_timeouts : s.opp_timeouts) = timeouts;
    uint8_t *lines = ours ? s.team_lines : s.opp_lines;
    uint8_t &count = ours ? s.team_line_count : s.opp_line_count;
    count = 0;
    for (JsonVariantConst ls : c["linescores"].as<JsonArrayConst>()) {
      // Capped before the cast: a value past int's range is undefined.
      float v = ls["value"] | 0.0f;
      int pts = v > 0 ? (int) (std::min(v, 255.0f) + 0.5f) : 0;
      if (count < GameSnapshot::kLinesMax)
        lines[count++] = 0;
      pts += lines[count - 1];
      lines[count - 1] = (uint8_t) std::min(pts, 255);
    }
    if (ours) {
      s.team_winner = winner;
      s.team_home = home;
    }
    if (!possession.empty() && possession == str_or_empty(c["id"]))
      s.possession = ours ? 1 : 2;
  }
  if (!found_us)
    return false;

  // A touchdown is worth 6 and a field goal 3; the extra point, two-point try
  // and safety after them don't repeat the drive.
  JsonObjectConst lp = sit["lastPlay"];
  if ((lp["scoreValue"] | 0) >= 3)
    s.drive = str_or_empty(lp["drive"]["description"]);
  s.play_type = str_or_empty(lp["type"]["text"]);
  s.play_athlete = str_or_empty(lp["athletesInvolved"][0]["shortName"]);
  s.play_value = (int8_t) std::min(100, std::max(0, lp["scoreValue"] | 0));
  s.play_yards = (int16_t) std::min(200, std::max(-200, lp["statYardage"] | 0));
  s.play_team = (uint32_t) atol(str_or_empty(lp["team"]["id"]).c_str());
  JsonVariantConst win = lp["probability"][s.team_home ? "homeWinPercentage" : "awayWinPercentage"];
  float win_f = win.is<float>() ? win.as<float>() : -1.0f;
  if (win_f >= 0.0f && win_f <= 1.0f) {  // NaN fails too; past int's range the cast is undefined
    // ESPN goes to 0.999 and 0.001 well before the end; 100% would claim
    // a result the game hasn't reached.
    int pct = (int) (win_f * 100.0f + 0.5f);
    s.team_win_pct = (int8_t) std::min(99, std::max(1, pct));
  }

  JsonObjectConst odds = comp["odds"][0];
  s.odds = str_or_empty(odds["details"]);
  s.over_under = format_over_under(odds["overUnder"]);
  s.tv = str_or_empty(comp["broadcasts"][0]["names"][0]);
  s.venue = str_or_empty(comp["venue"]["fullName"]);
  s.venue_id = venue_number(comp["venue"]["id"]);
  s.game_name = short_game_name(str_or_empty(comp["notes"][0]["headline"]));
  s.headline = str_or_empty(comp["headlines"][0]["shortLinkText"]);
  s.regular_season = (ev["season"]["type"] | 0) == 2;
  if (s.state == GameState::PRE) {
    // The week only in the regular season: a playoff game has a name.
    int week = ev["week"]["number"] | 0;
    if (s.regular_season && week >= 1 && week <= 30)
      s.week = (uint8_t) week;
    // A dome's forecast is the city's, not the game's.
    JsonVariantConst indoor = comp["venue"]["indoor"];
    s.venue_indoor = indoor.is<bool>() ? (indoor.as<bool>() ? 1 : 0) : -1;
    if (s.venue_indoor != 1) {
      s.weather = weather_text(ev["weather"]);
      if (!s.weather.empty()) {
        // weather_text read a temperature that fits
        float f = ev["weather"]["temperature"].as<float>();
        s.weather_f = (int16_t) (f < 0 ? f - 0.5f : f + 0.5f);
        // The icon number rides in whichever field has no letters
        for (const char *k : {"conditionId", "displayValue"}) {
          const char *v = ev["weather"][k].as<const char *>();
          int n = v != nullptr && *v && !has_letter(v) ? atoi(v) : 0;
          if (n > 0 && n < 100) {
            s.weather_accu = (uint8_t) n;
            break;
          }
        }
      }
      JsonObjectConst a = comp["venue"]["address"];
      s.venue_place = venue_place(str_or_empty(a["city"]), str_or_empty(a["state"]), str_or_empty(a["country"]));
    }
  }
  s.valid = true;
  out = std::move(s);
  return true;
}

inline Half half_from_detail(const std::string &detail) {
  if (detail.rfind("Top", 0) == 0)
    return Half::TOP;
  if (detail.rfind("Bot", 0) == 0)
    return Half::BOTTOM;
  if (detail.rfind("Mid", 0) == 0)
    return Half::MID;
  if (detail.rfind("End", 0) == 0)
    return Half::END;
  return Half::NONE;
}

// Each side's leaders (football, baseball, basketball, hockey), for the
// pre-game ticker. Before the start ESPN lists season leaders; once the game
// is on they are the game's.
inline void fill_leaders_filter(JsonObject ev) {
  JsonObject l = keep_each(keep_each(keep_each(ev, "competitions"), "competitors"), "leaders");
  keep(l, {"name"});
  JsonObject top = keep_each(l, "leaders");
  keep(top, {"displayValue"});
  keep(keep_in(top, "athlete"), {"shortName"});
}

// One side's top entry in ESPN's leader list `name`, null when it has none.
inline JsonObjectConst top_leader(JsonObjectConst competitor, const char *name) {
  for (JsonObjectConst l : competitor["leaders"].as<JsonArrayConst>())
    if (str_or_empty(l["name"]) == name)
      return l["leaders"][0];
  return JsonObjectConst();
}

// Fills s.team_leader and s.opp_leader before the start, from an event
// already read into s by snapshot_from_event (s.sport set). Football: the
// passing leader, or the rushing or receiving leader when ESPN has no passing
// line yet. Baseball: the home run leader, with the RBIs when the same player
// leads both. Basketball: points per game. Hockey: points.
inline void leaders_from_event(JsonObjectConst ev, GameSnapshot &s) {
  if (s.state != GameState::PRE)
    return;
  static const char *const kFootball[] = {"passingLeader", "rushingLeader", "receivingLeader"};
  auto name = [](JsonObjectConst top) { return str_or_empty(top["athlete"]["shortName"]); };
  auto value = [](JsonObjectConst top) { return str_or_empty(top["displayValue"]); };
  for (JsonObjectConst c : ev["competitions"][0]["competitors"].as<JsonArrayConst>()) {
    bool ours = (uint32_t) atol(str_or_empty(c["id"]).c_str()) == s.team_id;
    std::string &line = ours ? s.team_leader : s.opp_leader;
    if (s.sport == Sport::FOOTBALL) {
      for (const char *want : kFootball) {
        JsonObjectConst top = top_leader(c, want);
        line = leader_line(name(top), value(top));
        if (!line.empty())
          break;
      }
    } else if (s.sport == Sport::BASEBALL) {
      JsonObjectConst hr = top_leader(c, "homeRuns"), rbi = top_leader(c, "RBIs");
      line = stat_leader(name(hr), value(hr), "HR");
      if (!line.empty() && name(hr) == name(rbi) && !stat_leader(name(rbi), value(rbi), "RBI").empty())
        line += " " + value(rbi) + " RBI";
    } else if (s.sport == Sport::BASKETBALL) {
      JsonObjectConst top = top_leader(c, "pointsPerGame");
      line = stat_leader(name(top), value(top), "PPG");
    } else if (s.sport == Sport::HOCKEY) {
      JsonObjectConst top = top_leader(c, "points");
      line = stat_leader(name(top), value(top), "pts");
    }
  }
}

// Fills s.mlb from an event already read into s by snapshot_from_event.
inline void baseball_from_event(JsonObjectConst ev, GameSnapshot &s) {
  Baseball &b = s.mlb;
  JsonObjectConst comp = ev["competitions"][0];
  b.series = str_or_empty(comp["series"]["summary"]);
  for (JsonObjectConst c : comp["competitors"].as<JsonArrayConst>()) {
    bool ours = (uint32_t) atol(str_or_empty(c["id"]).c_str()) == s.team_id;
    (ours ? b.team_hits : b.opp_hits) = c["hits"] | 0;
    (ours ? b.team_errors : b.opp_errors) = c["errors"] | 0;
    (ours ? b.team_probable : b.opp_probable) = str_or_empty(c["probables"][0]["athlete"]["shortName"]);
  }
#if LEAGUE_CBASE() || LEAGUE_CSOFT()
  college_diamond(ev, s);
#endif
  if (s.state != GameState::IN)
    return;
  b.half = half_from_detail(s.short_detail);
  JsonObjectConst sit = comp["situation"];
  b.play_type = str_or_empty(sit["lastPlay"]["type"]["text"]);
  if (b.half != Half::TOP && b.half != Half::BOTTOM)
    return;  // between half innings ESPN keeps the last count; it means nothing
  if (!sit["balls"].isNull())
    b.balls = (int8_t) (sit["balls"] | 0);
  if (!sit["strikes"].isNull())
    b.strikes = (int8_t) (sit["strikes"] | 0);
  if (!sit["outs"].isNull())
    b.outs = (int8_t) (sit["outs"] | 0);
  b.bases = ((sit["onFirst"] | false) ? Baseball::FIRST : 0) | ((sit["onSecond"] | false) ? Baseball::SECOND : 0) |
            ((sit["onThird"] | false) ? Baseball::THIRD : 0);
  b.batter = str_or_empty(sit["batter"]["athlete"]["shortName"]);
  b.pitcher = str_or_empty(sit["pitcher"]["athlete"]["shortName"]);
  // The visitors bat in the top half: that side gets the underline.
  bool we_bat = (b.half == Half::TOP) != s.team_home;
  s.possession = we_bat ? 1 : 2;
}

#if LEAGUE_UFL()
// Marks a game of the UFL's: the uid names ESPN's league,
// "s:20~l:37~e:401857550". Its overtime has no clock (football_shootout),
// whatever ESPN's says.
inline void football_from_event(JsonObjectConst ev, GameSnapshot &s) {
  const char *uid = ev["uid"].as<const char *>();
  s.ufl = uid != nullptr && strstr(uid, "~l:37~") != nullptr;
  if (!football_shootout(s))
    return;
  s.display_clock.clear();
  if (s.short_detail.find(':') != std::string::npos)
    s.short_detail = "OT";
}
#endif

// Soccer (sport_soccer.cpp): the status name, details, form, stats and
// moneyline on top of the shared event filter, read into s.soc.
void fill_soccer_filter(JsonObject ev);
void soccer_from_event(JsonObjectConst ev, GameSnapshot &s);
// Basketball (sport_basketball.cpp): the extra fields to keep, and s.nba
// filled from an event already read into s by snapshot_from_event.
void fill_basketball_filter(JsonObject ev);
void basketball_from_event(JsonObjectConst ev, GameSnapshot &s);
// Hockey's extra filter fields and their parse (sport_hockey.cpp)
void fill_hockey_filter(JsonObject ev);
void hockey_from_event(JsonObjectConst ev, GameSnapshot &s);

}  // namespace detail

// Must be set before any parse runs, since the fetch task reads it unlocked.
inline void set_json_allocator(ArduinoJson::Allocator *allocator) { detail::json_allocator_slot() = allocator; }

// Parses the team endpoint. `input` is anything ArduinoJson can read from:
// a std::string, or a reader object with read() and readBytes().
template<typename TInput> bool parse_team(TInput &input, Schedule &out) {
  JsonDocument filter(detail::json_allocator());
  detail::fill_team_filter(filter);
  JsonDocument doc(detail::json_allocator());
  DeserializationError err = deserializeJson(doc, input, DeserializationOption::Filter(filter),
                                              DeserializationOption::NestingLimit(40));
  if (err)
    return false;
  JsonObjectConst team = doc["team"];
  if (team.isNull())
    return false;
  Schedule s;
  s.team_color = detail::str_or_empty(team["color"]);
  s.team_record = detail::str_or_empty(team["record"]["items"][0]["summary"]);
  // ESPN sends the group id as a string ("1"), sometimes as a number.
  JsonVariantConst group = team["groups"]["id"];
  s.group = group.is<const char *>() ? (uint32_t) atol(group.as<const char *>()) : (group | 0);
  JsonObjectConst ne = team["nextEvent"][0];
  if (!ne.isNull()) {
    s.event_id = detail::str_or_empty(ne["id"]);
    s.kickoff_epoch = parse_iso8601_z(ne["date"].as<const char *>());
    s.time_tbd = detail::time_tbd(ne["competitions"][0]);
    s.next_final = detail::str_or_empty(ne["competitions"][0]["status"]["type"]["state"]) == "post";
    s.neutral = ne["competitions"][0]["neutralSite"] | false;
    std::string us = detail::str_or_empty(team["id"]);
    for (JsonObjectConst c : ne["competitions"][0]["competitors"].as<JsonArrayConst>()) {
      std::string id = detail::str_or_empty(c["id"]);
      if (!id.empty() && id == us) {
        const std::string where = detail::str_or_empty(c["homeAway"]);
        s.home = where == "home" ? 1 : where == "away" ? 0 : -1;
      }
      if (id.empty() || id == us)
        continue;
      s.opp_id = (uint32_t) atol(id.c_str());
      s.opp_abbr = detail::str_or_empty(c["team"]["abbreviation"]);
#if LEAGUE_CBASE() || LEAGUE_CSOFT()
      detail::fill_letters(s.opp_abbr, c["team"]);
#endif
      detail::short_code(s.opp_abbr);
    }
  }
  s.valid = true;
  out = std::move(s);
  return true;
}

namespace detail {
template<typename TInput, typename F>
bool each_event(TInput &input, JsonVariantConst filter, uint8_t limit, bool *listed, F fn);

inline void fill_strip_filter(JsonDocument &f, [[maybe_unused]] uint8_t league) {
  JsonObject ev = keep_each(f.to<JsonObject>(), "events");
  keep(ev, {"id", "date"});
  JsonObject st = keep_in(ev, "status");
  keep(st, {"period", "clock"});
  keep(keep_in(st, "type"), {"state", "completed", "shortDetail"});
#if LEAGUE_PWHL()
  keep(ev, {"uid"});  // pwhl_level_final
#endif
  JsonObject comp = keep_each(ev, "competitions");
  keep(comp, {"timeValid", "neutralSite"});
  JsonObject c = keep_each(comp, "competitors");
  keep(c, {"id", "homeAway", "score"});
  JsonObject team = keep_in(c, "team");
  keep(team, {"abbreviation", "color"});
#if LEAGUE_CBASE() || LEAGUE_CSOFT()
  if (league == (uint8_t) League::CBASE || league == (uint8_t) League::CSOFT)
    keep(team, {"location"});
#endif
  keep(keep_in(c, "curatedRank"), {"current"});
}

}  // namespace detail

// Every game of a day scoreboard for the ticker's other games
// (score_strip.h), appended to out with league set: live, final and later
// today. A postponed or canceled game is left out. A game later today gets
// its status from the main loop, which has the clock.
// now: the clock, for pwhl_level_final. Only a build with the PWHL takes it:
// unused, it still made the others 1.3 KB bigger.
template<typename TInput>
bool parse_strip_day(TInput &input, uint8_t league, StripList &out
#if LEAGUE_PWHL()
                     , int64_t now = 0
#endif
) {
  JsonDocument filter(detail::json_allocator());
  detail::fill_strip_filter(filter, league);
  const size_t before = out.size();
  bool listed = false;
  const bool ok = detail::each_event(input, filter["events"][0], 20, &listed, [&](JsonObjectConst e) {
    std::string state = detail::str_or_empty(e["status"]["type"]["state"]);
#if LEAGUE_PWHL()
    if (state == "post" && detail::pwhl_level_final(e, now))
      state = "in";
#endif
    StripGame g;
    g.league = league;
    if (state == "in") {
      g.state = StripState::LIVE;
      strip_status(detail::str_or_empty(e["status"]["type"]["shortDetail"]), g.status, sizeof g.status);
#if LEAGUE_GLEAGUE() || LEAGUE_UFL()
      // Their overtimes have no clock (target_overtime, football_shootout).
      if ((league == (uint8_t) League::GLEAGUE || league == (uint8_t) League::UFL) &&
          strncmp(g.status, "OT ", 3) == 0)
        g.status[2] = '\0';
#endif
    } else if (state == "post") {
      if (!(e["status"]["type"]["completed"] | false))
        return;
      g.state = StripState::FINAL;
      snprintf(g.status, sizeof g.status, "%s", detail::str_or_empty(e["status"]["type"]["shortDetail"]).c_str());
    } else if (state == "pre") {
      g.state = StripState::LATER;
    } else {
      return;
    }
    g.event = (uint32_t) strtoul(detail::str_or_empty(e["id"]).c_str(), nullptr, 10);
    g.kickoff = parse_iso8601_z(e["date"].as<const char *>());
    LiveGame live;  // where it stands, for its interest
    live.league = league;
    live.period = (uint8_t) detail::game_period(e["status"]["period"]);
    live.clock_s = (int32_t) (e["status"]["clock"] | -1.0f);
    JsonObjectConst comp = e["competitions"][0];
    g.tbd = g.state == StripState::LATER && detail::time_tbd(comp);
    g.neutral = comp["neutralSite"] | false;
    for (JsonObjectConst t : comp["competitors"].as<JsonArrayConst>()) {
      const int r = t["curatedRank"]["current"] | 99;
      if (r >= 1 && r < g.rank)
        g.rank = (uint8_t) r;
      const bool home = detail::str_or_empty(t["homeAway"]) == "home";
      std::string abbr = detail::str_or_empty(t["team"]["abbreviation"]);
#if LEAGUE_CBASE() || LEAGUE_CSOFT()
      detail::fill_letters(abbr, t["team"]);
#endif
      detail::short_code(abbr);
      uint32_t rgb = strip_rgb(detail::str_or_empty(t["team"]["color"]).c_str());
      const uint32_t id = (uint32_t) atol(detail::str_or_empty(t["id"]).c_str());
      if (college_hockey((League) league))
        detail::college_abbr(id, abbr);
#if LEAGUE_PWHL() || LEAGUE_WCHK()
      std::string color = detail::str_or_empty(t["team"]["color"]);
      fill_hockey_color((League) league, id, color);
      rgb = strip_rgb(color.c_str());
#endif
      const int16_t pts = (int16_t) detail::score_value(t["score"]);
      snprintf(home ? g.home : g.away, sizeof g.home, "%s", abbr.c_str());
      (home ? g.home_id : g.away_id) = id;
      (home ? g.home_rgb : g.away_rgb) = rgb;
      (home ? g.home_score : g.away_score) = pts;
      (home ? live.home_score : live.away_score) = pts;
      if (r >= 1 && r < 99)
        (home ? live.home_rank : live.away_rank) = (uint8_t) r;
    }
    if (g.state == StripState::LIVE)
      g.interest = (int16_t) live_interest(live);
    if (g.away_id != 0 && g.home_id != 0 && g.away[0] != '\0' && g.home[0] != '\0')
      out.push_back(g);
  });
  if (!ok)
    out.resize(before);
  return ok && listed;
}

namespace detail {

inline void fill_rankings_filter(JsonDocument &f) {
  JsonObject root = f.to<JsonObject>();
  keep(root, {"date"});
  keep(keep_in(root, "occurrence"), {"displayValue", "last"});
  JsonObject rank = keep_each(root, "ranks");
  keep(rank, {"current", "previous"});
  keep(keep_in(rank, "record"), {"summary"});
  keep(keep_in(rank, "team"), {"$ref"});
}

}  // namespace detail

// Parses an AP poll from ESPN's core API (rankings.h): the ranks to
// kTop25Max, every team of a tie at the last one, at most kTop25RowsMax
// rows. The rest of the document (the season's types and weeks, the teams
// that got votes) is skipped as it streams.
template<typename TInput> bool parse_rankings(TInput &input, Poll &out) {
  JsonDocument filter(detail::json_allocator());
  detail::fill_rankings_filter(filter);
  JsonDocument doc(detail::json_allocator());
  DeserializationError err = deserializeJson(doc, input, DeserializationOption::Filter(filter),
                                              DeserializationOption::NestingLimit(20));
  if (err)
    return false;
  JsonArrayConst ranks = doc["ranks"];
  if (ranks.isNull() || ranks.size() == 0)
    return false;
  Poll p;
  p.date = parse_iso8601_z(doc["date"].as<const char *>());
  top25_when(doc["occurrence"]["displayValue"] | "", doc["occurrence"]["last"] | false, p.when);
  for (JsonObjectConst r : ranks) {
    if (p.rows.size() >= kTop25RowsMax)
      break;
    RankRow row;
    int cur = r["current"] | 0;
    int prev = r["previous"] | 0;
    row.id = top25_ref_id(r["team"]["$ref"] | "");
    if (cur < 1 || cur > kTop25Max || row.id == 0)
      continue;
    row.rank = (uint8_t) cur;
    row.prev = prev > 0 && prev < 100 ? (uint8_t) prev : 0;
    const char *rec = r["record"]["summary"] | "";
    // "10-2", "8-3-1": digits and dashes only, so a long or odd value can't
    // spill out of its column.
    size_t n = 0;
    for (; rec[n] != '\0' && n < sizeof(row.rec) - 1; n++)
      if (!((rec[n] >= '0' && rec[n] <= '9') || rec[n] == '-'))
        break;
    if (rec[n] == '\0')
      memcpy(row.rec, rec, n);
    p.rows.push_back(row);
  }
  if (p.rows.empty())
    return false;
  out = std::move(p);
  return true;
}

namespace detail {

// One byte of parse_golf's input, -1 at the end: a string in the host tests,
// or a stream with read() such as the panel's ContainerReader.
template<typename T> inline int next_byte(T &in, size_t & /*at*/) { return in.read(); }
inline int next_byte(std::string &s, size_t &at) { return at < s.size() ? (unsigned char) s[at++] : -1; }
inline int next_byte(const std::string &s, size_t &at) { return at < s.size() ? (unsigned char) s[at++] : -1; }

// Walks a JSON document as it streams in, so a parse can step through its
// containers and deserialize one array element at a time. It is also the
// reader deserializeJson takes for each element. ArduinoJson stops right
// after an object's closing brace or a string's closing quote, so the walk
// carries on from there. It accepts and refuses what ArduinoJson does when
// it reads the whole document through a filter.
template<typename TInput> class JsonWalk {
 public:
  explicit JsonWalk(TInput &in) : in_(in), key_(json_allocator()), sink_(json_allocator()), all_(json_allocator()) {
    this->all_.set(true);
  }

  // ArduinoJson's reader interface.
  int read() {
    const int c = this->look_();
    this->held_ = false;
    return c;
  }
  size_t readBytes(char *dst, size_t n) {
    size_t k = 0;
    for (int c; k < n && (c = this->read()) >= 0; k++)
      dst[k] = (char) c;
    return k;
  }

  bool failed() const { return this->failed_; }

  // The next character after white space, left unread. -1 at the end.
  int peek() {
    int c;
    while ((c = this->look_()) == ' ' || c == '\t' || c == '\r' || c == '\n')
      this->held_ = false;
    return c;
  }

  // Steps into the object or array that comes next. limit is the nesting
  // left, counted as ArduinoJson's NestingLimit counts it, and becomes the
  // limit of the members.
  bool enter(char open, uint8_t &limit) {
    if (this->failed_ || limit == 0 || this->peek() != open)
      return this->fail_();
    this->held_ = false;
    limit--;
    return true;
  }

  // Reads the next member's key into key[n]. A key that doesn't fit, or
  // holds a NUL, reads as "" so it matches none. False after the closing
  // brace and on an error (failed()).
  bool next_key(bool &first, char *key, size_t n) {
    if (!this->step_(first, '}'))
      return false;
    const int c = this->peek();
    key[0] = '\0';
    if (c == '"' || c == '\'') {
      // ArduinoJson reads a quoted key, so its escapes decode as they do in
      // a whole-document read. Through value(), so the firmware carries one
      // copy of ArduinoJson's parser for the walk, not two.
      if (!this->value(this->key_, this->all_.template as<JsonVariantConst>(), 1))
        return false;
      const JsonString k = this->key_.template as<JsonString>();
      if (k.size() < n && strlen(k.c_str()) == k.size())
        memcpy(key, k.c_str(), k.size() + 1);
    } else {
      // ArduinoJson also takes a key with no quotes, made of letters,
      // digits and the characters between '_' and 'z'.
      size_t len = 0;
      for (int k; (k = this->look_()) > 0 && is_key_char_(k); len++) {
        if (len + 1 < n)
          key[len] = (char) k;
        this->held_ = false;
      }
      if (len == 0)
        return this->fail_();
      key[len < n ? len : 0] = '\0';
    }
    if (this->peek() != ':')
      return this->fail_();
    this->held_ = false;
    return true;
  }

  // Moves to the array's next element. False after the closing bracket and
  // on an error.
  bool next_item(bool &first) { return this->step_(first, ']'); }

  // Skips the value that comes next, with limit as for enter().
  // A null filter keeps nothing.
  bool skip(uint8_t limit) { return this->value(this->sink_, JsonVariantConst(), limit); }

  // Deserializes the value that comes next into doc through filter. The
  // walk reads a number, true, false or null itself and leaves doc empty,
  // because ArduinoJson reads one character past a number and the walk
  // would lose it.
  bool value(JsonDocument &doc, JsonVariantConst filter, uint8_t limit) {
    int c = this->peek();
    if (this->failed_)
      return false;
    if (c == '{' || c == '[' || c == '"' || c == '\'') {
      if (deserializeJson(doc, *this, DeserializationOption::Filter(filter), DeserializationOption::NestingLimit(limit)))
        return this->fail_();
      return true;
    }
    doc.clear();
    if (c == 't' || c == 'f' || c == 'n') {
      for (const char *word = c == 't' ? "true" : c == 'f' ? "false" : "null"; *word != '\0'; word++) {
        if (this->look_() != *word)
          return this->fail_();
        this->held_ = false;
      }
      return true;
    }
    // Take the characters a number can have, as ArduinoJson does. A value
    // the filter skips may have none.
    char number[64];
    size_t len = 0;
    for (; (c = this->look_()) > 0 && is_number_char_(c); len++) {
      if (len < sizeof(number))
        number[len] = (char) c;
      this->held_ = false;
    }
    if (!(filter == true))
      return true;
    // A value the filter keeps must be a number ArduinoJson reads, in at
    // most 63 characters.
    if (len == 0 || len >= sizeof(number) || deserializeJson(doc, number, len))
      return this->fail_();
    return true;
  }

 private:
  int look_() {
    if (!this->held_) {
      const int c = next_byte(this->in_, this->at_);
      // ArduinoJson ends a document at a NUL too.
      this->byte_ = c > 0 ? c : -1;
      this->held_ = true;
    }
    return this->byte_;
  }
  bool fail_() {
    this->failed_ = true;
    return false;
  }
  static bool is_number_char_(int c) {
    return (c >= '0' && c <= '9') || c == '+' || c == '-' || c == '.' || c == 'e' || c == 'E';
  }
  static bool is_key_char_(int c) { return (c >= '0' && c <= '9') || (c >= '_' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
  // Moves past the comma before the next member or element, or reads the
  // closing character and returns false.
  bool step_(bool &first, char close) {
    if (this->failed_)
      return false;
    const int c = this->peek();
    if (c == close) {
      this->held_ = false;
      return false;
    }
    if (!first) {
      if (c != ',')
        return this->fail_();
      this->held_ = false;
    }
    first = false;
    return true;
  }

  TInput &in_;
  size_t at_{0};
  int byte_{-1};
  bool held_{false};
  bool failed_{false};
  JsonDocument key_;   // the key next_key() read
  JsonDocument sink_;  // what a skipped value is read into: always empty
  JsonDocument all_;   // true: the filter that keeps everything, for a key
};

// Reads a scoreboard's or a schedule's "events" one at a time, each through
// filter (what one event keeps), and hands it to fn: a college Saturday held
// one game at a time. False when the document doesn't parse, and then fn may
// have had some of its events: the caller drops what it took. listed: whether
// the document had a list of events. limit as ArduinoJson's NestingLimit for
// the whole document.
template<typename TInput, typename F>
bool each_event(TInput &input, JsonVariantConst filter, uint8_t limit, bool *listed, F fn) {
  JsonWalk<TInput> w(input);
  JsonDocument doc(json_allocator());
  char key[8];
  if (!w.enter('{', limit))
    return false;
  for (bool first = true; w.next_key(first, key, sizeof(key));) {
    if (strcmp(key, "events") != 0 || w.peek() != '[') {
      w.skip(limit);
      continue;
    }
    if (listed != nullptr)
      *listed = true;
    uint8_t items = limit;
    w.enter('[', items);
    for (bool f = true; w.next_item(f);)
      if (w.value(doc, filter, items))
        fn(doc.as<JsonObjectConst>());
  }
  return !w.failed();
}

// The fields of one golfer that parse_golf reads.
inline void fill_golf_competitor_filter(JsonObject c) {
  keep(c, {"id", "order", "score"});
  keep(keep_in(c, "athlete"), {"shortName", "displayName"});
  // A team event (the Zurich Classic's pairs) lists teams with the pair's
  // score: "Smalley/Springer".
  keep(keep_in(c, "team"), {"displayName"});
  JsonObject ls = keep_each(c, "linescores");
  keep(ls, {"period", "displayValue"});
  // Only the number of holes counts, so each hole is kept empty.
  keep_each(ls, "linescores");
}

// An event's or its competition's status.
inline void fill_golf_status_filter(JsonObject s) {
  keep(s, {"period"});
  keep(keep_in(s, "type"), {"state", "completed", "detail", "shortDetail"});
}

// The whole document's filter: everything parse_golf reads. The fuzz seeds
// cut the fixtures down with it.
inline void fill_golf_filter(JsonDocument &f) {
  JsonObject ev = keep_each(f.to<JsonObject>(), "events");
  keep(ev, {"id", "name", "date", "endDate"});
  fill_golf_status_filter(keep_in(ev, "status"));
  JsonObject comp = keep_each(ev, "competitions");
  fill_golf_status_filter(keep_in(comp, "status"));
  fill_golf_competitor_filter(keep_each(comp, "competitors"));
}

// One golfer's line for a round, kept until the competition's status says
// which round is current. The status comes after the competitors.
struct GolfLine {
  int period{0};
  uint8_t thru{0};
  char today[6]{};
};
constexpr uint8_t kGolfLines = 8;  // rounds kept per golfer
constexpr uint16_t kGolfRoundMin = 10;  // a playoff has fewer golfers, a cut or a round more

// The rounds a golfer has a line for, and has a score in: bit 1 is round 1.
struct GolfRounds {
  uint16_t has{0}, scored{0};
};

struct GolfPending {
  GolfRow row;
  GolfRounds played;
  uint8_t lines{0};
  GolfLine line[kGolfLines];

  const GolfLine *round(int period) const {
    for (uint8_t i = 0; i < this->lines; i++)
      if (this->line[i].period == period)
        return &this->line[i];
    return nullptr;
  }
};

// One event of a tour's document, read as it streams in.
struct GolfEvent {
  GolfBoard b;
  bool listed{false};    // its first competition lists competitors
  bool round_in{false};  // the competition's own state is "in"
  bool followed{false};  // a followed golfer is in its field
  uint8_t top{0};        // rows kept from the top of the leaderboard
  uint8_t favs{0};       // followed golfers kept past the top
  // Golfers on one score, one after another, share a place: the first one's.
  uint16_t run_first{0}, run_n{0};
  uint16_t lead_n{0};  // golfers on the leader's score
  int run_total{0};
  bool run_weekend{false};  // they have a line for round 3 (a cut golfer doesn't)
  uint16_t played[kGolfLines + 1]{};  // golfers with a line for each round
  uint16_t unplayed3{0};  // golfers with rounds 1 and 2 played and an empty line for round 3
  PsVector<GolfPending> rows;
  // Every golfer's total after each round, for the places after each round:
  // one GolfField (1.4 KB), in PSRAM, made by begin_event().
  PsVector<::espn::golf::GolfField> field;
  // The rounds each golfer of b.all has lines for, for gone_ once the
  // field is read.
  PsVector<GolfRounds> all_played;

  void clear_field() {
    this->listed = false;
    this->followed = false;
    this->b.field = 0;
    this->top = this->favs = 0;
    this->run_first = this->run_n = this->lead_n = this->unplayed3 = 0;
    memset(this->played, 0, sizeof(this->played));
    this->rows.clear();
    if (!this->field.empty())
      this->field[0].clear();
    this->b.all.clear();
    this->b.all_names.clear();
    this->b.all_gone.clear();
    this->all_played.clear();
  }
};

// parse_golf's state between the walk's steps: the filters, the document
// each value is read into, the event being read and the one picked so far.
class GolfRead {
 public:
  GolfRead(const uint32_t *fav_ids, size_t fav_count)
      : doc(json_allocator()), all_(json_allocator()), filters_(json_allocator()), fav_ids_(fav_ids), fav_count_(fav_count) {
    this->all_.set(true);
    fill_golf_status_filter(this->filters_["status"].to<JsonObject>());
    fill_golf_competitor_filter(this->filters_["golfer"].to<JsonObject>());
    // The country and every hole's strokes too (golf_scores.h).
    ::espn::golf::fill_golf_competitor_filter(this->filters_["golfer"].as<JsonObject>());
    // Give back the rest of the document's first block, most of its 4 KB.
    this->filters_.shrinkToFit();
  }

  JsonDocument doc;

  // A second "events" key replaces the first, as it does in ArduinoJson.
  void restart(bool list) {
    this->have_pick_ = false;
    this->seen_ = list;
    this->pick_ = GolfEvent();
  }

  void begin_event() {
    this->cur_ = GolfEvent();
    this->cur_.rows.reserve(kGolfRowsMax);
    this->cur_.field.resize(1);
    if (this->keep_field_) {
      this->cur_.b.all.reserve(kGolfAllMax);
      this->cur_.b.all_names.reserve(kGolfAllMax);
      this->cur_.all_played.reserve(kGolfAllMax);
    }
  }

  // Keep every golfer for the moments (GolfBoard::all), not only the rows.
  void keep_field(bool on) { this->keep_field_ = on; }
  // The whole field the moments look at: The Open's 156 with room over.
  static constexpr size_t kGolfAllMax = 160;

  // The filter for one of the event's own keys. Null for a key the board
  // doesn't use.
  JsonVariantConst event_filter(const char *key) const {
    if (strcmp(key, "id") == 0 || strcmp(key, "name") == 0 || strcmp(key, "date") == 0 ||
        strcmp(key, "endDate") == 0)
      return this->all_.as<JsonVariantConst>();
    if (strcmp(key, "status") == 0)
      return this->status_filter();
    return JsonVariantConst();
  }
  JsonVariantConst status_filter() const { return this->filters_["status"]; }
  JsonVariantConst golfer_filter() const { return this->filters_["golfer"]; }

  void event_value(const char *key, JsonVariantConst v) {
    GolfBoard &b = this->cur_.b;
    if (strcmp(key, "id") == 0) {
      const std::string id = str_or_empty(v);
      char *end = nullptr;
      const unsigned long long n = strtoull(id.c_str(), &end, 10);
      b.event_id = (end == id.c_str() || *end != '\0' || n > 0xFFFFFFFFull) ? 0 : (uint32_t) n;
    } else if (strcmp(key, "name") == 0) {
      snprintf(b.event, sizeof(b.event), "%s", str_or_empty(v).c_str());
    } else if (strcmp(key, "date") == 0) {
      b.start_epoch = parse_iso8601_z(v.as<const char *>());
    } else if (strcmp(key, "endDate") == 0) {
      b.end_epoch = parse_iso8601_z(v.as<const char *>());
    } else {
      const std::string state = str_or_empty(v["type"]["state"]);
      b.state = state == "in" ? GolfState::IN : state == "post" ? GolfState::POST : GolfState::PRE;
    }
  }

  // A new "competitions" key: whatever an earlier one listed is gone.
  void clear_competition() {
    this->cur_.clear_field();
    this->competition_status(JsonVariantConst());
  }
  void clear_field() { this->cur_.clear_field(); }

  // The status of the event's first competition: the round, and whether
  // it is being played right now. The event stays "in" from the first tee
  // time to the last putt. The competition's state is "post" overnight and
  // while play is stopped ("Round 3 - Suspended").
  void competition_status(JsonVariantConst s) {
    GolfBoard &b = this->cur_.b;
    this->cur_.round_in = str_or_empty(s["type"]["state"]) == "in";
    std::string detail = str_or_empty(s["type"]["shortDetail"]);
    if (detail.empty())
      detail = str_or_empty(s["type"]["detail"]);
    snprintf(b.detail, sizeof(b.detail), "%s", detail.c_str());
    b.round = (uint8_t) (s["period"] | 0);
    b.round_done = s["type"]["completed"] | false;
    b.playoff = strncmp(b.detail, "Playoff", 7) == 0;
  }

  // One element of the first competition's competitors, null when it is
  // not an object. Every element counts in the field. The top kGolfTopRows
  // become rows, and followed golfers past them up to kGolfFavRows more.
  void golfer(JsonObjectConst gc) {
    GolfEvent &ev = this->cur_;
    ev.listed = true;
    ev.b.field++;
    GolfPending p;
    GolfRow &r = p.row;
    // Every golfer counts in the places after each round, kept or not.
    ::espn::golf::parse_golf_competitor(gc, r.scores);
    if (!ev.field.empty())
      ev.field[0].add(r.scores);
    r.pos = (uint16_t) (gc["order"] | 0);
    r.id = (uint32_t) atol(str_or_empty(gc["id"]).c_str());
    int total = 0;
    const std::string score = str_or_empty(gc["score"]);
    const bool scored = golf_score(score.c_str(), total);
    this->count_(gc, p.played);
    if (scored) {
      snprintf(r.score, sizeof(r.score), "%s", score.c_str());
      this->place_(total, (p.played.has & (1u << 3)) != 0);
      r.place = ev.run_first;
      r.tied = ev.run_n > 1;
    } else {
      ev.run_n = 0;
    }
    const bool is_fav = this->fav_(r.id);
    ev.followed = ev.followed || is_fav;
    // The top is full at kGolfTopRows rows even when a document repeats an
    // order or has none, so a read keeps kGolfRowsMax rows at most.
    const bool top = r.pos <= kGolfTopRows && ev.top < kGolfTopRows;
    const bool row = top || (is_fav && ev.favs < kGolfFavRows);
    const bool keep = this->keep_field_ && ev.b.all.size() < kGolfAllMax;
    if (!row && !keep)
      return;
    r.favorite = is_fav;
    // The surname, for a narrow panel, is the short name without its initial
    // ("H. Varner III"), or the full name's last word.
    const std::string brief = ascii_fold(str_or_empty(gc["athlete"]["shortName"]));
    const std::string full = ascii_fold(str_or_empty(gc["athlete"]["displayName"]));
    const size_t sp = brief.find(' '), cut = full.rfind(' ');
    snprintf(r.name, sizeof(r.name), "%s", brief.c_str());
    snprintf(r.last, sizeof(r.last), "%s",
             sp != std::string::npos ? brief.c_str() + sp + 1 : full.c_str() + (cut == std::string::npos ? 0 : cut + 1));
    if (keep) {
      ev.b.all.push_back(r.scores);
      GolfBoard::Name n{};
      snprintf(n.last, sizeof(n.last), "%s", r.last);
      ev.b.all_names.push_back(n);
      ev.all_played.push_back(p.played);
    }
    if (!row)
      return;
    // A pair in a team event goes by the pair's name, "Smalley/Springer",
    // and on a single panel by the first name and the second's initial,
    // "Smalley/S". A side of a team match (the Presidents Cup) is no pair.
    if (r.name[0] == '\0' && r.last[0] == '\0') {
      const std::string pair = ascii_fold(str_or_empty(gc["team"]["displayName"]));
      const size_t slash = pair.find('/');
      if (slash != std::string::npos) {
        snprintf(r.name, sizeof(r.name), "%s", pair.c_str());
        snprintf(r.last, sizeof(r.last), "%s", pair.substr(0, slash + 2).c_str());
      }
    }
    // Neither a golfer nor a pair (a team match, a team game's document read
    // by mistake): it counts in the field but is never a row.
    if (r.name[0] == '\0' && r.last[0] == '\0')
      return;
    // Each round's score to par and how many holes of it the document
    // shows. The PGA Tour's document lists the holes, the LPGA's and the DP
    // World Tour's don't, so their rows have no thru. A later line for the
    // same round wins, as does a later score that reads as one.
    for (JsonObjectConst gl : gc["linescores"].as<JsonArrayConst>()) {
      const int period = gl["period"] | 0;
      GolfLine *line = const_cast<GolfLine *>(p.round(period));
      if (line == nullptr) {
        if (p.lines >= kGolfLines)
          continue;
        line = &p.line[p.lines++];
        line->period = period;
      }
      const std::string dv = str_or_empty(gl["displayValue"]);
      int round_score = 0;
      if (golf_score(dv.c_str(), round_score))
        snprintf(line->today, sizeof(line->today), "%s", dv.c_str());
      const size_t holes = gl["linescores"].as<JsonArrayConst>().size();
      line->thru = (uint8_t) (holes > 18 ? 18 : holes);
    }
    if (top)
      ev.top++;
    else
      ev.favs++;
    ev.rows.push_back(p);
  }

  // The event to show: one in progress wins, then the first over, then the
  // first with a field. An event with no field yet is kept only until one
  // has: it says when the tour plays next. Of two in the same state, as in
  // a week with two tournaments, one with a followed golfer wins.
  void end_event() {
    const uint8_t rank = this->rank_(this->cur_);
    if (this->have_pick_ && rank <= this->rank_(this->pick_))
      return;
    this->pick_ = std::move(this->cur_);
    this->have_pick_ = true;
  }

  // The picked event's board, with each row's line for the current round.
  // A tour between events reads well with no rows. False when the document
  // has no list of events at all.
  bool finish(League league, GolfBoard &out) {
    if (!this->seen_)
      return false;
    GolfEvent &ev = this->pick_;
    GolfBoard &b = ev.b;
    b.league = league;
    b.valid = true;
    b.round_live = b.state == GolfState::IN && ev.round_in;
    b.lead_n = b.state == GolfState::POST && ev.lead_n > 1 ? 1 : ev.lead_n;  // a playoff has one winner
    b.rows.clear();
    b.rows.reserve(ev.rows.size());
    // The read handed over the whole field: places after each round count.
    if (!ev.field.empty())
      ev.field[0].finish();
    for (const GolfPending &p : ev.rows) {
      GolfRow r = p.row;
      // Only rounds the competition is past: the LPGA and the DP World Tour
      // send a round being played with its to-par and no holes, which would
      // count as done.
      for (int k = 0; k < 3 && !ev.field.empty(); k++) {
        if (k + 1 >= (int) b.round && b.state != GolfState::POST)
          break;
        const uint16_t at = ev.field[0].place_after(r.scores, k + 1).place;
        r.after[k] = (uint8_t) (at > 255 ? 255 : at);
      }
      const GolfLine *line = p.round(b.round);
      if (line != nullptr) {
        memcpy(r.today, line->today, sizeof(r.today));
        r.thru = line->thru;
      }
      r.gone = this->gone_(ev, p.played);
      r.in_playoff = this->in_playoff_(ev, r, line != nullptr);
      // A playoff leaves its golfers on one score: the winner is listed
      // first, and the rest share second.
      if (b.state == GolfState::POST && r.place == 1 && ev.lead_n > 1) {
        const bool won = b.rows.empty();
        r.place = won ? 1 : 2;
        r.tied = !won && ev.lead_n > 2;
      }
      b.rows.push_back(r);
    }
    // The same for the whole field, so a moment's place leaves out who the
    // board does: in round 3 a missed cut still has a 36-hole total.
    b.all_gone.clear();
    if (!ev.rows.empty() && ev.all_played.size() == b.all.size()) {
      b.all_gone.reserve(b.all.size());
      for (const GolfRounds &g : ev.all_played)
        b.all_gone.push_back(this->gone_(ev, g) != GolfGone::NO ? 1 : 0);
    }
    out = std::move(b);
    return true;
  }

 private:
  bool fav_(uint32_t id) const {
    for (size_t i = 0; i < this->fav_count_; i++)
      if (this->fav_ids_[i] == id)
        return true;
    return false;
  }

  static uint8_t rank_(const GolfEvent &ev) {
    const uint8_t state = !ev.listed ? 0 : ev.b.state == GolfState::IN ? 3 : ev.b.state == GolfState::POST ? 2 : 1;
    return (uint8_t) (state * 2 + (ev.listed && ev.followed ? 1 : 0));
  }

  // The rounds this golfer has lines for, counted over the field.
  void count_(JsonObjectConst gc, GolfRounds &g) {
    GolfEvent &ev = this->cur_;
    for (JsonObjectConst gl : gc["linescores"].as<JsonArrayConst>()) {
      const int k = gl["period"] | 0;
      if (k < 1 || k > kGolfLines)
        continue;
      int n = 0;
      if (golf_score(gl["displayValue"] | "", n))
        g.scored |= (uint16_t) (1u << k);
      if (!(g.has & (1u << k)))
        ev.played[k]++;
      g.has |= (uint16_t) (1u << k);
    }
    if ((g.scored & 0b1110) == 0b0110 && (g.has & (1u << 3)))
      ev.unplayed3++;
  }

  // The golfer just counted has this total: the run they join or start.
  void place_(int total, bool weekend) {
    GolfEvent &ev = this->cur_;
    if (ev.run_n > 0 && total == ev.run_total && weekend == ev.run_weekend) {
      ev.run_n++;
      for (GolfPending &p : ev.rows)
        p.row.tied = p.row.tied || p.row.place == ev.run_first;
    } else {
      ev.run_first = ev.b.field;
      ev.run_n = 1;
      ev.run_total = total;
      ev.run_weekend = weekend;
    }
    if (ev.run_first == 1)
      ev.lead_n = ev.run_n;
  }

  // Whether a golfer is still in the tournament, against the leader's
  // rounds: ESPN marks neither a missed cut nor a withdrawal. A golfer who
  // missed the cut has no line for round 3 (the PGA Tour, the LPGA) or, like
  // dozens of others, an empty one (the DP World Tour). One who withdrew has
  // a round with no score that the leader played. A round few golfers have
  // a line for is a playoff, whatever its number.
  static GolfGone gone_(const GolfEvent &ev, const GolfRounds &mine) {
    const GolfBoard &b = ev.b;
    const GolfRounds &lead = ev.rows[0].played;
    for (int k = 1; k <= kGolfLines && k <= (int) b.round; k++) {
      const uint16_t bit = (uint16_t) (1u << k);
      if (ev.played[k] < kGolfRoundMin || !(lead.has & bit) || (mine.scored & bit))
        continue;
      if (!(mine.has & bit) && k >= 3)
        return GolfGone::CUT;
      if ((lead.scored & bit) && (k < (int) b.round || b.state == GolfState::POST))
        return k == 3 && ev.unplayed3 >= kGolfRoundMin ? GolfGone::CUT : GolfGone::LEFT;
    }
    return GolfGone::NO;
  }

  // Whether a golfer is in the playoff being played. ESPN gives only them a
  // line for its round. Without those lines, or with the last full round still
  // the current one, it's the golfers tied for first.
  static bool in_playoff_(const GolfEvent &ev, const GolfRow &r, bool has_line) {
    const GolfBoard &b = ev.b;
    if (!b.playoff || !b.round_live)
      return false;
    const uint16_t lines = b.round <= kGolfLines ? ev.played[b.round] : 0;
    if (lines > 0 && lines < kGolfRoundMin)
      return has_line;
    return r.place == 1 && r.tied;
  }

  JsonDocument all_;      // the filter that keeps everything
  JsonDocument filters_;  // the status filter and the golfer filter
  const uint32_t *fav_ids_;
  size_t fav_count_;
  GolfEvent cur_, pick_;
  bool have_pick_{false};
  bool keep_field_{false};  // keep_field(): every golfer into GolfBoard::all
  bool seen_{false};  // the document has a list of events
};

// The first competition of an event: its status, and its competitors one
// at a time. A later competition is read the same way and dropped, so a bad
// value in it fails the read as it does for ArduinoJson. limit is the nesting
// left at the competitions array.
template<typename TInput> void golf_competitions(JsonWalk<TInput> &w, GolfRead &g, uint8_t limit) {
  g.clear_competition();
  if (w.peek() != '[') {
    w.skip(limit);
    return;
  }
  w.enter('[', limit);
  char key[16];
  for (bool first = true, zero = true; w.next_item(first); zero = false) {
    uint8_t comp = limit;
    if (w.peek() != '{') {
      w.skip(limit);
      continue;
    }
    w.enter('{', comp);
    for (bool kf = true; w.next_key(kf, key, sizeof(key));) {
      if (strcmp(key, "status") == 0) {
        if (w.value(g.doc, g.status_filter(), comp) && zero)
          g.competition_status(g.doc.as<JsonVariantConst>());
      } else if (strcmp(key, "competitors") != 0) {
        w.skip(comp);
      } else {
        if (zero)
          g.clear_field();
        uint8_t list = comp;
        if (w.peek() != '[') {
          w.skip(comp);
          continue;
        }
        w.enter('[', list);
        for (bool cf = true; w.next_item(cf);)
          if (w.value(g.doc, g.golfer_filter(), list) && zero)
            g.golfer(g.doc.as<JsonObjectConst>());
      }
    }
  }
}

}  // namespace detail

// Parses a tour's scoreboard document (golf.h): the event being played, else
// the one over, else the next one, its state and round, and the leaderboard
// rows the panel keeps.
// Those are the top kGolfTopRows, plus the followed golfers (fav_ids, this
// tour's athlete ids) wherever they stand, up to kGolfFavRows more.
// Competitors arrive in leaderboard order. The document is 90-600 KB, most
// of it statistics and hole-by-hole linescores for the whole field, so it
// is walked as it streams in and each golfer is deserialized on their own.
// A read holds one golfer's document at a time, a few KB.
// With keep_field, every golfer of the event also goes into out.all, with
// a surname each in out.all_names, for the golf moments.
template<typename TInput>
bool parse_golf(TInput &input, League league, const uint32_t *fav_ids, size_t fav_count, GolfBoard &out,
                bool keep_field = false) {
  detail::JsonWalk<TInput> w(input);
  detail::GolfRead g(fav_ids, fav_count);
  g.keep_field(keep_field);
  char key[16];
  // ArduinoJson's NestingLimit as the whole-document read had it.
  uint8_t root = 20;
  if (!w.enter('{', root))
    return false;
  for (bool rf = true; w.next_key(rf, key, sizeof(key));) {
    if (strcmp(key, "events") != 0) {
      w.skip(root);
      continue;
    }
    g.restart(w.peek() == '[');
    if (w.peek() != '[') {
      w.skip(root);
      continue;
    }
    uint8_t events = root;
    w.enter('[', events);
    for (bool ef = true; w.next_item(ef);) {
      uint8_t ev = events;
      if (w.peek() != '{') {
        w.skip(events);
        continue;
      }
      w.enter('{', ev);
      g.begin_event();
      for (bool kf = true; w.next_key(kf, key, sizeof(key));) {
        if (strcmp(key, "competitions") == 0) {
          detail::golf_competitions(w, g, ev);
          continue;
        }
        JsonVariantConst filter = g.event_filter(key);
        if (filter.isNull())
          w.skip(ev);
        else if (w.value(g.doc, filter, ev))
          g.event_value(key, g.doc.as<JsonVariantConst>());
      }
      g.end_event();
    }
  }
  if (w.failed())
    return false;
  return g.finish(league, out);
}

// Games that have not started yet, in the order ESPN lists them (by date).
// False, with out left as it was, when the document does not parse or has no
// list of games (an error in its place).
template<typename TInput>
bool parse_upcoming(TInput &input, uint32_t our_team_id, size_t max, std::vector<Upcoming> &out) {
  JsonDocument filter(detail::json_allocator());
  detail::fill_upcoming_filter(filter);
  JsonDocument doc(detail::json_allocator());
  DeserializationError err = deserializeJson(doc, input, DeserializationOption::Filter(filter),
                                              DeserializationOption::NestingLimit(40));
  if (err || !doc["events"].is<JsonArrayConst>())
    return false;
  out.clear();
  for (JsonObjectConst ev : doc["events"].as<JsonArrayConst>()) {
    if (out.size() >= max)
      break;
    JsonObjectConst comp = ev["competitions"][0];
    if (detail::str_or_empty(comp["status"]["type"]["state"]) != "pre")
      continue;
    Upcoming u;
    u.event_id = detail::str_or_empty(ev["id"]);
    u.kickoff_epoch = parse_iso8601_z(ev["date"].as<const char *>());
    u.time_tbd = detail::time_tbd(comp);
    u.neutral = comp["neutralSite"] | false;
    for (JsonObjectConst c : comp["competitors"].as<JsonArrayConst>()) {
      uint32_t id = (uint32_t) atol(detail::str_or_empty(c["team"]["id"]).c_str());
      bool home = detail::str_or_empty(c["homeAway"]) == "home";
      if (id == our_team_id) {
        u.home = home;
      } else {
        u.opp_id = id;
        u.opp_abbr = detail::str_or_empty(c["team"]["abbreviation"]);
        detail::short_code(u.opp_abbr);
        u.opp_name = detail::str_or_empty(c["team"]["shortDisplayName"]);
      }
    }
    JsonVariantConst tv = comp["broadcasts"][0]["media"]["shortName"];
    u.tv = detail::str_or_empty(tv);
    if (!u.event_id.empty() && u.opp_id != 0)
      out.push_back(u);
  }
  return true;
}

// The season read (season.h): parse_upcoming's fields, and what a final
// needs for the recap.
namespace detail {
inline void fill_season_filter(JsonDocument &f) {
  JsonObject root = f.to<JsonObject>();
  keep(keep_in(root, "requestedSeason"), {"year", "type"});
  keep(keep_in(root, "season"), {"year"});
  JsonObject ev = keep_each(root, "events");
  keep(ev, {"date"});
  keep(keep_in(ev, "seasonType"), {"type", "name"});
  JsonObject comp = keep_each(ev, "competitions");
  keep(comp, {"timeValid", "neutralSite"});
  JsonObject st = keep_in(comp, "status");
  keep(st, {"period"});
  keep(keep_in(st, "type"), {"state", "completed"});
  keep(keep_each(comp, "notes"), {"headline"});
  JsonObject c = keep_each(comp, "competitors");
  keep(c, {"homeAway", "winner"});
  keep(keep_in(c, "team"), {"id", "abbreviation"});
#if SOCCER_TWO_LEGS()
  keep(keep_in(comp, "leg"), {"value"});
  keep(keep_in(c, "score"), {"aggregateScore", "shootoutScore"});
#endif
  keep(keep_in(keep_each(comp, "broadcasts"), "media"), {"shortName"});
}

#if SOCCER_TWO_LEGS()
// A season schedule names soccer's rounds in the season type: "Round of 16",
// "Promotion Semifinals", "Clausura - Quarterfinals", "Apertura - 7th Place
// vs 8th Place", "Apertura - 8th Seed Game".
inline bool soccer_knockout(const std::string &type_name) {
  for (const char *word : {"inal", "Round of ", " Place", "Seed Game", "Playoff"})
    if (type_name.find(word) != std::string::npos)
      return true;
  return false;
}

// That round for the recap card. Liga MX's games for the last two places
// are its Play-In.
inline std::string soccer_round(const std::string &type_name) {
  if (type_name.find(" Place") != std::string::npos || type_name.find("Seed Game") != std::string::npos)
    return type_name.substr(0, type_name.find(' ')) + " Play-In";
  return season_round("", type_name);
}

// Whether we came through a second leg, by the rules sport_soccer.cpp has:
// ESPN's winner here is this game's alone. seed: a level tie goes to the
// side at home, as in Liga MX.
inline bool season_tie_won(JsonObjectConst us, JsonObjectConst them, bool seed) {
  for (const char *goals : {"aggregateScore", "shootoutScore"}) {
    const float ours = us["score"][goals] | -1.0f, theirs = them["score"][goals] | -1.0f;
    if (ours != theirs)
      return ours > theirs;
  }
  return seed ? str_or_empty(us["homeAway"]) == "home" : us["winner"] | false;
}
#endif
}  // namespace detail

// A team's season schedule into out: the games not started (soonest first,
// up to kSeasonGames), the regular season's finals counted (and the losses
// past a third period, for hockey's record), and the last
// playoff game's round and result. A playoff game is season type 3, or a
// soccer type named for the playoffs; preseason (type 1) doesn't count.
// Volleyball's NCAA tournament counts in the record and is never the playoff
// game: days after a team's last match ESPN's schedule can still end at the
// win before it (2026's second round), so its last result can't be trusted.
// False when the document doesn't parse.
template<typename TInput> bool parse_season(TInput &input, uint32_t our_team_id, SeasonRead &out) {
  JsonDocument filter(detail::json_allocator());
  detail::fill_season_filter(filter);
  JsonDocument doc(detail::json_allocator());
  DeserializationError err = deserializeJson(doc, input, DeserializationOption::Filter(filter),
                                              DeserializationOption::NestingLimit(40));
  if (err || !doc["events"].is<JsonArrayConst>())
    return false;
  out = SeasonRead{};
  out.year = (uint16_t) (doc["requestedSeason"]["year"] | (doc["season"]["year"] | 0));
  out.type = (uint8_t) (doc["requestedSeason"]["type"] | 0);
  int64_t last_post = 0;
#if SOCCER_TWO_LEGS()
  bool clausura = false;
#endif
  for (JsonObjectConst ev : doc["events"].as<JsonArrayConst>()) {
    JsonObjectConst comp = ev["competitions"][0];
    const std::string state = detail::str_or_empty(comp["status"]["type"]["state"]);
    const int64_t at = parse_iso8601_z(ev["date"].as<const char *>());
    JsonObjectConst us, them;
    for (JsonObjectConst c : comp["competitors"].as<JsonArrayConst>()) {
      if ((uint32_t) atol(detail::str_or_empty(c["team"]["id"]).c_str()) == our_team_id)
        us = c;
      else
        them = c;
    }
    if (us.isNull() || them.isNull())
      continue;
    if (state == "pre") {
      SeasonGame g;
      g.kickoff_epoch = at;
      g.time_tbd = detail::time_tbd(comp);
      g.home = detail::str_or_empty(us["homeAway"]) == "home";
      g.neutral = comp["neutralSite"] | false;
      g.opp = detail::str_or_empty(them["team"]["abbreviation"]);
      detail::short_code(g.opp);
      g.tv = detail::str_or_empty(comp["broadcasts"][0]["media"]["shortName"]);
      // Short strings stay inline in the PSRAM entry; a network this long
      // never fits on the card's line anyway.
      if (g.tv.size() > 15)
        g.tv.clear();
      if (g.opp.size() > 15)
        g.opp.resize(15);
      if (at > 0 && !g.opp.empty())
        out.next.push_back(std::move(g));
      continue;
    }
    if (state != "post" || !(comp["status"]["type"]["completed"] | false))
      continue;  // postponed or canceled
    const int type = ev["seasonType"]["type"] | 0;
    const std::string type_name = detail::str_or_empty(ev["seasonType"]["name"]);
    const bool won = us["winner"] | false, lost = them["winner"] | false;
#if LEAGUE_WCHK()
    // A game ESPN closed without a score: "Final", 0-0 at period 0, no
    // winner (a dozen in women's college hockey's 2025-26). Not a tie.
    if (!won && !lost && comp["status"]["period"].is<int>() && comp["status"]["period"].as<int>() == 0)
      continue;
#endif
#if SOCCER_TWO_LEGS()
    // Liga MX plays two championships a season, the Apertura and then the
    // Clausura: the recap is the newer one's alone.
    const bool second = type_name.find("Clausura") != std::string::npos;
    const bool halves = second || type_name.find("Apertura") != std::string::npos;
    if (halves && clausura && !second)
      continue;
    if (second && !clausura) {
      clausura = true;
      last_post = 0;
      out.wins = out.losses = out.ties = 0;
      out.post = out.post_won = false;
      out.round[0] = '\0';
      out.year++;  // ESPN's year is the one the season began in
    }
    const bool knockout = type != 3 && detail::soccer_knockout(type_name);
    const bool playoff = type == 3 || knockout;
#else
    const bool playoff = type == 3 || type_name.find("Playoff") != std::string::npos;
#endif
    const std::string headline = playoff ? detail::str_or_empty(comp["notes"][0]["headline"]) : std::string();
    if (playoff && !volleyball_tourney(headline)) {
      // Soccer lists its results newest first: the latest by date.
      if (at >= last_post) {
        last_post = at;
        out.post = true;
        out.post_won = won;
        out.set_round(season_round(headline, type_name));
#if SOCCER_TWO_LEGS()
        if ((comp["leg"]["value"] | 0) == 2)
          out.post_won = detail::season_tie_won(us, them, halves);
        // A soccer headline is the leg, "2nd Leg - Toluca win 4-2 on aggregate".
        if (knockout)
          out.set_round(detail::soccer_round(type_name));
#endif
      }
    } else if (type != 1) {
      uint8_t &n = won ? out.wins : lost ? out.losses : out.ties;
      if (n < 255) {
        n++;
        if (lost && (comp["status"]["period"] | 0) > 3)
          out.late_losses++;
#if LEAGUE_PWHL()
        if (won && (comp["status"]["period"] | 0) > 3)
          out.late_wins++;
#endif
      }
    }
  }
  // Soonest first, in place: an insertion sort is plenty for a season.
  for (size_t i = 1; i < out.next.size(); i++)
    for (size_t k = i; k > 0 && out.next[k].kickoff_epoch < out.next[k - 1].kickoff_epoch; k--)
      std::swap(out.next[k], out.next[k - 1]);
  if (out.next.size() > kSeasonGames)
    out.next.resize(kSeasonGames);
  return true;
}

namespace detail {
// The better AP rank of a game's two sides, 99 when neither is ranked.
inline uint8_t best_rank(JsonObjectConst comp) {
  int rank = 99;
  for (JsonObjectConst c : comp["competitors"].as<JsonArrayConst>()) {
    int r = c["curatedRank"]["current"] | 99;
    if (r >= 1 && r < rank)
      rank = r;
  }
  return (uint8_t) rank;
}
}  // namespace detail

// Lists the in-progress games in a scoreboard document. With next_kickoff,
// also reports the earliest kickoff among the games not started yet, or 0
// when there is none. A game whose time is still TBD is listed at midnight
// Eastern with timeValid false, and does not count. With finals, also lists
// the games that were played to the end (not postponed or canceled). With
// pending, also lists the games next_kickoff counts (a postponed or
// canceled game is "post", not "pre"): the kPendingKeep best by
// pending_before(), in that order. Finals and pending come with no league
// set: the caller knows which league it asked for. With watch (team ids) and
// watch_kickoff, also reports the earliest kickoff not started yet of a game
// one of those teams plays, 0 when there is none (Favorites take over).
// With tourney (a tournament row, tourney.h), only that tournament's games
// count (tourney_keeps): a game outside it is no live game, final, game to
// come or next kickoff, unless a watched team plays in it, which is still a
// live game and a kickoff to watch. Finals and games to come carry their
// round, and title_final gets the latest kickoff of a title game that is
// final (tourney_title), left as it was when there is none.
// With watched_only, a game counts for anything only when a watched team
// plays in it: a league a playlist reads for its teams' games alone. now is
// the clock, as in parse_strip_day.
// False when the document does not parse or has no list of games.
template<typename TInput, typename TOut>
bool parse_live_games(TInput &input, TOut &out, int64_t *next_kickoff = nullptr,
                      FinalList *finals = nullptr, PendingList *pending = nullptr,
                      const std::vector<uint32_t> *watch = nullptr, int64_t *watch_kickoff = nullptr,
                      uint8_t tourney = 0, int64_t *title_final = nullptr, bool watched_only = false
#if LEAGUE_PWHL()
                      , int64_t now = 0
#endif
) {
  JsonDocument filter(detail::json_allocator());
  detail::fill_scan_filter(filter, finals != nullptr, pending != nullptr, tourney != 0);
#if LEAGUE_CBASE() || LEAGUE_CSOFT()
  if (tourney == kDiamondNames)
    filter["events"][0]["competitions"][0]["competitors"][0]["team"]["location"] = true;
#endif
  // Taken only when the whole document parses.
  const size_t live_before = out.size(), finals_before = finals != nullptr ? finals->size() : 0;
  int64_t next = 0, watched_at = 0, title = title_final != nullptr ? *title_final : 0;
  // Kept apart from *pending until the end, so the cap counts this document only.
  PendingList later;
  bool listed = false;
  const bool ok = detail::each_event(input, filter["events"][0], 40, &listed, [&](JsonObjectConst ev) {
    std::string state = detail::str_or_empty(ev["status"]["type"]["state"]);
#if LEAGUE_PWHL()
    if (state == "post" && detail::pwhl_level_final(ev, now))
      state = "in";
#endif
    bool tbd = detail::time_tbd(ev["competitions"][0]);
    bool counts = true;
    char round[kTourneyRoundMax + 1] = "";
    if (tourney != 0) {
      std::string head = detail::str_or_empty(ev["competitions"][0]["notes"][0]["headline"]);
      counts = tourney_keeps(tourney, ev["season"]["type"] | 0, head);
      if (counts) {
#if LEAGUE_CBASE() || LEAGUE_CSOFT()
        if (tourney == kDiamondNames)
          snprintf(round, sizeof(round), "%s", diamond_round(head).c_str());
        else
#endif
        snprintf(round, sizeof(round), "%s", tourney_round(head).c_str());
        if (title_final != nullptr && state == "post" && (ev["status"]["type"]["completed"] | false) &&
            tourney_title(tourney, head)) {
          int64_t k = parse_iso8601_z(ev["date"].as<const char *>());
          if (k > title)
            title = k;
        }
      }
    }
    // A watched team plays in it: a game outside the tournament still counts
    // as live, and its kickoff as one to watch.
    bool watched = false;
    if ((!counts || watched_only) && watch != nullptr)
      for (JsonObjectConst c : ev["competitions"][0]["competitors"].as<JsonArrayConst>()) {
        uint32_t id = (uint32_t) atol(detail::str_or_empty(c["id"]).c_str());
        watched = watched || (id != 0 && std::find(watch->begin(), watch->end(), id) != watch->end());
      }
    if (!watched && (!counts || watched_only))
      return;
    uint32_t away = 0;
    if (finals != nullptr || pending != nullptr)
      for (JsonObjectConst c : ev["competitions"][0]["competitors"].as<JsonArrayConst>())
        if (detail::str_or_empty(c["homeAway"]) != "home")
          away = (uint32_t) atol(detail::str_or_empty(c["id"]).c_str());
    if (state == "pre" && !tbd) {
      int64_t k = parse_iso8601_z(ev["date"].as<const char *>());
      if (k > 0 && counts && (next == 0 || k < next))
        next = k;
      if (k > 0 && watch != nullptr && watch_kickoff != nullptr && (watched_at == 0 || k < watched_at))
        for (JsonObjectConst c : ev["competitions"][0]["competitors"].as<JsonArrayConst>()) {
          uint32_t id = (uint32_t) atol(detail::str_or_empty(c["id"]).c_str());
          if (id != 0 && std::find(watch->begin(), watch->end(), id) != watch->end()) {
            watched_at = k;
            break;
          }
        }
      GameSnapshot g;
      if (k > 0 && counts && pending != nullptr && away != 0 && detail::snapshot_from_event(ev, away, g)) {
        Pending p;
        memcpy(p.round, round, sizeof(p.round));
        p.rank = detail::best_rank(ev["competitions"][0]);
        p.kickoff_epoch = k;
        p.event_id = std::move(g.event_id);
        p.away_id = g.team_id;
        p.home_id = g.opp_id;
        p.away_rank = g.team_rank;
        p.home_rank = g.opp_rank;
        p.neutral = g.neutral_site;
        p.away_abbr = std::move(g.team_abbr);
        p.home_abbr = std::move(g.opp_abbr);
        p.away_color = std::move(g.team_color);
        p.home_color = std::move(g.opp_color);
        p.away_record = std::move(g.team_record);
        p.home_record = std::move(g.opp_record);
        p.tv = std::move(g.tv);
        // Sorted as it goes and never more than kPendingKeep: a college
        // Saturday has sixty games to come.
        auto at = std::upper_bound(later.begin(), later.end(), p, pending_before);
        if (later.size() < kPendingKeep || at != later.end()) {
          later.insert(at, std::move(p));
          if (later.size() > kPendingKeep)
            later.pop_back();
        }
      }
    }
    if (state == "post" && finals != nullptr && (ev["status"]["type"]["completed"] | false)) {
      GameSnapshot g;
      if (counts && away != 0 && detail::snapshot_from_event(ev, away, g)) {
        Final fin;
        memcpy(fin.round, round, sizeof(fin.round));
        fin.rank = detail::best_rank(ev["competitions"][0]);
        fin.kickoff_epoch = g.kickoff_epoch;
        fin.detail = g.short_detail;
        fin.away_id = g.team_id;
        fin.home_id = g.opp_id;
        fin.away_rank = g.team_rank;
        fin.home_rank = g.opp_rank;
        fin.away_score = g.team_score;
        fin.home_score = g.opp_score;
        for (JsonObjectConst c : ev["competitions"][0]["competitors"].as<JsonArrayConst>())
          (detail::str_or_empty(c["homeAway"]) == "home" ? fin.home_shootout : fin.away_shootout) =
              c["shootoutScore"] | (int8_t) -1;
        fin.away_abbr = g.team_abbr;
        fin.home_abbr = g.opp_abbr;
        fin.away_color = g.team_color;
        fin.home_color = g.opp_color;
        fin.away_record = g.team_record;
        fin.home_record = g.opp_record;
        finals->push_back(std::move(fin));
      }
      return;
    }
    if (state != "in")
      return;
    LiveGame g;
    g.event_id = detail::str_or_empty(ev["id"]);
    g.period = (uint8_t) detail::game_period(ev["status"]["period"]);
    float clock = ev["status"]["clock"] | -1.0f;
    g.clock_s = clock >= 0 && clock <= 100000 ? (int32_t) clock : -1;  // NaN fails both
    for (JsonObjectConst c : ev["competitions"][0]["competitors"].as<JsonArrayConst>()) {
      bool home = detail::str_or_empty(c["homeAway"]) == "home";
      std::string abbr = detail::str_or_empty(c["team"]["abbreviation"]);
      detail::short_code(abbr);
      int16_t pts = (int16_t) detail::score_value(c["score"]);
      int r = c["curatedRank"]["current"] | 99;
      uint8_t rank = (uint8_t) (r >= 1 && r <= 25 ? r : 99);
      if (home) {
        g.home_abbr = abbr;
        g.home_id = (uint32_t) atol(detail::str_or_empty(c["id"]).c_str());
        g.group = (uint32_t) atol(detail::str_or_empty(c["team"]["conferenceId"]).c_str());
        g.home_score = pts;
        g.home_rank = rank;
      } else {
        g.away_abbr = abbr;
        g.away_id = (uint32_t) atol(detail::str_or_empty(c["id"]).c_str());
        g.away_score = pts;
        g.away_rank = rank;
      }
    }
    if (!g.event_id.empty() && g.away_id != 0)
      out.push_back(g);
  });
  if (!ok || !listed) {
    out.resize(live_before);
    if (finals != nullptr)
      finals->resize(finals_before);
    return false;
  }
  if (next_kickoff != nullptr)
    *next_kickoff = next;
  if (watch_kickoff != nullptr)
    *watch_kickoff = watched_at;
  if (title_final != nullptr)
    *title_final = title;
  if (pending != nullptr)
    for (auto &p : later)
      pending->push_back(std::move(p));
  return true;
}

// The first game in a day's scoreboard with our team that is not over yet
// (game 2 of a doubleheader after game 1's final). skip_event is a game the
// panel already saw finish, which the scoreboard may still list as live.
// Returns 1 and fills event_id, kickoff_epoch and time_tbd, 0 when the team
// does not play that day, -1 when the document does not parse or has no list
// of games (an error in its place).
template<typename TInput>
int parse_team_game(TInput &input, uint32_t our_team_id, const std::string &skip_event, Schedule &out) {
  JsonDocument filter(detail::json_allocator());
  detail::fill_team_game_filter(filter);
  JsonDocument doc(detail::json_allocator());
  DeserializationError err = deserializeJson(doc, input, DeserializationOption::Filter(filter),
                                              DeserializationOption::NestingLimit(40));
  if (err || !doc["events"].is<JsonArrayConst>())
    return -1;
  for (JsonObjectConst ev : doc["events"].as<JsonArrayConst>()) {
    if (detail::str_or_empty(ev["status"]["type"]["state"]) == "post")
      continue;
    if (!skip_event.empty() && detail::str_or_empty(ev["id"]) == skip_event)
      continue;
    for (JsonObjectConst c : ev["competitions"][0]["competitors"].as<JsonArrayConst>()) {
      if ((uint32_t) atol(detail::str_or_empty(c["id"]).c_str()) != our_team_id)
        continue;
      out.event_id = detail::str_or_empty(ev["id"]);
      out.kickoff_epoch = parse_iso8601_z(ev["date"].as<const char *>());
      out.time_tbd = detail::time_tbd(ev["competitions"][0]);
      return out.event_id.empty() ? 0 : 1;
    }
  }
  return 0;
}

// Parses a single-event document (event_url): the root object is the event.
// ESPN serves it with the same fields as the event's entry in the day's
// scoreboard, at a tenth of the size or less. Returns false on a JSON error,
// when our team is not in it, or when event_id is given and the document is
// some other game. parsed, when given, says whether the JSON read through
// whole: false for a reply cut short or broken, true when the document was
// rejected for what it holds.
template<typename TInput>
bool parse_event(TInput &input, Sport sport, uint32_t our_team_id, GameSnapshot &out,
                 const std::string &event_id = "", bool *parsed = nullptr) {
  if (parsed != nullptr)
    *parsed = false;
  JsonDocument filter(detail::json_allocator());
  detail::fill_event_filter(filter.to<JsonObject>());
  if (sport != Sport::SOCCER && sport != Sport::VOLLEYBALL && !is_lacrosse(sport))
    detail::fill_leaders_filter(filter.as<JsonObject>());
  if (sport == Sport::BASEBALL)
    detail::fill_baseball_filter(filter.as<JsonObject>());
  if (sport == Sport::SOCCER)
    detail::fill_soccer_filter(filter.as<JsonObject>());
  if (sport == Sport::BASKETBALL)
    detail::fill_basketball_filter(filter.as<JsonObject>());
  if (sport == Sport::HOCKEY)
    detail::fill_hockey_filter(filter.as<JsonObject>());
#if LEAGUE_PLL()
  if (sport == Sport::LACROSSE)
    filter["uid"] = true;
#endif
  if (sport == Sport::FOOTBALL || sport == Sport::BASEBALL || sport == Sport::SOCCER)
    detail::fill_venue_place_filter(filter.as<JsonObject>());
#if LEAGUE_UFL()
  if (sport == Sport::FOOTBALL)
    filter["uid"] = true;
#endif
  JsonDocument doc(detail::json_allocator());
  DeserializationError err = deserializeJson(doc, input, DeserializationOption::Filter(filter),
                                              DeserializationOption::NestingLimit(40));
  if (err)
    return false;
  if (parsed != nullptr)
    *parsed = true;
  if (!event_id.empty() && detail::str_or_empty(doc["id"]) != event_id)
    return false;
  GameSnapshot s;
  if (!detail::snapshot_from_event(doc.as<JsonObjectConst>(), our_team_id, s))
    return false;
  s.sport = sport;
  detail::leaders_from_event(doc.as<JsonObjectConst>(), s);
  if (sport == Sport::BASEBALL)
    detail::baseball_from_event(doc.as<JsonObjectConst>(), s);
  if (sport == Sport::SOCCER)
    detail::soccer_from_event(doc.as<JsonObjectConst>(), s);
  if (sport == Sport::BASKETBALL)
    detail::basketball_from_event(doc.as<JsonObjectConst>(), s);
  if (sport == Sport::HOCKEY)
    detail::hockey_from_event(doc.as<JsonObjectConst>(), s);
#if LEAGUE_PLL()
  // ESPN's uid names the league: "s:500~l:20813~e:..."
  if (sport == Sport::LACROSSE)
    s.two_point_goals = strstr(doc["uid"] | "", "~l:20813~") != nullptr;
#endif
#if LEAGUE_UFL()
  if (sport == Sport::FOOTBALL)
    detail::football_from_event(doc.as<JsonObjectConst>(), s);
#endif
  // A copy, not a move: the panel reads every poll into the same game, whose
  // strings already have the room. A move would trade them for this read's,
  // and long-lived strings that change address split the internal heap.
  out = s;
  return true;
}

// Parses a scoreboard document and extracts the event with `event_id`.
// Returns false on a JSON error or when the event is not in the document.
template<typename TInput>
bool parse_scoreboard(TInput &input, const std::string &event_id, uint32_t our_team_id, GameSnapshot &out) {
  JsonDocument filter(detail::json_allocator());
  detail::fill_scoreboard_filter(filter);
  JsonDocument doc(detail::json_allocator());
  DeserializationError err = deserializeJson(doc, input, DeserializationOption::Filter(filter),
                                              DeserializationOption::NestingLimit(40));
  if (err)
    return false;
  for (JsonObjectConst ev : doc["events"].as<JsonArrayConst>()) {
    if (detail::str_or_empty(ev["id"]) != event_id)
      continue;
    return detail::snapshot_from_event(ev, our_team_id, out);
  }
  return false;
}

// Parses a news feed (news_url) into its headlines, up to kNewsMax, each one
// line cleaned like a message entry and joined by '\n' into list (S is the
// string type it fills, PSRAM on the panel). Returns how many, or -1 on a
// JSON error or a document with no articles list.
template<typename TInput, typename S> int parse_news(TInput &input, S &list) {
  JsonDocument filter(detail::json_allocator());
  filter["articles"][0]["headline"] = true;
  JsonDocument doc(detail::json_allocator());
  DeserializationError err = deserializeJson(doc, input, DeserializationOption::Filter(filter),
                                              DeserializationOption::NestingLimit(40));
  if (err || !doc["articles"].is<JsonArrayConst>())
    return -1;
  list.clear();
  int n = 0;
  for (JsonObjectConst a : doc["articles"].as<JsonArrayConst>()) {
    if (n >= (int) kNewsMax)
      break;
    std::string h = message_clean(detail::str_or_empty(a["headline"]), kNewsLineMax, false);
    if (h.empty())
      continue;
    if (!list.empty())
      list += '\n';
    list.append(h.data(), h.size());
    n++;
  }
  return n;
}

}  // namespace espn
