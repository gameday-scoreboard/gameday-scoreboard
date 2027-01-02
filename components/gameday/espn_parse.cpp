// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#include "espn_parse.h"
#include "champ_card.h"
#include "flights.h"
#include "flights_iss.h"
#include "game_leaders.h"
#include "golf_course.h"
#include "racing.h"
#include "racing_board.h"
#include "ufc.h"
#include "ufc_result.h"
#include "ufc_week.h"
#include "nws.h"
#include "pirate.h"
#include "tomorrow_io.h"
#include "weather.h"
#include "weather_station.h"

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cctype>
#include <cstring>

namespace espn {

// A pointer to a literal: no copy in RAM, and one atomic store when a bench
// build swaps it under a read on the worker task.
static std::atomic<const char *> site_root{"https://site.api.espn.com/apis/site/v2/sports/"};

void set_site_root(const char *root) { site_root.store(root, std::memory_order_relaxed); }

static std::atomic<const char *> core_root{"https://sports.core.api.espn.com/v2/sports/"};

void set_core_root(const char *root) { core_root.store(root, std::memory_order_relaxed); }

const char *current_site_root() { return site_root.load(std::memory_order_relaxed); }

const char *current_core_root() { return core_root.load(std::memory_order_relaxed); }

std::string rankings_url(League league) {
  return std::string(core_root.load(std::memory_order_relaxed)) + top25_path(league);
}

// "https://.../sports/football/nfl", with no trailing slash.
static std::string site_base(League league) {
  const LeagueInfo *l = league_info(league);
  return std::string(site_root.load(std::memory_order_relaxed)) + (l != nullptr ? l->path : "football/nfl");
}

std::string golf_url(League league) { return site_base(league) + "/scoreboard"; }

void ufc_url(char *out, size_t n, uint32_t event, uint32_t bout) {
  if (bout == 0)
    snprintf(out, n, "%smma/ufc/scoreboard", site_root.load(std::memory_order_relaxed));
  else
    snprintf(out, n, "%smma/leagues/ufc/events/%u/competitions/%u", core_root.load(std::memory_order_relaxed),
             (unsigned) event, (unsigned) bout);
}

void ufc_result_url(char *out, size_t n, uint32_t event, uint32_t bout) {
  snprintf(out, n, "%smma/leagues/ufc/events/%u/competitions/%u/status", core_root.load(std::memory_order_relaxed),
           (unsigned) event, (unsigned) bout);
}

void ufc_fighter_url(char *out, size_t n, uint32_t fighter) {
  snprintf(out, n, "%smma/athletes/%u", core_root.load(std::memory_order_relaxed), (unsigned) fighter);
}

std::string golf_leaderboard_url(League league, uint32_t event_id) {
  return std::string(site_root.load(std::memory_order_relaxed)) + "golf/leaderboard?league=" + league_path(league) +
         "&event=" + std::to_string(event_id);
}

const char *league_path(League league) {
  const LeagueInfo *l = league_info(league);
  if (l == nullptr)
    return "";
  const char *slash = strrchr(l->path, '/');
  return slash != nullptr ? slash + 1 : l->path;
}

std::string team_option(const Team &t) {
  const LeagueInfo *l = league_info(t.league);
  return std::string(l != nullptr ? l->prefix : "?") + ": " + t.name;
}

std::string team_url(League league, uint32_t espn_id) {
  return site_base(league) + "/teams/" + std::to_string(espn_id);
}

std::string news_url(League league, uint32_t team_id) {
  std::string url = site_base(league) + "/news?limit=" + std::to_string(kNewsMax);
  if (team_id != 0)
    url += "&team=" + std::to_string(team_id);
  return url;
}

std::string schedule_url(League league, uint32_t espn_id) {
  // A soccer team's schedule lists past results unless asked for fixtures.
  if (league_sport(league) == Sport::SOCCER)
    return team_url(league, espn_id) + "/schedule?fixture=true";
  return team_url(league, espn_id) + "/schedule";
}

std::string season_url(League league, uint32_t espn_id, bool results) {
  if (results && league_sport(league) == Sport::SOCCER)
    return team_url(league, espn_id) + "/schedule";
  return schedule_url(league, espn_id);
}

std::string season_post_url(League league, uint32_t espn_id) {
  return team_url(league, espn_id) + "/schedule?seasontype=3";
}

static void civil_from_epoch(int64_t epoch, int &y, int &m, int &d);

std::string team_day_url(League league, uint32_t group, int64_t day_epoch) {
  return team_day_url(league, group, day_epoch, nullptr);
}

static std::string comp_base(League league, const char *comp_slug);

std::string team_day_url(League league, uint32_t group, int64_t day_epoch, const char *comp_slug) {
  std::string url = comp_base(league, comp_slug) + "/scoreboard?";
  int y, m, d;
  civil_from_epoch(day_epoch - 5 * 3600, y, m, d);
  char buf[48];
  if ((league == League::MCBB || league == League::WCBB || league == League::NCAA || league == League::WCVB) &&
      group != 0) {
    snprintf(buf, sizeof(buf), "groups=%u&", (unsigned) group);
    url += buf;
  }
  snprintf(buf, sizeof(buf), "dates=%04d%02d%02d", y, m, d);
  return url + buf;
}

std::string event_url(League league, const std::string &event_id) {
  return site_base(league) + "/scoreboard/" + event_id;
}

// A cup lives next to its league: soccer/eng.1 -> soccer/uefa.champions.
static std::string comp_base(League league, const char *comp_slug) {
  const LeagueInfo *l = league_info(league);
  if (comp_slug == nullptr || l == nullptr)
    return site_base(league);
  const char *slash = strchr(l->path, '/');
  std::string sport = slash != nullptr ? std::string(l->path, slash - l->path + 1) : std::string();
  return site_root.load(std::memory_order_relaxed) + sport + comp_slug;
}

std::string team_url(League league, uint32_t espn_id, const char *comp_slug) {
  return comp_base(league, comp_slug) + "/teams/" + std::to_string(espn_id);
}

std::string event_url(League league, const std::string &event_id, const char *comp_slug) {
  return comp_base(league, comp_slug) + "/scoreboard/" + event_id;
}

std::string summary_url(League league, const std::string &event_id) {
  return site_base(league) + "/summary?event=" + event_id;
}

// Number of days since 1970-01-01 for a UTC epoch, then split into y/m/d.
// Avoids gmtime_r so the host and device agree regardless of libc quirks.
static void civil_from_epoch(int64_t epoch, int &y, int &m, int &d) {
  int64_t z = epoch / 86400 + 719468;
  if (epoch < 0 && epoch % 86400 != 0)
    z -= 1;
  int64_t era = (z >= 0 ? z : z - 146096) / 146097;
  int64_t doe = z - era * 146097;
  int64_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  int64_t yy = yoe + era * 400;
  int64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  int64_t mp = (5 * doy + 2) / 153;
  d = (int) (doy - (153 * mp + 2) / 5 + 1);
  m = (int) (mp < 10 ? mp + 3 : mp - 9);
  y = (int) (yy + (m <= 2 ? 1 : 0));
}

std::string scoreboard_url(League league, uint32_t group, int64_t kickoff_epoch, bool time_tbd) {
  std::string url = site_base(league) + "/scoreboard";
  int y, m, d;
  // ESPN's date parameter is in US Eastern; shift the UTC kickoff by five
  // hours so late east-coast games stay on the right day. Being off by an
  // hour around a DST change only matters for a game kicking off between
  // 11 PM and midnight Eastern, which does not happen in football. A TBD
  // game's midnight placeholder is exactly that case, so it goes by noon.
  if (time_tbd)
    kickoff_epoch = tbd_day_epoch(kickoff_epoch);
  civil_from_epoch(kickoff_epoch - 5 * 3600, y, m, d);
  char buf[64];
  if (league == League::NCAA)
    snprintf(buf, sizeof(buf), "?groups=%u&dates=%04d%02d%02d", (unsigned) group, y, m, d);
  else
    snprintf(buf, sizeof(buf), "?dates=%04d%02d%02d", y, m, d);
  url += buf;
  return url;
}

std::string scan_url(League league, int64_t now_epoch, bool top25, uint32_t group) {
  std::string url = site_base(league) + "/scoreboard";
  int y, m, d;
  civil_from_epoch(now_epoch - scan_day_shift(league), y, m, d);
  char buf[64];
  // 80 is every FBS game. College basketball without a group lists only the
  // ranked teams' games (17 of 132 on 2/14/2026); 50 is all of Division I.
  if (league == League::NCAA)
    snprintf(buf, sizeof(buf), "?groups=%u&limit=300&dates=%04d%02d%02d", (unsigned) (group != 0 ? group : 80), y, m,
             d);
  else if (top25_slate_league(league) && !top25)
    snprintf(buf, sizeof(buf), "?groups=50&limit=300&dates=%04d%02d%02d", y, m, d);
  else
    snprintf(buf, sizeof(buf), "?dates=%04d%02d%02d", y, m, d);
  url += buf;
  return url;
}

// Dark-background variant, shrunk to 64px by ESPN's image resizer. A 500px
// logo PNG is up to 95KB and takes the ESP32 almost two seconds to decode;
// the 64px one is about 3KB and decodes in a few milliseconds.
std::string dark_logo(const char *url) {
  if (url == nullptr)
    return "";
  // ".../guid/<id>/logos/default.png", where ESPN keeps some small schools' logos.
  const char *guid = strstr(url, "/guid/");
  const char *file = guid != nullptr ? strstr(guid, "/default.png") : nullptr;
  if (file != nullptr)
    return std::string("https://a.espncdn.com/combiner/i?img=")
        .append(guid, file - guid)
        .append("/default-dark.png&w=64&h=64");
  // "/500/" becomes "/500-dark/", and a team logo goes through the resizer.
  const char *dark = strstr(url, "/500/");
  const char *path = strstr(url, "/i/teamlogos/");
  const char *from = path != nullptr ? path : url;
  std::string out;
  out.reserve(strlen(from) + 60);
  if (path != nullptr)
    out = "https://a.espncdn.com/combiner/i?img=";
  if (dark != nullptr && dark >= from) {
    out.append(from, dark - from).append("/500-dark/");
    from = dark + 5;
  }
  out += from;
  if (path != nullptr)
    out += "&w=64&h=64";
  return out;
}

// The same URL the scoreboard gives this team, so the logo cache downloads it
// once. The scoreboard's NFL, MLB, NBA, NHL and PWHL logos sit under
// /scoreboard/, and that variant is not always the same picture (the Jets').
std::string team_logo_url(League league, uint32_t espn_id, const char *abbr) {
  std::string a = abbr ? abbr : "";
  for (auto &c : a)
    c = (char) tolower((unsigned char) c);
  const LeagueInfo *l = league_info(league);
  if (l == nullptr)
    return "";
#if LEAGUE_CBASE() || LEAGUE_CSOFT()
  // ESPN gives a school a team id of its own in these two, but its logo
  // files go by the number every other college league has it under.
  if (league == League::CBASE || league == League::CSOFT) {
    const Team *t = std::find_if(std::begin(kTeams), std::end(kTeams),
                                 [&](const Team &x) { return x.league == league && x.espn_id == espn_id; });
    if (t == std::end(kTeams))
      return "";
    char png[64];
    snprintf(png, sizeof(png), "https://a.espncdn.com/i/teamlogos/%s/500/%u.png", l->logo_dir, (unsigned) t->group);
    return dark_logo(png);
  }
#endif
  std::string file = l->logo_by_id ? std::to_string(espn_id) : a;
  bool scoreboard = league == League::NFL || league == League::MLB || league == League::NBA || league == League::NHL ||
                    (LEAGUE_PWHL() != 0 && league == League::PWHL);
#if LEAGUE_UFL()
  scoreboard = scoreboard || league == League::UFL;
#endif
#if LEAGUE_GLEAGUE()
  if (league == League::GLEAGUE) {
    const char *guid = espn_id == 22  ? "ed81f2d5-eaa5-343d-5b76-c685a731f733"   // Coachella Valley
                       : espn_id == 7 ? "373d77e0-4edd-aaeb-ec83-eefc2ca511cb"  // Noblesville
                                      : nullptr;
    if (guid != nullptr)
      return dark_logo((std::string("https://a.espncdn.com/guid/") + guid + "/logos/default.png").c_str());
    // Two go by ESPN's longer names, and Rip City's is with the plain ones.
    scoreboard = espn_id != 128019;
    file = espn_id == 128019 ? "rcity" : espn_id == 129713 ? "valley" : file;
  }
#endif
  return dark_logo((std::string("https://a.espncdn.com/i/teamlogos/") + l->logo_dir +
                    (scoreboard ? "/500/scoreboard/" : "/500/") + file + ".png").c_str());
}

// What a hockey league's own rules, colors and short names add to a game built
// from the day's list, which has no event to read them from (hockey_from_event).
static void hockey_snapshot(League league, GameSnapshot &g) {
  if (g.sport != Sport::HOCKEY)
    return;
#if LEAGUE_PWHL() || LEAGUE_WCHK()
  fill_hockey_color(league, g.team_id, g.team_color);
  fill_hockey_color(league, g.opp_id, g.opp_color);
#endif
#if LEAGUE_PWHL()
  g.nhl.pwhl = league == League::PWHL;
#endif
  g.nhl.college = college_hockey(league);
  if (g.nhl.college) {
    detail::college_abbr(g.team_id, g.team_abbr);
    detail::college_abbr(g.opp_id, g.opp_abbr);
  }
}

GameSnapshot final_snapshot(const Final &f) {
  GameSnapshot g;
  g.valid = true;
  g.state = GameState::POST;
  g.completed = true;
  g.kickoff_epoch = f.kickoff_epoch;
  g.short_detail = f.detail;
  g.team_id = f.away_id;
  g.opp_id = f.home_id;
  g.team_score = f.away_score;
  g.opp_score = f.home_score;
  g.team_rank = f.away_rank;
  g.opp_rank = f.home_rank;
  g.team_abbr = f.away_abbr;
  g.opp_abbr = f.home_abbr;
  g.team_color = f.away_color;
  g.opp_color = f.home_color;
  g.team_record = f.away_record;
  g.opp_record = f.home_record;
  g.team_logo = team_logo_url((League) f.league, f.away_id, f.away_abbr.c_str());
  g.opp_logo = team_logo_url((League) f.league, f.home_id, f.home_abbr.c_str());
  g.sport = league_sport((League) f.league);
  hockey_snapshot((League) f.league, g);
  g.soc.team_shootout = f.away_shootout;
  g.soc.opp_shootout = f.home_shootout;
  g.game_name = f.round;  // "" off a tournament row; a card's snapshot, built once per card like the logos above
  return g;
}

GameSnapshot pending_snapshot(const Pending &p) {
  GameSnapshot g;
  g.valid = true;
  g.state = GameState::PRE;
  g.event_id = p.event_id;
  g.kickoff_epoch = p.kickoff_epoch;
  g.team_id = p.away_id;
  g.opp_id = p.home_id;
  g.team_rank = p.away_rank;
  g.opp_rank = p.home_rank;
  g.neutral_site = p.neutral;
  g.team_abbr = p.away_abbr;
  g.opp_abbr = p.home_abbr;
  g.team_color = p.away_color;
  g.opp_color = p.home_color;
  g.team_record = p.away_record;
  g.opp_record = p.home_record;
  g.tv = p.tv;
  g.team_logo = team_logo_url((League) p.league, p.away_id, p.away_abbr.c_str());
  g.opp_logo = team_logo_url((League) p.league, p.home_id, p.home_abbr.c_str());
  g.sport = league_sport((League) p.league);
  hockey_snapshot((League) p.league, g);
  g.game_name = p.round;  // as final_snapshot's
  return g;
}

bool parse_team_str(const std::string &json, Schedule &out, League league) { return parse_team(json, league, out); }

bool parse_upcoming_str(const std::string &json, uint32_t our_team_id, size_t max, std::vector<Upcoming> &out,
                        League league) {
  return parse_upcoming(json, league, our_team_id, max, out);
}

bool parse_scoreboard_str(const std::string &json, const std::string &event_id, uint32_t our_team_id,
                          GameSnapshot &out) {
  return parse_scoreboard(json, event_id, our_team_id, out);
}

bool parse_team_game_str(const std::string &json, uint32_t our_team_id, Schedule &out, const std::string &skip_event) {
  return parse_team_game(json, our_team_id, skip_event, out) == 1;
}

bool parse_event_str(const std::string &json, Sport sport, uint32_t our_team_id, GameSnapshot &out,
                     const std::string &event_id, bool *parsed) {
  return parse_event(json, sport, our_team_id, out, event_id, parsed);
}

bool parse_summary_str(const std::string &json, Sport sport, uint32_t our_team_id, const std::string &event_id,
                       LeadersStage stage, GameLeaders &out) {
  return parse_summary(json, sport, our_team_id, event_id, stage, out);
}
int parse_news_str(const std::string &json, std::string &list) { return parse_news(json, list); }
bool parse_season_from(ByteSource &in, League league, uint32_t our_team_id, SeasonRead &out) {
  return parse_season(in, league, our_team_id, out);
}
bool parse_golf_from(ByteSource &in, League league, const uint32_t *fav_ids, size_t fav_count, GolfBoard &out,
                     bool keep_field) {
  return parse_golf(in, league, fav_ids, fav_count, out, keep_field);
}
bool parse_golf_courses_from(ByteSource &in, uint32_t &host_id, uint8_t &courses, GolfBoardCut &cut) {
  golf::GolfTournament t;
  host_id = 0;
  courses = 0;
  if (!golf::parse_golf_tournament_from(t, in))
    return false;
  host_id = golf::host_course_id(t);
  courses = t.n_courses;
  cut.round = t.cut.round;
  cut.made = t.cut.made();
  cut.score = cut.made ? t.cut.score : 0;
  return true;
}
bool parse_champ_road(ByteSource &in, Champ &c) {
  JsonDocument filter(detail::json_allocator());
  JsonObject ev = filter["events"].add<JsonObject>();
  ev["date"] = true;
  JsonObject comp = ev["competitions"].add<JsonObject>();
  comp["status"]["type"]["completed"] = true;
  comp["notes"].add<JsonObject>()["headline"] = true;
  JsonObject side = comp["competitors"].add<JsonObject>();
  side["winner"] = true;
  side["score"]["value"] = true;
  side["team"]["id"] = true;
  side["team"]["abbreviation"] = true;
  JsonDocument doc(detail::json_allocator());
  if (deserializeJson(doc, in, DeserializationOption::Filter(filter), DeserializationOption::NestingLimit(40)) ||
      !doc["events"].is<JsonArrayConst>())
    return false;
  if (c.n == 0)
    return false;
  c.game[0] = c.title();  // a second read starts over from the title game
  c.n = 1;
  c.road = false;
  uint8_t number = 0;
  for (JsonObjectConst e : doc["events"].as<JsonArrayConst>()) {
    JsonObjectConst game = e["competitions"][0];
    ChampGame g;
    g.at = parse_iso8601_z(e["date"].as<const char *>());
    // Under two months from the first round to the title in both leagues
    if (!(game["status"]["type"]["completed"] | false) || g.at >= c.kickoff || g.at < c.kickoff - 60 * 86400)
      continue;
    bool won = false;
    for (JsonObjectConst s : game["competitors"].as<JsonArrayConst>()) {
      const uint32_t id = (uint32_t) atol(s["team"]["id"] | "0");
      // ESPN's number can be anything a float holds, more than an int16_t does
      const float value = s["score"]["value"] | 0.0f;
      const int16_t score = value > 0.0f && value < 1000.0f ? (int16_t) value : 0;
      if (id == c.id) {
        won = s["winner"] | false;
        g.us = score;
      } else {
        g.opp_id = id;
        g.them = score;
        champ_copy(g.opp, sizeof(g.opp), s["team"]["abbreviation"] | "");
      }
    }
    if (!won || g.opp_id == 0)
      continue;
    champ_round(detail::str_or_empty(game["notes"][0]["headline"]), ++number, g.round);
    champ_add(c, g);
  }
  c.road = c.n > 1;
  return true;
}
bool parse_season_str(const std::string &json, uint32_t our_team_id, SeasonRead &out, League league) {
  struct StringSource : ByteSource {
    const std::string &s;
    size_t at{0};
    explicit StringSource(const std::string &str) : s(str) {}
    size_t next_block(char *buf, size_t n) override {
      const size_t k = s.copy(buf, n, at);
      at += k;
      return k;
    }
  } src(json);
  return parse_season_from(src, league, our_team_id, out);
}

bool parse_geocode_from(ByteSource &input, WxPlace &out) { return parse_geocode(input, out); }
bool parse_where_from(ByteSource &input, WxPlace &out) { return parse_where(input, out); }
bool parse_forecast_from(ByteSource &input, WxForecast &out, WxUtcOffset offset) {
  return parse_forecast(input, out, offset);
}
bool parse_hour_from(ByteSource &input, WxHour &out) { return parse_hour(input, out); }
bool parse_stations_from(ByteSource &input, float lat, float lon, int64_t now, WxStation &out) {
  return parse_stations(input, lat, lon, now, out);
}
bool parse_pirate_from(ByteSource &input, float lat, float lon, int64_t at, WxForecast &out, WxUtcOffset offset) {
  return parse_pirate(input, lat, lon, at, out, offset);
}
bool parse_tomorrow_from(ByteSource &input, float lat, float lon, int64_t at, WxForecast &out, WxUtcOffset offset) {
  return parse_tomorrow(input, lat, lon, at, out, offset);
}
bool parse_nws_grid_from(ByteSource &input, NwsGrid &out) { return parse_nws_grid(input, out); }
bool parse_nws_days_from(ByteSource &input, NwsDays &out) { return parse_nws_days(input, out); }
bool parse_nws_hour_from(ByteSource &input, int64_t kickoff, WxHour &out) { return parse_nws_hour(input, kickoff, out); }
bool parse_sky_from(ByteSource &input, float home_lat, float home_lon, float radius_km, Sky &out) {
  return parse_sky(input, home_lat, home_lon, radius_km, out);
}
bool parse_route_from(ByteSource &input, Route &out) { return parse_route(input, out); }
bool parse_iss_from(ByteSource &input, Iss &out) { return parse_iss(input, out); }
bool parse_f1_weekend_from(ByteSource &input, int64_t now, F1Weekend &out, const RacingSeries &series) {
  return parse_f1_weekend(input, now, out, series);
}
bool parse_f1_order_from(ByteSource &input, F1Order &out) { return parse_f1_order(input, out); }
bool parse_f1_status_from(ByteSource &input, F1Status &out) { return parse_f1_status(input, out); }
bool parse_f1_stat_from(ByteSource &input, F1Stat &out) { return parse_f1_stat(input, out); }
#if RACING_BOARDS()
bool parse_board_races_from(ByteSource &input, int64_t now, F1Weekend &out, const BoardSeries &series) {
  return parse_board_races(input, now, out, series);
}
bool parse_board_points_from(ByteSource &input, uint32_t follow, BoardPoints &out) {
  return parse_board_points(input, follow, out);
}
#endif
bool parse_ufc_card_from(ByteSource &input, UfcCard &out) { return parse_ufc_card(input, out); }
bool parse_ufc_bout_from(ByteSource &input, uint32_t bout, UfcBoutInfo &out) { return parse_ufc_bout(input, bout, out); }
bool parse_ufc_result_from(ByteSource &input, uint32_t bout, UfcResult &out) { return parse_ufc_result(input, bout, out); }
bool parse_ufc_tape_from(ByteSource &input, uint32_t fighter, UfcTape &out) {
  return parse_ufc_tape(input, fighter, out);
}

uint32_t parse_color(const std::string &hex) {
  if (hex.size() != 6)
    return 0xFFFFFF;
  char *end = nullptr;
  unsigned long v = strtoul(hex.c_str(), &end, 16);
  if (end == nullptr || *end != '\0')
    return 0xFFFFFF;
  return (uint32_t) v;
}

static const char *score_word(int delta, bool ours) {
  switch (delta) {
    case 6:
    case 7:
    case 8:
      return ours ? "TOUCHDOWN!" : "TOUCHDOWN";
    case 3:
      return ours ? "FIELD GOAL!" : "FIELD GOAL";
    case 1:
      return ours ? "EXTRA POINT!" : "EXTRA POINT";
    case 2:
      return ours ? "2-POINT!" : "2-POINT";
    default:
      return ours ? "SCORE!" : "SCORE";
  }
}

Splash decide_splash(const GameSnapshot &prev, const GameSnapshot &cur, bool opponent_splashes, bool neutral) {
  if (cur.sport == Sport::BASEBALL)
    return baseball_splash(prev, cur, opponent_splashes, neutral);
  if (cur.sport == Sport::SOCCER)
    return soccer_splash(prev, cur, opponent_splashes, neutral);
  if (cur.sport == Sport::BASKETBALL)
    return basketball_splash(prev, cur, opponent_splashes, neutral);
  if (cur.sport == Sport::HOCKEY)
    return hockey_splash(prev, cur, opponent_splashes, neutral);
  if (cur.sport == Sport::VOLLEYBALL)
    return volleyball_splash(prev, cur, opponent_splashes, neutral);
#if SPORT_LACROSSE()
  if (cur.sport == Sport::LACROSSE)
    return lacrosse_splash(prev, cur, opponent_splashes, neutral);
#endif
  Splash none;
  if (!prev.valid || !cur.valid || prev.event_id != cur.event_id)
    return none;
  if (prev.state == GameState::IN && cur.state == GameState::POST) {
    // ESPN also moves a suspended or canceled game to post, with completed
    // false. Only a completed game has a winner.
    if (!cur.completed)
      return none;
    if (cur.team_score > cur.opp_score)
      return Splash{cur.team_abbr + " WINS!", parse_color(cur.team_color)};
    if (neutral && cur.opp_score > cur.team_score)
      return Splash{cur.opp_abbr + " WINS!", parse_color(cur.opp_color)};
    return none;
  }
  if (prev.state != GameState::IN || cur.state != GameState::IN)
    return none;
  int delta = football_points(cur, cur.team_score - prev.team_score);
#if LEAGUE_UFL()
  if (cur.three_try && delta > 0)
    return Splash{neutral ? cur.team_abbr + " 3-POINT" : "3-POINT!", parse_color(cur.team_color)};
  if (cur.three_try)
    return opponent_splashes ? Splash{cur.opp_abbr + " 3-POINT", parse_color(cur.opp_color)} : none;
#endif
  if (delta > 0 && neutral)
    return Splash{cur.team_abbr + " " + score_word(delta, false), parse_color(cur.team_color)};
  if (delta > 0)
    return Splash{score_word(delta, true), parse_color(cur.team_color)};
  int odelta = football_points(cur, cur.opp_score - prev.opp_score);
  if (odelta > 0 && opponent_splashes)
    return Splash{cur.opp_abbr + " " + score_word(odelta, false), parse_color(cur.opp_color)};
  return none;
}

namespace detail {

void add_part(std::string &out, const std::string &part) {
  if (part.empty())
    return;
  if (!out.empty())
    out += " | ";
  out += part;
}

// "#19 ILL" for a side in the AP Top 25, the plain abbreviation otherwise.
static std::string ranked_abbr(const std::string &abbr, uint8_t rank) {
  if (rank < 1 || rank > 25)
    return abbr;
  char num[8];
  snprintf(num, sizeof(num), "#%u ", (unsigned) rank);
  return num + abbr;
}

// One side's ticker part: "#19 ILL 7-0", "ILL 7-0", or "#19 ILL" for a
// ranked side with no record yet. "" when it has neither.
static std::string side_part(const std::string &abbr, uint8_t rank, const std::string &record) {
  const bool ranked = rank >= 1 && rank <= 25;
  if (record.empty())
    return ranked ? ranked_abbr(abbr, rank) : std::string();
  return ranked_abbr(abbr, rank) + " " + record;
}

std::string records_line(const GameSnapshot &s) {
  std::string out;
  add_part(out, side_part(s.team_abbr, s.team_rank, s.team_record));
  add_part(out, side_part(s.opp_abbr, s.opp_rank, s.opp_record));
  return out;
}

std::string ranked_teams(const GameSnapshot &s) {
  std::string out;
  if (s.team_rank >= 1 && s.team_rank <= 25)
    out = ranked_abbr(s.team_abbr, s.team_rank);
  if (s.opp_rank >= 1 && s.opp_rank <= 25)
    out += (out.empty() ? "" : ", ") + ranked_abbr(s.opp_abbr, s.opp_rank);
  return out;
}

std::string pregame_records(const GameSnapshot &s, bool records) {
  if (!records)
    return ranked_teams(s);
  std::string out = side_part(s.team_abbr, s.team_rank, s.team_record);
  const std::string opp = side_part(s.opp_abbr, s.opp_rank, s.opp_record);
  if (!opp.empty())
    out += (out.empty() ? "" : ", ") + opp;
  return out;
}

// "1381" to "1,381". Anything but digits is dropped first, so a count ESPN
// already wrote as "1,381" comes out the same instead of "1,,381".
static std::string with_commas(const std::string &number) {
  std::string digits, out;
  for (char c : number)
    if (c >= '0' && c <= '9')
      digits += c;
  size_t n = digits.size();
  for (size_t i = 0; i < n; i++) {
    if (i > 0 && (n - i) % 3 == 0)
      out += ',';
    out += digits[i];
  }
  return out;
}

std::string leader_line(const std::string &short_name, const std::string &display_value) {
  std::string name = leader_short_surname(short_name);
  std::string yards, tds;
  football_yards_tds(display_value, yards, tds);
  std::string yds = with_commas(yards);
  if (name.empty() || yds.empty())
    return "";
  std::string out = name + " " + yds + " yds";
  if (!tds.empty())
    out += " " + tds + " TD";
  return out;
}

std::string stat_leader(const std::string &short_name, const std::string &value, const char *unit) {
  // Digits with at most one point, and not all zeros: "35.0", "42", ".291"
  bool point = false, nonzero = false;
  for (char c : value) {
    if (c == '.' && !point)
      point = true;
    else if (c >= '0' && c <= '9')
      nonzero |= c != '0';
    else
      return "";
  }
  std::string name = leader_short_surname(short_name);
  if (name.empty() || !nonzero)
    return "";
  return name + " " + value + " " + unit;
}

std::string pregame_name(const GameSnapshot &s) {
  if (!s.game_name.empty() || s.week == 0)
    return s.game_name;
  return "Week " + std::to_string(s.week);
}

std::string venue_line(const GameSnapshot &s, const TickerOptions &o) {
  std::string venue = s.venue == s.game_name ? std::string() : s.venue;
  const std::string &weather = o.weather.empty() ? s.weather : o.weather;
  if (weather.empty())
    return venue;
  return venue.empty() ? weather : weather + " at " + venue;
}

void add_odds(std::string &out, const GameSnapshot &s, const TickerOptions &o, const std::string &odds) {
  if (!o.odds)
    return;
  add_part(out, odds);
  if (!s.over_under.empty())
    add_part(out, "O/U " + s.over_under);
  add_part(out, s.tv);
}

void add_odds(std::string &out, const GameSnapshot &s, const TickerOptions &o) { add_odds(out, s, o, s.odds); }

void add_leaders(std::string &out, const GameSnapshot &s, const TickerOptions &o) {
  if (!o.leaders)
    return;
  add_part(out, s.team_leader);
  add_part(out, s.opp_leader);
}

void add_last_play(std::string &out, std::string play) {
  if (play.size() > 160) {
    // Back to the start of a letter: an accented one is two bytes or more.
    size_t cut = 157;
    while (cut > 0 && ((unsigned char) play[cut] & 0xC0) == 0x80)
      cut--;
    play.resize(cut);
    play += "...";
  }
  add_part(out, play);
}

}  // namespace detail

using detail::add_last_play;
using detail::add_odds;
using detail::add_part;
using detail::pregame_name;
using detail::pregame_records;
using detail::records_line;
using detail::venue_line;

std::string no_game_text(bool clock_set, bool live_mode, bool no_game_confirmed, uint32_t misses, bool captive,
                         uint32_t since_join_ms, Net net) {
  if (captive)
    return "Wi-Fi needs a sign-in";
  const bool late = clock_late(clock_set, since_join_ms);
  if (!clock_set && !late)
    return "Getting ready";
  if (!late && no_game_confirmed && !(live_mode && misses >= kLiveMisses))
    return "";
  return trouble_head(score_trouble(late, misses, net));
}

std::string status_text(const GameSnapshot &s, const TickerOptions &o, const std::string &kickoff_local) {
  if (s.sport == Sport::BASEBALL)
    return baseball_status_text(s, o, kickoff_local);
  if (s.sport == Sport::SOCCER)
    return soccer_status_text(s, o, kickoff_local);
  if (s.sport == Sport::BASKETBALL)
    return basketball_status_text(s, o, kickoff_local);
  if (s.sport == Sport::HOCKEY)
    return hockey_status_text(s, o, kickoff_local);
  if (s.sport == Sport::VOLLEYBALL)
    return volleyball_status_text(s, o, kickoff_local);
#if SPORT_LACROSSE()
  if (s.sport == Sport::LACROSSE)
    return lacrosse_status_text(s, o, kickoff_local);
#endif
  std::string out;
  switch (s.state) {
    case GameState::NOT_FOUND:
      return "No upcoming game";
    case GameState::PRE:
      add_part(out, pregame_name(s));
      add_part(out, kickoff_local.empty() ? s.short_detail : kickoff_local);
      add_part(out, pregame_records(s, o.records));
      add_odds(out, s, o);
      detail::add_leaders(out, s, o);
      add_part(out, venue_line(s, o));
      return out;
    case GameState::POST:
      // A game that ended without being completed says why: Postponed,
      // Canceled or Suspended
      out = s.completed || s.short_detail.empty() ? std::string("Final") : s.short_detail;
      add_part(out, records_line(s));
      return out;
    case GameState::IN:
      break;
  }
  if (s.short_detail.find("Halftime") != std::string::npos) {
    out = "Halftime";
    add_part(out, records_line(s));
    return out;
  }
  if (o.down_distance && !o.row_down)
    add_part(out, s.down_distance);
  if (o.clock)
    add_part(out, s.short_detail);
  if (o.last_play) {
    add_last_play(out, s.last_play);
    if (!s.drive.empty())
      add_part(out, "Drive: " + s.drive);
  }
  if (o.odds && !o.row_win && o.win_due)
    add_part(out, win_chance(s));
#if LEAGUE_UFL()
  // ESPN sends no plays for it: the network, not the clock a second time
  if (out.empty() && s.ufl)
    out = s.tv;
#endif
  if (out.empty())
    out = s.short_detail.empty() ? "In Progress" : s.short_detail;
  return out;
}

bool timeout_play(const std::string &text) {
  std::string low = text;
  for (char &c : low)
    c = (char) tolower((unsigned char) c);
  return low.find("timeout") != std::string::npos;
}

std::string win_chance(const GameSnapshot &s) {
  if (s.team_win_pct < 1)
    return "";
  // The side ahead in ESPN's model, so the number is always 50 or more.
  bool ours = s.team_win_pct >= 50;
  int pct = ours ? s.team_win_pct : 100 - s.team_win_pct;
  return (ours ? s.team_abbr : s.opp_abbr) + " " + std::to_string(pct) + "% to win";
}

std::string ha_status_text(const GameSnapshot &s, const std::string &kickoff_local) {
  std::string out;
  switch (s.state) {
    case GameState::NOT_FOUND:
      return "No upcoming game";
    case GameState::PRE:
      add_part(out, s.game_name);
      add_part(out, s.team_abbr + " vs " + s.opp_abbr);
      add_part(out, kickoff_local.empty() ? s.short_detail : kickoff_local);
      return out;
    case GameState::POST:
      out = s.completed || s.short_detail.empty() ? std::string("Final") : s.short_detail;
      break;
    case GameState::IN:
      out = s.short_detail.find("Halftime") != std::string::npos ? "Halftime" : "Live";
      break;
  }
  add_part(out, s.team_abbr + " " + std::to_string(s.team_score) + ", " + s.opp_abbr + " " +
                    std::to_string(s.opp_score));
  return out;
}

// Bowls named after their sponsor ("Allstate Sugar Bowl") go by the word
// before "Bowl". Only bowls whose sponsor changes or runs long are listed; one
// not here keeps its full name.
static const char *const kBowls[] = {
    "Rose",       "Sugar",        "Orange",     "Cotton",      "Fiesta",          "Peach",        "Citrus",
    "Gator",      "Sun",          "Liberty",    "Alamo",       "Holiday",         "Texas",        "Music City",
    "Las Vegas",  "Pinstripe",    "Military",   "New Mexico",  "Independence",    "Gasparilla",   "Frisco",
    "Fenway",     "Armed Forces", "Arizona",    "Hawai'i",     "Hawaii",          "Cure",         "New Orleans",
    "Camellia",   "Boca Raton",   "Birmingham", "Bahamas",     "First Responder", "Myrtle Beach",
    "Puerto Rico", "Poinsettia",
};

static bool replace_first(std::string &s, const char *from, const char *to) {
  size_t at = s.find(from);
  if (at == std::string::npos)
    return false;
  s.replace(at, strlen(from), to);
  return true;
}

// "FLEX: 3:30 - 4:30pm OR 6 - 8pm ET start": ESPN puts a TBD game's TV
// window in the same notes as game names.
static bool has_time_of_day(const std::string &lower) {
  for (size_t i = 0; i + 2 < lower.size(); i++) {
    if (!isdigit((unsigned char) lower[i]))
      continue;
    size_t j = i + 1;
    while (j < lower.size() && lower[j] == ' ')
      j++;
    if (j + 1 < lower.size() && (lower[j] == 'a' || lower[j] == 'p') && lower[j + 1] == 'm')
      return true;
  }
  return lower.find(" et start") != std::string::npos;
}

std::string short_game_name(const std::string &headline) {
  if (headline.empty())
    return "";
  std::string s = headline;
  std::string lower = s;
  for (char &c : lower)
    c = (char) tolower((unsigned char) c);
  if (has_time_of_day(lower))
    return "";
  // Sponsor tails: "... Presented by AT&T", "LA Bowl Hosted by Gronk",
  // "Ivy League Tournament pres. by TIAA"
  for (const char *tail : {" presented by ", " pres. by ", " powered by ", " hosted by "}) {
    size_t at = lower.find(tail);
    if (at != std::string::npos) {
      s.resize(at);
      lower.resize(at);
    }
  }
  // Notes that report a result or a schedule change, not a name: "Paris
  // Saint-Germain win 4-3 on penalties", "Rain - Makeup date April 5". After
  // the tail, so a sponsor's name can't wipe out the game's.
  for (const char *note : {" win ", " wins ", "makeup", "postponed", "suspended"})
    if (lower.find(note) != std::string::npos)
      return "";
  // A playoff game at a bowl goes by the bowl
  size_t at = s.find(" at the ");
  if (at != std::string::npos && s.find(" Bowl", at) != std::string::npos)
    s = s.substr(at + 8);
  if (!replace_first(s, "College Football Playoff National Championship", "CFP Championship"))
    replace_first(s, "College Football Playoff", "CFP");
  // "NFC Wild Card Playoffs", "AFC Divisional Playoffs"
  static const char kPlayoffs[] = " Playoffs";
  size_t n = sizeof(kPlayoffs) - 1;
  if (s.size() > n && s.compare(s.size() - n, n, kPlayoffs) == 0)
    s.resize(s.size() - n);
#if LEAGUE_MCVB()
  // The NCAA's: "NC" is National Collegiate, one title for every division.
  replace_first(s, "NC Men's Volleyball Tournament", "NCAA Tournament");
#endif
  for (const char *bowl : kBowls) {
    // "<bowl> Bowl" at the start or after a space: the first time it is there
    const size_t len = strlen(bowl);
    size_t b = s.find(bowl);
    while (b != std::string::npos && s.compare(b + len, 5, " Bowl") != 0)
      b = s.find(bowl, b + 1);
    if (b != std::string::npos && (b == 0 || s[b - 1] == ' ')) {
      s = s.substr(b, len + 5);
      break;
    }
  }
  return s;
}

void kickoff_label(char *out, size_t n, const struct tm &kick_local, const struct tm &now_local, bool time_tbd) {
  if (n == 0)
    return;
  out[0] = '\0';
  static const char *const kDays[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
  static const char *const kMonths[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                        "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
  // An ESPTime the panel couldn't convert comes out with month and weekday
  // -1: no kickoff time to show.
  if (kick_local.tm_mon < 0 || kick_local.tm_mon > 11 || kick_local.tm_wday < 0 || kick_local.tm_wday > 6)
    return;
  int64_t diff = local_day(kick_local) - local_day(now_local);
  char when[16];
  if (diff == 0)
    snprintf(when, sizeof(when), "Today");
  else if (diff == 1)
    snprintf(when, sizeof(when), "Tomorrow");
  else if (diff > 1 && diff < 7)
    snprintf(when, sizeof(when), "%s", kDays[kick_local.tm_wday]);
  else
    snprintf(when, sizeof(when), "%s %d", kMonths[kick_local.tm_mon], kick_local.tm_mday);
  if (time_tbd) {
    snprintf(out, n, "%s TBD", when);
    return;
  }
  int h = kick_local.tm_hour % 12;
  if (h == 0)
    h = 12;
  snprintf(out, n, "%s %d:%02d %s", when, h, kick_local.tm_min, kick_local.tm_hour < 12 ? "AM" : "PM");
}

std::string kickoff_label(const struct tm &kick_local, const struct tm &now_local, bool time_tbd) {
  char buf[32];
  kickoff_label(buf, sizeof(buf), kick_local, now_local, time_tbd);
  return buf;
}

static int64_t epoch_from_civil(int y, int mo, int d, int h, int mi, int sec) {
  // days from civil (Howard Hinnant's algorithm)
  int yy = y - (mo <= 2 ? 1 : 0);
  int64_t era = (yy >= 0 ? yy : yy - 399) / 400;
  int64_t yoe = yy - era * 400;
  int64_t doy = (153 * (mo + (mo > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  int64_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  int64_t days = era * 146097 + doe - 719468;
  return days * 86400 + h * 3600 + mi * 60 + sec;
}

int scan_counts(const char *s, const char *widths, const char *seps, int *out) {
  int n = 0;
  for (; widths[n] != '\0'; n++) {
    if (n != 0 && *s++ != seps[n - 1])
      return n;
    int v = 0, digits = 0;
    for (; digits < widths[n] - '0' && *s >= '0' && *s <= '9'; digits++)
      v = v * 10 + (*s++ - '0');
    if (digits == 0)
      return n;
    out[n] = v;
  }
  return n;
}

// "2026-09-05T19:30Z" or "2026-09-05T19:30:00Z" (ESPN always sends UTC).
// The field widths keep a run of digits from overflowing an int, and a date
// out of range reads as no date, like garbage does.
int64_t parse_iso8601_z(const char *s) {
  if (s == nullptr)
    return 0;
  int t[6] = {};
  const int n = scan_counts(s, "422222", "--T::", t);
  const int y = t[0], mo = t[1], d = t[2], h = t[3], mi = t[4], sec = t[5];
  if (n < 5 || y < 1970 || mo < 1 || mo > 12 || d < 1 || d > 31 || h > 23 || mi > 59 || sec > 60)
    return 0;
  return epoch_from_civil(y, mo, d, h, mi, sec);
}

int64_t parse_http_date(const std::string &s) {
  static const char *const kMonths[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                        "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
  // "Sat, 17 Oct 2026 23:39:29 GMT": fixed width, so check it by position.
  if (s.size() != 29 || s[3] != ',' || s[4] != ' ' || s[7] != ' ' || s[11] != ' ' || s[16] != ' ' ||
      s[19] != ':' || s[22] != ':' || s.compare(25, 4, " GMT") != 0)
    return 0;
  auto num = [&s](size_t at, size_t len) {
    int v = 0;
    for (size_t i = at; i < at + len; i++) {
      if (s[i] < '0' || s[i] > '9')
        return -1;
      v = v * 10 + (s[i] - '0');
    }
    return v;
  };
  int mo = 0;
  for (int i = 0; i < 12; i++)
    if (s.compare(8, 3, kMonths[i]) == 0)
      mo = i + 1;
  int d = num(5, 2), y = num(12, 4), h = num(17, 2), mi = num(20, 2), sec = num(23, 2);
  if (mo == 0 || d < 1 || d > 31 || y < 2020 || y > 2099 || h < 0 || h > 23 || mi < 0 || mi > 59 || sec < 0 ||
      sec > 60)
    return 0;
  return epoch_from_civil(y, mo, d, h, mi, sec);
}

static std::string period_name(int period) {
  switch (period) {
    case 1:
      return "1st";
    case 2:
      return "2nd";
    case 3:
      return "3rd";
    case 4:
      return "4th";
    case 5:
      return "OT";
    default:
      return period > 5 ? std::to_string(period - 4) + "OT" : "";
  }
}

std::string clock_text(const GameSnapshot &s) {
  if (s.sport == Sport::BASEBALL)
    return baseball_clock_text(s);
  if (s.sport == Sport::SOCCER)
    return soccer_clock_text(s);
  if (s.sport == Sport::BASKETBALL)
    return basketball_clock_text(s);
  if (s.sport == Sport::HOCKEY)
    return hockey_clock_text(s);
  if (s.sport == Sport::VOLLEYBALL)
    return volleyball_clock_text(s);
  bool has_clock = s.display_clock.find(':') != std::string::npos && s.period > 0;
  bool special = s.short_detail.find(':') == std::string::npos;  // Halftime, End of 3rd, Delayed, Final
  if (!has_clock || special)
    return clock_detail(s.short_detail);
  return s.display_clock + " " + period_name(s.period);
}

std::string clock_detail(const std::string &short_detail) {
  std::string t = short_detail;
  size_t dash = t.find(" - ");
  if (dash != std::string::npos)
    t.replace(dash, 3, " ");
  static const char kEnd[] = "End of ";
  const size_t start = sizeof(kEnd) - 1;
  if (t.compare(0, start, kEnd) != 0)
    return t;
  size_t digits = 0;
  while (start + digits < t.size() && t[start + digits] >= '0' && t[start + digits] <= '9')
    digits++;
  if (digits == 0)
    return t;  // "End of 1st", "End of OT"
  const std::string n = t.substr(start, digits), rest = t.substr(start + digits);
  if (rest != "OT" && rest != "st OT" && rest != "nd OT" && rest != "rd OT" && rest != "th OT")
    return t;
  return n == "1" ? "End OT" : "End " + n + "OT";
}

const char *state_name(GameState s) {
  switch (s) {
    case GameState::PRE:
      return "PRE";
    case GameState::IN:
      return "IN";
    case GameState::POST:
      return "POST";
    default:
      return "NOT_FOUND";
  }
}

}  // namespace espn
